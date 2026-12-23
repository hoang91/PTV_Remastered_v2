#include "ImageDecoder.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlwapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace ptv {

namespace {

uint16_t ReadU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

int32_t ReadI32LE(const uint8_t* p) {
    uint32_t v = static_cast<uint32_t>(p[0]) |
                 (static_cast<uint32_t>(p[1]) << 8) |
                 (static_cast<uint32_t>(p[2]) << 16) |
                 (static_cast<uint32_t>(p[3]) << 24);
    return static_cast<int32_t>(v);
}

uint32_t ReadU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(ReadI32LE(p));
}

struct ComGuard {
    bool shouldUninit = false;
    ComGuard() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hr == S_OK || hr == S_FALSE) {
            shouldUninit = true;
        }
    }
    ~ComGuard() {
        if (shouldUninit) {
            CoUninitialize();
        }
    }
};

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ~ComPtr() { Reset(); }
    void Reset() {
        if (ptr) {
            ptr->Release();
            ptr = nullptr;
        }
    }
    T** Put() {
        Reset();
        return &ptr;
    }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool ComputeHasNonOpaqueAlpha(const std::vector<uint8_t>& rgba) {
    for (size_t i = 3; i < rgba.size(); i += 4) {
        if (rgba[i] < 255) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool DecodeBmpFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError) {
    outImage = RgbaImage{};
    outError.clear();

    if (bytes.size() < 54) {
        outError = "BMP too small (< 54 bytes)";
        return false;
    }

    std::vector<uint8_t> decrypted;
    const std::vector<uint8_t>* src = &bytes;
    if (bytes[0] == 'A' && bytes[1] == '8') {
        // Priston Tale encrypted BMP header (DXTextureFactory::DecryptBMP)
        decrypted = bytes;
        decrypted[0] = 'B';
        decrypted[1] = 'M';
        for (uint8_t c = 2; c < 14; ++c) {
            decrypted[c] = static_cast<uint8_t>(decrypted[c] - static_cast<uint8_t>(c * c));
        }
        src = &decrypted;
    }

    if ((*src)[0] != 'B' || (*src)[1] != 'M') {
        outError = "Invalid BMP signature";
        return false;
    }

    const uint32_t pixelOffset = ReadU32LE(src->data() + 10);
    const uint32_t dibSize = ReadU32LE(src->data() + 14);
    if (dibSize < 40 || 14u + dibSize > src->size()) {
        outError = "Unsupported or truncated BMP DIB header";
        return false;
    }

    const int32_t rawWidth = ReadI32LE(src->data() + 18);
    const int32_t rawHeight = ReadI32LE(src->data() + 22);
    const uint16_t planes = ReadU16LE(src->data() + 26);
    const uint16_t bpp = ReadU16LE(src->data() + 28);
    const uint32_t compression = ReadU32LE(src->data() + 30);
    const uint32_t colorsUsed = ReadU32LE(src->data() + 46);

    if (rawWidth <= 0 || rawHeight == 0 || planes != 1) {
        outError = "Invalid BMP dimensions or plane count";
        return false;
    }
    const uint32_t width = static_cast<uint32_t>(rawWidth);
    const bool topDown = (rawHeight < 0);
    // QA-055: Avoid signed INT32_MIN negation undefined behavior using unsigned wrap arithmetic
    const uint32_t height = topDown ? (0u - static_cast<uint32_t>(rawHeight)) : static_cast<uint32_t>(rawHeight);
    if (width > 16384 || height > 16384) {
        outError = "BMP dimensions exceed safety cap";
        return false;
    }

    // BI_RGB (0) or BI_BITFIELDS (3 for 32-bit)
    if (compression != 0 && !(compression == 3 && bpp == 32)) {
        // Fallback to WIC for compressed BMPs (e.g. RLE8)
        return DecodePngFromMemory(*src, outImage, outError);
    }
    if (bpp != 8 && bpp != 24 && bpp != 32) {
        return DecodePngFromMemory(*src, outImage, outError);
    }

    const uint64_t rowRawBytes = (static_cast<uint64_t>(width) * bpp + 7) / 8;
    const uint64_t rowStride = (rowRawBytes + 3) & ~3ull;
    const uint64_t neededBytes = static_cast<uint64_t>(pixelOffset) + rowStride * height;
    if (pixelOffset > src->size() || neededBytes > src->size()) {
        outError = "BMP pixel data truncated";
        return false;
    }

    const uint8_t* palette = nullptr;
    uint32_t paletteCount = 0;
    if (bpp == 8) {
        const size_t palOff = 14u + dibSize;
        paletteCount = (colorsUsed > 0) ? colorsUsed : 256u;
        if (palOff + static_cast<size_t>(paletteCount) * 4u > src->size()) {
            outError = "BMP 8-bit palette truncated";
            return false;
        }
        palette = src->data() + palOff;
    }

    outImage.width = width;
    outImage.height = height;
    outImage.rgba.resize(static_cast<size_t>(width) * height * 4u);

    bool anyNonZeroAlpha32 = false;
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t dstY = topDown ? y : (height - 1u - y);
        const uint8_t* srcRow = src->data() + pixelOffset + static_cast<size_t>(y) * static_cast<size_t>(rowStride);
        uint8_t* dstRow = outImage.rgba.data() + static_cast<size_t>(dstY) * width * 4u;

        if (bpp == 8) {
            for (uint32_t x = 0; x < width; ++x) {
                const uint8_t idx = srcRow[x];
                if (idx < paletteCount) {
                    dstRow[x * 4u + 0] = palette[idx * 4u + 2];
                    dstRow[x * 4u + 1] = palette[idx * 4u + 1];
                    dstRow[x * 4u + 2] = palette[idx * 4u + 0];
                } else {
                    dstRow[x * 4u + 0] = 0;
                    dstRow[x * 4u + 1] = 0;
                    dstRow[x * 4u + 2] = 0;
                }
                dstRow[x * 4u + 3] = 255;
            }
        } else if (bpp == 24) {
            for (uint32_t x = 0; x < width; ++x) {
                dstRow[x * 4u + 0] = srcRow[x * 3u + 2];
                dstRow[x * 4u + 1] = srcRow[x * 3u + 1];
                dstRow[x * 4u + 2] = srcRow[x * 3u + 0];
                dstRow[x * 4u + 3] = 255;
            }
        } else {
            for (uint32_t x = 0; x < width; ++x) {
                const uint8_t a = srcRow[x * 4u + 3];
                if (a != 0) {
                    anyNonZeroAlpha32 = true;
                }
                dstRow[x * 4u + 0] = srcRow[x * 4u + 2];
                dstRow[x * 4u + 1] = srcRow[x * 4u + 1];
                dstRow[x * 4u + 2] = srcRow[x * 4u + 0];
                dstRow[x * 4u + 3] = a;
            }
        }
    }

    // Classic 32-bit XRGB BMPs store 0 in the unused alpha byte; treat as opaque if all alpha == 0.
    if (bpp == 32 && !anyNonZeroAlpha32) {
        for (size_t i = 3; i < outImage.rgba.size(); i += 4) {
            outImage.rgba[i] = 255;
        }
    }

    outImage.hasNonOpaqueAlpha = ComputeHasNonOpaqueAlpha(outImage.rgba);
    return true;
}

