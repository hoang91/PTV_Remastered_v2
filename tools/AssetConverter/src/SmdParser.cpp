#include "SmdParser.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>

namespace ptv {

namespace {

class BinaryReader {
public:
    explicit BinaryReader(const std::vector<uint8_t>& data) : data_(data) {}

    size_t Pos() const { return pos_; }
    size_t Size() const { return data_.size(); }
    size_t Remaining() const { return pos_ <= data_.size() ? (data_.size() - pos_) : 0; }

    bool Seek(size_t offset) {
        if (offset > data_.size()) {
            return false;
        }
        pos_ = offset;
        return true;
    }

    bool ReadBytes(void* dst, size_t count) {
        if (count > Remaining()) {
            return false;
        }
        if (count > 0) {
            std::memcpy(dst, data_.data() + pos_, count);
            pos_ += count;
        }
        return true;
    }

    template <typename T>
    bool ReadStruct(T& out) {
        return ReadBytes(&out, sizeof(T));
    }

    template <typename T>
    bool ReadArray(std::vector<T>& out, int32_t count, int32_t maxReasonableCount = 50'000'000) {
        if (count < 0 || count > maxReasonableCount) {
            return false;
        }
        const uint64_t totalBytes = static_cast<uint64_t>(count) * sizeof(T);
        if (totalBytes > Remaining()) {
            return false;
        }
        out.resize(static_cast<size_t>(count));
        if (totalBytes > 0) {
            return ReadBytes(out.data(), static_cast<size_t>(totalBytes));
        }
        return true;
    }

private:
    const std::vector<uint8_t>& data_;
    size_t pos_ = 0;
};

int32_t ResolveTextureLinkPtr(uint32_t ptr, uint32_t basePtr, size_t linkCount) {
    if (ptr == 0 || linkCount == 0 || ptr < basePtr) {
        return -1;
    }
    const uint32_t delta = ptr - basePtr;
    if ((delta % sizeof(RawSMDTextureLink32)) != 0) {
        return -1;
    }
    const uint32_t idx = delta / static_cast<uint32_t>(sizeof(RawSMDTextureLink32));
    if (idx >= linkCount) {
        return -1;
    }
    return static_cast<int32_t>(idx);
}

bool ReadCStringPairFromBuffer(const std::vector<char>& buf, size_t& cursor, std::string& outPrimary) {
    if (cursor >= buf.size()) {
        return false;
    }
    // First null-terminated string: texture path
    size_t start = cursor;
    while (cursor < buf.size() && buf[cursor] != '\0') {
        ++cursor;
    }
    if (cursor >= buf.size()) {
        return false;
    }
    outPrimary.assign(buf.data() + start, cursor - start);
    ++cursor;  // skip NUL

    // Second null-terminated string (optional opacity/aux string, usually empty "")
    if (cursor < buf.size()) {
        while (cursor < buf.size() && buf[cursor] != '\0') {
            ++cursor;
        }
        if (cursor < buf.size()) {
            ++cursor;  // skip NUL
        }
    }
    return true;
}

bool LoadMaterials(BinaryReader& reader, SmdDocument& doc, std::string& outError) {
    RawSMDMaterialHeader32 matHeader{};
    if (!reader.ReadStruct(matHeader)) {
        outError = "Unexpected EOF while reading RawSMDMaterialHeader32";
        return false;
    }
    if (matHeader.uMaterialCount > 100'000 ||
        static_cast<uint64_t>(matHeader.uMaterialCount) * sizeof(RawSMDMaterial32) > reader.Remaining()) {
        outError = "Unreasonable or truncated material count: " + std::to_string(matHeader.uMaterialCount);
        return false;
    }

    doc.materials.clear();
    doc.materials.reserve(matHeader.uMaterialCount);

    for (uint32_t u = 0; u < matHeader.uMaterialCount; ++u) {
        RawSMDMaterial32 raw{};
        if (!reader.ReadStruct(raw)) {
            outError = "Unexpected EOF while reading RawSMDMaterial32 #" + std::to_string(u);
            return false;
        }

        SmdMaterial mat;
        mat.inUse = (raw.iInUse != 0);
        mat.hasTransparency = (raw.iHasTransparency != 0);
        mat.twoSided = (raw.iIsTwoSided != 0);
        mat.textureType = raw.iTextureType;
        mat.blendType = raw.iBlendType;
        mat.diffuse[0] = raw.fDiffuseRed;
        mat.diffuse[1] = raw.fDiffuseGreen;
        mat.diffuse[2] = raw.fDiffuseBlue;
        mat.transparency = raw.fTransparency;
        mat.selfIllumination = raw.fSelfIllumination;
        mat.flags1 = static_cast<uint32_t>(raw.eMaterialType1);
        mat.flags2 = static_cast<uint32_t>(raw.eMaterialType2);
        mat.flags3 = static_cast<uint32_t>(raw.eMaterialType3);

        if (raw.iInUse != 0) {
            int32_t appendedSize = 0;
            if (!reader.ReadStruct(appendedSize)) {
                outError = "Unexpected EOF while reading material appended buffer size #" + std::to_string(u);
                return false;
            }
            if (appendedSize < 0 || static_cast<size_t>(appendedSize) > reader.Remaining()) {
                outError = "Invalid material appended buffer size (" + std::to_string(appendedSize) +
                           ") at material #" + std::to_string(u);
                return false;
            }
            std::vector<char> buf(static_cast<size_t>(appendedSize));
            if (appendedSize > 0 && !reader.ReadBytes(buf.data(), buf.size())) {
                outError = "Unexpected EOF reading material string buffer #" + std::to_string(u);
                return false;
            }

            if (raw.uTextureCount > 8 || raw.uAnimatedTextureCount > 32) {
                outError = "Material texture count out of struct bounds at material #" + std::to_string(u);
                return false;
            }

            size_t cursor = 0;
            for (uint32_t t = 0; t < raw.uTextureCount; ++t) {
                std::string texPath;
                if (!ReadCStringPairFromBuffer(buf, cursor, texPath)) {
                    doc.warnings.push_back("Truncated texture string in material #" + std::to_string(u));
                    break;
                }
                mat.texturePaths.push_back(std::move(texPath));
            }

            // ExportSMDFile writes animated textures sequentially after static textures.
            // Some legacy files share offset 0 when animated textures duplicate static textures.
            if (raw.uAnimatedTextureCount > 0) {
                size_t animCursor = (cursor < buf.size()) ? cursor : 0;
                for (uint32_t a = 0; a < raw.uAnimatedTextureCount; ++a) {
                    std::string texPath;
                    if (!ReadCStringPairFromBuffer(buf, animCursor, texPath)) {
                        break;
                    }
                    mat.animatedTexturePaths.push_back(std::move(texPath));
                }
            }
        }

        doc.materials.push_back(std::move(mat));
    }

    return true;
}

bool LoadModelBody(BinaryReader& reader, const RawSMDHeader32& hdr, SmdDocument& doc,
                   const SmdParseOptions& opts, std::string& outError) {
    if (hdr.iObjectCount < 0 || hdr.iObjectCount > 4096) {
        outError = "Invalid SMD object count: " + std::to_string(hdr.iObjectCount);
        return false;
    }

    std::vector<RawSMDObjectInfo32> objInfos;
    if (!reader.ReadArray(objInfos, hdr.iObjectCount)) {
        outError = "Unexpected EOF reading RawSMDObjectInfo32 array";
        return false;
    }

    if (hdr.iMaterialCount > 0) {
        if (!LoadMaterials(reader, doc, outError)) {
            return false;
        }
    }

    doc.objects.clear();
    doc.objects.reserve(static_cast<size_t>(hdr.iObjectCount));
    int64_t maxAbsDrift = 0;

    for (int32_t i = 0; i < hdr.iObjectCount; ++i) {
        const auto& info = objInfos[static_cast<size_t>(i)];
        if (info.iFilePointerToObject < 0 || info.iLength < static_cast<int32_t>(sizeof(RawSMDObject32))) {
            outError = "Invalid object offset/length at object #" + std::to_string(i);
            return false;
        }
        const size_t objStart = static_cast<size_t>(info.iFilePointerToObject);
        const size_t expectedEnd = objStart + static_cast<size_t>(info.iLength);
        if (expectedEnd > reader.Size() || !reader.Seek(objStart)) {
            outError = "Object #" + std::to_string(i) + " exceeds file size";
            return false;
        }

        RawSMDObject32 rawObj{};
        if (!reader.ReadStruct(rawObj)) {
            outError = "Unexpected EOF reading RawSMDObject32 #" + std::to_string(i);
            return false;
        }

        SmdObject obj;
        obj.name = SafeReadCString(rawObj.szObjectName, sizeof(rawObj.szObjectName));
        if (obj.name.empty()) {
            obj.name = SafeReadCString(info.szObjectName, sizeof(info.szObjectName));
        }
        obj.parentName = SafeReadCString(rawObj.szParentObjectName, sizeof(rawObj.szParentObjectName));
        obj.matrixTM = Mat4FromRawI(rawObj.sMatrixTM);
        obj.invertedMatrixTM = Mat4FromRawI(rawObj.sInvertedMatrixTM);
        obj.frameMatrix = Mat4FromRawF(rawObj.sFrameMatrix);
        obj.rotationMatrix = Mat4FromRawI(rawObj.sRotationMatrix);
        obj.rotationQuat = rawObj.sRotationQuaternion;
        obj.scalingVec = {
            static_cast<float>(rawObj.sScalingVector.iX) / kPtFixedScale,
            static_cast<float>(rawObj.sScalingVector.iY) / kPtFixedScale,
            static_cast<float>(rawObj.sScalingVector.iZ) / kPtFixedScale
        };
        obj.translationVec = {
            static_cast<float>(rawObj.sTranslationVector.iX) / kPtFixedScale,
            static_cast<float>(rawObj.sTranslationVector.iY) / kPtFixedScale,
            static_cast<float>(rawObj.sTranslationVector.iZ) / kPtFixedScale
        };
        obj.frameCount = rawObj.iFrameCount;
        std::memcpy(obj.rotationFrames, rawObj.aRotationFrame, sizeof(obj.rotationFrames));
        std::memcpy(obj.translationFrames, rawObj.aTranslationFrame, sizeof(obj.translationFrames));
        std::memcpy(obj.scalingFrames, rawObj.aScalingFrame, sizeof(obj.scalingFrames));

        if (!reader.ReadArray(obj.vertices, rawObj.iVertexCount, 2'000'000)) {
            outError = "Failed reading vertices of object #" + std::to_string(i);
            return false;
        }

        std::vector<RawSMDFace32> rawFaces;
        if (!reader.ReadArray(rawFaces, rawObj.iFaceCount, 4'000'000)) {
            outError = "Failed reading faces of object #" + std::to_string(i);
            return false;
        }

        std::vector<RawSMDTextureLink32> rawLinks;
        if (!reader.ReadArray(rawLinks, rawObj.iTextureLinkCount, 8'000'000)) {
            outError = "Failed reading texture links of object #" + std::to_string(i);
            return false;
        }

        if (!reader.ReadArray(obj.keyRotations, rawObj.iKeyRotationCount, 2'000'000)) {
            outError = "Failed reading key rotations of object #" + std::to_string(i);
            return false;
        }
        if (!reader.ReadArray(obj.keyPositions, rawObj.iKeyPositionCount, 2'000'000)) {
            outError = "Failed reading key positions of object #" + std::to_string(i);
            return false;
        }
        if (!reader.ReadArray(obj.keyScales, rawObj.iKeyScaleCount, 2'000'000)) {
            outError = "Failed reading key scales of object #" + std::to_string(i);
            return false;
        }
        if (!reader.ReadArray(obj.keyRotationMatrices, rawObj.iKeyRotationCount, 2'000'000)) {
            outError = "Failed reading key rotation matrices of object #" + std::to_string(i);
            return false;
        }

        // Exact-byte physique detection:
        // If paPhysique != 0 AND remaining bytes in object block match vertices * 32, read physique.
        // This handles both non-Bip meshes and legacy Bip bones with stale non-null paPhysique pointers!
        const size_t remainingInObject = (reader.Pos() <= expectedEnd) ? (expectedEnd - reader.Pos()) : 0;
        const size_t physiqueBytes = obj.vertices.size() * sizeof(RawSMDVertexPhysique32);
        if (rawObj.paPhysique != 0 && !obj.vertices.empty() && remainingInObject == physiqueBytes) {
            std::vector<RawSMDVertexPhysique32> rawPhys;
            if (!reader.ReadArray(rawPhys, static_cast<int32_t>(obj.vertices.size()))) {
                outError = "Failed reading physique data of object #" + std::to_string(i);
                return false;
            }
            obj.physiqueBones.reserve(rawPhys.size());
            for (const auto& p : rawPhys) {
                obj.physiqueBones.push_back(SafeReadCString(p.szName, sizeof(p.szName)));
            }
        }

        obj.byteDrift = static_cast<int64_t>(reader.Pos()) - static_cast<int64_t>(expectedEnd);
        if (std::abs(obj.byteDrift) > maxAbsDrift) {
            maxAbsDrift = std::abs(obj.byteDrift);
        }
        if (opts.strictZeroDrift && obj.byteDrift != 0) {
            std::ostringstream oss;
            oss << "Object #" << i << " (" << obj.name << ") binary drift = " << obj.byteDrift
                << " bytes (pos=" << reader.Pos() << ", expectedEnd=" << expectedEnd << ")";
            outError = oss.str();
            return false;
        }

        // Resolve texture link indices safely
        obj.textureLinks.resize(rawLinks.size());
        for (size_t l = 0; l < rawLinks.size(); ++l) {
            for (int k = 0; k < 3; ++k) {
                obj.textureLinks[l].u[k] = rawLinks[l].u[k];
                obj.textureLinks[l].v[k] = rawLinks[l].v[k];
            }
            obj.textureLinks[l].nextIndex =
                ResolveTextureLinkPtr(rawLinks[l].pNext, rawObj.paTextureLink, rawLinks.size());
        }

        obj.faces.resize(rawFaces.size());
        for (size_t f = 0; f < rawFaces.size(); ++f) {
            for (int k = 0; k < 3; ++k) {
                if (rawFaces[f].saVertex[k] >= obj.vertices.size()) {
                    outError = "Face vertex index out of bounds in object #" + std::to_string(i);
                    return false;
                }
                obj.faces[f].v[k] = rawFaces[f].saVertex[k];
            }
            obj.faces[f].materialIndex = rawFaces[f].sMaterial;
            obj.faces[f].textureLinkIndex =
                ResolveTextureLinkPtr(rawFaces[f].pTextureLink, rawObj.paTextureLink, rawLinks.size());
        }

        doc.objects.push_back(std::move(obj));
    }

    doc.eofByteDrift = maxAbsDrift;
    return true;
}

bool LoadTerrainBody(BinaryReader& reader, const RawSMDHeader32& hdr, SmdDocument& doc,
                     const SmdParseOptions& opts, std::string& outError) {
    // Heap-allocate RawSMDTerrain32 (262 KB) so we never risk stack overflow
    std::vector<RawSMDTerrain32> terrainBuf(1);
    RawSMDTerrain32& rawT = terrainBuf[0];
    if (!reader.ReadStruct(rawT)) {
        outError = "Unexpected EOF reading RawSMDTerrain32";
        return false;
    }

    if (hdr.iMaterialCount > 0) {
        if (!LoadMaterials(reader, doc, outError)) {
            return false;
        }
    }

    if (!reader.ReadArray(doc.terrain.vertices, rawT.iVertexCount, 4'000'000)) {
        outError = "Failed reading terrain vertices (count=" + std::to_string(rawT.iVertexCount) + ")";
        return false;
    }

    std::vector<RawSMDTerrainFace32> rawFaces;
    if (!reader.ReadArray(rawFaces, rawT.iFaceCount, 4'000'000)) {
        outError = "Failed reading terrain faces (count=" + std::to_string(rawT.iFaceCount) + ")";
        return false;
    }

    std::vector<RawSMDTextureLink32> rawLinks;
    if (!reader.ReadArray(rawLinks, rawT.iTextureLinkCount, 8'000'000)) {
        outError = "Failed reading terrain texture links (count=" + std::to_string(rawT.iTextureLinkCount) + ")";
        return false;
    }

    if (!reader.ReadArray(doc.terrain.lights, rawT.iLightCount, 100'000)) {
        outError = "Failed reading terrain lights (count=" + std::to_string(rawT.iLightCount) + ")";
        return false;
    }

    doc.terrain.sunDir[0] = rawT.iSunLightDirectionX;
    doc.terrain.sunDir[1] = rawT.iSunLightDirectionY;
    doc.terrain.sunDir[2] = rawT.iSunLightDirectionZ;
    doc.terrain.rect[0] = rawT.iTerrainRectangleLeft;
    doc.terrain.rect[1] = rawT.iTerrainRectangleTop;
    doc.terrain.rect[2] = rawT.iTerrainRectangleRight;
    doc.terrain.rect[3] = rawT.iTerrainRectangleBottom;
    doc.terrain.contrast = rawT.iContrast;
    doc.terrain.brightness = rawT.iBrightness;

    doc.terrain.textureLinks.resize(rawLinks.size());
    for (size_t l = 0; l < rawLinks.size(); ++l) {
        for (int k = 0; k < 3; ++k) {
            doc.terrain.textureLinks[l].u[k] = rawLinks[l].u[k];
            doc.terrain.textureLinks[l].v[k] = rawLinks[l].v[k];
        }
        doc.terrain.textureLinks[l].nextIndex =
            ResolveTextureLinkPtr(rawLinks[l].pNext, rawT.paTextureLink, rawLinks.size());
    }

    doc.terrain.faces.resize(rawFaces.size());
    for (size_t f = 0; f < rawFaces.size(); ++f) {
        for (int k = 0; k < 3; ++k) {
            if (rawFaces[f].saVertex[k] >= doc.terrain.vertices.size()) {
                outError = "Terrain face vertex index out of bounds at face #" + std::to_string(f);
                return false;
            }
            doc.terrain.faces[f].v[k] = rawFaces[f].saVertex[k];
        }
        doc.terrain.faces[f].materialIndex = rawFaces[f].sMaterial;
        doc.terrain.faces[f].textureLinkIndex =
            ResolveTextureLinkPtr(rawFaces[f].pTextureLink, rawT.paTextureLink, rawLinks.size());
        for (int k = 0; k < 4; ++k) {
            doc.terrain.faces[f].normal[k] = rawFaces[f].saNormal[k];
        }
    }

    // Read 256x256 spatial area grid (ver 0.72 / 0.73 uses 32-bit DWORD face indices)
    int32_t nonEmptyCells = 0;
    int64_t totalRefs = 0;
    for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 256; ++j) {
            if (rawT.aaArea[j][i] != 0) {
                int32_t cellLen = 0;
                if (!reader.ReadStruct(cellLen)) {
                    outError = "Unexpected EOF reading terrain area cell length";
                    return false;
                }
                if (cellLen < 0 || cellLen > 1'000'000 || static_cast<uint64_t>(cellLen) * sizeof(uint32_t) > reader.Remaining()) {
                    outError = "Invalid terrain area cell length (" + std::to_string(cellLen) + ")";
                    return false;
                }
                if (!reader.Seek(reader.Pos() + static_cast<size_t>(cellLen) * sizeof(uint32_t))) {
                    outError = "Failed skipping terrain area cell entries";
                    return false;
                }
                ++nonEmptyCells;
                totalRefs += cellLen;
            }
        }
    }

