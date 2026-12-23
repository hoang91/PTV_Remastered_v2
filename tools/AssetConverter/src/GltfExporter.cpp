#include "GltfExporter.h"

#include "ImageDecoder.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <unordered_map>

namespace ptv {

namespace {

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

std::string FormatFloat(float v) {
    if (!std::isfinite(v)) {
        v = 0.0f;
    }
    if (std::fabs(v) < 1e-7f) {
        v = 0.0f;
    }
    std::ostringstream oss;
    oss << std::setprecision(9) << v;
    return oss.str();
}

std::string ToLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

struct BinBufferBuilder {
    std::vector<uint8_t> data;

    struct View {
        size_t offset = 0;
        size_t length = 0;
        int target = 0;  // 34962 ARRAY_BUFFER, 34963 ELEMENT_ARRAY_BUFFER, 0 none
    };
    std::vector<View> views;

    struct Accessor {
        size_t bufferView = 0;
        int componentType = 5126;
        size_t count = 0;
        std::string type = "VEC3";
        bool hasMinMax = false;
        std::vector<float> minVals;
        std::vector<float> maxVals;
    };
    std::vector<Accessor> accessors;

    void Pad4(uint8_t padByte = 0) {
        while ((data.size() % 4u) != 0u) {
            data.push_back(padByte);
        }
    }

    size_t AddView(const void* src, size_t byteLen, int target = 0) {
        Pad4(0);
        const size_t off = data.size();
        if (byteLen > 0) {
            data.resize(off + byteLen);
            std::memcpy(data.data() + off, src, byteLen);
        }
        Pad4(0);
        const size_t idx = views.size();
        views.push_back({off, byteLen, target});
        return idx;
    }