bool DecodeTgaFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError) {
    outImage = RgbaImage{};
    outError.clear();

    if (bytes.size() < 18) {
        outError = "TGA too small (< 18 bytes)";
        return false;
    }

    std::vector<uint8_t> decrypted;
    const std::vector<uint8_t>* src = &bytes;
    if (bytes[0] == 'G' && bytes[1] == '8') {
        // Priston Tale encrypted TGA header (DXTextureFactory::DecryptTGA)
        decrypted = bytes;
        decrypted[0] = 0;
        decrypted[1] = 0;
        for (uint8_t c = 2; c < 18; ++c) {
            decrypted[c] = static_cast<uint8_t>(decrypted[c] - static_cast<uint8_t>(c * c));
        }
        src = &decrypted;
    }

    const uint8_t idLength = (*src)[0];
    const uint8_t colorMapType = (*src)[1];
    const uint8_t imageType = (*src)[2];
    const uint16_t colorMapLength = ReadU16LE(src->data() + 5);
    const uint8_t colorMapEntryBits = (*src)[7];
    const uint16_t width = ReadU16LE(src->data() + 12);
    const uint16_t height = ReadU16LE(src->data() + 14);
    const uint8_t bpp = (*src)[16];
    const uint8_t descriptor = (*src)[17];

    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        outError = "Invalid TGA dimensions";
        return false;
    }

    const bool isRle = (imageType == 10 || imageType == 11);
    const bool isTrueColor = (imageType == 2 || imageType == 10);
    const bool isGray = (imageType == 3 || imageType == 11);
    if (!isTrueColor && !isGray) {
        outError = "Unsupported TGA imageType: " + std::to_string(imageType);
        return false;
    }
    if ((isTrueColor && bpp != 24 && bpp != 32) || (isGray && bpp != 8)) {
        outError = "Unsupported TGA bpp: " + std::to_string(bpp);
        return false;
    }

    const size_t colorMapBytes = (colorMapType != 0)
                                     ? (static_cast<size_t>(colorMapLength) * ((colorMapEntryBits + 7u) / 8u))
                                     : 0u;
    size_t pos = 18u + idLength + colorMapBytes;
    if (pos > src->size()) {
        outError = "TGA header/colormap exceeds file size";
        return false;
    }

    const size_t bytesPerPixel = bpp / 8u;
    const size_t pixelCount = static_cast<size_t>(width) * height;
    std::vector<uint8_t> rawPixels(pixelCount * 4u);

    auto readPixel = [&](size_t dstPixelIdx, const uint8_t* p) {
        uint8_t* dst = rawPixels.data() + dstPixelIdx * 4u;
        if (bpp == 8) {
            dst[0] = p[0];
            dst[1] = p[0];
            dst[2] = p[0];
            dst[3] = 255;
        } else if (bpp == 24) {
            dst[0] = p[2];
            dst[1] = p[1];
            dst[2] = p[0];
            dst[3] = 255;
        } else {
            dst[0] = p[2];
            dst[1] = p[1];
            dst[2] = p[0];
            dst[3] = p[3];
        }
    };

    if (!isRle) {
        if (pos + pixelCount * bytesPerPixel > src->size()) {
            outError = "Uncompressed TGA pixel data truncated";
            return false;
        }
        for (size_t i = 0; i < pixelCount; ++i) {
            readPixel(i, src->data() + pos);
            pos += bytesPerPixel;
        }
    } else {
        size_t decoded = 0;
        while (decoded < pixelCount) {
            if (pos >= src->size()) {
                outError = "RLE TGA packet truncated";
                return false;
            }
            const uint8_t header = (*src)[pos++];
            const size_t runLen = static_cast<size_t>(header & 0x7Fu) + 1u;
            if (decoded + runLen > pixelCount) {
                outError = "RLE TGA run exceeds pixel count";
                return false;
            }
            if ((header & 0x80u) != 0) {
                if (pos + bytesPerPixel > src->size()) {
                    outError = "RLE TGA color payload truncated";
                    return false;
                }
                const uint8_t* px = src->data() + pos;
                pos += bytesPerPixel;
                for (size_t k = 0; k < runLen; ++k) {
                    readPixel(decoded++, px);
                }
            } else {
                if (pos + runLen * bytesPerPixel > src->size()) {
                    outError = "RLE TGA raw run truncated";
                    return false;
                }
                for (size_t k = 0; k < runLen; ++k) {
                    readPixel(decoded++, src->data() + pos);
                    pos += bytesPerPixel;
                }
            }
        }
    }

    const bool topOrigin = ((descriptor & 0x20u) != 0);
    const bool rightOrigin = ((descriptor & 0x10u) != 0);

    outImage.width = width;
    outImage.height = height;
    outImage.rgba.resize(pixelCount * 4u);

    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t dstY = topOrigin ? y : (height - 1u - y);
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t dstX = rightOrigin ? (width - 1u - x) : x;
            const size_t srcIdx = (static_cast<size_t>(y) * width + x) * 4u;
            const size_t dstIdx = (static_cast<size_t>(dstY) * width + dstX) * 4u;
            std::memcpy(outImage.rgba.data() + dstIdx, rawPixels.data() + srcIdx, 4u);
        }
    }

    outImage.hasNonOpaqueAlpha = ComputeHasNonOpaqueAlpha(outImage.rgba);
    return true;
}

