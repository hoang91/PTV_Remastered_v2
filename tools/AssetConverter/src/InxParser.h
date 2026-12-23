#pragma once

#include "PtvFormats.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ptv {

struct InxAnimationClip {
    uint32_t index = 0;
    int32_t type = 0;
    int32_t startFrame = 0;
    int32_t endFrame = 0;
    int32_t eventFrames[4] = {0, 0, 0, 0};
    int32_t areaType = 0;
    bool loop = false;
    uint32_t classFlag = 0;
    int32_t subFileFrameNumber = 0;

    std::string TypeName() const;
};

struct InxDocument {
    std::string modelFileRaw;
    std::string animationSmbRaw;
    std::string deathInxRaw;
    std::string animationInxRaw;
    std::string talkInxRaw;
    std::string talkSmbRaw;

    uint32_t animationCount = 0;
    std::vector<std::string> highLodNames;
    std::vector<std::string> mediumLodNames;
    std::vector<std::string> lowLodNames;
    std::vector<InxAnimationClip> clips;  // Decoded clips from index 10 .. animationCount-1
};

// Pure decoding function (exposed for direct unit testing).
inline void DecodeInxAnimationFrames(int32_t rawStart, int32_t key1, int32_t rawEnd, int32_t key2,
                                     int32_t& outStartFrame, int32_t& outEndFrame) {
    const uint32_t s = static_cast<uint32_t>(rawStart);
    const uint32_t k1 = static_cast<uint32_t>(key1);
    const uint32_t e = static_cast<uint32_t>(rawEnd);
    const uint32_t k2 = static_cast<uint32_t>(key2);

    const uint32_t ds =
        ((s & 0x000000FFu) << 24) |
        (s & 0x00FF0000u) |
        ((k1 & 0x00FF0000u) >> 8) |
        (k1 & 0x000000FFu);

    const uint32_t de =
        ((k2 & 0x00FF0000u) << 8) |
        ((k2 & 0x000000FFu) << 16) |
        ((e & 0x00FF0000u) >> 8) |
        (e & 0x000000FFu);

    outStartFrame = static_cast<int32_t>(ds);
    outEndFrame = static_cast<int32_t>(de);
}

bool LoadInxFromMemory(const std::vector<uint8_t>& bytes, InxDocument& outDoc, std::string& outError);
bool LoadInxFromFile(const std::string& filePath, InxDocument& outDoc, std::string& outError);

// Resolve PTV INX relative path (converting .ASE -> .smd/.smb, .in -> .inx) against clientRoot.
std::string ResolveInxAssetPath(const std::string& rawPath, const std::string& clientRoot,
                                const std::string& newExtension);

}  // namespace ptv