    size_t AddVec3Accessor(const std::vector<Vec3>& vecs, bool withBounds = true, int target = 34962) {
        const size_t bv = AddView(vecs.data(), vecs.size() * sizeof(Vec3), target);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5126;
        acc.count = vecs.size();
        acc.type = "VEC3";
        if (withBounds && !vecs.empty()) {
            Vec3 mn = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                       std::numeric_limits<float>::max()};
            Vec3 mx = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                       -std::numeric_limits<float>::max()};
            for (const auto& v : vecs) {
                mn.x = std::min(mn.x, v.x); mn.y = std::min(mn.y, v.y); mn.z = std::min(mn.z, v.z);
                mx.x = std::max(mx.x, v.x); mx.y = std::max(mx.y, v.y); mx.z = std::max(mx.z, v.z);
            }
            acc.hasMinMax = true;
            acc.minVals = {mn.x, mn.y, mn.z};
            acc.maxVals = {mx.x, mx.y, mx.z};
        }
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddVec2Accessor(const std::vector<Vec2>& vecs, int target = 34962) {
        const size_t bv = AddView(vecs.data(), vecs.size() * sizeof(Vec2), target);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5126;
        acc.count = vecs.size();
        acc.type = "VEC2";
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddVec4Accessor(const std::vector<Vec4>& vecs, int target = 34962) {
        const size_t bv = AddView(vecs.data(), vecs.size() * sizeof(Vec4), target);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5126;
        acc.count = vecs.size();
        acc.type = "VEC4";
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddJointsU16Accessor(const std::vector<std::array<uint16_t, 4>>& joints) {
        const size_t bv = AddView(joints.data(), joints.size() * sizeof(uint16_t) * 4u, 34962);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5123;
        acc.count = joints.size();
        acc.type = "VEC4";
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddIndicesU32Accessor(const std::vector<uint32_t>& indices) {
        const size_t bv = AddView(indices.data(), indices.size() * sizeof(uint32_t), 34963);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5125;
        acc.count = indices.size();
        acc.type = "SCALAR";
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddScalarFloatAccessor(const std::vector<float>& vals, bool withBounds = true) {
        const size_t bv = AddView(vals.data(), vals.size() * sizeof(float), 0);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5126;
        acc.count = vals.size();
        acc.type = "SCALAR";
        if (withBounds && !vals.empty()) {
            float mn = vals.front();
            float mx = vals.front();
            for (float v : vals) {
                mn = std::min(mn, v);
                mx = std::max(mx, v);
            }
            acc.hasMinMax = true;
            acc.minVals = {mn};
            acc.maxVals = {mx};
        }
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }

    size_t AddMat4Accessor(const std::vector<Mat4>& mats) {
        const size_t bv = AddView(mats.data(), mats.size() * sizeof(Mat4), 0);
        Accessor acc;
        acc.bufferView = bv;
        acc.componentType = 5126;
        acc.count = mats.size();
        acc.type = "MAT4";
        const size_t idx = accessors.size();
        accessors.push_back(std::move(acc));
        return idx;
    }
};

struct GltfMaterialEntry {
    std::string name;
    int textureIndex = -1;
    bool doubleSided = false;
    std::string alphaMode = "OPAQUE";
    float alphaCutoff = 0.5f;
    float baseColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int32_t ptvBlendType = 0;
    uint32_t ptvFlags = 0;
};

struct GltfImageEntry {
    std::string name;
    size_t bufferView = 0;
};

struct GltfPrimitiveEntry {
    int posAcc = -1;
    int nrmAcc = -1;
    int uvAcc = -1;
    int colorAcc = -1;
    int jointsAcc = -1;
    int weightsAcc = -1;
    int idxAcc = -1;
    int materialIndex = -1;
};

struct GltfNodeEntry {
    std::string name;
    int meshIndex = -1;
    int skinIndex = -1;
    bool hasTRS = false;
    Vec3 t = {0.0f, 0.0f, 0.0f};
    Vec4 q = {0.0f, 0.0f, 0.0f, 1.0f};
    Vec3 s = {1.0f, 1.0f, 1.0f};
    std::vector<int> children;
};

struct GltfAnimSampler {
    int inputAcc = -1;
    int outputAcc = -1;
    std::string interpolation = "LINEAR";
};

struct GltfAnimChannel {
    int samplerIndex = -1;
    int targetNode = -1;
    std::string path;  // "translation", "rotation", "scale"
};

struct GltfAnimationEntry {
    std::string name;
    std::vector<GltfAnimSampler> samplers;
    std::vector<GltfAnimChannel> channels;
};

bool WriteGlbFile(const std::string& glbPath, const BinBufferBuilder& bin,
                  const std::vector<GltfImageEntry>& images,
                  const std::vector<GltfMaterialEntry>& materials,
                  const std::vector<std::vector<GltfPrimitiveEntry>>& meshes,
                  const std::vector<std::string>& meshNames,
                  const std::vector<GltfNodeEntry>& nodes,
                  const std::vector<int>& sceneNodes,
                  const std::vector<int>& skinJoints,
                  int skinIbmAccessor,
                  int skinSkeletonNode,
                  const std::vector<GltfAnimationEntry>& animations,
                  std::string& outError) {
    std::ostringstream js;
    js << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"PTV_Remastered AssetConverter v1.0\"}";
    js << ",\"scene\":0,\"scenes\":[{\"name\":\"PTV_Scene\",\"nodes\":[";
    for (size_t i = 0; i < sceneNodes.size(); ++i) {
        if (i) js << ",";
        js << sceneNodes[i];
    }
    js << "]}]";

    // Nodes
    js << ",\"nodes\":[";
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (i) js << ",";
        const auto& n = nodes[i];
        js << "{\"name\":\"" << EscapeJson(n.name) << "\"";
        if (n.meshIndex >= 0) js << ",\"mesh\":" << n.meshIndex;
        if (n.skinIndex >= 0) js << ",\"skin\":" << n.skinIndex;
        if (n.hasTRS) {
            js << ",\"translation\":[" << FormatFloat(n.t.x) << "," << FormatFloat(n.t.y) << "," << FormatFloat(n.t.z) << "]";
            js << ",\"rotation\":[" << FormatFloat(n.q.x) << "," << FormatFloat(n.q.y) << "," << FormatFloat(n.q.z) << "," << FormatFloat(n.q.w) << "]";
            js << ",\"scale\":[" << FormatFloat(n.s.x) << "," << FormatFloat(n.s.y) << "," << FormatFloat(n.s.z) << "]";
        }
        if (!n.children.empty()) {
            js << ",\"children\":[";
            for (size_t c = 0; c < n.children.size(); ++c) {
                if (c) js << ",";
                js << n.children[c];
            }
            js << "]";
        }
        js << "}";
    }
    js << "]";

    // Skins
    if (!skinJoints.empty() && skinIbmAccessor >= 0) {
        js << ",\"skins\":[{\"name\":\"PTV_Skeleton\",\"inverseBindMatrices\":" << skinIbmAccessor;
        if (skinSkeletonNode >= 0) {
            js << ",\"skeleton\":" << skinSkeletonNode;
        }
        js << ",\"joints\":[";
        for (size_t i = 0; i < skinJoints.size(); ++i) {
            if (i) js << ",";
            js << skinJoints[i];
        }
        js << "]}]";
    }

    // Meshes
    js << ",\"meshes\":[";
    for (size_t m = 0; m < meshes.size(); ++m) {
        if (m) js << ",";
        js << "{\"name\":\"" << EscapeJson(m < meshNames.size() ? meshNames[m] : ("Mesh_" + std::to_string(m)))
           << "\",\"primitives\":[";
        for (size_t p = 0; p < meshes[m].size(); ++p) {
            if (p) js << ",";
            const auto& pr = meshes[m][p];
            js << "{\"attributes\":{\"POSITION\":" << pr.posAcc;
            if (pr.nrmAcc >= 0) js << ",\"NORMAL\":" << pr.nrmAcc;
            if (pr.uvAcc >= 0) js << ",\"TEXCOORD_0\":" << pr.uvAcc;
            if (pr.colorAcc >= 0) js << ",\"COLOR_0\":" << pr.colorAcc;
            if (pr.jointsAcc >= 0) js << ",\"JOINTS_0\":" << pr.jointsAcc;
            if (pr.weightsAcc >= 0) js << ",\"WEIGHTS_0\":" << pr.weightsAcc;
            js << "}";
            if (pr.idxAcc >= 0) js << ",\"indices\":" << pr.idxAcc;
            if (pr.materialIndex >= 0) js << ",\"material\":" << pr.materialIndex;
            js << ",\"mode\":4}";
        }
        js << "]}";
    }
    js << "]";

    // Samplers, Images, Textures
    if (!images.empty()) {
        js << ",\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]";
        js << ",\"images\":[";
        for (size_t i = 0; i < images.size(); ++i) {
            if (i) js << ",";
            js << "{\"name\":\"" << EscapeJson(images[i].name) << "\",\"mimeType\":\"image/png\",\"bufferView\":"
               << images[i].bufferView << "}";
        }
        js << "],\"textures\":[";
        for (size_t i = 0; i < images.size(); ++i) {
            if (i) js << ",";
            js << "{\"sampler\":0,\"source\":" << i << "}";
        }
        js << "]";
    }

    // Materials
    if (!materials.empty()) {
        js << ",\"materials\":[";
        for (size_t i = 0; i < materials.size(); ++i) {
            if (i) js << ",";
            const auto& mat = materials[i];
            js << "{\"name\":\"" << EscapeJson(mat.name) << "\",\"pbrMetallicRoughness\":{";
            js << "\"baseColorFactor\":[" << FormatFloat(mat.baseColor[0]) << ","
               << FormatFloat(mat.baseColor[1]) << "," << FormatFloat(mat.baseColor[2]) << ","
               << FormatFloat(mat.baseColor[3]) << "],\"metallicFactor\":0.0,\"roughnessFactor\":0.92";
            if (mat.textureIndex >= 0) {
                js << ",\"baseColorTexture\":{\"index\":" << mat.textureIndex << "}";
            }
            js << "}";
            if (mat.doubleSided) {
                js << ",\"doubleSided\":true";
            }
            if (mat.alphaMode != "OPAQUE") {
                js << ",\"alphaMode\":\"" << mat.alphaMode << "\"";
                if (mat.alphaMode == "MASK") {
                    js << ",\"alphaCutoff\":" << FormatFloat(mat.alphaCutoff);
                }
            }
            js << ",\"extras\":{\"ptvBlendType\":" << mat.ptvBlendType
               << ",\"ptvFlags\":" << mat.ptvFlags << "}}";
        }
        js << "]";
    }

    // Animations
    if (!animations.empty()) {
        js << ",\"animations\":[";
        for (size_t a = 0; a < animations.size(); ++a) {
            if (a) js << ",";
            const auto& an = animations[a];
            js << "{\"name\":\"" << EscapeJson(an.name) << "\",\"channels\":[";
            for (size_t c = 0; c < an.channels.size(); ++c) {
                if (c) js << ",";
                const auto& ch = an.channels[c];
                js << "{\"sampler\":" << ch.samplerIndex << ",\"target\":{\"node\":" << ch.targetNode
                   << ",\"path\":\"" << ch.path << "\"}}";
            }
            js << "],\"samplers\":[";
            for (size_t s = 0; s < an.samplers.size(); ++s) {
                if (s) js << ",";
                const auto& sp = an.samplers[s];
                js << "{\"input\":" << sp.inputAcc << ",\"interpolation\":\"" << sp.interpolation
                   << "\",\"output\":" << sp.outputAcc << "}";
            }
            js << "]}";
        }
        js << "]";
    }

    // Accessors
    js << ",\"accessors\":[";
    for (size_t i = 0; i < bin.accessors.size(); ++i) {
        if (i) js << ",";
        const auto& a = bin.accessors[i];
        js << "{\"bufferView\":" << a.bufferView << ",\"componentType\":" << a.componentType
           << ",\"count\":" << a.count << ",\"type\":\"" << a.type << "\"";
        if (a.hasMinMax) {
            js << ",\"min\":[";
            for (size_t k = 0; k < a.minVals.size(); ++k) {
                if (k) js << ",";
                js << FormatFloat(a.minVals[k]);
            }
            js << "],\"max\":[";
            for (size_t k = 0; k < a.maxVals.size(); ++k) {
                if (k) js << ",";
                js << FormatFloat(a.maxVals[k]);
            }
            js << "]";
        }
        js << "}";
    }
    js << "]";

    // BufferViews
    js << ",\"bufferViews\":[";
    for (size_t i = 0; i < bin.views.size(); ++i) {
        if (i) js << ",";
        const auto& v = bin.views[i];
        js << "{\"buffer\":0,\"byteOffset\":" << v.offset << ",\"byteLength\":" << v.length;
        if (v.target != 0) js << ",\"target\":" << v.target;
        js << "}";
    }
    js << "]";

    // Buffers
    js << ",\"buffers\":[{\"byteLength\":" << bin.data.size() << "}]";
    js << "}";

    std::string jsonChunk = js.str();
    while ((jsonChunk.size() % 4u) != 0u) {
        jsonChunk.push_back(' ');
    }

    std::vector<uint8_t> binChunk = bin.data;
    while ((binChunk.size() % 4u) != 0u) {
        binChunk.push_back(0);
    }

    const uint64_t totalLen64 = 12ull + 8ull + jsonChunk.size() + 8ull + binChunk.size();
    if (totalLen64 > std::numeric_limits<uint32_t>::max()) {
        outError = "GLB exceeds 4GB binary container limit";
        return false;
    }
    const uint32_t totalLen = static_cast<uint32_t>(totalLen64);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(glbPath).parent_path(), ec);
    std::ofstream ofs(glbPath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        outError = "Cannot create GLB file: " + glbPath;
        return false;
    }

    auto writeU32 = [&](uint32_t v) {
        ofs.write(reinterpret_cast<const char*>(&v), sizeof(v));
    };

    // GLB Header
    writeU32(0x46546C67u);  // "glTF"
    writeU32(2u);
    writeU32(totalLen);

    // JSON Chunk
    writeU32(static_cast<uint32_t>(jsonChunk.size()));
    writeU32(0x4E4F534Au);  // "JSON"
    ofs.write(jsonChunk.data(), static_cast<std::streamsize>(jsonChunk.size()));

    // BIN Chunk
    writeU32(static_cast<uint32_t>(binChunk.size()));
    writeU32(0x004E4942u);  // "BIN\0"
    if (!binChunk.empty()) {
        ofs.write(reinterpret_cast<const char*>(binChunk.data()), static_cast<std::streamsize>(binChunk.size()));
    }

    if (!ofs) {
        outError = "Failed writing GLB file: " + glbPath;
        return false;
    }
    return true;
}

void BuildMaterialTable(const std::vector<SmdMaterial>& smdMaterials, const std::string& clientRoot,
                        const std::string& assetDir, const std::string& texturesOutDir,
                        const ExportOptions& opts, BinBufferBuilder& bin,
                        std::vector<GltfImageEntry>& images,
                        std::vector<GltfMaterialEntry>& gltfMaterials,
                        ExportReport& report) {
    std::unordered_map<std::string, int> resolvedPathToImgIdx;
    std::unordered_map<std::string, bool> resolvedPathHasAlpha;

    gltfMaterials.clear();
    gltfMaterials.reserve(smdMaterials.size());

    for (size_t i = 0; i < smdMaterials.size(); ++i) {
        const auto& m = smdMaterials[i];
        GltfMaterialEntry gm;
        gm.name = "Mat_" + std::to_string(i);
        gm.doubleSided = m.twoSided;
        gm.ptvBlendType = m.blendType;
        gm.ptvFlags = m.CombinedFlags();

        const float r = (m.diffuse[0] > 0.01f) ? std::clamp(m.diffuse[0], 0.0f, 1.0f) : 1.0f;
        const float g = (m.diffuse[1] > 0.01f) ? std::clamp(m.diffuse[1], 0.0f, 1.0f) : 1.0f;
        const float b = (m.diffuse[2] > 0.01f) ? std::clamp(m.diffuse[2], 0.0f, 1.0f) : 1.0f;
        gm.baseColor[0] = r;
        gm.baseColor[1] = g;
        gm.baseColor[2] = b;
        gm.baseColor[3] = 1.0f;

        bool imageHasAlpha = false;
        if (m.inUse && !m.texturePaths.empty()) {
            const std::string& rawTex = m.texturePaths[0];
            std::string resolved = ResolvePtvTexturePath(rawTex, clientRoot, assetDir);
            if (!resolved.empty()) {
                const std::string key = ToLowerStr(resolved);
                auto it = resolvedPathToImgIdx.find(key);
                if (it != resolvedPathToImgIdx.end()) {
                    gm.textureIndex = it->second;
                    imageHasAlpha = resolvedPathHasAlpha[key];
                } else {
                    RgbaImage rgba;
                    std::string imgErr;
                    if (LoadImageFileToRgba(resolved, rgba, imgErr)) {
                        std::vector<uint8_t> pngBytes;
                        if (EncodePngToMemory(rgba, pngBytes, imgErr)) {
                            const std::string stem = std::filesystem::path(resolved).stem().string();
                            const int imgIdx = static_cast<int>(images.size());
                            const size_t bv = bin.AddView(pngBytes.data(), pngBytes.size(), 0);
                            images.push_back({stem, bv});
                            resolvedPathToImgIdx[key] = imgIdx;
                            resolvedPathHasAlpha[key] = rgba.hasNonOpaqueAlpha;
                            gm.textureIndex = imgIdx;
                            imageHasAlpha = rgba.hasNonOpaqueAlpha;
                            ++report.texturesResolved;

                            if (opts.dumpTexturesToDisk && !texturesOutDir.empty()) {
                                std::string pngOut = (std::filesystem::path(texturesOutDir) / (stem + ".png")).string();
                                std::error_code ec;
                                std::filesystem::create_directories(texturesOutDir, ec);
                                std::ofstream pf(pngOut, std::ios::binary | std::ios::trunc);
                                if (pf) {
                                    pf.write(reinterpret_cast<const char*>(pngBytes.data()),
                                             static_cast<std::streamsize>(pngBytes.size()));
                                }
                            }
                        } else {
                            report.warnings.push_back("PNG encode failed for " + resolved + ": " + imgErr);
                            ++report.texturesMissing;
                        }
                    } else {
                        report.warnings.push_back("Texture decode failed for " + resolved + ": " + imgErr);
                        ++report.texturesMissing;
                    }
                }
            } else {
                ++report.texturesMissing;
                report.missingTexturePaths.push_back(rawTex);
            }
        }

        // PTV sets iBlendType = kBlendAlpha (1) by default even on 100% opaque stone ground/walls (QA-018).
        // Exporting opaque terrain as glTF "BLEND" disables ZWrite in Unity URP, causing distant water/ground to draw through!
        const bool isAdditive = (m.blendType == kBlendAddColor || m.blendType == kBlendLamp);
        const bool isWater = ((m.CombinedFlags() & kMatWater) != 0);
        const bool isTranslucent = (m.transparency > 0.02f && m.transparency < 0.99f);
        if (isAdditive || isWater || isTranslucent) {
            gm.alphaMode = "BLEND";
            if (isTranslucent) {
                gm.baseColor[3] = std::clamp(1.0f - m.transparency, 0.05f, 1.0f);
            }
            ++report.materialsBlend;
        } else if (imageHasAlpha) {
            // Cutout foliage, grass, railings: MASK keeps ZWrite ON so nothing behind bleeds through
            gm.alphaMode = "MASK";
            gm.alphaCutoff = 0.45f;
        } else {
            gm.alphaMode = "OPAQUE";
        }

        gltfMaterials.push_back(std::move(gm));
    }
    report.materialsExported = gltfMaterials.size();
}

// Interpolate rotation matrix for bone at a given tick (3ds Max 160 ticks/frame).
Mat4 EvaluateBoneLocalMaxAtTick(const SmdObject& bone, int32_t tick, const Mat4& bindLocalMax) {
    const bool hasRot = !bone.keyRotations.empty() &&
                        bone.keyRotationMatrices.size() == bone.keyRotations.size();
    const bool hasPos = !bone.keyPositions.empty();
    const bool hasScale = !bone.keyScales.empty();

    if (!hasRot && !hasPos && !hasScale) {
        return bindLocalMax;
    }

    // 1. Rotation matrix
    Mat4 rotMat = bone.rotationMatrix;
    if (hasRot) {
        const auto& kr = bone.keyRotations;
        const auto& rm = bone.keyRotationMatrices;
        if (tick <= kr.front().iFrame) {
            rotMat = Mat4FromRawF(rm.front());
        } else if (tick >= kr.back().iFrame) {
            rotMat = Mat4FromRawF(rm.back());
        } else {
            // Binary search for segment [k, k+1]
            size_t lo = 0;
            size_t hi = kr.size() - 1;
            while (lo + 1 < hi) {
                const size_t mid = lo + (hi - lo) / 2;
                if (kr[mid].iFrame <= tick) lo = mid;
                else hi = mid;
            }
            const int32_t t0 = kr[lo].iFrame;
            const int32_t t1 = kr[hi].iFrame;
            const float alpha = (t1 > t0) ? std::clamp(static_cast<float>(tick - t0) / static_cast<float>(t1 - t0), 0.0f, 1.0f) : 0.0f;

            // Slerp between cumulative keyframe matrices rm[lo] and rm[hi]
            Vec3 td0{}, sd0{}, td1{}, sd1{};
            Vec4 q0{}, q1{};
            DecomposeGltfTRS(Mat4FromRawF(rm[lo]), td0, q0, sd0);
            DecomposeGltfTRS(Mat4FromRawF(rm[hi]), td1, q1, sd1);

            float dot = q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w;
            if (dot < 0.0f) {
                dot = -dot;
                q1 = {-q1.x, -q1.y, -q1.z, -q1.w};
            }
            Vec4 q{};
            if (dot > 0.9995f) {
                q = {
                    q0.x + (q1.x - q0.x) * alpha,
                    q0.y + (q1.y - q0.y) * alpha,
                    q0.z + (q1.z - q0.z) * alpha,
                    q0.w + (q1.w - q0.w) * alpha
                };
            } else {
                const float theta = std::acos(std::clamp(dot, -1.0f, 1.0f));
                const float sinTheta = std::sin(theta);
                const float w0 = std::sin((1.0f - alpha) * theta) / sinTheta;
                const float w1 = std::sin(alpha * theta) / sinTheta;
                q = {
                    q0.x * w0 + q1.x * w1,
                    q0.y * w0 + q1.y * w1,
                    q0.z * w0 + q1.z * w1,
                    q0.w * w0 + q1.w * w1
                };
            }
            const float ql = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
            if (ql > 1e-8f) {
                q = {q.x / ql, q.y / ql, q.z / ql, q.w / ql};
            }
            rotMat = ComposeGltfTRS({0.0f, 0.0f, 0.0f}, q, {1.0f, 1.0f, 1.0f});
        }
    }

    // 2. Scale matrix
    if (hasScale) {
        const auto& ks = bone.keyScales;
        Vec3 sc = {1.0f, 1.0f, 1.0f};
        if (tick <= ks.front().iFrame) {
            sc = {ks.front().iX / kPtFixedScale, ks.front().iY / kPtFixedScale, ks.front().iZ / kPtFixedScale};
        } else if (tick >= ks.back().iFrame) {
            sc = {ks.back().iX / kPtFixedScale, ks.back().iY / kPtFixedScale, ks.back().iZ / kPtFixedScale};
        } else {
            size_t lo = 0, hi = ks.size() - 1;
            while (lo + 1 < hi) {
                const size_t mid = lo + (hi - lo) / 2;
                if (ks[mid].iFrame <= tick) lo = mid;
                else hi = mid;
            }
            const int32_t t0 = ks[lo].iFrame, t1 = ks[hi].iFrame;
            const float a = (t1 > t0) ? std::clamp(static_cast<float>(tick - t0) / static_cast<float>(t1 - t0), 0.0f, 1.0f) : 0.0f;
            sc = {
                (ks[lo].iX + (ks[hi].iX - ks[lo].iX) * a) / kPtFixedScale,
                (ks[lo].iY + (ks[hi].iY - ks[lo].iY) * a) / kPtFixedScale,
                (ks[lo].iZ + (ks[hi].iZ - ks[lo].iZ) * a) / kPtFixedScale
            };
        }
        Mat4 sMat = Mat4Identity();
        sMat.m[0][0] = sc.x;
        sMat.m[1][1] = sc.y;
        sMat.m[2][2] = sc.z;
        rotMat = Mat4Mul(rotMat, sMat);
    }

    // 3. Position
    Vec3 pos = bone.translationVec;
    if (hasPos) {
        const auto& kp = bone.keyPositions;
        if (tick <= kp.front().iFrame) {
            pos = {kp.front().fX, kp.front().fY, kp.front().fZ};
        } else if (tick >= kp.back().iFrame) {
            pos = {kp.back().fX, kp.back().fY, kp.back().fZ};
        } else {
            size_t lo = 0, hi = kp.size() - 1;
            while (lo + 1 < hi) {
                const size_t mid = lo + (hi - lo) / 2;
                if (kp[mid].iFrame <= tick) lo = mid;
                else hi = mid;
            }
            const int32_t t0 = kp[lo].iFrame, t1 = kp[hi].iFrame;
            const float a = (t1 > t0) ? std::clamp(static_cast<float>(tick - t0) / static_cast<float>(t1 - t0), 0.0f, 1.0f) : 0.0f;
            pos = {
                kp[lo].fX + (kp[hi].fX - kp[lo].fX) * a,
                kp[lo].fY + (kp[hi].fY - kp[lo].fY) * a,
                kp[lo].fZ + (kp[hi].fZ - kp[lo].fZ) * a
            };
        }
    }

    rotMat.m[3][0] = pos.x;
    rotMat.m[3][1] = pos.y;
    rotMat.m[3][2] = pos.z;
    rotMat.m[3][3] = 1.0f;
    return rotMat;
}

}  // namespace

bool ExportStageToGlb(const SmdDocument& stageDoc, const std::string& stageFilePath,
                      const std::string& clientRoot, const std::string& outDir,
                      const std::string& baseName, const ExportOptions& opts,
                      ExportReport& outReport) {
    outReport = ExportReport{};
    if (stageDoc.type != SmdType::Terrain) {
        outReport.error = "Document is not a Stage/Terrain SMD";
        return false;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(outDir, ec);

    if (!std::isfinite(opts.unitsPerMeter) || opts.unitsPerMeter <= 1e-4f) {
        outReport.error = "Invalid ExportOptions::unitsPerMeter (must be finite and > 0)";
        return false;
    }
    const float meterScale = 1.0f / opts.unitsPerMeter;
    const std::string assetDir = fs::path(stageFilePath).parent_path().string();
    const std::string texOutDir = (fs::path(outDir) / "textures").string();

    BinBufferBuilder bin;
    std::vector<GltfImageEntry> images;
    std::vector<GltfMaterialEntry> gltfMaterials;
    BuildMaterialTable(stageDoc.materials, clientRoot, assetDir, texOutDir, opts, bin, images, gltfMaterials, outReport);

    // Bucket visual triangles by material index
    struct Bucket {
        std::vector<Vec3> positions;
        std::vector<Vec3> normals;
        std::vector<Vec2> uvs;
        std::vector<Vec4> colors;
        std::vector<uint32_t> indices;
    };
    std::map<uint16_t, Bucket> visualBuckets;

    // Collision mesh (separate lightweight GLB)
    std::vector<Vec3> colPositions;
    std::vector<uint32_t> colIndices;

    size_t alignedFaces = 0;
    size_t checkedFaces = 0;
    size_t upwardHorizontalFaces = 0;
    size_t totalHorizontalFaces = 0;

    Vec3 mn = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec3 mx = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

    for (const auto& f : stageDoc.terrain.faces) {
        // QA-068: Bounds-check face vertex indices against terrain vertex array to block OOB heap reads
        if (f.v[0] >= stageDoc.terrain.vertices.size() ||
            f.v[1] >= stageDoc.terrain.vertices.size() ||
            f.v[2] >= stageDoc.terrain.vertices.size()) {
            continue;
        }
        const bool validMat = (f.materialIndex < stageDoc.materials.size());
        const bool isInvisible = validMat && stageDoc.materials[f.materialIndex].IsInvisible();
        const bool isWalkThrough = validMat && stageDoc.materials[f.materialIndex].IsWalkThrough();
        const bool isSolid = validMat && stageDoc.materials[f.materialIndex].IsSolid();

        // Convert the 3 vertices to glTF Right-Handed Y-up (flip Z)
        Vec3 p[3];
        Vec4 col[3];
        for (int k = 0; k < 3; ++k) {
            const auto& rv = stageDoc.terrain.vertices[f.v[k]];
            const Vec3 ptPos = {
                static_cast<float>(rv.iX) / kPtFixedScale,
                static_cast<float>(rv.iY) / kPtFixedScale,
                static_cast<float>(rv.iZ) / kPtFixedScale
            };
            p[k] = PtWorldToGltfPos(ptPos, meterScale);
            col[k] = {
                std::clamp(static_cast<float>(rv.sRed) / 255.0f, 0.0f, 1.0f),
                std::clamp(static_cast<float>(rv.sGreen) / 255.0f, 0.0f, 1.0f),
                std::clamp(static_cast<float>(rv.sBlue) / 255.0f, 0.0f, 1.0f),
                1.0f
            };
        }

        // PTV renders terrain with D3DCULL_CW (DXGraphicEngine.cpp:506), so front faces are CCW in LH space.
        // After Z-flip into glTF RH space, keeping order (0, 1, 2) preserves CCW outward/upward (+Y) front faces (QA-017).
        const Vec3 storedN = Vec3Normalize(PtWorldToGltfDir({
            static_cast<float>(f.normal[0]),
            static_cast<float>(f.normal[1]),
            static_cast<float>(f.normal[2])
        }), {0.0f, -1.0f, 0.0f});
        const Vec3 outwardStoredN = Vec3Scale(storedN, -1.0f);
        const Vec3 geoCross = Vec3Cross(Vec3Sub(p[1], p[0]), Vec3Sub(p[2], p[0]));
        const float geoLen = Vec3Len(geoCross);
        const Vec3 faceN = (geoLen > 1e-8f) ? Vec3Scale(geoCross, 1.0f / geoLen) : outwardStoredN;
        if (geoLen > 1e-8f) {
            if (std::fabs(faceN.y) > 0.7f) {
                ++totalHorizontalFaces;
                if (faceN.y > 0.7f) {
                    ++upwardHorizontalFaces;
                }
            }
            if (Vec3Len({static_cast<float>(f.normal[0]), static_cast<float>(f.normal[1]),
                         static_cast<float>(f.normal[2])}) > 1.0f) {
                ++checkedFaces;
                if (Vec3Dot(faceN, outwardStoredN) > 0.0f) {
                    ++alignedFaces;
                }
            }
        }

        Vec2 uv[3] = {{0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}};
        if (f.textureLinkIndex >= 0 && static_cast<size_t>(f.textureLinkIndex) < stageDoc.terrain.textureLinks.size()) {
            const auto& tl = stageDoc.terrain.textureLinks[static_cast<size_t>(f.textureLinkIndex)];
            for (int k = 0; k < 3; ++k) {
                uv[k] = {
                    std::isfinite(tl.u[k]) ? tl.u[k] : 0.0f,
                    std::isfinite(tl.v[k]) ? tl.v[k] : 0.0f
                };
            }
        }

        // Visual mesh (exclude Invisible collision barriers)
        if (!isInvisible) {
            const uint16_t matKey = validMat ? f.materialIndex : 0u;
            Bucket& bk = visualBuckets[matKey];
            const uint32_t baseIdx = static_cast<uint32_t>(bk.positions.size());
            const int order[3] = {0, 1, 2};
            for (int t = 0; t < 3; ++t) {
                const int k = order[t];
                bk.positions.push_back(p[k]);
                bk.normals.push_back(faceN);
                bk.uvs.push_back(uv[k]);
                bk.colors.push_back(col[k]);
                bk.indices.push_back(baseIdx + static_cast<uint32_t>(t));

                mn.x = std::min(mn.x, p[k].x); mn.y = std::min(mn.y, p[k].y); mn.z = std::min(mn.z, p[k].z);
                mx.x = std::max(mx.x, p[k].x); mx.y = std::max(mx.y, p[k].y); mx.z = std::max(mx.z, p[k].z);
            }
        }

        // Collision mesh (solid ground, walls, and invisible blockers; exclude pure decorative walk-through)
        if (opts.exportCollisionGlb && (isInvisible || isSolid || !isWalkThrough)) {
            const uint32_t baseIdx = static_cast<uint32_t>(colPositions.size());
            colPositions.push_back(p[0]);
            colPositions.push_back(p[1]);
            colPositions.push_back(p[2]);
            colIndices.push_back(baseIdx + 0);
            colIndices.push_back(baseIdx + 1);
            colIndices.push_back(baseIdx + 2);
        }
    }

    std::vector<GltfPrimitiveEntry> prims;
    for (const auto& [matIdx, bk] : visualBuckets) {
        if (bk.positions.empty()) continue;
        GltfPrimitiveEntry pr;
        pr.posAcc = static_cast<int>(bin.AddVec3Accessor(bk.positions, true));
        pr.nrmAcc = static_cast<int>(bin.AddVec3Accessor(bk.normals, false));
        pr.uvAcc = static_cast<int>(bin.AddVec2Accessor(bk.uvs));
        pr.colorAcc = static_cast<int>(bin.AddVec4Accessor(bk.colors));
        pr.idxAcc = static_cast<int>(bin.AddIndicesU32Accessor(bk.indices));
        pr.materialIndex = (matIdx < gltfMaterials.size()) ? static_cast<int>(matIdx) : -1;
        prims.push_back(pr);

        outReport.visualVertices += bk.positions.size();
        outReport.visualTriangles += bk.indices.size() / 3u;
    }

    const std::string primaryGlb = (fs::path(outDir) / (baseName + ".glb")).string();
    std::vector<std::vector<GltfPrimitiveEntry>> meshes = {prims};
    std::vector<std::string> meshNames = {baseName + "_Visual"};
    std::vector<GltfNodeEntry> nodes = {{baseName, 0, -1, false, {}, {}, {}, {}}};
    std::vector<int> sceneNodes = {0};

    if (!WriteGlbFile(primaryGlb, bin, images, gltfMaterials, meshes, meshNames, nodes, sceneNodes,
                      {}, -1, -1, {}, outReport.error)) {
        return false;
    }
    outReport.primaryGlbPath = primaryGlb;

    // Write separate Collision GLB
    if (opts.exportCollisionGlb && !colPositions.empty()) {
        BinBufferBuilder colBin;
        GltfPrimitiveEntry cpr;
        cpr.posAcc = static_cast<int>(colBin.AddVec3Accessor(colPositions, true));
        cpr.idxAcc = static_cast<int>(colBin.AddIndicesU32Accessor(colIndices));
        std::vector<std::vector<GltfPrimitiveEntry>> colMeshes = {{cpr}};
        std::vector<std::string> colMeshNames = {baseName + "_Collision"};
        std::vector<GltfNodeEntry> colNodes = {{baseName + "_Collision", 0, -1, false, {}, {}, {}, {}}};
        const std::string colGlb = (fs::path(outDir) / (baseName + "_collision.glb")).string();
        if (!WriteGlbFile(colGlb, colBin, {}, {}, colMeshes, colMeshNames, colNodes, {0},
                          {}, -1, -1, {}, outReport.error)) {
            return false;
        }
        outReport.collisionGlbPath = colGlb;
        outReport.collisionVertices = colPositions.size();
        outReport.collisionTriangles = colIndices.size() / 3u;
    }

    outReport.normalAlignmentRatio = (checkedFaces > 0)
                                         ? (static_cast<double>(alignedFaces) / static_cast<double>(checkedFaces))
                                         : 1.0;
    outReport.upwardFloorRatio = (totalHorizontalFaces > 0)
                                     ? (static_cast<double>(upwardHorizontalFaces) / static_cast<double>(totalHorizontalFaces))
                                     : 1.0;
    if (outReport.visualVertices > 0) {
        outReport.minBoundsMeters[0] = mn.x; outReport.minBoundsMeters[1] = mn.y; outReport.minBoundsMeters[2] = mn.z;
        outReport.maxBoundsMeters[0] = mx.x; outReport.maxBoundsMeters[1] = mx.y; outReport.maxBoundsMeters[2] = mx.z;
    }

    // Write Metadata JSON
    const std::string metaPath = (fs::path(outDir) / (baseName + ".meta.json")).string();
    std::ofstream mf(metaPath, std::ios::binary | std::ios::trunc);
    if (!mf) {
        outReport.error = "Cannot create metadata JSON: " + metaPath;
        return false;
    }
    mf << "{\n"
       << "  \"kind\": \"stage\",\n"
       << "  \"sourceFile\": \"" << EscapeJson(stageFilePath) << "\",\n"
       << "  \"unitsPerMeter\": " << FormatFloat(opts.unitsPerMeter) << ",\n"
       << "  \"visualGlb\": \"" << EscapeJson(outReport.primaryGlbPath) << "\",\n"
       << "  \"collisionGlb\": \"" << EscapeJson(outReport.collisionGlbPath) << "\",\n"
       << "  \"visualVertices\": " << outReport.visualVertices << ",\n"
       << "  \"visualTriangles\": " << outReport.visualTriangles << ",\n"
       << "  \"collisionTriangles\": " << outReport.collisionTriangles << ",\n"
       << "  \"materials\": " << outReport.materialsExported << ",\n"
       << "  \"texturesResolved\": " << outReport.texturesResolved << ",\n"
       << "  \"texturesMissing\": " << outReport.texturesMissing << ",\n"
       << "  \"normalAlignmentRatio\": " << std::fixed << std::setprecision(4) << outReport.normalAlignmentRatio << ",\n"
       << "  \"boundsMeters\": {\n"
       << "    \"min\": [" << FormatFloat(outReport.minBoundsMeters[0]) << ", "
       << FormatFloat(outReport.minBoundsMeters[1]) << ", " << FormatFloat(outReport.minBoundsMeters[2]) << "],\n"
       << "    \"max\": [" << FormatFloat(outReport.maxBoundsMeters[0]) << ", "
       << FormatFloat(outReport.maxBoundsMeters[1]) << ", " << FormatFloat(outReport.maxBoundsMeters[2]) << "]\n"
       << "  },\n"
       << "  \"lightsCount\": " << stageDoc.terrain.lights.size() << ",\n"
       << "  \"missingTextures\": [";
    for (size_t i = 0; i < outReport.missingTexturePaths.size(); ++i) {
        if (i) mf << ", ";
        mf << "\"" << EscapeJson(outReport.missingTexturePaths[i]) << "\"";
    }
    mf << "]\n}\n";

    outReport.metadataJsonPath = metaPath;
    outReport.success = true;
    return true;
}

bool EndsWithCI(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return ToLowerStr(s.substr(s.size() - suffix.size())) == ToLowerStr(suffix);
}

bool ShouldIncludeObjectForLod(const SmdObject& obj, const std::vector<SmdObject>& allObjects,
                               const std::vector<std::string>& explicitInclude, bool highLodOnly) {
    if (!highLodOnly) return true;

    if (!explicitInclude.empty()) {
        const std::string lower = ToLowerStr(obj.name);
        for (const auto& inc : explicitInclude) {
            if (ToLowerStr(inc) == lower) return true;
        }
        return false;
    }

    bool hasExplicitHighSuffix = false;
    for (const auto& o : allObjects) {
        if (EndsWithCI(o.name, "-h")) {
            hasExplicitHighSuffix = true;
            break;
        }
    }
    if (hasExplicitHighSuffix) {
        if (EndsWithCI(obj.name, "-m") || EndsWithCI(obj.name, "-l")) {
            return false;
        }
    }
    return true;
}

bool ExportCompositeModelToGlb(const std::vector<ModelPartInput>& parts,
                               const SmdDocument* skeletonSmb, const InxDocument* animInx,
                               const std::string& clientRoot, const std::string& outDir,
                               const std::string& baseName, const ExportOptions& opts,
                               ExportReport& outReport) {
    outReport = ExportReport{};
    if (parts.empty()) {
        outReport.error = "No model parts provided";
        return false;
    }
    for (const auto& part : parts) {
        if (part.doc == nullptr || part.doc->type != SmdType::Model) {
            outReport.error = "One or more model parts is not a valid Model SMD";
            return false;
        }
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(outDir, ec);

    if (!std::isfinite(opts.unitsPerMeter) || opts.unitsPerMeter <= 1e-4f) {
        outReport.error = "Invalid ExportOptions::unitsPerMeter (must be finite and > 0)";
        return false;
    }
    const float meterScale = 1.0f / opts.unitsPerMeter;
    const std::string texOutDir = (fs::path(outDir) / "textures").string();

    BinBufferBuilder bin;
    std::vector<GltfImageEntry> images;
    std::vector<GltfMaterialEntry> gltfMaterials;
    std::vector<size_t> partMaterialOffsets(parts.size(), 0);

    // Combine material tables across all parts cleanly
    for (size_t pi = 0; pi < parts.size(); ++pi) {
        partMaterialOffsets[pi] = gltfMaterials.size();
        const std::string assetDir = fs::path(parts[pi].filePath).parent_path().string();
        std::vector<GltfMaterialEntry> partMats;
        ExportReport partRep;
        BuildMaterialTable(parts[pi].doc->materials, clientRoot, assetDir, texOutDir, opts,
                           bin, images, partMats, partRep);
        outReport.texturesResolved += partRep.texturesResolved;
        outReport.texturesMissing += partRep.texturesMissing;
        for (const auto& mt : partRep.missingTexturePaths) {
            outReport.missingTexturePaths.push_back(mt);
        }
        for (auto& pm : partMats) {
            pm.name = "P" + std::to_string(pi) + "_" + pm.name;
            gltfMaterials.push_back(std::move(pm));
        }
    }
    outReport.materialsExported = gltfMaterials.size();

    // Build Skeleton hierarchy if SMB provided
    std::unordered_map<std::string, int> boneNameToIdx;
    std::vector<int> boneParentIdx;
    std::vector<Mat4> boneBindGlobalMax;
    std::vector<Mat4> boneBindLocalMax;
    std::vector<Mat4> boneBindGlobalGltf;
    std::vector<Mat4> boneIbmGltf;
    std::vector<GltfNodeEntry> nodes;
    std::vector<int> sceneNodes;
    std::vector<int> skinJoints;
    int skinIbmAccessor = -1;
    int skinSkeletonNode = -1;

    // Node 0 = Mesh root node
    nodes.push_back({baseName, 0, -1, false, {}, {}, {}, {}});
    sceneNodes.push_back(0);

    const bool hasSkeleton = (skeletonSmb != nullptr && skeletonSmb->type == SmdType::Model && !skeletonSmb->objects.empty());
    if (hasSkeleton) {
        const size_t nBones = skeletonSmb->objects.size();
        boneParentIdx.assign(nBones, -1);
        boneBindGlobalMax.resize(nBones);
        boneBindLocalMax.resize(nBones);
        boneBindGlobalGltf.resize(nBones);
        boneIbmGltf.resize(nBones);

        for (size_t b = 0; b < nBones; ++b) {
            boneNameToIdx[ToLowerStr(skeletonSmb->objects[b].name)] = static_cast<int>(b);
            boneBindGlobalMax[b] = skeletonSmb->objects[b].matrixTM;
            boneBindGlobalGltf[b] = MaxMatrixToGltf(boneBindGlobalMax[b], meterScale);
            Mat4Invert(boneBindGlobalGltf[b], boneIbmGltf[b]);
        }

        // Resolve parent indices and local bind matrices
        for (size_t b = 0; b < nBones; ++b) {
            const std::string pLower = ToLowerStr(skeletonSmb->objects[b].parentName);
            auto it = boneNameToIdx.find(pLower);
            if (!pLower.empty() && it != boneNameToIdx.end() && it->second != static_cast<int>(b)) {
                boneParentIdx[b] = it->second;
                Mat4 invParent{};
                if (Mat4Invert(boneBindGlobalMax[static_cast<size_t>(it->second)], invParent)) {
                    boneBindLocalMax[b] = Mat4Mul(boneBindGlobalMax[b], invParent);
                } else {
                    boneBindLocalMax[b] = boneBindGlobalMax[b];
                }
            } else {
                boneBindLocalMax[b] = boneBindGlobalMax[b];
            }
        }

        // Create glTF bone nodes (node indices 1 .. nBones)
        for (size_t b = 0; b < nBones; ++b) {
            GltfNodeEntry bn;
            bn.name = skeletonSmb->objects[b].name;
            bn.hasTRS = true;
            const Mat4 localGltf = MaxMatrixToGltf(boneBindLocalMax[b], meterScale);
            DecomposeGltfTRS(localGltf, bn.t, bn.q, bn.s);
            const int nodeIdx = static_cast<int>(nodes.size());
            nodes.push_back(std::move(bn));
            skinJoints.push_back(nodeIdx);
        }

        // Wire parent-child relationships
        for (size_t b = 0; b < nBones; ++b) {
            const int nodeIdx = static_cast<int>(b) + 1;
            if (boneParentIdx[b] >= 0) {
                nodes[static_cast<size_t>(boneParentIdx[b] + 1)].children.push_back(nodeIdx);
            } else {
                if (skinSkeletonNode < 0) skinSkeletonNode = nodeIdx;
                sceneNodes.push_back(nodeIdx);
            }
        }

        skinIbmAccessor = static_cast<int>(bin.AddMat4Accessor(boneIbmGltf));
        nodes[0].skinIndex = 0;
        outReport.bonesExported = nBones;
    }

    // Build visual primitives bucketed by global material index
    struct SkinnedBucket {
        std::vector<Vec3> positions;
        std::vector<Vec3> normals;
        std::vector<Vec2> uvs;
        std::vector<std::array<uint16_t, 4>> joints;
        std::vector<Vec4> weights;
        std::vector<uint32_t> indices;
    };
    std::map<uint32_t, SkinnedBucket> buckets;

    Vec3 mn = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec3 mx = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

    size_t alignedFaces = 0;
    size_t checkedFaces = 0;
    size_t upwardHorizontalFaces = 0;
    size_t totalHorizontalFaces = 0;

    for (size_t pi = 0; pi < parts.size(); ++pi) {
        const SmdDocument& modelDoc = *parts[pi].doc;
        const size_t matOffset = partMaterialOffsets[pi];
        const auto& partLodNames = parts[pi].lodIncludeNames;

        // Verify at least 1 object matches LOD filter, otherwise fall back to all objects in this part
        bool anyMatchedLod = false;
        for (const auto& obj : modelDoc.objects) {
            if (!obj.vertices.empty() && !obj.faces.empty() &&
                ShouldIncludeObjectForLod(obj, modelDoc.objects, partLodNames, opts.highLodOnly)) {
                anyMatchedLod = true;
                break;
            }
        }

        for (const auto& obj : modelDoc.objects) {
            if (obj.vertices.empty() || obj.faces.empty()) continue;
            if (anyMatchedLod && !ShouldIncludeObjectForLod(obj, modelDoc.objects, partLodNames, opts.highLodOnly)) {
                continue;
            }

            const bool objHasPhysique = (hasSkeleton && obj.physiqueBones.size() == obj.vertices.size());

            std::vector<Vec3> vPos(obj.vertices.size());
            std::vector<Vec3> vNrm(obj.vertices.size());
            std::vector<uint16_t> vJoint(obj.vertices.size(), 0);

            int fallbackBoneIdx = 0;
            if (hasSkeleton && !obj.parentName.empty()) {
                auto pit = boneNameToIdx.find(ToLowerStr(obj.parentName));
                if (pit != boneNameToIdx.end()) {
                    fallbackBoneIdx = pit->second;
                }
            }

            for (size_t vi = 0; vi < obj.vertices.size(); ++vi) {
                const auto& rv = obj.vertices[vi];
                const Vec3 localPos = {
                    static_cast<float>(rv.iX) / kPtFixedScale,
                    static_cast<float>(rv.iY) / kPtFixedScale,
                    static_cast<float>(rv.iZ) / kPtFixedScale
                };
                const Vec3 localNorm = Vec3Normalize({
                    static_cast<float>(rv.iNormalX - rv.iX) / kPtFixedScale,
                    static_cast<float>(rv.iNormalY - rv.iY) / kPtFixedScale,
                    static_cast<float>(rv.iNormalZ - rv.iZ) / kPtFixedScale
                }, {0.0f, 0.0f, 1.0f});

                Mat4 bindMax = obj.matrixTM;
                uint16_t jIdx = static_cast<uint16_t>(fallbackBoneIdx);
                if (objHasPhysique) {
                    auto it = boneNameToIdx.find(ToLowerStr(obj.physiqueBones[vi]));
                    if (it != boneNameToIdx.end()) {
                        jIdx = static_cast<uint16_t>(it->second);
                        bindMax = boneBindGlobalMax[static_cast<size_t>(jIdx)];
                    } else {
                        jIdx = 0;
                        bindMax = boneBindGlobalMax[0];
                    }
                } else if (hasSkeleton) {
                    bindMax = obj.matrixTM;
                }

                const Vec3 maxPos = Mat4TransformPoint(localPos, bindMax);
                const Vec3 maxNrm = Vec3Normalize(Mat4TransformDir(localNorm, bindMax), {0.0f, 0.0f, 1.0f});
                vPos[vi] = MaxToGltfPos(maxPos, meterScale);
                vNrm[vi] = Vec3Normalize(MaxToGltfDir(maxNrm), {0.0f, 1.0f, 0.0f});
                vJoint[vi] = jIdx;
            }

            size_t posWinding = 0;
            size_t negWinding = 0;
            for (const auto& f : obj.faces) {
                if (f.v[0] >= vPos.size() || f.v[1] >= vPos.size() || f.v[2] >= vPos.size()) {
                    continue;
                }
                const Vec3& p0 = vPos[f.v[0]];
                const Vec3& p1 = vPos[f.v[1]];
                const Vec3& p2 = vPos[f.v[2]];
                const Vec3 cr = Vec3Cross(Vec3Sub(p1, p0), Vec3Sub(p2, p0));
                const Vec3 avgN = Vec3Add(Vec3Add(vNrm[f.v[0]], vNrm[f.v[1]]), vNrm[f.v[2]]);
                const float d = Vec3Dot(cr, avgN);
                if (d > 1e-10f) ++posWinding;
                else if (d < -1e-10f) ++negWinding;
            }
            const bool flipWinding = (negWinding > posWinding);
            const int order[3] = {0, flipWinding ? 2 : 1, flipWinding ? 1 : 2};

            for (const auto& f : obj.faces) {
                if (f.v[0] >= vPos.size() || f.v[1] >= vPos.size() || f.v[2] >= vPos.size()) {
                    continue;
                }
                const bool validMat = (f.materialIndex < modelDoc.materials.size());
                if (validMat && modelDoc.materials[f.materialIndex].IsInvisible()) {
                    continue;
                }
                const uint32_t matKey = validMat ? static_cast<uint32_t>(matOffset + f.materialIndex) : 0u;
                SkinnedBucket& bk = buckets[matKey];

                Vec2 uv[3] = {{0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}};
                if (f.textureLinkIndex >= 0 && static_cast<size_t>(f.textureLinkIndex) < obj.textureLinks.size()) {
                    const auto& tl = obj.textureLinks[static_cast<size_t>(f.textureLinkIndex)];
                    for (int k = 0; k < 3; ++k) {
                        uv[k] = {
                            std::isfinite(tl.u[k]) ? tl.u[k] : 0.0f,
                            std::isfinite(tl.v[k]) ? tl.v[k] : 0.0f
                        };
                    }
                }

                const Vec3& q0 = vPos[f.v[order[0]]];
                const Vec3& q1 = vPos[f.v[order[1]]];
                const Vec3& q2 = vPos[f.v[order[2]]];
                const Vec3 cr = Vec3Cross(Vec3Sub(q1, q0), Vec3Sub(q2, q0));
                const float cl = Vec3Len(cr);
                const Vec3 avgN = Vec3Normalize(Vec3Add(Vec3Add(vNrm[f.v[order[0]]], vNrm[f.v[order[1]]]),
                                                        vNrm[f.v[order[2]]]));
                if (cl > 1e-8f) {
                    ++checkedFaces;
                    if (Vec3Dot(cr, avgN) > 0.0f) ++alignedFaces;
                }

                const uint32_t baseIdx = static_cast<uint32_t>(bk.positions.size());
                for (int t = 0; t < 3; ++t) {
                    const int k = order[t];
                    const uint16_t vi = f.v[k];
                    bk.positions.push_back(vPos[vi]);
                    bk.normals.push_back(vNrm[vi]);
                    bk.uvs.push_back(uv[k]);
                    if (hasSkeleton) {
                        bk.joints.push_back({vJoint[vi], 0, 0, 0});
                        bk.weights.push_back({1.0f, 0.0f, 0.0f, 0.0f});
                    }
                    bk.indices.push_back(baseIdx + static_cast<uint32_t>(t));

                    mn.x = std::min(mn.x, vPos[vi].x); mn.y = std::min(mn.y, vPos[vi].y); mn.z = std::min(mn.z, vPos[vi].z);
                    mx.x = std::max(mx.x, vPos[vi].x); mx.y = std::max(mx.y, vPos[vi].y); mx.z = std::max(mx.z, vPos[vi].z);
                }
            }
        }
    }

    const std::string modelFilePath = parts[0].filePath;

    std::vector<GltfPrimitiveEntry> prims;
    for (const auto& [matIdx, bk] : buckets) {
        if (bk.positions.empty()) continue;
        GltfPrimitiveEntry pr;
        pr.posAcc = static_cast<int>(bin.AddVec3Accessor(bk.positions, true));
        pr.nrmAcc = static_cast<int>(bin.AddVec3Accessor(bk.normals, false));
        pr.uvAcc = static_cast<int>(bin.AddVec2Accessor(bk.uvs));
        if (hasSkeleton) {
            pr.jointsAcc = static_cast<int>(bin.AddJointsU16Accessor(bk.joints));
            pr.weightsAcc = static_cast<int>(bin.AddVec4Accessor(bk.weights));
        }
        pr.idxAcc = static_cast<int>(bin.AddIndicesU32Accessor(bk.indices));
        pr.materialIndex = (matIdx < gltfMaterials.size()) ? static_cast<int>(matIdx) : -1;
        prims.push_back(pr);

        outReport.visualVertices += bk.positions.size();
        outReport.visualTriangles += bk.indices.size() / 3u;
    }

    // Export Animation clips from SMB + INX
    std::vector<GltfAnimationEntry> animations;
    if (hasSkeleton && animInx != nullptr && !animInx->clips.empty()) {
        // Find max tick in SMB to validate clip bounds
        int32_t maxSmbTick = 0;
        for (const auto& b : skeletonSmb->objects) {
            if (!b.keyRotations.empty()) maxSmbTick = std::max(maxSmbTick, b.keyRotations.back().iFrame);
            if (!b.keyPositions.empty()) maxSmbTick = std::max(maxSmbTick, b.keyPositions.back().iFrame);
        }

        const int32_t step = std::max<int32_t>(1, opts.animationFrameStep);

        // Gather all valid candidate clips first
        std::vector<const InxAnimationClip*> validClips;
        validClips.reserve(animInx->clips.size());
        for (const auto& clip : animInx->clips) {
            if (!opts.onlyClipTypes.empty() &&
                std::find(opts.onlyClipTypes.begin(), opts.onlyClipTypes.end(), clip.type) == opts.onlyClipTypes.end()) {
                continue;
            }
            if (clip.startFrame < 0 || clip.endFrame <= clip.startFrame ||
                clip.endFrame > 1000000 || (clip.endFrame - clip.startFrame) > 50000) continue;
            const int64_t startTick64 = static_cast<int64_t>(clip.startFrame) * kPtTicksPerFrame;
            const int64_t endTick64 = static_cast<int64_t>(clip.endFrame) * kPtTicksPerFrame;
            if (endTick64 <= startTick64 || endTick64 > std::numeric_limits<int32_t>::max()) continue;
            if (maxSmbTick > 0 && startTick64 > maxSmbTick) continue;
            validClips.push_back(&clip);
        }

        // Diverse-type selection when maxAnimationClips caps the export (QA-015):
        // Guarantee Idle, Walk, Run, Attack, Skill, Hit, Death, Sit are represented before duplicates.
        std::vector<const InxAnimationClip*> selectedClips;
        if (opts.maxAnimationClips > 0 &&
            static_cast<int32_t>(validClips.size()) > opts.maxAnimationClips) {
            std::vector<uint8_t> used(validClips.size(), 0);
            const int32_t priorityTypes[] = {0x40, 0x50, 0x60, 0x100, 0x150, 0x110, 0x120, 0x200};
            auto pickOneOfType = [&](int32_t t) {
                for (size_t i = 0; i < validClips.size(); ++i) {
                    if (!used[i] && validClips[i]->type == t) {
                        used[i] = 1;
                        selectedClips.push_back(validClips[i]);
                        return true;
                    }
                }
                return false;
            };
            // Pass 1: 1st clip of each essential gameplay type
            for (int32_t t : priorityTypes) {
                if (static_cast<int32_t>(selectedClips.size()) >= opts.maxAnimationClips) break;
                pickOneOfType(t);
            }
            // Pass 2: extra variety (Attack, Skill, Run, Idle)
            const int32_t extraTypes[] = {0x100, 0x150, 0x60, 0x40};
            for (int32_t t : extraTypes) {
                if (static_cast<int32_t>(selectedClips.size()) >= opts.maxAnimationClips) break;
                pickOneOfType(t);
            }
            // Pass 3: fill any remaining slots in original order
            for (size_t i = 0; i < validClips.size() && static_cast<int32_t>(selectedClips.size()) < opts.maxAnimationClips; ++i) {
                if (!used[i]) {
                    used[i] = 1;
                    selectedClips.push_back(validClips[i]);
                }
            }
        } else {
            selectedClips = validClips;
        }

        for (const InxAnimationClip* clipPtr : selectedClips) {
            const auto& clip = *clipPtr;

            std::vector<int32_t> sampleFrames;
            for (int32_t fr = clip.startFrame; fr <= clip.endFrame; fr += step) {
                sampleFrames.push_back(fr);
            }
            if (sampleFrames.back() != clip.endFrame) {
                sampleFrames.push_back(clip.endFrame);
            }
            if (sampleFrames.size() < 2) continue;

            std::vector<float> times(sampleFrames.size());
            for (size_t s = 0; s < sampleFrames.size(); ++s) {
                times[s] = static_cast<float>(sampleFrames[s] - clip.startFrame) / kPtFps;
            }
            const int timeAcc = static_cast<int>(bin.AddScalarFloatAccessor(times, true));

            GltfAnimationEntry animEntry;
            animEntry.name = clip.TypeName() + "_" + std::to_string(clip.index);

            const size_t nBones = skeletonSmb->objects.size();
            for (size_t b = 0; b < nBones; ++b) {
                const auto& bone = skeletonSmb->objects[b];
                if (bone.keyRotations.empty() && bone.keyPositions.empty() && bone.keyScales.empty()) {
                    continue;
                }

                std::vector<Vec3> ts(sampleFrames.size());
                std::vector<Vec4> qs(sampleFrames.size());
                std::vector<Vec3> ss(sampleFrames.size());

                for (size_t s = 0; s < sampleFrames.size(); ++s) {
                    const int32_t tick = sampleFrames[s] * kPtTicksPerFrame;
                    const Mat4 locMax = EvaluateBoneLocalMaxAtTick(bone, tick, boneBindLocalMax[b]);
                    const Mat4 locGltf = MaxMatrixToGltf(locMax, meterScale);
                    DecomposeGltfTRS(locGltf, ts[s], qs[s], ss[s]);
                    // Enforce quaternion hemisphere continuity to prevent 360-deg spin glitches
                    if (s > 0) {
                        const float dot = qs[s - 1].x * qs[s].x + qs[s - 1].y * qs[s].y +
                                          qs[s - 1].z * qs[s].z + qs[s - 1].w * qs[s].w;
                        if (dot < 0.0f) {
                            qs[s] = {-qs[s].x, -qs[s].y, -qs[s].z, -qs[s].w};
                        }
                    }
                }

                const int nodeIdx = static_cast<int>(b) + 1;
                const int tAcc = static_cast<int>(bin.AddVec3Accessor(ts, false, 0));
                const int rAcc = static_cast<int>(bin.AddVec4Accessor(qs, 0));
                const int sAcc = static_cast<int>(bin.AddVec3Accessor(ss, false, 0));

                const int sT = static_cast<int>(animEntry.samplers.size());
                animEntry.samplers.push_back({timeAcc, tAcc, "LINEAR"});
                animEntry.channels.push_back({sT, nodeIdx, "translation"});

                const int sR = static_cast<int>(animEntry.samplers.size());
                animEntry.samplers.push_back({timeAcc, rAcc, "LINEAR"});
                animEntry.channels.push_back({sR, nodeIdx, "rotation"});

                const int sS = static_cast<int>(animEntry.samplers.size());
                animEntry.samplers.push_back({timeAcc, sAcc, "LINEAR"});
                animEntry.channels.push_back({sS, nodeIdx, "scale"});
            }

            if (!animEntry.channels.empty()) {
                animations.push_back(std::move(animEntry));
            }
        }
    }
    outReport.animationsExported = animations.size();

    const std::string primaryGlb = (fs::path(outDir) / (baseName + ".glb")).string();
    std::vector<std::vector<GltfPrimitiveEntry>> meshes = {prims};
    std::vector<std::string> meshNames = {baseName};

    if (!WriteGlbFile(primaryGlb, bin, images, gltfMaterials, meshes, meshNames, nodes, sceneNodes,
                      skinJoints, skinIbmAccessor, skinSkeletonNode, animations, outReport.error)) {
        return false;
    }

    outReport.primaryGlbPath = primaryGlb;
    outReport.normalAlignmentRatio = (checkedFaces > 0)
                                         ? (static_cast<double>(alignedFaces) / static_cast<double>(checkedFaces))
                                         : 1.0;
    outReport.upwardFloorRatio = (totalHorizontalFaces > 0)
                                     ? (static_cast<double>(upwardHorizontalFaces) / static_cast<double>(totalHorizontalFaces))
                                     : 1.0;
    if (outReport.visualVertices > 0) {
        outReport.minBoundsMeters[0] = mn.x; outReport.minBoundsMeters[1] = mn.y; outReport.minBoundsMeters[2] = mn.z;
        outReport.maxBoundsMeters[0] = mx.x; outReport.maxBoundsMeters[1] = mx.y; outReport.maxBoundsMeters[2] = mx.z;
    }

    // Write Metadata JSON
    const std::string metaPath = (fs::path(outDir) / (baseName + ".meta.json")).string();
    std::ofstream mf(metaPath, std::ios::binary | std::ios::trunc);
    if (!mf) {
        outReport.error = "Cannot create metadata JSON: " + metaPath;
        return false;
    }
    mf << "{\n"
       << "  \"kind\": \"model\",\n"
       << "  \"sourceFile\": \"" << EscapeJson(modelFilePath) << "\",\n"
       << "  \"unitsPerMeter\": " << FormatFloat(opts.unitsPerMeter) << ",\n"
       << "  \"glb\": \"" << EscapeJson(outReport.primaryGlbPath) << "\",\n"
       << "  \"vertices\": " << outReport.visualVertices << ",\n"
       << "  \"triangles\": " << outReport.visualTriangles << ",\n"
       << "  \"materials\": " << outReport.materialsExported << ",\n"
       << "  \"texturesResolved\": " << outReport.texturesResolved << ",\n"
       << "  \"texturesMissing\": " << outReport.texturesMissing << ",\n"
       << "  \"bones\": " << outReport.bonesExported << ",\n"
       << "  \"animationsExported\": " << outReport.animationsExported << ",\n"
       << "  \"normalAlignmentRatio\": " << std::fixed << std::setprecision(4) << outReport.normalAlignmentRatio << ",\n"
       << "  \"boundsMeters\": {\n"
       << "    \"min\": [" << FormatFloat(outReport.minBoundsMeters[0]) << ", "
       << FormatFloat(outReport.minBoundsMeters[1]) << ", " << FormatFloat(outReport.minBoundsMeters[2]) << "],\n"
       << "    \"max\": [" << FormatFloat(outReport.maxBoundsMeters[0]) << ", "
       << FormatFloat(outReport.maxBoundsMeters[1]) << ", " << FormatFloat(outReport.maxBoundsMeters[2]) << "]\n"
       << "  },\n"
       << "  \"clips\": [";
    if (animInx != nullptr) {
        for (size_t i = 0; i < animInx->clips.size(); ++i) {
            if (i) mf << ",";
            const auto& c = animInx->clips[i];
            mf << "\n    {\"index\":" << c.index << ",\"name\":\"" << EscapeJson(c.TypeName())
               << "\",\"type\":" << c.type << ",\"startFrame\":" << c.startFrame
               << ",\"endFrame\":" << c.endFrame << ",\"loop\":" << (c.loop ? "true" : "false") << "}";
        }
    }
    mf << "\n  ],\n  \"missingTextures\": [";
    for (size_t i = 0; i < outReport.missingTexturePaths.size(); ++i) {
        if (i) mf << ", ";
        mf << "\"" << EscapeJson(outReport.missingTexturePaths[i]) << "\"";
    }
    mf << "]\n}\n";

    outReport.metadataJsonPath = metaPath;
    outReport.success = true;
    return true;
}

bool ExportModelToGlb(const SmdDocument& modelDoc, const std::string& modelFilePath,
                      const SmdDocument* skeletonSmb, const InxDocument* animInx,
                      const std::string& clientRoot, const std::string& outDir,
                      const std::string& baseName, const ExportOptions& opts,
                      ExportReport& outReport) {
    ModelPartInput part;
    part.doc = &modelDoc;
    part.filePath = modelFilePath;
    part.lodIncludeNames = opts.lodIncludeNames;
    return ExportCompositeModelToGlb({part}, skeletonSmb, animInx, clientRoot, outDir, baseName, opts, outReport);
}

}  // namespace ptv
