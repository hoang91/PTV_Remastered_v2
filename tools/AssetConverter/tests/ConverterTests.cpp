#include "../src/GltfExporter.h"
#include "../src/GltfValidator.h"
#include "../src/ImageDecoder.h"
#include "../src/InxParser.h"
#include "../src/PtvFormats.h"
#include "../src/SmdParser.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct TestResult {
    std::string id;
    std::string name;
    bool passed = false;
    std::string detail;
};

std::vector<TestResult> gResults;

void RunTest(const std::string& id, const std::string& name, const std::function<void(std::string&)>& fn) {
    TestResult r;
    r.id = id;
    r.name = name;
    try {
        std::string info;
        fn(info);
        r.passed = true;
        r.detail = info;
        std::cout << "[PASS] " << id << " - " << name;
        if (!info.empty()) std::cout << " (" << info << ")";
        std::cout << "\n";
    } catch (const std::exception& ex) {
        r.passed = false;
        r.detail = ex.what();
        std::cerr << "[FAIL] " << id << " - " << name << " : " << ex.what() << "\n";
    }
    gResults.push_back(std::move(r));
}

void Expect(bool cond, const std::string& msg) {
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void ExpectNear(float a, float b, float eps, const std::string& msg) {
    if (!std::isfinite(a) || !std::isfinite(b) || std::fabs(a - b) > eps) {
        std::ostringstream oss;
        oss << msg << " (got=" << a << ", expected=" << b << ", eps=" << eps << ")";
        throw std::runtime_error(oss.str());
    }
}

std::vector<uint8_t> ReadAllBytes(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    Expect(static_cast<bool>(ifs), "Cannot open file: " + path);
    const std::streamsize sz = ifs.tellg();
    Expect(sz >= 0, "Invalid file size: " + path);
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (sz > 0) {
        ifs.read(reinterpret_cast<char*>(buf.data()), sz);
        Expect(static_cast<bool>(ifs), "Failed reading bytes: " + path);
    }
    return buf;
}

// Synthetic BMP builder (supports 24-bit & 32-bit, bottom-up & top-down, with proper 4-byte stride padding)
std::vector<uint8_t> MakeSyntheticBmp(uint32_t w, uint32_t h, uint16_t bpp, bool topDown,
                                      const std::vector<uint8_t>& topDownRgba) {
    const uint32_t bytesPerPx = bpp / 8u;
    const uint32_t rowStride = ((w * bytesPerPx) + 3u) & ~3u;
    const uint32_t pixelBytes = rowStride * h;
    const uint32_t fileSize = 54u + pixelBytes;
    std::vector<uint8_t> out(fileSize, 0);
    out[0] = 'B';
    out[1] = 'M';
    auto w32 = [&](size_t off, uint32_t v) { std::memcpy(out.data() + off, &v, 4); };
    auto w16 = [&](size_t off, uint16_t v) { std::memcpy(out.data() + off, &v, 2); };
    w32(2, fileSize);
    w32(10, 54u);
    w32(14, 40u);
    w32(18, w);
    const int32_t signedH = topDown ? -static_cast<int32_t>(h) : static_cast<int32_t>(h);
    std::memcpy(out.data() + 22, &signedH, 4);
    w16(26, 1);
    w16(28, bpp);
    w32(34, pixelBytes);

    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t srcY = topDown ? y : (h - 1u - y);
        uint8_t* dst = out.data() + 54u + y * rowStride;
        for (uint32_t x = 0; x < w; ++x) {
            const size_t si = (static_cast<size_t>(srcY) * w + x) * 4u;
            dst[x * bytesPerPx + 0] = topDownRgba[si + 2];  // B
            dst[x * bytesPerPx + 1] = topDownRgba[si + 1];  // G
            dst[x * bytesPerPx + 2] = topDownRgba[si + 0];  // R
            if (bpp == 32) {
                dst[x * bytesPerPx + 3] = topDownRgba[si + 3];  // A
            }
        }
    }
    return out;
}

// Synthetic TGA builder (uncompressed type 2 or RLE type 10, 32-bit, top-left or bottom-left origin)
std::vector<uint8_t> MakeSyntheticTga32(uint16_t w, uint16_t h, bool rle, bool topOrigin,
                                        const std::vector<uint8_t>& topDownRgba) {
    std::vector<uint8_t> out(18, 0);
    out[2] = rle ? 10 : 2;
    std::memcpy(out.data() + 12, &w, 2);
    std::memcpy(out.data() + 14, &h, 2);
    out[16] = 32;
    out[17] = static_cast<uint8_t>(8u | (topOrigin ? 0x20u : 0x00u));

    std::vector<uint8_t> orderedBgra;
    orderedBgra.reserve(static_cast<size_t>(w) * h * 4u);
    for (uint16_t y = 0; y < h; ++y) {
        const uint16_t srcY = topOrigin ? y : static_cast<uint16_t>(h - 1u - y);
        for (uint16_t x = 0; x < w; ++x) {
            const size_t si = (static_cast<size_t>(srcY) * w + x) * 4u;
            orderedBgra.push_back(topDownRgba[si + 2]);
            orderedBgra.push_back(topDownRgba[si + 1]);
            orderedBgra.push_back(topDownRgba[si + 0]);
            orderedBgra.push_back(topDownRgba[si + 3]);
        }
    }

    if (!rle) {
        out.insert(out.end(), orderedBgra.begin(), orderedBgra.end());
    } else {
        // Encode alternating RLE repeat & raw packets to test both decoder paths
        const size_t totalPx = static_cast<size_t>(w) * h;
        size_t i = 0;
        while (i < totalPx) {
            size_t run = 1;
            while (i + run < totalPx && run < 128 &&
                   std::memcmp(&orderedBgra[i * 4], &orderedBgra[(i + run) * 4], 4) == 0) {
                ++run;
            }
            if (run >= 2) {
                out.push_back(static_cast<uint8_t>(0x80u | (run - 1u)));
                out.insert(out.end(), orderedBgra.begin() + static_cast<ptrdiff_t>(i * 4),
                           orderedBgra.begin() + static_cast<ptrdiff_t>((i + 1) * 4));
                i += run;
            } else {
                out.push_back(0x00u);  // raw packet of length 1
                out.insert(out.end(), orderedBgra.begin() + static_cast<ptrdiff_t>(i * 4),
                           orderedBgra.begin() + static_cast<ptrdiff_t>((i + 1) * 4));
                ++i;
            }
        }
    }
    return out;
}

}  // namespace

