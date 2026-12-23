#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ptv {

struct GlbValidationReport {
    bool valid = false;
    uint32_t gltfVersion = 0;
    uint32_t totalLength = 0;
    uint32_t jsonChunkLength = 0;
    uint32_t binChunkLength = 0;

    size_t meshCount = 0;
    size_t primitiveCount = 0;
    size_t materialCount = 0;
    size_t imageCount = 0;
    size_t nodeCount = 0;
    size_t skinCount = 0;
    size_t animationCount = 0;
    size_t totalVertices = 0;
    size_t totalTriangles = 0;
    size_t nanOrInfFloatCount = 0;
    size_t badNormalCount = 0;
    size_t outOfBoundsIndexCount = 0;
    size_t badSkinWeightCount = 0;
    size_t invalidPngImageCount = 0;

    float minPos[3] = {0.0f, 0.0f, 0.0f};
    float maxPos[3] = {0.0f, 0.0f, 0.0f};
    bool hasBounds = false;

    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

bool ValidateGlbMemory(const std::vector<uint8_t>& bytes, GlbValidationReport& outReport);
bool ValidateGlbFile(const std::string& glbPath, GlbValidationReport& outReport);

}  // namespace ptv
