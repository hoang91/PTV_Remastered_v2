#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ptv {

struct RgbaImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;  // Row-major top-down RGBA8 (size == width * height * 4)
    bool hasNonOpaqueAlpha = false;
};

// Decode BMP (8-bit paletted, 24-bit BGR, 32-bit BGRA/BGRX) from memory to top-down RGBA8.
bool DecodeBmpFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError);

// Decode TGA (types 2, 3, 10, 11; 8/24/32-bit; uncompressed & RLE; any origin) to top-down RGBA8.
bool DecodeTgaFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError);

// Decode PNG (or WIC-supported image) from memory to top-down RGBA8.
bool DecodePngFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError);

// Encode top-down RGBA8 image to compressed PNG bytes in memory (via Windows WIC).
bool EncodePngToMemory(const RgbaImage& image, std::vector<uint8_t>& outPngBytes, std::string& outError);

// Auto-detect format by magic/extension and decode a texture file from disk to top-down RGBA8.
bool LoadImageFileToRgba(const std::string& filePath, RgbaImage& outImage, std::string& outError);

// Write top-down RGBA8 image to PNG file on disk.
bool SaveRgbaToPngFile(const RgbaImage& image, const std::string& outPngPath, std::string& outError);

// Resolve a PTV SMD material texture path against clientRoot and the SMD's own directory.
// Returns empty string if not found.
std::string ResolvePtvTexturePath(const std::string& rawTexPath, const std::string& clientRoot,
                                  const std::string& assetDir);

}  // namespace ptv
