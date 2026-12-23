#include "InxParser.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ptv {

std::string InxAnimationClip::TypeName() const {
    switch (type) {
        case 0x40:  return "Idle";
        case 0x50:  return "Walk";
        case 0x60:  return "Run";
        case 0x70:  return "Fall";
        case 0x100: return "Attack";
        case 0x110: return "Hit";
        case 0x120: return "Death";
        case 0x130: return "Special";
        case 0x150: return "Skill";
        case 0x200: return "Sit";
        case 0x230: return "Emotion";
        default: {
            std::ostringstream oss;
            oss << "Anim_0x" << std::hex << std::uppercase << type;
            return oss.str();
        }
    }
}

template <typename TFile>
bool ParseInxTyped(const std::vector<uint8_t>& bytes, InxDocument& outDoc, std::string& outError) {
    std::vector<TFile> rawBuf(1);
    std::memcpy(&rawBuf[0], bytes.data(), sizeof(TFile));
    const TFile& raw = rawBuf[0];

    if (raw.uAnimationCount > 512) {
        outError = "INX uAnimationCount out of bounds: " + std::to_string(raw.uAnimationCount);
        return false;
    }

    outDoc.modelFileRaw = SafeReadCString(raw.szModelFileSMD, sizeof(raw.szModelFileSMD));
    outDoc.animationSmbRaw = SafeReadCString(raw.szAnimationFileSMB, sizeof(raw.szAnimationFileSMB));
    outDoc.deathInxRaw = SafeReadCString(raw.szDeathFileINX, sizeof(raw.szDeathFileINX));
    outDoc.animationInxRaw = SafeReadCString(raw.szAnimationFileINX, sizeof(raw.szAnimationFileINX));
    outDoc.talkInxRaw = SafeReadCString(raw.szTalkFileINX, sizeof(raw.szTalkFileINX));
    outDoc.talkSmbRaw = SafeReadCString(raw.szTalkAnimationFileSMB, sizeof(raw.szTalkAnimationFileSMB));
    outDoc.animationCount = raw.uAnimationCount;

    auto extractLod = [](const RawINXLODGroup32& grp, std::vector<std::string>& dst) {
        const int32_t cnt = std::clamp(grp.iCount, 0, 4);
        for (int32_t k = 0; k < cnt; ++k) {
            std::string nm = SafeReadCString(grp.szaObjectName[k], sizeof(grp.szaObjectName[k]));
            if (!nm.empty()) dst.push_back(std::move(nm));
        }
    };
    extractLod(raw.sHighLODGroup, outDoc.highLodNames);
    extractLod(raw.sMediumLODGroup, outDoc.mediumLodNames);
    extractLod(raw.sLowLODGroup, outDoc.lowLodNames);

    for (uint32_t i = 10; i < raw.uAnimationCount; ++i) {
        const auto& a = raw.saAnimation[i];
        InxAnimationClip clip;
        clip.index = i;
        clip.type = a.iType;
        DecodeInxAnimationFrames(a.iStartFrame, a.iKey1, a.iEndFrame, a.iKey2,
                                 clip.startFrame, clip.endFrame);
        for (int k = 0; k < 4; ++k) {
            clip.eventFrames[k] = a.iaEventFrame[k];
        }
        clip.areaType = a.iAreaType;
        clip.loop = (a.iLoop != 0);
        clip.classFlag = a.uClassFlag;
        clip.subFileFrameNumber = a.iSubFileFrameNumber;
        outDoc.clips.push_back(clip);
    }
    return true;
}

bool LoadInxFromMemory(const std::vector<uint8_t>& bytes, InxDocument& outDoc, std::string& outError) {
    outDoc = InxDocument{};
    outError.clear();

    if (bytes.size() == sizeof(RawINXFile32)) {
        return ParseInxTyped<RawINXFile32>(bytes, outDoc, outError);
    }
    if (bytes.size() == sizeof(RawINXFileV1_32)) {
        return ParseInxTyped<RawINXFileV1_32>(bytes, outDoc, outError);
    }

    outError = "INX file size mismatch: got " + std::to_string(bytes.size()) +
               ", expected " + std::to_string(sizeof(RawINXFile32)) +
               " (V2) or " + std::to_string(sizeof(RawINXFileV1_32)) + " (V1)";
    return false;
}

bool LoadInxFromFile(const std::string& filePath, InxDocument& outDoc, std::string& outError) {
    std::ifstream ifs(filePath, std::ios::binary | std::ios::ate);
    if (!ifs) {
        outError = "Cannot open INX file: " + filePath;
        return false;
    }
    const std::streamsize size = ifs.tellg();
    if (size < 0 || size > 1024 * 1024) {
        outError = "Invalid or oversized INX file (> 1 MB): " + filePath;
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (size > 0 && !ifs.read(reinterpret_cast<char*>(bytes.data()), size)) {
        outError = "Failed reading INX bytes: " + filePath;
        return false;
    }
    return LoadInxFromMemory(bytes, outDoc, outError);
}

std::string ResolveInxAssetPath(const std::string& rawPath, const std::string& clientRoot,
                                const std::string& newExtension) {
    if (rawPath.empty()) {
        return {};
    }
    namespace fs = std::filesystem;
    std::string norm = rawPath;
    std::replace(norm.begin(), norm.end(), '/', '\\');
    while (!norm.empty() && norm.front() == '\\') {
        norm.erase(norm.begin());
    }

    fs::path rel(norm);
    // QA-064 & QA-088: Block '..' path traversal, absolute, or Windows drive-relative ("C:foo.smd") escape
    if (rel.is_absolute() || rel.has_root_name() || rel.has_root_directory()) {
        return {};
    }
    for (const auto& part : rel) {
        if (part == "..") {
            return {};
        }
    }
    if (!newExtension.empty()) {
        rel.replace_extension(newExtension);
    }

    fs::path candidate = fs::path(clientRoot) / rel;
    std::error_code ec;
    if (fs::exists(candidate, ec)) {
        return candidate.string();
    }

    // Fallback: case-insensitive lookup inside the parent folder
    fs::path parent = candidate.parent_path();
    std::string targetName = candidate.filename().string();
    std::transform(targetName.begin(), targetName.end(), targetName.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (fs::exists(parent, ec) && fs::is_directory(parent, ec)) {
        for (const auto& entry : fs::directory_iterator(parent, ec)) {
            std::string cur = entry.path().filename().string();
            std::transform(cur.begin(), cur.end(), cur.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (cur == targetName) {
                return entry.path().string();
            }
        }
    }

    return candidate.string();
}

}  // namespace ptv