bool DecodePngFromMemory(const std::vector<uint8_t>& bytes, RgbaImage& outImage, std::string& outError) {
    outImage = RgbaImage{};
    outError.clear();

    if (bytes.empty()) {
        outError = "Empty image buffer";
        return false;
    }

    ComGuard com;
    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(factory.Put()));
    if (FAILED(hr)) {
        outError = "Failed creating IWICImagingFactory";
        return false;
    }

    ComPtr<IWICStream> stream;
    hr = factory->CreateStream(stream.Put());
    if (FAILED(hr)) {
        outError = "Failed creating IWICStream";
        return false;
    }

    hr = stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()));
    if (FAILED(hr)) {
        outError = "Failed initializing WIC stream from memory";
        return false;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromStream(stream.ptr, nullptr, WICDecodeMetadataCacheOnLoad, decoder.Put());
    if (FAILED(hr)) {
        outError = "WIC failed decoding image buffer";
        return false;
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, frame.Put());
    if (FAILED(hr)) {
        outError = "WIC failed reading frame 0";
        return false;
    }

    UINT w = 0, h = 0;
    hr = frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0 || h == 0 || w > 16384 || h > 16384) {
        outError = "Invalid WIC image dimensions";
        return false;
    }

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(converter.Put());
    if (FAILED(hr)) {
        outError = "Failed creating WIC format converter";
        return false;
    }

    hr = converter->Initialize(frame.ptr, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                               nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        outError = "Failed converting WIC image to 32bppBGRA";
        return false;
    }

    const UINT stride = w * 4u;
    std::vector<uint8_t> bgra(static_cast<size_t>(stride) * h);
    hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(bgra.size()), bgra.data());
    if (FAILED(hr)) {
        outError = "Failed copying WIC pixels";
        return false;
    }

    outImage.width = w;
    outImage.height = h;
    outImage.rgba.resize(bgra.size());
    for (size_t i = 0; i < bgra.size(); i += 4) {
        outImage.rgba[i + 0] = bgra[i + 2];
        outImage.rgba[i + 1] = bgra[i + 1];
        outImage.rgba[i + 2] = bgra[i + 0];
        outImage.rgba[i + 3] = bgra[i + 3];
    }
    outImage.hasNonOpaqueAlpha = ComputeHasNonOpaqueAlpha(outImage.rgba);
    return true;
}

