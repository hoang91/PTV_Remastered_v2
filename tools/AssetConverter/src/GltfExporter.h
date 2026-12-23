#pragma once

#include "InxParser.h"
#include "SmdParser.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ptv {

struct ExportOptions {
    float unitsPerMeter = kPtDefaultUnitsPerMeter;
    bool embedTexturesInGlb = true;
    bool dumpTexturesToDisk = true;
    bool exportCollisionGlb = true;
    bool highLodOnly = true;            // Strip -M/-L or non-HighLOD duplicate sub-meshes
    int32_t maxAnimationClips = 12;     // For PoC keep GLB snappy; set <= 0 to export all clips
    int32_t animationFrameStep = 1;     // Sample every N frames (1 = exact 30 FPS)
    std::vector<int32_t> onlyClipTypes; // Optional filter by INX clip type (empty = all up to max)
    std::vector<std::string> lodIncludeNames; // Optional explicit object names (e.g. from INX highLodNames)
};

struct ExportReport {
    bool success = false;
    std::string primaryGlbPath;
    std::string collisionGlbPath;
    std::string metadataJsonPath;

    size_t visualVertices = 0;
    size_t visualTriangles = 0;
    size_t collisionVertices = 0;
    size_t collisionTriangles = 0;
    size_t materialsExported = 0;
    size_t materialsBlend = 0;
    size_t texturesResolved = 0;
    size_t texturesMissing = 0;
    size_t bonesExported = 0;
    size_t animationsExported = 0;
    double normalAlignmentRatio = 1.0;
    double upwardFloorRatio = 1.0;

    float minBoundsMeters[3] = {0.0f, 0.0f, 0.0f};
    float maxBoundsMeters[3] = {0.0f, 0.0f, 0.0f};

    std::vector<std::string> missingTexturePaths;
    std::vector<std::string> warnings;
    std::string error;
};

// Export a PTV Stage/Terrain (.smd Ver 0.72/0.73) to visual GLB + collision GLB + metadata JSON.
bool ExportStageToGlb(const SmdDocument& stageDoc, const std::string& stageFilePath,
                      const std::string& clientRoot, const std::string& outDir,
                      const std::string& baseName, const ExportOptions& opts,
                      ExportReport& outReport);

// Export a PTV 3D Model (.smd) optionally paired with skeleton (.smb) and animation index (.inx).
bool ExportModelToGlb(const SmdDocument& modelDoc, const std::string& modelFilePath,
                      const SmdDocument* skeletonSmb, const InxDocument* animInx,
                      const std::string& clientRoot, const std::string& outDir,
                      const std::string& baseName, const ExportOptions& opts,
                      ExportReport& outReport);

// Export multiple PTV 3D Models (e.g., Character Body + Head) merged onto one shared skeleton (.smb).
struct ModelPartInput {
    const SmdDocument* doc = nullptr;
    std::string filePath;
    std::vector<std::string> lodIncludeNames;
};

bool ExportCompositeModelToGlb(const std::vector<ModelPartInput>& parts,
                               const SmdDocument* skeletonSmb, const InxDocument* animInx,
                               const std::string& clientRoot, const std::string& outDir,
                               const std::string& baseName, const ExportOptions& opts,
                               ExportReport& outReport);

}  // namespace ptv
