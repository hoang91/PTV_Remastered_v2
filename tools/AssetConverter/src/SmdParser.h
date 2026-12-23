#pragma once

#include "PtvFormats.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ptv {

enum class SmdType {
    Unknown = 0,
    Model,
    Terrain
};

struct SmdMaterial {
    bool inUse = false;
    bool hasTransparency = false;
    bool twoSided = false;
    int32_t textureType = 0;
    int32_t blendType = 0;
    float diffuse[3] = {1.0f, 1.0f, 1.0f};
    float transparency = 0.0f;
    float selfIllumination = 0.0f;
    uint32_t flags1 = 0;
    uint32_t flags2 = 0;
    uint32_t flags3 = 0;
    std::vector<std::string> texturePaths;
    std::vector<std::string> animatedTexturePaths;

    uint32_t CombinedFlags() const { return flags1 | flags2 | flags3; }
    bool IsInvisible() const { return (CombinedFlags() & kMatInvisible) != 0; }
    bool IsWalkThrough() const { return (CombinedFlags() & kMatWalkThrough) != 0; }
    bool IsSolid() const { return (CombinedFlags() & kMatSolid) != 0; }
};

struct SmdTextureLink {
    float u[3] = {0.0f, 0.0f, 0.0f};
    float v[3] = {0.0f, 0.0f, 0.0f};
    int32_t nextIndex = -1;
};

struct SmdFace {
    uint16_t v[3] = {0, 0, 0};
    uint16_t materialIndex = 0;
    int32_t textureLinkIndex = -1;
};

struct SmdTerrainFace {
    uint16_t v[3] = {0, 0, 0};
    uint16_t materialIndex = 0;
    int32_t textureLinkIndex = -1;
    int16_t normal[4] = {0, 0, 0, 0};
};

struct SmdObject {
    std::string name;
    std::string parentName;

    Mat4 matrixTM = Mat4Identity();
    Mat4 invertedMatrixTM = Mat4Identity();
    Mat4 frameMatrix = Mat4Identity();
    Mat4 rotationMatrix = Mat4Identity();
    Vec3 scalingVec = {1.0f, 1.0f, 1.0f};
    Vec3 translationVec = {0.0f, 0.0f, 0.0f};
    RawSMDQuaternion32 rotationQuat = {0.0f, 0.0f, 0.0f, 1.0f};

    std::vector<RawSMDVertex32> vertices;
    std::vector<SmdFace> faces;
    std::vector<SmdTextureLink> textureLinks;
    std::vector<std::string> physiqueBones;  // empty if not skinned, else size == vertices.size()

    std::vector<RawSMDKeyRotation32> keyRotations;
    std::vector<RawSMDKeyPosition32> keyPositions;
    std::vector<RawSMDKeyScale32> keyScales;
    std::vector<RawSMDMatrixF32> keyRotationMatrices;

    int32_t frameCount = 0;
    RawSMDFrame32 rotationFrames[32] = {};
    RawSMDFrame32 translationFrames[32] = {};
    RawSMDFrame32 scalingFrames[32] = {};

    int64_t byteDrift = 0;  // Must be 0 for exact binary parse verification
};

struct SmdTerrain {
    std::vector<RawSMDTerrainVertex32> vertices;
    std::vector<SmdTerrainFace> faces;
    std::vector<SmdTextureLink> textureLinks;
    std::vector<RawSMDLight32> lights;
    int32_t sunDir[3] = {0, 0, 0};
    int32_t rect[4] = {0, 0, 0, 0};  // left, top, right, bottom
    int32_t contrast = 0;
    int32_t brightness = 0;
    int32_t nonEmptyAreaCells = 0;
    int32_t totalAreaFaceRefs = 0;
};

struct SmdDocument {
    SmdType type = SmdType::Unknown;
    std::string headerTag;
    bool headerEncrypted = false;
    int32_t frameCount = 0;
    RawSMDFrame32 frames[32] = {};

    std::vector<SmdMaterial> materials;
    std::vector<SmdObject> objects;  // populated when type == Model
    SmdTerrain terrain;              // populated when type == Terrain

    int64_t eofByteDrift = 0;        // Must be 0 on Terrain; max abs object drift on Model
    size_t fileSizeBytes = 0;
    std::vector<std::string> warnings;
};

struct SmdParseOptions {
    bool strictZeroDrift = true;
};

bool LoadSmdFromMemory(const std::vector<uint8_t>& bytes, SmdDocument& outDoc, std::string& outError,
                       const SmdParseOptions& opts = {});

bool LoadSmdFromFile(const std::string& filePath, SmdDocument& outDoc, std::string& outError,
                     const SmdParseOptions& opts = {});

}  // namespace ptv