    doc.terrain.nonEmptyAreaCells = nonEmptyCells;
    doc.terrain.totalAreaFaceRefs = (totalRefs > std::numeric_limits<int32_t>::max())
        ? std::numeric_limits<int32_t>::max()
        : static_cast<int32_t>(totalRefs);
    doc.eofByteDrift = static_cast<int64_t>(reader.Size()) - static_cast<int64_t>(reader.Pos());

    if (opts.strictZeroDrift && doc.eofByteDrift != 0) {
        outError = "Terrain EOF drift = " + std::to_string(doc.eofByteDrift) + " bytes";
        return false;
    }

    return true;
}

}  // namespace

bool LoadSmdFromMemory(const std::vector<uint8_t>& bytes, SmdDocument& outDoc, std::string& outError,
                       const SmdParseOptions& opts) {
    outDoc = SmdDocument{};
    outDoc.fileSizeBytes = bytes.size();
    outError.clear();

    if (bytes.size() < sizeof(RawSMDHeader32)) {
        outError = "File smaller than RawSMDHeader32 (" + std::to_string(bytes.size()) + " bytes)";
        return false;
    }

    BinaryReader reader(bytes);
    RawSMDHeader32 hdr{};
    if (!reader.ReadStruct(hdr)) {
        outError = "Failed reading RawSMDHeader32";
        return false;
    }

    outDoc.frameCount = hdr.iFrameCount;
    std::memcpy(outDoc.frames, hdr.aFrame, sizeof(outDoc.frames));

    const bool isModelEnc = (std::memcmp(hdr.szHeader, kSmdModelHeaderEncrypted, 23) == 0);
    const bool isModelPrefix = (std::strncmp(hdr.szHeader, "SMD Model data Ver ", 19) == 0);
    const bool isTerrainPrefix = (std::strncmp(hdr.szHeader, "SMD Stage data Ver ", 19) == 0);

    if (isModelEnc || isModelPrefix) {
        outDoc.type = SmdType::Model;
        outDoc.headerEncrypted = isModelEnc;
        outDoc.headerTag = isModelEnc ? "SMD_MODEL_ENCRYPTED" : SafeReadCString(hdr.szHeader, 24);
        return LoadModelBody(reader, hdr, outDoc, opts, outError);
    }

    if (isTerrainPrefix) {
        outDoc.type = SmdType::Terrain;
        outDoc.headerEncrypted = false;
        outDoc.headerTag = SafeReadCString(hdr.szHeader, 24);
        return LoadTerrainBody(reader, hdr, outDoc, opts, outError);
    }

    outError = "Unrecognized SMD header signature";
    return false;
}

bool LoadSmdFromFile(const std::string& filePath, SmdDocument& outDoc, std::string& outError,
                     const SmdParseOptions& opts) {
    std::ifstream ifs(filePath, std::ios::binary | std::ios::ate);
    if (!ifs) {
        outError = "Cannot open file: " + filePath;
        return false;
    }
    const std::streamsize size = ifs.tellg();
    if (size < 0 || size > 256LL * 1024LL * 1024LL) {
        outError = "Invalid or oversized SMD file (> 256 MB): " + filePath;
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (size > 0 && !ifs.read(reinterpret_cast<char*>(bytes.data()), size)) {
        outError = "Failed reading file bytes: " + filePath;
        return false;
    }
    return LoadSmdFromMemory(bytes, outDoc, outError, opts);
}

}  // namespace ptv