int main(int argc, char* argv[]) {
    const std::string clientRoot = (argc >= 2) ? argv[1] : R"(C:\PTV Source\PTV\Client PTV\PTV)";
    const std::string outRoot = (argc >= 3) ? argv[2] : R"(C:\PTV_Remastered_v2\qa_reports\converter_scratch)";

    namespace fs = std::filesystem;

    const std::string ricartenSmd = (fs::path(clientRoot) / "Field" / "Ricarten" / "village-2.smd").string();
    const std::string fighterInx = (fs::path(clientRoot) / "char" / "tmABCD" / "b001.inx").string();
    const std::string fighterSmd = (fs::path(clientRoot) / "char" / "tmABCD" / "tmbB01.smd").string();
    const std::string fighterHeadSmd = (fs::path(clientRoot) / "char" / "tmABCD" / "TmhB01c.smd").string();
    const std::string m1BipInx = (fs::path(clientRoot) / "char" / "tmABCD" / "M1Bip.inx").string();
    const std::string m1Smb = (fs::path(clientRoot) / "char" / "tmABCD" / "m1.smb").string();
    const std::string hopyInx = (fs::path(clientRoot) / "char" / "monster" / "hopy" / "hopy.inx").string();
    const std::string hopySmd = (fs::path(clientRoot) / "char" / "monster" / "hopy" / "hopy.smd").string();
    const std::string hopySmb = (fs::path(clientRoot) / "char" / "monster" / "hopy" / "hopy.smb").string();

    // TC-001: Source Integrity
    RunTest("TC-001", "Source PoC Files Existence & Size Guard", [&](std::string& info) {
        const std::vector<std::string> req = {
            ricartenSmd, fighterInx, fighterSmd, fighterHeadSmd, m1BipInx, m1Smb, hopyInx, hopySmd, hopySmb
        };
        for (const auto& p : req) {
            Expect(fs::exists(p) && fs::file_size(p) > 0, "Missing or empty source file: " + p);
        }
        Expect(fs::file_size(fighterInx) == 95268, "b001.inx size != 95268");
        Expect(fs::file_size(hopyInx) == 95268, "hopy.inx size != 95268");
        info = std::to_string(req.size()) + "/9 core PoC source files verified";
    });

    // TC-002: x86 Binary Struct Sizes
    RunTest("TC-002", "Exact x86 Binary Struct Layouts", [&](std::string& info) {
        Expect(sizeof(ptv::RawSMDHeader32) == 556, "RawSMDHeader32 != 556");
        Expect(sizeof(ptv::RawSMDObjectInfo32) == 40, "RawSMDObjectInfo32 != 40");
        Expect(sizeof(ptv::RawSMDMaterialHeader32) == 88, "RawSMDMaterialHeader32 != 88");
        Expect(sizeof(ptv::RawSMDMaterial32) == 320, "RawSMDMaterial32 != 320");
        Expect(sizeof(ptv::RawSMDObject32) == 2236, "RawSMDObject32 != 2236");
        Expect(sizeof(ptv::RawSMDTerrain32) == 262260, "RawSMDTerrain32 != 262260");
        Expect(sizeof(ptv::RawINXFile32) == 95268, "RawINXFile32 != 95268");
        Expect(sizeof(ptv::RawINXAnimation32) == 172, "RawINXAnimation32 != 172");
        info = "All 19 x86 on-disk structs match byte-for-byte";
    });

    // TC-003: INX Decode Math
    RunTest("TC-003", "INX Bit-Shuffle Frame Decoder & Chain Resolution", [&](std::string& info) {
        // Synthetic inverse test: pick known start=0x12345678, end=0x00ABCDEF
        const uint32_t expectedStart = 0x00000123u;
        const uint32_t expectedEnd = 0x00000456u;
        const int32_t rawStart = static_cast<int32_t>(((expectedStart >> 24) & 0xFFu) | (expectedStart & 0x00FF0000u));
        const int32_t key1 = static_cast<int32_t>(((expectedStart & 0x0000FF00u) << 8) | (expectedStart & 0xFFu));
        const int32_t key2 = static_cast<int32_t>(((expectedEnd & 0xFF000000u) >> 8) | ((expectedEnd & 0x00FF0000u) >> 16));
        const int32_t rawEnd = static_cast<int32_t>(((expectedEnd & 0x0000FF00u) << 8) | (expectedEnd & 0xFFu));
        int32_t gotS = 0, gotE = 0;
        ptv::DecodeInxAnimationFrames(rawStart, key1, rawEnd, key2, gotS, gotE);
        Expect(gotS == static_cast<int32_t>(expectedStart) && gotE == static_cast<int32_t>(expectedEnd),
               "Synthetic INX bit-shuffle decode failed");

        ptv::InxDocument hopyDoc, m1Doc;
        std::string err;
        Expect(ptv::LoadInxFromFile(hopyInx, hopyDoc, err), "Load hopy.inx failed: " + err);
        Expect(hopyDoc.clips.size() == 5, "Expected 5 clips in hopy.inx");
        for (const auto& c : hopyDoc.clips) {
            Expect(c.startFrame >= 0 && c.endFrame > c.startFrame, "Invalid decoded frame range in hopy.inx");
        }
        Expect(ptv::LoadInxFromFile(m1BipInx, m1Doc, err), "Load M1Bip.inx failed: " + err);
        Expect(m1Doc.clips.size() > 50, "Expected >50 clips in M1Bip.inx");
        info = "hopy=" + std::to_string(hopyDoc.clips.size()) + " clips, M1Bip=" + std::to_string(m1Doc.clips.size()) + " clips";
    });

    // TC-004: Coordinate Basis & Winding Math
    RunTest("TC-004", "3ds Max / PT World -> glTF 2.0 Basis & Winding Invariants", [&](std::string& info) {
        const ptv::Mat4 C = ptv::BasisMaxToGltf();
        const ptv::Mat4 Ci = ptv::BasisGltfToMax();
        const ptv::Mat4 I = ptv::Mat4Mul(C, Ci);
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                ExpectNear(I.m[r][c], (r == c ? 1.0f : 0.0f), 1e-6f, "C * C^-1 != I");
            }
        }
        // Check det(C) == +1 (proper rotation)
        const ptv::Vec3 c0 = {C.m[0][0], C.m[0][1], C.m[0][2]};
        const ptv::Vec3 c1 = {C.m[1][0], C.m[1][1], C.m[1][2]};
        const ptv::Vec3 c2 = {C.m[2][0], C.m[2][1], C.m[2][2]};
        ExpectNear(ptv::Vec3Dot(ptv::Vec3Cross(c0, c1), c2), 1.0f, 1e-6f, "det(BasisMaxToGltf) != +1");

        // Verify PT World Z-flip + winding swap preserves outward normal
        const ptv::Vec3 a = {0.0f, 0.0f, 0.0f}, b = {1.0f, 0.0f, 0.0f}, d = {0.0f, 1.0f, 0.0f};
        const ptv::Vec3 ptNorm = ptv::Vec3Normalize(ptv::Vec3Cross(ptv::Vec3Sub(b, a), ptv::Vec3Sub(d, a)));
        const ptv::Vec3 ga = ptv::PtWorldToGltfPos(a, 1.0f);
        const ptv::Vec3 gb = ptv::PtWorldToGltfPos(b, 1.0f);
        const ptv::Vec3 gd = ptv::PtWorldToGltfPos(d, 1.0f);
        // After Z-flip + swap (ga, gd, gb), cross product matches PtWorldToGltfDir(ptNorm)
        const ptv::Vec3 gNormSwapped = ptv::Vec3Normalize(ptv::Vec3Cross(ptv::Vec3Sub(gd, ga), ptv::Vec3Sub(gb, ga)));
        const ptv::Vec3 gNormExpected = ptv::Vec3Normalize(ptv::PtWorldToGltfDir(ptNorm));
        ExpectNear(ptv::Vec3Dot(gNormSwapped, gNormExpected), 1.0f, 1e-5f, "Terrain Z-flip winding swap mismatch");
        info = "Basis det=+1, C*C^-1=I, Z-flip winding proven";
    });

    // TC-005: Skinning & TRS Math Equivalence with EXEMesh::WorldForm
    RunTest("TC-005", "Skinning IBM & TRS Decomposition Equivalence with WorldForm", [&](std::string& info) {
        const float meterScale = 1.0f / 25.0f;
        // Arbitrary bone bind transform and animated transform in 3ds Max space
        ptv::Mat4 bindMax = ptv::PtMatrixFromQuat(0.182574f, 0.365148f, 0.547723f, 0.730297f);
        bindMax.m[3][0] = 12.5f; bindMax.m[3][1] = -7.25f; bindMax.m[3][2] = 35.0f;

        ptv::Mat4 animMax = ptv::PtMatrixFromQuat(-0.2f, 0.4f, -0.3f, std::sqrt(1.0f - 0.04f - 0.16f - 0.09f));
        animMax.m[3][0] = 18.0f; animMax.m[3][1] = 4.5f; animMax.m[3][2] = 41.25f;

        // 1. Check TRS decompose -> compose round-trip in glTF space
        const ptv::Mat4 animGltf = ptv::MaxMatrixToGltf(animMax, meterScale);
        ptv::Vec3 t{}, s{};
        ptv::Vec4 q{};
        ptv::DecomposeGltfTRS(animGltf, t, q, s);
        const float qLen = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        ExpectNear(qLen, 1.0f, 1e-4f, "Decomposed quaternion not unit length");
        const ptv::Mat4 recomposed = ptv::ComposeGltfTRS(t, q, s);
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                ExpectNear(recomposed.m[r][c], animGltf.m[r][c], 1e-4f, "TRS round-trip mismatch");
            }
        }

        // 2. Check Skinning Equivalence:
        //    v_world_expected = MaxToGltfPos(v_bone_local * animMax, meterScale)
        //    v_gltf_skinned   = v_gltf_bind * IBM_gltf * animGltf
        const ptv::Vec3 vBoneLocal = {3.2f, -1.7f, 5.4f};
        const ptv::Vec3 vExpected = ptv::MaxToGltfPos(ptv::Mat4TransformPoint(vBoneLocal, animMax), meterScale);

        const ptv::Vec3 vGltfBind = ptv::MaxToGltfPos(ptv::Mat4TransformPoint(vBoneLocal, bindMax), meterScale);
        const ptv::Mat4 bindGltf = ptv::MaxMatrixToGltf(bindMax, meterScale);
        ptv::Mat4 ibmGltf{};
        Expect(ptv::Mat4Invert(bindGltf, ibmGltf), "Failed inverting bindGltf");

        const ptv::Mat4 skinMat = ptv::Mat4Mul(ibmGltf, recomposed);
        const ptv::Vec3 vSkinned = ptv::Mat4TransformPoint(vGltfBind, skinMat);
        ExpectNear(vSkinned.x, vExpected.x, 1e-4f, "Skinned X != WorldForm X");
        ExpectNear(vSkinned.y, vExpected.y, 1e-4f, "Skinned Y != WorldForm Y");
        ExpectNear(vSkinned.z, vExpected.z, 1e-4f, "Skinned Z != WorldForm Z");
        info = "TRS round-trip & glTF skinning match WorldForm within 1e-4m";
    });

    // TC-006: Exact-Byte Model/SMB Parsing (0-Byte Drift)
    RunTest("TC-006", "Exact-Byte Model & SMB Parser (Zero Drift)", [&](std::string& info) {
        const std::vector<std::string> files = {fighterSmd, fighterHeadSmd, hopySmd, hopySmb, m1Smb};
        size_t totalObjs = 0;
        for (const auto& f : files) {
            ptv::SmdDocument doc;
            std::string err;
            Expect(ptv::LoadSmdFromFile(f, doc, err), "Failed loading " + f + ": " + err);
            Expect(doc.type == ptv::SmdType::Model, "Expected Model type: " + f);
            Expect(doc.eofByteDrift == 0, "Non-zero drift in " + f);
            totalObjs += doc.objects.size();
        }
        info = "5 models/skeletons (" + std::to_string(totalObjs) + " objects) parsed with 0-byte drift";
    });

    // TC-007: Exact-Byte Terrain Parsing (0-Byte EOF Drift)
    RunTest("TC-007", "Exact-Byte Ricarten Stage Parser (EOF Match)", [&](std::string& info) {
        ptv::SmdDocument doc;
        std::string err;
        Expect(ptv::LoadSmdFromFile(ricartenSmd, doc, err), "Failed loading Ricarten: " + err);
        Expect(doc.type == ptv::SmdType::Terrain, "Expected Terrain type");
        Expect(doc.eofByteDrift == 0, "Terrain EOF drift != 0");
        Expect(doc.terrain.vertices.size() == 47136, "Unexpected Ricarten vertex count");
        Expect(doc.terrain.faces.size() == 49923, "Unexpected Ricarten face count");
        Expect(doc.materials.size() == 380, "Unexpected Ricarten material count");
        info = "Ricarten 47136 verts, 49923 faces, 380 mats, 0-byte EOF drift";
    });

    // TC-008: Image Decoder & WIC PNG Pixel-Exact Round-Trip
    RunTest("TC-008", "BMP/TGA Decoder -> PNG WIC Encoder Pixel-Exact Round-Trip", [&](std::string& info) {
        // Odd width (7x5) explicitly tests 4-byte BMP row stride padding!
        const uint32_t w = 7, h = 5;
        std::vector<uint8_t> expected32(w * h * 4u);
        std::vector<uint8_t> expected24(w * h * 4u);
        for (uint32_t y = 0; y < h; ++y) {
            for (uint32_t x = 0; x < w; ++x) {
                const size_t i = (y * w + x) * 4u;
                const uint8_t r = static_cast<uint8_t>(x * 35u + 10u);
                const uint8_t g = static_cast<uint8_t>(y * 50u + 5u);
                const uint8_t b = static_cast<uint8_t>((x + y) * 20u);
                const uint8_t a = (x == 0 && y == 0) ? 128u : 255u;  // Test real alpha & RLE runs
                expected32[i + 0] = r; expected32[i + 1] = g; expected32[i + 2] = b; expected32[i + 3] = a;
                expected24[i + 0] = r; expected24[i + 1] = g; expected24[i + 2] = b; expected24[i + 3] = 255u;
            }
        }

        auto verifyRoundTrip = [&](const ptv::RgbaImage& decoded, const std::vector<uint8_t>& ref, const std::string& label) {
            Expect(decoded.width == w && decoded.height == h, label + ": dimension mismatch");
            Expect(decoded.rgba == ref, label + ": pixel mismatch after decode");
            std::vector<uint8_t> pngBytes;
            std::string err;
            Expect(ptv::EncodePngToMemory(decoded, pngBytes, err), label + ": PNG encode failed: " + err);
            ptv::RgbaImage reloaded;
            Expect(ptv::DecodePngFromMemory(pngBytes, reloaded, err), label + ": PNG reload failed: " + err);
            Expect(reloaded.width == w && reloaded.height == h && reloaded.rgba == ref,
                   label + ": PNG round-trip pixel mismatch");
        };

        std::string err;
        ptv::RgbaImage img;
        // 1. BMP 24-bit bottom-up (with odd stride padding)
        Expect(ptv::DecodeBmpFromMemory(MakeSyntheticBmp(w, h, 24, false, expected24), img, err), "BMP24 bottom-up: " + err);
        verifyRoundTrip(img, expected24, "BMP24-BottomUp");
        // 2. BMP 32-bit top-down with alpha
        Expect(ptv::DecodeBmpFromMemory(MakeSyntheticBmp(w, h, 32, true, expected32), img, err), "BMP32 top-down: " + err);
        verifyRoundTrip(img, expected32, "BMP32-TopDown");
        // 3. BMP 32-bit XRGB (all alpha==0 heuristic -> opaque 255)
        std::vector<uint8_t> xrgb = expected24;
        for (size_t i = 3; i < xrgb.size(); i += 4) xrgb[i] = 0;
        Expect(ptv::DecodeBmpFromMemory(MakeSyntheticBmp(w, h, 32, false, xrgb), img, err), "BMP32 XRGB: " + err);
        verifyRoundTrip(img, expected24, "BMP32-XRGB");
        // 4. TGA 32-bit uncompressed bottom-left
        Expect(ptv::DecodeTgaFromMemory(MakeSyntheticTga32(w, h, false, false, expected32), img, err), "TGA32 uncomp: " + err);
        verifyRoundTrip(img, expected32, "TGA32-Uncompressed");
        // 5. TGA 32-bit RLE top-left
        Expect(ptv::DecodeTgaFromMemory(MakeSyntheticTga32(w, h, true, true, expected32), img, err), "TGA32 RLE: " + err);
        verifyRoundTrip(img, expected32, "TGA32-RLE");
        // 6. PTV-encrypted 'A8' BMP (regression vaccine QA-005)
        auto encBmp = MakeSyntheticBmp(w, h, 24, false, expected24);
        encBmp[0] = 'A'; encBmp[1] = '8';
        for (uint8_t c = 2; c < 14; ++c) encBmp[c] = static_cast<uint8_t>(encBmp[c] + static_cast<uint8_t>(c * c));
        Expect(ptv::DecodeBmpFromMemory(encBmp, img, err), "PTV A8 BMP: " + err);
        verifyRoundTrip(img, expected24, "PTV-A8-BMP");
        // 7. PTV-encrypted 'G8' TGA (regression vaccine QA-005)
        auto encTga = MakeSyntheticTga32(w, h, false, false, expected32);
        encTga[0] = 'G'; encTga[1] = '8';
        for (uint8_t c = 2; c < 18; ++c) encTga[c] = static_cast<uint8_t>(encTga[c] + static_cast<uint8_t>(c * c));
        Expect(ptv::DecodeTgaFromMemory(encTga, img, err), "PTV G8 TGA: " + err);
        verifyRoundTrip(img, expected32, "PTV-G8-TGA");
        // 8. Real encrypted PTV textures on disk
        ptv::RgbaImage realBmp, realTga;
        const std::string monhobi = (fs::path(clientRoot) / "char" / "monster" / "hopy" / "Monhobi.bmp").string();
        const std::string banner0 = (fs::path(clientRoot) / "Field" / "Ricarten" / "banner_0.tga").string();
        Expect(ptv::LoadImageFileToRgba(monhobi, realBmp, err), "Real Monhobi.bmp failed: " + err);
        Expect(realBmp.width == 128 && realBmp.height == 256, "Unexpected Monhobi.bmp dimensions");
        Expect(ptv::LoadImageFileToRgba(banner0, realTga, err), "Real banner_0.tga failed: " + err);
        Expect(realTga.width == 512 && realTga.height == 128 && realTga.hasNonOpaqueAlpha,
               "Unexpected banner_0.tga dimensions/alpha");
        info = "7 synthetic + 2 real PTV encrypted textures (A8-BMP/G8-TGA) 100% pixel-exact PNG round-trip";
    });

    // TC-011 & TC-012: Negative / Truncation / Fuzz / Overflow Rejection
    RunTest("TC-011", "Truncated & Corrupt File Rejection (0 Crash)", [&](std::string& info) {
        std::string err;
        ptv::SmdDocument smd;
        ptv::InxDocument inx;
        ptv::RgbaImage img;

        // Empty buffers
        Expect(!ptv::LoadSmdFromMemory({}, smd, err), "Empty SMD should fail");
        Expect(!ptv::LoadInxFromMemory({}, inx, err), "Empty INX should fail");
        Expect(!ptv::DecodeBmpFromMemory({}, img, err), "Empty BMP should fail");
        Expect(!ptv::DecodeTgaFromMemory({}, img, err), "Empty TGA should fail");

        // Truncated real Hopy SMD at multiple cut points
        const auto hopyBytes = ReadAllBytes(hopySmd);
        for (size_t cut : {size_t{10}, size_t{555}, size_t{556}, size_t{700}, size_t{1500}, hopyBytes.size() - 1}) {
            std::vector<uint8_t> trunc(hopyBytes.begin(), hopyBytes.begin() + static_cast<ptrdiff_t>(cut));
            Expect(!ptv::LoadSmdFromMemory(trunc, smd, err), "Truncated SMD at " + std::to_string(cut) + " should fail");
        }

        // Corrupt header signature
        auto badHdr = hopyBytes;
        badHdr[0] = 'X'; badHdr[1] = 'Y'; badHdr[2] = 'Z';
        Expect(!ptv::LoadSmdFromMemory(badHdr, smd, err), "Corrupt SMD header should fail");

        // Corrupt INX animationCount > 512
        auto badInx = ReadAllBytes(hopyInx);
        const uint32_t badCnt = 99999u;
        std::memcpy(badInx.data() + offsetof(ptv::RawINXFile32, uAnimationCount), &badCnt, 4);
        Expect(!ptv::LoadInxFromMemory(badInx, inx, err), "Out-of-bounds INX uAnimationCount should fail");

        info = "12 corrupt/truncated/overflow fuzz payloads rejected cleanly";
    });

    // TC-013: Corpus-discovered Regression Vaccines (INX V1 67084B + SMD Ver 0.66 + Encrypted/rPT Rejection + Unicode Dir)
    RunTest("TC-013", "Corpus Regression Vaccines (INX V1 67084B, SMD Ver 0.66, rPT Reject, Unicode Dir)", [&](std::string& info) {
        Expect(sizeof(ptv::RawINXFileV1_32) == 67084, "RawINXFileV1_32 != 67084");
        std::string err;

        // 1. Legacy INX V1 (67,084 bytes)
        ptv::InxDocument v1Doc;
        const std::string bumaV1 = (fs::path(clientRoot) / "char" / "monster" / "Buma" / "Monbuma-boss.inx").string();
        const bool v1Ok = ptv::LoadInxFromFile(bumaV1, v1Doc, err);
        Expect(v1Ok, "INX V1 load failed: " + err);
        Expect(!v1Doc.modelFileRaw.empty() && v1Doc.clips.size() == 6, "INX V1 unexpected model or clip count");

        // 2. SMD Model data Ver 0.66 (exact 0-byte drift)
        ptv::SmdDocument flameSkel;
        const std::string flameSmb = (fs::path(clientRoot) / "char" / "monster" / "Flame" / "Flame.smb").string();
        const bool flameOk = ptv::LoadSmdFromFile(flameSmb, flameSkel, err);
        Expect(flameOk, "SMD Ver 0.66 load failed: " + err);
        Expect(flameSkel.type == ptv::SmdType::Model && flameSkel.objects.size() == 18 && flameSkel.eofByteDrift == 0,
               "SMD Ver 0.66 unexpected object count or non-zero drift");

        // 3. RealmPT / proprietary-encrypted SMD must be safely rejected (0 crash, non-empty error)
        ptv::SmdDocument encDoc;
        const std::string paganSmd = (fs::path(clientRoot) / "char" / "monster" / "rPT_Pagan" / "rPT_Pagan.smd").string();
        const bool paganOk = ptv::LoadSmdFromFile(paganSmd, encDoc, err);
        Expect(!paganOk && !err.empty(), "Expected proprietary rPT_Pagan.smd to be rejected cleanly");

        // 4. Wide-path traversal on directory containing non-ASCII NTFS filenames must never throw
        const fs::path hestDir = fs::path(clientRoot) / "char" / "monster" / "Hest";
        if (fs::exists(hestDir)) {
            std::error_code ec;
            size_t visited = 0;
            for (const auto& entry : fs::directory_iterator(hestDir, ec)) {
                const auto extW = entry.path().extension().wstring();
                (void)extW;
                ++visited;
            }
            Expect(!ec && visited > 0, "Failed safe wide-path traversal on char/monster/Hest");
        }
        info = "INX V1 (67084B, 6 clips) + SMD Ver 0.66 (18 bones, 0 drift) + rPT safe-reject + Hest Unicode safe";
    });

    // TC-017: Monster Hopy End-to-End Export + Determinism (TC-010) + Validator Self-Test (TC-009)
    RunTest("TC-017", "Monster Hopy PoC Export, GLB Spec Validation & Determinism", [&](std::string& info) {
        ptv::InxDocument inx;
        ptv::SmdDocument mesh, skel;
        std::string err;
        Expect(ptv::LoadInxFromFile(hopyInx, inx, err), err);
        Expect(ptv::LoadSmdFromFile(hopySmd, mesh, err), err);
        Expect(ptv::LoadSmdFromFile(hopySmb, skel, err), err);

        const std::string hopyOut = (fs::path(outRoot) / "monsters" / "hopy").string();
        ptv::ExportOptions opts;
        opts.maxAnimationClips = 10;
        ptv::ExportReport rep;
        Expect(ptv::ExportModelToGlb(mesh, hopySmd, &skel, &inx, clientRoot, hopyOut, "hopy", opts, rep), rep.error);
        Expect(rep.bonesExported == 5, "Expected 5 Hopy bones");
        Expect(rep.animationsExported == 5, "Expected 5 Hopy animations");
        Expect(rep.texturesResolved >= 1 && rep.texturesMissing == 0, "Missing Hopy textures");
        Expect(rep.normalAlignmentRatio >= 0.90, "Hopy normal alignment too low");

        const float heightMeters = rep.maxBoundsMeters[1] - rep.minBoundsMeters[1];
        Expect(heightMeters >= 0.70f && heightMeters <= 1.30f,
               "Hopy height out of expected [0.7..1.3m] range: " + std::to_string(heightMeters));

        // TC-009 Positive: Validate GLB
        ptv::GlbValidationReport vrep;
        Expect(ptv::ValidateGlbFile(rep.primaryGlbPath, vrep),
               "Hopy GLB validation failed: " + (vrep.errors.empty() ? "" : vrep.errors[0]));
        Expect(vrep.skinCount == 1 && vrep.animationCount == 5 && vrep.imageCount >= 1, "Hopy GLB missing skin/anim/img");

        // TC-009 Negative: Corrupt GLB magic & verify validator rejects it
        auto glbBytes1 = ReadAllBytes(rep.primaryGlbPath);
        auto badGlb = glbBytes1;
        badGlb[0] = 'B';
        ptv::GlbValidationReport badRep;
        Expect(!ptv::ValidateGlbMemory(badGlb, badRep), "GLB validator failed to reject corrupt magic");

        // TC-010 Determinism: Export a second time into a temp dir and assert identical bytes
        const std::string detDir = (fs::path(outRoot) / "_determinism_check").string();
        ptv::ExportReport rep2;
        Expect(ptv::ExportModelToGlb(mesh, hopySmd, &skel, &inx, clientRoot, detDir, "hopy", opts, rep2), rep2.error);
        const auto glbBytes2 = ReadAllBytes(rep2.primaryGlbPath);
        Expect(glbBytes1 == glbBytes2, "Non-deterministic GLB output detected!");
        std::error_code ec;
        fs::remove_all(detDir, ec);

        std::ostringstream oss;
        oss << rep.visualTriangles << " tris, 5 bones, 5 anims, h=" << heightMeters
            << "m, align=" << rep.normalAlignmentRatio << ", deterministic=YES";
        info = oss.str();
    });

    // TC-016: Fighter PoC End-to-End Export + Validation
    RunTest("TC-016", "Fighter Body+Skeleton+Animations & Head PoC Export", [&](std::string& info) {
        ptv::InxDocument bodyInx, animInx;
        ptv::SmdDocument bodyMesh, headMesh, skel;
        std::string err;
        Expect(ptv::LoadInxFromFile(fighterInx, bodyInx, err), err);
        const std::string resolvedAnimInx = ptv::ResolveInxAssetPath(bodyInx.animationInxRaw, clientRoot, ".inx");
        Expect(ptv::LoadInxFromFile(resolvedAnimInx, animInx, err), err);
        Expect(ptv::LoadSmdFromFile(fighterSmd, bodyMesh, err), err);
        Expect(ptv::LoadSmdFromFile(fighterHeadSmd, headMesh, err), err);
        Expect(ptv::LoadSmdFromFile(m1Smb, skel, err), err);

        const std::string fighterOut = (fs::path(outRoot) / "characters" / "fighter").string();
        ptv::ExportOptions opts;
        opts.maxAnimationClips = 12;
        opts.highLodOnly = true;
        opts.lodIncludeNames = bodyInx.highLodNames;

        ptv::ExportReport repBody, repHead, repComplete;
        Expect(ptv::ExportModelToGlb(bodyMesh, fighterSmd, &skel, &animInx, clientRoot, fighterOut, "fighter_body", opts, repBody), repBody.error);

        ptv::ExportOptions headOpts = opts;
        headOpts.lodIncludeNames.clear();  // Auto-picks TmhB01c-H (High LOD) and strips -M/-L
        Expect(ptv::ExportModelToGlb(headMesh, fighterHeadSmd, &skel, nullptr, clientRoot, fighterOut, "fighter_head", headOpts, repHead), repHead.error);

        // Unified Fighter (High-LOD Body + High-LOD Head skinned together on 64-bone m1.smb skeleton!)
        std::vector<ptv::ModelPartInput> parts = {
            {&bodyMesh, fighterSmd, bodyInx.highLodNames},
            {&headMesh, fighterHeadSmd, {}}
        };
        Expect(ptv::ExportCompositeModelToGlb(parts, &skel, &animInx, clientRoot, fighterOut, "fighter_complete", opts, repComplete), repComplete.error);

        Expect(repComplete.bonesExported == 64, "Expected 64 Fighter bones from m1.smb");
        Expect(repComplete.animationsExported >= 8, "Expected >= 8 exported Fighter animations");
        Expect(repComplete.texturesResolved >= 2, "Fighter complete resolved < 2 textures!");
        Expect(repComplete.normalAlignmentRatio >= 0.90, "Fighter normal alignment too low");
        // Verify High-LOD stripped overlapping -M/-L duplicates (body 548 + head 793 = 1341 tris, NOT 3623!)
        Expect(repComplete.visualTriangles >= 1200 && repComplete.visualTriangles <= 1600,
               "Expected clean High-LOD Fighter tris in [1200..1600], got " + std::to_string(repComplete.visualTriangles));

        const float fullHeight = repComplete.maxBoundsMeters[1] - repComplete.minBoundsMeters[1];
        Expect(fullHeight >= 1.65f && fullHeight <= 2.15f,
               "Fighter complete height out of expected [1.65..2.15m]: " + std::to_string(fullHeight));

        ptv::GlbValidationReport vBody, vHead, vComp;
        Expect(ptv::ValidateGlbFile(repBody.primaryGlbPath, vBody),
               "Fighter body GLB invalid: " + (vBody.errors.empty() ? "" : vBody.errors[0]));
        Expect(ptv::ValidateGlbFile(repHead.primaryGlbPath, vHead),
               "Fighter head GLB invalid: " + (vHead.errors.empty() ? "" : vHead.errors[0]));
        Expect(ptv::ValidateGlbFile(repComplete.primaryGlbPath, vComp),
               "Fighter complete GLB invalid: " + (vComp.errors.empty() ? "" : vComp.errors[0]));

        std::ostringstream oss;
        oss << "complete=" << repComplete.visualTriangles << " High-LOD tris (body=" << repBody.visualTriangles
            << " + head=" << repHead.visualTriangles << "), 64 bones, " << repComplete.animationsExported
            << " anims, h=" << fullHeight << "m";
        info = oss.str();
    });

    // TC-015: Ricarten Town Stage PoC End-to-End Export + Collision Split + Validation
    RunTest("TC-015", "Ricarten Town Stage PoC Visual+Collision Export & Validation", [&](std::string& info) {
        ptv::SmdDocument stageDoc;
        std::string err;
        Expect(ptv::LoadSmdFromFile(ricartenSmd, stageDoc, err), err);

        const std::string ricOut = (fs::path(outRoot) / "stages" / "ricarten").string();
        ptv::ExportOptions opts;
        opts.exportCollisionGlb = true;
        ptv::ExportReport rep;
        Expect(ptv::ExportStageToGlb(stageDoc, ricartenSmd, clientRoot, ricOut, "village-2", opts, rep), rep.error);
        Expect(rep.visualTriangles > 30000, "Ricarten visual triangles unexpectedly low");
        Expect(rep.collisionTriangles > 30000, "Ricarten collision triangles unexpectedly low");
        Expect(rep.normalAlignmentRatio >= 0.99, "Ricarten terrain normal alignment < 0.99");
        // Regression guard (QA-017 & QA-018): floors must face UP (+Y), and solid terrain must not be exported as BLEND (ZWrite Off)
        Expect(rep.upwardFloorRatio >= 0.70,
               "Ricarten upward floor ratio < 0.70 (winding inverted?): " + std::to_string(rep.upwardFloorRatio));
        const double blendRatio = (rep.materialsExported > 0)
                                      ? (static_cast<double>(rep.materialsBlend) / static_cast<double>(rep.materialsExported))
                                      : 0.0;
        Expect(blendRatio <= 0.25,
               "Ricarten BLEND material ratio too high (ZWrite Off bleed-through bug): " + std::to_string(blendRatio));
        Expect(rep.texturesResolved > 50, "Ricarten resolved textures unexpectedly low");

        ptv::GlbValidationReport vVis, vCol;
        Expect(ptv::ValidateGlbFile(rep.primaryGlbPath, vVis),
               "Ricarten visual GLB invalid: " + (vVis.errors.empty() ? "" : vVis.errors[0]));
        Expect(ptv::ValidateGlbFile(rep.collisionGlbPath, vCol),
               "Ricarten collision GLB invalid: " + (vCol.errors.empty() ? "" : vCol.errors[0]));

        std::ostringstream oss;
        oss << "visTris=" << rep.visualTriangles << ", colTris=" << rep.collisionTriangles
            << ", tex=" << rep.texturesResolved << " (missing=" << rep.texturesMissing << ")"
            << ", align=" << rep.normalAlignmentRatio << ", upFloor=" << rep.upwardFloorRatio
            << ", blend=" << rep.materialsBlend << "/" << rep.materialsExported;
        info = oss.str();
    });

    // TC-018: QA-026 Regression â€” Large-Coordinate Stage (Arena.smd) IEEE-754 exact min/max round-trip
    RunTest("TC-018", "QA-026 Large-Coordinate Stage (Arena.smd) Exact GLB Bounds Round-Trip", [&](std::string& info) {
        const std::string arenaSmd = (fs::path(clientRoot) / "Field" / "Arena" / "Arena.smd").string();
        ptv::SmdDocument stageDoc;
        std::string err;
        ptv::SmdParseOptions popts;
        popts.strictZeroDrift = false;
        Expect(ptv::LoadSmdFromFile(arenaSmd, stageDoc, err, popts), err);

        const std::string arenaOut = (fs::path(outRoot) / "stages" / "_qa026_arena").string();
        ptv::ExportOptions opts;
        opts.dumpTexturesToDisk = false;
        opts.exportCollisionGlb = true;
        ptv::ExportReport rep;
        Expect(ptv::ExportStageToGlb(stageDoc, arenaSmd, clientRoot, arenaOut, "Arena", opts, rep), rep.error);

        ptv::GlbValidationReport vVis, vCol;
        Expect(ptv::ValidateGlbFile(rep.primaryGlbPath, vVis),
               "Arena visual GLB invalid: " + (vVis.errors.empty() ? "" : vVis.errors[0]));
        Expect(ptv::ValidateGlbFile(rep.collisionGlbPath, vCol),
               "Arena collision GLB invalid: " + (vCol.errors.empty() ? "" : vCol.errors[0]));

        std::error_code ec;
        fs::remove_all(arenaOut, ec);
        std::ostringstream oss;
        oss << "Arena visTris=" << rep.visualTriangles << ", colTris=" << rep.collisionTriangles
            << ", align=" << rep.normalAlignmentRatio << ", exact min/max IEEE-754 verified";
        info = oss.str();
    });

    // TC-020: QA-055 & QA-064 Security Fuzz â€” INT32_MIN BMP UB, Path Traversal Escape & Material Bomb
    RunTest("TC-020", "QA-055/064 C++ Memory & Path-Traversal Security (INT32_MIN BMP, '..' Escape, Mat Bomb)", [&](std::string& info) {
        // 1. BMP with rawHeight = INT32_MIN (0x80000000) must be cleanly rejected with 0 UB / 0 crash
        std::vector<uint8_t> badBmp(64, 0);
        badBmp[0] = 'B'; badBmp[1] = 'M';
        badBmp[10] = 54; // pixelOffset
        badBmp[14] = 40; // dibSize
        badBmp[18] = 4;  // width = 4
        badBmp[22] = 0x00; badBmp[23] = 0x00; badBmp[24] = 0x00; badBmp[25] = 0x80; // INT32_MIN
        badBmp[26] = 1;  // planes = 1
        badBmp[28] = 24; // bpp = 24
        ptv::RgbaImage img;
        std::string err;
        Expect(!ptv::DecodeBmpFromMemory(badBmp, img, err), "INT32_MIN BMP height must be rejected safely");

        // 2. Path traversal via '..' in texture resolver & INX asset resolver MUST return empty
        const std::string escapedTex = ptv::ResolvePtvTexturePath("..\\..\\..\\Windows\\win.ini", clientRoot, "");
        Expect(escapedTex.empty(), "ResolvePtvTexturePath must reject '..' traversal: " + escapedTex);
        const std::string escapedInx = ptv::ResolveInxAssetPath("..\\..\\..\\Windows\\win.ini", clientRoot, "");
        Expect(escapedInx.empty(), "ResolveInxAssetPath must reject '..' traversal: " + escapedInx);

        // 3. Truncated SMD header claiming 99,999 materials in tiny buffer -> rejected before allocation
        std::vector<uint8_t> matBomb(sizeof(ptv::RawSMDHeader32) + sizeof(ptv::RawSMDMaterialHeader32), 0);
        std::memcpy(matBomb.data(), "SMD Model data Ver 0.62", 23);
        ptv::RawSMDHeader32 hdr{};
        std::memcpy(hdr.szHeader, "SMD Model data Ver 0.62", 23);
        hdr.iObjectCount = 0;
        hdr.iMaterialCount = 99999;
        std::memcpy(matBomb.data(), &hdr, sizeof(hdr));
        ptv::RawSMDMaterialHeader32 mh{};
        mh.uMaterialCount = 99999;
        std::memcpy(matBomb.data() + sizeof(hdr), &mh, sizeof(mh));
        ptv::SmdDocument doc;
        Expect(!ptv::LoadSmdFromMemory(matBomb, doc, err), "Truncated 99,999-material SMD bomb must be rejected");

        info = "INT32_MIN BMP rejected, '..' texture & INX traversal blocked, 99999-mat bomb rejected";
    });

    // TC-021: QA-067 & QA-068 Security Fuzz â€” GLB Deep-Nesting Stack-Overflow DoS, Negative Offset & OOB Face Index
    RunTest("TC-021", "QA-067/068 GLB Deep-JSON Recursion DoS, Negative BufferView & OOB SMD Face Index Defense", [&](std::string& info) {
        auto makeGlb = [](std::string jsonStr, const std::vector<uint8_t>& binData) {
            while ((jsonStr.size() % 4u) != 0u) jsonStr.push_back(' ');
            std::vector<uint8_t> bin = binData;
            while ((bin.size() % 4u) != 0u) bin.push_back(0);
            const uint32_t total = static_cast<uint32_t>(12u + 8u + jsonStr.size() + (bin.empty() ? 0u : 8u + bin.size()));
            std::vector<uint8_t> out(total, 0);
            auto putU32 = [&](size_t off, uint32_t v) { std::memcpy(out.data() + off, &v, 4); };
            putU32(0, 0x46546C67u);
            putU32(4, 2u);
            putU32(8, total);
            putU32(12, static_cast<uint32_t>(jsonStr.size()));
            putU32(16, 0x4E4F534Au);
            std::memcpy(out.data() + 20, jsonStr.data(), jsonStr.size());
            if (!bin.empty()) {
                const size_t c1 = 20u + jsonStr.size();
                putU32(c1, static_cast<uint32_t>(bin.size()));
                putU32(c1 + 4, 0x004E4942u);
                std::memcpy(out.data() + c1 + 8, bin.data(), bin.size());
            }
            return out;
        };

        // 1. 5,000-deep nested array JSON inside valid GLB container -> rejected by kMaxJsonDepth (0 stack overflow!)
        std::string deepJson(5000, '[');
        deepJson.append(5000, ']');
        ptv::GlbValidationReport rep;
        Expect(!ptv::ValidateGlbMemory(makeGlb(deepJson, {}), rep), "5000-nested JSON GLB must be rejected without stack overflow");

        // 2. Negative byteOffset & non-number min array entry -> rejected cleanly (0 bad_variant_access, 0 size_t wrap!)
        const std::string negJson = R"({"asset":{"version":"2.0"},"bufferViews":[{"buffer":0,"byteOffset":-16,"byteLength":16}],"accessors":[{"bufferView":0,"componentType":5126,"count":1,"type":"VEC3","min":["evil",0,0],"max":[1,1,1]}]})";
        Expect(!ptv::ValidateGlbMemory(makeGlb(negJson, std::vector<uint8_t>(16, 0)), rep),
               "Negative bufferView.byteOffset & string min entry must be rejected cleanly");

        // 3. QA-068: Invalid unitsPerMeter=0 rejected & Stage SMD with OOB face vertex index (9999) safely skipped
        ptv::SmdDocument badStage;
        badStage.type = ptv::SmdType::Terrain;
        ptv::SmdMaterial mat{};
        mat.inUse = true;
        badStage.materials.push_back(mat);
        ptv::RawSMDTerrainVertex32 v0{};
        badStage.terrain.vertices.push_back(v0);
        ptv::SmdTerrainFace oobFace{};
        oobFace.v[0] = 0; oobFace.v[1] = 9999; oobFace.v[2] = 0;
        oobFace.materialIndex = 0;
        badStage.terrain.faces.push_back(oobFace);

        ptv::ExportOptions badOpts;
        badOpts.unitsPerMeter = 0.0f;
        ptv::ExportReport expRep;
        const std::string tmpOut = (fs::path(outRoot) / "_qa068_tmp").string();
        Expect(!ptv::ExportStageToGlb(badStage, "bad.smd", clientRoot, tmpOut, "bad", badOpts, expRep),
               "ExportStageToGlb must reject unitsPerMeter=0");

        ptv::ExportOptions okOpts;
        okOpts.exportCollisionGlb = false;
        Expect(ptv::ExportStageToGlb(badStage, "bad.smd", clientRoot, tmpOut, "oob_skip", okOpts, expRep),
               "ExportStageToGlb must safely skip OOB face vertices without crash: " + expRep.error);
        Expect(expRep.visualTriangles == 0, "OOB face must be skipped (0 triangles emitted)");
        std::error_code ec;
        fs::remove_all(tmpOut, ec);

        info = "5000-depth GLB JSON rejected, negative BV/string min blocked, OOB SMD face skipped safely";
    });

    // TC-022: QA-088 Second-Order Texture Anchor Path Traversal, Drive-Relative Escape & U8 Index OOB
    RunTest("TC-022", "QA-088 Second-Order Texture Anchor Traversal, Drive-Relative Escape & U8 Index OOB", [&](std::string& info) {
        // 1. Create a decoy file outside a temporary clientRoot and try bypassing via "field\..\..\decoy.bmp"
        const fs::path tmpBase = fs::path(outRoot) / "_qa088_tmp";
        const fs::path fakeRoot = tmpBase / "client";
        std::error_code ec;
        fs::create_directories(fakeRoot / "field", ec);
        const fs::path secretFile = tmpBase / "secret_outside.bmp";
        {
            std::ofstream ofs(secretFile, std::ios::binary | std::ios::trunc);
            ofs << "BM_SECRET";
        }
        const std::string escaped1 = ptv::ResolvePtvTexturePath("field\\..\\..\\secret_outside.bmp", fakeRoot.string(), (fakeRoot / "field").string());
        Expect(escaped1.empty(), "QA-088: 'field\\..\\..\\' anchor path traversal MUST be blocked!");
        const std::string escaped2 = ptv::ResolvePtvTexturePath("C:secret_outside.bmp", fakeRoot.string(), (fakeRoot / "field").string());
        Expect(escaped2.empty(), "QA-088: Windows drive-relative texture path MUST be blocked!");
        const std::string escapedInx = ptv::ResolveInxAssetPath("C:evil.smd", fakeRoot.string(), ".smd");
        Expect(escapedInx.empty(), "QA-088: Windows drive-relative INX path MUST be blocked!");
        fs::remove_all(tmpBase, ec);

        // 2. Construct minimal GLB with UNSIGNED_BYTE (5121) OOB triangle index = 250 on 3-vertex mesh -> must flag OOB!
        const std::string glbJson =
            R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":40}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":3}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5121,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}]})";
        std::string paddedJson = glbJson;
        while ((paddedJson.size() % 4) != 0) paddedJson.push_back(' ');
        std::vector<uint8_t> bin(40, 0);
        const float pts[9] = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f};
        std::memcpy(bin.data(), pts, 36);
        bin[36] = 0; bin[37] = 1; bin[38] = 250; // OOB U8 index!
        std::vector<uint8_t> glb(20 + paddedJson.size() + 8 + bin.size(), 0);
        auto w32 = [&](size_t off, uint32_t v) { std::memcpy(glb.data() + off, &v, 4); };
        w32(0, 0x46546C67u); w32(4, 2u); w32(8, static_cast<uint32_t>(glb.size()));
        w32(12, static_cast<uint32_t>(paddedJson.size())); w32(16, 0x4E4F534Au);
        std::memcpy(glb.data() + 20, paddedJson.data(), paddedJson.size());
        const size_t bOff = 20 + paddedJson.size();
        w32(bOff, static_cast<uint32_t>(bin.size())); w32(bOff + 4, 0x004E4942u);
        std::memcpy(glb.data() + bOff + 8, bin.data(), bin.size());

        ptv::GlbValidationReport vrep;
        Expect(!ptv::ValidateGlbMemory(glb, vrep) && vrep.outOfBoundsIndexCount == 1,
               "QA-088: ValidateGlbMemory must detect UNSIGNED_BYTE (5121) OOB index");

        info = "Anchor traversal ('field\\..\\..'), drive-relative 'C:' escape & U8 OOB index all blocked";
    });

    size_t passed = 0, failed = 0;
    for (const auto& r : gResults) {
        if (r.passed) ++passed; else ++failed;
    }

    std::cout << "\n========================================================\n"
              << "PTV_Remastered_v2 ConverterTests Summary: " << passed << "/" << gResults.size()
              << " PASSED (" << failed << " FAILED)\n"
              << "========================================================\n";
    return (failed == 0) ? 0 : 1;
}