bool EncodePngToMemory(const RgbaImage& image, std::vector<uint8_t>& outPngBytes, std::string& outError) {
    outPngBytes.clear();
    outError.clear();

    if (image.width == 0 || image.height == 0 ||
        image.rgba.size() != static_cast<size_t>(image.width) * image.height * 4u) {
        outError = "Invalid RGBA image for PNG encoding";
        return false;
    }

    ComGuard com;
    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(factory.Put()));
    if (FAILED(hr)) {
        outError = "Failed creating IWICImagingFactory";
        return false;
    }

    ComPtr<IStream> memStream;
    hr = CreateStreamOnHGlobal(nullptr, TRUE, memStream.Put());
    if (FAILED(hr)) {
        outError = "Failed creating in-memory IStream";
        return false;
    }

    ComPtr<IWICBitmapEncoder> encoder;
    hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.Put());
    if (FAILED(hr)) {
        outError = "Failed creating WIC PNG encoder";
        return false;
    }

    hr = encoder->Initialize(memStream.ptr, WICBitmapEncoderNoCache);
    if (FAILED(hr)) {
        outError = "Failed initializing WIC PNG encoder";
        return false;
    }

    ComPtr<IWICBitmapFrameEncode> frame;
    hr = encoder->CreateNewFrame(frame.Put(), nullptr);
    if (FAILED(hr)) {
        outError = "Failed creating PNG frame";
        return false;
    }

    hr = frame->Initialize(nullptr);
    if (FAILED(hr)) {
        outError = "Failed initializing PNG frame";
        return false;
    }

    hr = frame->SetSize(image.width, image.height);
    if (FAILED(hr)) {
        outError = "Failed setting PNG frame size";
        return false;
    }

    WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppBGRA;
    hr = frame->SetPixelFormat(&pixelFormat);
    if (FAILED(hr) || !IsEqualGUID(pixelFormat, GUID_WICPixelFormat32bppBGRA)) {
        outError = "WIC PNG encoder rejected 32bppBGRA pixel format";
        return false;
    }

    std::vector<uint8_t> bgra(image.rgba.size());
    for (size_t i = 0; i < image.rgba.size(); i += 4) {
        bgra[i + 0] = image.rgba[i + 2];
        bgra[i + 1] = image.rgba[i + 1];
        bgra[i + 2] = image.rgba[i + 0];
        bgra[i + 3] = image.rgba[i + 3];
    }

    const UINT stride = image.width * 4u;
    hr = frame->WritePixels(image.height, stride, static_cast<UINT>(bgra.size()), bgra.data());
    if (FAILED(hr)) {
        outError = "Failed writing PNG pixels";
        return false;
    }

    hr = frame->Commit();
    if (FAILED(hr)) {
        outError = "Failed committing PNG frame";
        return false;
    }

    hr = encoder->Commit();
    if (FAILED(hr)) {
        outError = "Failed committing PNG encoder";
        return false;
    }

    STATSTG stat{};
    hr = memStream->Stat(&stat, STATFLAG_NONAME);
    if (FAILED(hr) || stat.cbSize.QuadPart == 0) {
        outError = "Failed querying encoded PNG size";
        return false;
    }

    const LARGE_INTEGER zero{};
    hr = memStream->Seek(zero, STREAM_SEEK_SET, nullptr);
    if (FAILED(hr)) {
        outError = "Failed rewinding PNG stream";
        return false;
    }

    outPngBytes.resize(static_cast<size_t>(stat.cbSize.QuadPart));
    ULONG bytesRead = 0;
    hr = memStream->Read(outPngBytes.data(), static_cast<ULONG>(outPngBytes.size()), &bytesRead);
    if (FAILED(hr) || bytesRead != outPngBytes.size()) {
        outError = "Failed reading encoded PNG bytes";
        return false;
    }
    return true;
}

bool LoadImageFileToRgba(const std::string& filePath, RgbaImage& outImage, std::string& outError) {
    std::ifstream ifs(filePath, std::ios::binary | std::ios::ate);
    if (!ifs) {
        outError = "Cannot open image file: " + filePath;
        return false;
    }
    const std::streamsize size = ifs.tellg();
    if (size <= 0 || size > 128LL * 1024LL * 1024LL) {
        outError = "Empty or oversized image file (> 128 MB): " + filePath;
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!ifs.read(reinterpret_cast<char*>(bytes.data()), size)) {
        outError = "Failed reading image file: " + filePath;
        return false;
    }

    // Detect by magic first (including PTV encrypted 'A8' BMP & 'G8' TGA), then extension
    if (bytes.size() >= 2 && ((bytes[0] == 'B' && bytes[1] == 'M') || (bytes[0] == 'A' && bytes[1] == '8'))) {
        return DecodeBmpFromMemory(bytes, outImage, outError);
    }
    if (bytes.size() >= 2 && bytes[0] == 'G' && bytes[1] == '8') {
        return DecodeTgaFromMemory(bytes, outImage, outError);
    }
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') {
        return DecodePngFromMemory(bytes, outImage, outError);
    }

    const std::string ext = ToLowerAscii(std::filesystem::path(filePath).extension().string());
    if (ext == ".tga") {
        return DecodeTgaFromMemory(bytes, outImage, outError);
    }
    if (ext == ".bmp") {
        if (DecodeBmpFromMemory(bytes, outImage, outError)) {
            return true;
        }
        return DecodeTgaFromMemory(bytes, outImage, outError);
    }

    if (DecodePngFromMemory(bytes, outImage, outError)) {
        return true;
    }
    return DecodeTgaFromMemory(bytes, outImage, outError);
}

bool SaveRgbaToPngFile(const RgbaImage& image, const std::string& outPngPath, std::string& outError) {
    std::vector<uint8_t> pngBytes;
    if (!EncodePngToMemory(image, pngBytes, outError)) {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(outPngPath).parent_path(), ec);
    std::ofstream ofs(outPngPath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        outError = "Cannot create PNG file: " + outPngPath;
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(pngBytes.data()), static_cast<std::streamsize>(pngBytes.size()));
    if (!ofs) {
        outError = "Failed writing PNG file: " + outPngPath;
        return false;
    }
    return true;
}

std::string ResolvePtvTexturePath(const std::string& rawTexPath, const std::string& clientRoot,
                                  const std::string& assetDir) {
    if (rawTexPath.empty()) {
        return {};
    }
    namespace fs = std::filesystem;
    std::string norm = rawTexPath;
    std::replace(norm.begin(), norm.end(), '/', '\\');
    while (!norm.empty() && (norm.front() == '\\' || norm.front() == ' ')) {
        norm.erase(norm.begin());
    }
    while (!norm.empty() && norm.back() == ' ') {
        norm.pop_back();
    }

    auto tryExists = [](const fs::path& p) -> std::string {
        std::error_code ec;
        if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) {
            return p.string();
        }
        return {};
    };

    auto tryWithAltExts = [&](const fs::path& base) -> std::string {
        if (auto found = tryExists(base); !found.empty()) {
            return found;
        }
        static const char* kExts[] = {".tga", ".bmp", ".png", ".TGA", ".BMP", ".PNG"};
        for (const char* ext : kExts) {
            fs::path alt = base;
            alt.replace_extension(ext);
            if (auto found = tryExists(alt); !found.empty()) {
                return found;
            }
        }
        return {};
    };

    auto isUnderRoot = [](const fs::path& candidate, const fs::path& root) -> bool {
        if (root.empty()) return false;
        std::error_code ec;
        const fs::path normRoot = fs::weakly_canonical(root, ec);
        const fs::path normCand = fs::weakly_canonical(candidate, ec);
        if (ec) return false;
        const std::string r = ToLowerAscii(normRoot.string());
        const std::string c = ToLowerAscii(normCand.string());
        if (c.size() < r.size() || c.compare(0, r.size(), r) != 0) return false;
        return c.size() == r.size() || c[r.size()] == '\\' || c[r.size()] == '/' || (!r.empty() && (r.back() == '\\' || r.back() == '/'));
    };

    // 1. Direct relative to clientRoot (QA-055 & QA-088: block '..' traversal & Windows drive-relative paths)
    auto hasTraversalOrRoot = [](const fs::path& p) -> bool {
        if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return true;
        for (const auto& part : p) {
            if (part == "..") return true;
        }
        return false;
    };
    fs::path relPath(norm);
    if (!hasTraversalOrRoot(relPath)) {
        const fs::path joined = fs::path(clientRoot) / relPath;
        if (isUnderRoot(joined, fs::path(clientRoot))) {
            if (auto found = tryWithAltExts(joined); !found.empty()) {
                return found;
            }
        }
    }

    // 2. Same filename inside assetDir (handles absolute author paths like D:\work\tex.bmp)
    if (!assetDir.empty()) {
        fs::path fileOnly = relPath.filename();
        if (!fileOnly.empty()) {
            if (auto found = tryWithAltExts(fs::path(assetDir) / fileOnly); !found.empty()) {
                return found;
            }
            // Also try inside assetDir/image or clientRoot/image fallback
            if (auto found = tryWithAltExts(fs::path(assetDir) / "image" / fileOnly); !found.empty()) {
                return found;
            }
        }
    }

    // 3. If raw path contained a known PTV root segment (Field\, char\, Effect\, image\), slice from there
    // QA-088: Strictly enforce anti-traversal & isUnderRoot on sliced anchor paths (blocks "field\..\..\secret.bmp" bypass!)
    const std::string lower = ToLowerAscii(norm);
    static const char* kAnchors[] = {"field\\", "char\\", "effect\\", "image\\", "weapons\\"};
    for (const char* anchor : kAnchors) {
        const size_t pos = lower.find(anchor);
        if (pos != std::string::npos) {
            fs::path sliced(norm.substr(pos));
            if (hasTraversalOrRoot(sliced)) continue;
            const fs::path joined = fs::path(clientRoot) / sliced;
            if (!isUnderRoot(joined, fs::path(clientRoot))) continue;
            if (auto found = tryWithAltExts(joined); !found.empty()) {
                return found;
            }
        }
    }

    return {};
}

}  // namespace ptv
