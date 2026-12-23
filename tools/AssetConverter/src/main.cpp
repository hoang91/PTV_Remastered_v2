#include "GltfExporter.h"
#include "GltfValidator.h"
#include "InxParser.h"
#include "SmdParser.h"

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void PrintUsage() {
    std::cout
        << "PTV_Remastered AssetConverter v1.1 (C++20 x64)\n"
        << "Usage:\n"
        << "  ptv_asset_converter inspect <file.smd|.smb|.inx>\n"
        << "  ptv_asset_converter convert-stage <stage.smd> <client_root> <out_dir> [base_name]\n"
        << "  ptv_asset_converter convert-character <char.inx> <client_root> <out_dir> [base_name] [--max-clips N]\n"
        << "  ptv_asset_converter convert-composite <body.inx> <head.smd> <client_root> <out_dir> <base_name> [--max-clips N]\n"
        << "  ptv_asset_converter convert-model <model.smd> <client_root> <out_dir> [base_name] [--smb <skel.smb>]\n"
        << "  ptv_asset_converter batch-cook-stages <client_root> <out_dir> <report.json>\n"
        << "  ptv_asset_converter validate-glb <file.glb>\n"
        << "  ptv_asset_converter audit-corpus <client_root> <report.json>\n";
}

int CmdInspect(const std::string& path) {
    const std::string ext = ToLower(std::filesystem::path(path).extension().string());
    if (ext == ".inx") {
        ptv::InxDocument doc;
        std::string err;
        if (!ptv::LoadInxFromFile(path, doc, err)) {
            std::cerr << "[FAIL] " << err << "\n";
            return 1;
        }
        std::cout << "[OK] INX: " << path << "\n"
                  << "  ModelRaw   : " << doc.modelFileRaw << "\n"
                  << "  SmbRaw     : " << doc.animationSmbRaw << "\n"
                  << "  AnimInxRaw : " << doc.animationInxRaw << "\n"
                  << "  Clips      : " << doc.clips.size() << " (uAnimationCount=" << doc.animationCount << ")\n";
        for (size_t i = 0; i < std::min<size_t>(doc.clips.size(), 15); ++i) {
            const auto& c = doc.clips[i];
            std::cout << "    [" << c.index << "] " << c.TypeName()
                      << " frames=" << c.startFrame << ".." << c.endFrame
                      << " loop=" << (c.loop ? "1" : "0") << "\n";
        }
        return 0;
    }

    ptv::SmdDocument doc;
    std::string err;
    if (!ptv::LoadSmdFromFile(path, doc, err)) {
        std::cerr << "[FAIL] " << err << "\n";
        return 1;
    }
    std::cout << "[OK] SMD: " << path << " (" << doc.fileSizeBytes << " bytes)\n"
              << "  Type       : " << (doc.type == ptv::SmdType::Terrain ? "Terrain" : "Model") << "\n"
              << "  Header     : " << doc.headerTag << "\n"
              << "  Materials  : " << doc.materials.size() << "\n"
              << "  ByteDrift  : " << doc.eofByteDrift << "\n";
    if (doc.type == ptv::SmdType::Terrain) {
        std::cout << "  Vertices   : " << doc.terrain.vertices.size() << "\n"
                  << "  Faces      : " << doc.terrain.faces.size() << "\n"
                  << "  TexLinks   : " << doc.terrain.textureLinks.size() << "\n"
                  << "  Lights     : " << doc.terrain.lights.size() << "\n"
                  << "  AreaCells  : " << doc.terrain.nonEmptyAreaCells << "\n";
    } else {
        std::cout << "  Objects    : " << doc.objects.size() << "\n";
        for (size_t i = 0; i < std::min<size_t>(doc.objects.size(), 10); ++i) {
            const auto& o = doc.objects[i];
            std::cout << "    [" << i << "] " << o.name << " parent=" << o.parentName
                      << " v=" << o.vertices.size() << " f=" << o.faces.size()
                      << " phys=" << o.physiqueBones.size()
                      << " kr=" << o.keyRotations.size() << " kp=" << o.keyPositions.size()
                      << " drift=" << o.byteDrift << "\n";
        }
    }
    return 0;
}

int CmdValidateGlb(const std::string& path) {
    ptv::GlbValidationReport rep;
    const bool ok = ptv::ValidateGlbFile(path, rep);
    std::cout << (ok ? "[PASS]" : "[FAIL]") << " GLB Validate: " << path << "\n"
              << "  Size=" << rep.totalLength << "B Meshes=" << rep.meshCount
              << " Prims=" << rep.primitiveCount << " Verts=" << rep.totalVertices
              << " Tris=" << rep.totalTriangles << " Mats=" << rep.materialCount
              << " Imgs=" << rep.imageCount << " Skins=" << rep.skinCount
              << " Anims=" << rep.animationCount << "\n";
    if (rep.hasBounds) {
        std::cout << std::fixed << std::setprecision(3)
                  << "  Bounds(m): [" << rep.minPos[0] << "," << rep.minPos[1] << "," << rep.minPos[2]
                  << "] .. [" << rep.maxPos[0] << "," << rep.maxPos[1] << "," << rep.maxPos[2] << "]\n";
    }
    for (const auto& e : rep.errors) {
        std::cerr << "  ERROR: " << e << "\n";
    }
    return ok ? 0 : 1;
}

std::string PathToUtf8Safe(const std::filesystem::path& p) {
    try {
        const auto u8 = p.u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    } catch (...) {
        return "<unrepresentable-path>";
    }
}

std::wstring ToLowerW(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

int CmdAuditCorpus(const std::string& clientRoot, const std::string& reportPath) {
    namespace fs = std::filesystem;
    size_t inxTotal = 0, inxPass = 0, inxFail = 0;
    size_t smdTotal = 0, smdPass = 0, smdFail = 0, smdDriftNonZero = 0;
    size_t smbTotal = 0, smbPass = 0, smbFail = 0;
    size_t skippedNonAscii = 0;
    std::vector<std::string> failures;

    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fs::path(clientRoot), fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        const auto& entry = *it;
        if (!entry.is_regular_file(ec)) continue;
        const std::wstring extW = ToLowerW(entry.path().extension().wstring());
        if (extW != L".inx" && extW != L".smd" && extW != L".smb") {
            continue;
        }
        std::string full;
        try {
            full = entry.path().string();
        } catch (...) {
            ++skippedNonAscii;
            continue;
        }
        if (extW == L".inx") {
            ++inxTotal;
            ptv::InxDocument doc;
            std::string err;
            if (ptv::LoadInxFromFile(full, doc, err)) {
                ++inxPass;
            } else {
                ++inxFail;
                if (failures.size() < 50) failures.push_back("INX " + PathToUtf8Safe(entry.path()) + ": " + err);
            }
        } else {
            if (extW == L".smd") ++smdTotal; else ++smbTotal;
            ptv::SmdDocument doc;
            std::string err;
            ptv::SmdParseOptions opts;
            opts.strictZeroDrift = false;
            if (ptv::LoadSmdFromFile(full, doc, err, opts)) {
                if (extW == L".smd") ++smdPass; else ++smbPass;
                if (doc.eofByteDrift != 0) {
                    ++smdDriftNonZero;
                    if (failures.size() < 50) {
                        failures.push_back("DRIFT(" + std::to_string(doc.eofByteDrift) + ") " + PathToUtf8Safe(entry.path()));
                    }
                }
            } else {
                if (extW == L".smd") ++smdFail; else ++smbFail;
                if (failures.size() < 50) failures.push_back("SMD/SMB " + PathToUtf8Safe(entry.path()) + ": " + err);
            }
        }
    }

    fs::create_directories(fs::path(reportPath).parent_path(), ec);
    std::ofstream rf(reportPath, std::ios::binary | std::ios::trunc);
    if (rf) {
        rf << "{\n"
           << "  \"inxTotal\": " << inxTotal << ", \"inxPass\": " << inxPass << ", \"inxFail\": " << inxFail << ",\n"
           << "  \"smdTotal\": " << smdTotal << ", \"smdPass\": " << smdPass << ", \"smdFail\": " << smdFail << ",\n"
           << "  \"smbTotal\": " << smbTotal << ", \"smbPass\": " << smbPass << ", \"smbFail\": " << smbFail << ",\n"
           << "  \"nonZeroByteDriftCount\": " << smdDriftNonZero << ",\n"
           << "  \"skippedNonAsciiPaths\": " << skippedNonAscii << ",\n"
           << "  \"sampleIssues\": [\n";
        for (size_t i = 0; i < failures.size(); ++i) {
            if (i) rf << ",\n";
            std::string esc;
            for (char c : failures[i]) {
                if (c == '\\') esc += "\\\\";
                else if (c == '"') esc += "\\\"";
                else esc.push_back(c);
            }
            rf << "    \"" << esc << "\"";
        }
        rf << "\n  ]\n}\n";
    }

    std::cout << "[CORPUS AUDIT] INX: " << inxPass << "/" << inxTotal
              << " | SMD: " << smdPass << "/" << smdTotal
              << " | SMB: " << smbPass << "/" << smbTotal
              << " | NonZeroDrift: " << smdDriftNonZero
              << " | SkippedNonAscii: " << skippedNonAscii << "\n";
    return (inxFail == 0 && smdFail == 0 && smbFail == 0) ? 0 : 2;
}

std::string EscapeJsonMain(const std::string& s) {
    std::string esc;
    esc.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\\': esc += "\\\\"; break;
            case '"': esc += "\\\""; break;
            case '\n': esc += "\\n"; break;
            case '\r': esc += "\\r"; break;
            case '\t': esc += "\\t"; break;
            default: esc.push_back(static_cast<char>(c)); break;
        }
    }
    return esc;
}

int CmdBatchCookStages(const std::string& clientRoot, const std::string& outRoot, const std::string& reportPath) {
    namespace fs = std::filesystem;
    const fs::path fieldRoot = fs::path(clientRoot) / "Field";
    if (!fs::exists(fieldRoot)) {
        std::cerr << "[FAIL] Field directory not found: " << fieldRoot.string() << "\n";
        return 1;
    }

    std::vector<fs::path> stageFiles;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fieldRoot, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        const auto& entry = *it;
        if (!entry.is_regular_file(ec)) continue;
        if (ToLowerW(entry.path().extension().wstring()) != L".smd") continue;

        std::ifstream ifs(entry.path(), std::ios::binary);
        if (!ifs) continue;
        char hdr[24] = {};
        ifs.read(hdr, sizeof(hdr));
        if (ifs.gcount() >= 14 && std::string(hdr, 14) == "SMD Stage data") {
            stageFiles.push_back(entry.path());
        }
    }

    std::sort(stageFiles.begin(), stageFiles.end());

    struct StageAuditEntry {
        std::string relPath;
        std::string baseName;
        bool exported = false;
        bool visualValid = false;
        bool collisionValid = false;
        size_t visualTris = 0;
        size_t collisionTris = 0;
        size_t materials = 0;
        size_t blendMaterials = 0;
        double blendRatio = 0.0;
        double normalAlign = 0.0;
        double upwardFloor = 0.0;
        size_t texResolved = 0;
        size_t texMissing = 0;
        float minB[3] = {0.0f, 0.0f, 0.0f};
        float maxB[3] = {0.0f, 0.0f, 0.0f};
        std::string error;
    };

    std::vector<StageAuditEntry> entries;
    entries.reserve(stageFiles.size());
    size_t passCount = 0;
    size_t failCount = 0;
    size_t qa017Warnings = 0;
    size_t qa018Warnings = 0;

    for (const auto& sf : stageFiles) {
        StageAuditEntry item;
        const fs::path rel = fs::relative(sf, fieldRoot, ec);
        item.relPath = PathToUtf8Safe(rel);
        item.baseName = sf.stem().string();
        const std::string subFolder = rel.parent_path().empty() ? "root" : rel.parent_path().string();
        const fs::path stageOutDir = fs::path(outRoot) / subFolder;

        ptv::SmdDocument doc;
        std::string err;
        ptv::SmdParseOptions parseOpts;
        parseOpts.strictZeroDrift = false;
        if (!ptv::LoadSmdFromFile(sf.string(), doc, err, parseOpts)) {
            item.error = "LoadSmd: " + err;
            ++failCount;
            entries.push_back(std::move(item));
            continue;
        }

        ptv::ExportOptions expOpts;
        expOpts.dumpTexturesToDisk = false;
        expOpts.exportCollisionGlb = true;
        ptv::ExportReport rep;
        if (!ptv::ExportStageToGlb(doc, sf.string(), clientRoot, stageOutDir.string(), item.baseName, expOpts, rep)) {
            item.error = "ExportStage: " + rep.error;
            ++failCount;
            entries.push_back(std::move(item));
            continue;
        }

        item.exported = true;
        item.visualTris = rep.visualTriangles;
        item.collisionTris = rep.collisionTriangles;
        item.materials = rep.materialsExported;
        item.blendMaterials = rep.materialsBlend;
        item.blendRatio = (rep.materialsExported > 0)
                              ? (static_cast<double>(rep.materialsBlend) / static_cast<double>(rep.materialsExported))
                              : 0.0;
        item.normalAlign = rep.normalAlignmentRatio;
        item.upwardFloor = rep.upwardFloorRatio;
        item.texResolved = rep.texturesResolved;
        item.texMissing = rep.texturesMissing;
        for (int k = 0; k < 3; ++k) {
            item.minB[k] = rep.minBoundsMeters[k];
            item.maxB[k] = rep.maxBoundsMeters[k];
        }

        ptv::GlbValidationReport vVis, vCol;
        item.visualValid = ptv::ValidateGlbFile(rep.primaryGlbPath, vVis);
        item.collisionValid = (!rep.collisionGlbPath.empty() && fs::exists(rep.collisionGlbPath))
                                  ? ptv::ValidateGlbFile(rep.collisionGlbPath, vCol)
                                  : (rep.collisionTriangles == 0);

        if (item.upwardFloor < 0.70) ++qa017Warnings;
        if (item.blendRatio > 0.25) ++qa018Warnings;

        if (item.visualValid && item.collisionValid && item.normalAlign >= 0.95 && item.visualTris > 0) {
            ++passCount;
        } else {
            ++failCount;
            if (!item.visualValid) item.error = "Visual GLB invalid: " + (vVis.errors.empty() ? "" : vVis.errors[0]);
            else if (!item.collisionValid) item.error = "Collision GLB invalid: " + (vCol.errors.empty() ? "" : vCol.errors[0]);
            else item.error = "Geometry QA threshold failed";
        }
        entries.push_back(std::move(item));
    }

    fs::create_directories(fs::path(reportPath).parent_path(), ec);
    std::ofstream rf(reportPath, std::ios::binary | std::ios::trunc);
    if (rf) {
        rf << std::fixed << std::setprecision(4);
        rf << "{\n"
           << "  \"totalStages\": " << entries.size() << ",\n"
           << "  \"passedStages\": " << passCount << ",\n"
           << "  \"failedStages\": " << failCount << ",\n"
           << "  \"qa017Below70Count\": " << qa017Warnings << ",\n"
           << "  \"qa018Above25Count\": " << qa018Warnings << ",\n"
           << "  \"stages\": [\n";
        for (size_t i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            if (i) rf << ",\n";
            rf << "    {"
               << "\"relPath\":\"" << EscapeJsonMain(e.relPath) << "\","
               << "\"baseName\":\"" << EscapeJsonMain(e.baseName) << "\","
               << "\"exported\":" << (e.exported ? "true" : "false") << ","
               << "\"visualValid\":" << (e.visualValid ? "true" : "false") << ","
               << "\"collisionValid\":" << (e.collisionValid ? "true" : "false") << ","
               << "\"visualTris\":" << e.visualTris << ","
               << "\"collisionTris\":" << e.collisionTris << ","
               << "\"materials\":" << e.materials << ","
               << "\"blendMaterials\":" << e.blendMaterials << ","
               << "\"blendRatio\":" << e.blendRatio << ","
               << "\"normalAlign\":" << e.normalAlign << ","
               << "\"upwardFloor\":" << e.upwardFloor << ","
               << "\"texResolved\":" << e.texResolved << ","
               << "\"texMissing\":" << e.texMissing << ","
               << "\"minBounds\":[" << e.minB[0] << "," << e.minB[1] << "," << e.minB[2] << "],"
               << "\"maxBounds\":[" << e.maxB[0] << "," << e.maxB[1] << "," << e.maxB[2] << "],"
               << "\"error\":\"" << EscapeJsonMain(e.error) << "\""
               << "}";
        }
        rf << "\n  ]\n}\n";
    }

    std::cout << "[BATCH STAGES] Total=" << entries.size()
              << " | Pass=" << passCount << " | Fail=" << failCount
              << " | QA017(<0.70)=" << qa017Warnings
              << " | QA018(>0.25)=" << qa018Warnings
              << " | Report=" << reportPath << "\n";
    return (failCount == 0 && entries.size() >= 67) ? 0 : 2;
}

}  // namespace

int main(int argc, char* argv[]) try {
    if (argc < 3) {
        PrintUsage();
        return 1;
    }

    const std::string cmd = argv[1];
    if (cmd == "inspect") {
        return CmdInspect(argv[2]);
    }
    if (cmd == "validate-glb") {
        return CmdValidateGlb(argv[2]);
    }
    if (cmd == "audit-corpus") {
        if (argc < 4) { PrintUsage(); return 1; }
        return CmdAuditCorpus(argv[2], argv[3]);
    }
    if (cmd == "batch-cook-stages") {
        if (argc < 5) { PrintUsage(); return 1; }
        return CmdBatchCookStages(argv[2], argv[3], argv[4]);
    }
    if (cmd == "convert-composite") {
        if (argc < 7) { PrintUsage(); return 1; }
        const std::string bodyInxPath = argv[2];
        const std::string headSmdPath = argv[3];
        const std::string clientRoot = argv[4];
        const std::string outDir = argv[5];
        const std::string baseName = argv[6];
        ptv::ExportOptions opts;
        opts.highLodOnly = true;
        opts.dumpTexturesToDisk = false;
        opts.maxAnimationClips = 12;
        for (int i = 7; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--max-clips") {
                if (i + 1 >= argc) { std::cerr << "[FAIL] Missing value for --max-clips\n"; return 1; }
                try {
                    const int v = std::stoi(argv[++i]);
                    if (v < 0 || v > 10000) {
                        std::cerr << "[FAIL] Invalid --max-clips range (expected 0..10000)\n";
                        return 1;
                    }
                    opts.maxAnimationClips = v;
                } catch (const std::exception&) {
                    std::cerr << "[FAIL] Invalid --max-clips integer argument\n";
                    return 1;
                }
            } else {
                std::cerr << "[FAIL] Unknown argument: " << arg << "\n";
                return 1;
            }
        }

        ptv::InxDocument bodyInx;
        std::string err;
        if (!ptv::LoadInxFromFile(bodyInxPath, bodyInx, err)) {
            std::cerr << "[FAIL] Load body INX: " << err << "\n";
            return 1;
        }
        const std::string bodyModelPath = ptv::ResolveInxAssetPath(bodyInx.modelFileRaw, clientRoot, ".smd");
        ptv::SmdDocument bodyMesh, headMesh;
        if (!ptv::LoadSmdFromFile(bodyModelPath, bodyMesh, err)) {
            std::cerr << "[FAIL] Load body SMD (" << bodyModelPath << "): " << err << "\n";
            return 1;
        }
        if (!ptv::LoadSmdFromFile(headSmdPath, headMesh, err)) {
            std::cerr << "[FAIL] Load head SMD (" << headSmdPath << "): " << err << "\n";
            return 1;
        }

        ptv::InxDocument animInx = bodyInx;
        std::string smbPath = ptv::ResolveInxAssetPath(bodyInx.animationSmbRaw, clientRoot, ".smb");
        if ((smbPath.empty() || !std::filesystem::exists(smbPath)) && !bodyInx.animationInxRaw.empty()) {
            const std::string linkedInxPath = ptv::ResolveInxAssetPath(bodyInx.animationInxRaw, clientRoot, ".inx");
            if (ptv::LoadInxFromFile(linkedInxPath, animInx, err)) {
                smbPath = ptv::ResolveInxAssetPath(animInx.animationSmbRaw, clientRoot, ".smb");
            }
        }

        ptv::SmdDocument skelDoc;
        const ptv::SmdDocument* skelPtr = nullptr;
        if (!smbPath.empty() && std::filesystem::exists(smbPath)) {
            if (!ptv::LoadSmdFromFile(smbPath, skelDoc, err)) {
                std::cerr << "[FAIL] Load SMB (" << smbPath << "): " << err << "\n";
                return 1;
            }
            skelPtr = &skelDoc;
        }

        std::vector<ptv::ModelPartInput> parts = {
            {&bodyMesh, bodyModelPath, bodyInx.highLodNames},
            {&headMesh, headSmdPath, {}}
        };
        ptv::ExportReport rep;
        if (!ptv::ExportCompositeModelToGlb(parts, skelPtr, &animInx, clientRoot, outDir, baseName, opts, rep)) {
            std::cerr << "[FAIL] Export composite: " << rep.error << "\n";
            return 1;
        }
        std::cout << "[OK] Composite exported: " << rep.primaryGlbPath
                  << " (tris=" << rep.visualTriangles << ", bones=" << rep.bonesExported
                  << ", anims=" << rep.animationsExported
                  << ", tex=" << rep.texturesResolved << "/" << (rep.texturesResolved + rep.texturesMissing)
                  << ", align=" << std::fixed << std::setprecision(3) << rep.normalAlignmentRatio << ")\n";
        return CmdValidateGlb(rep.primaryGlbPath);
    }
    if (cmd == "convert-stage") {
        if (argc < 5) { PrintUsage(); return 1; }
        const std::string stagePath = argv[2];
        const std::string clientRoot = argv[3];
        const std::string outDir = argv[4];
        const std::string baseName = (argc >= 6) ? argv[5] : std::filesystem::path(stagePath).stem().string();

        ptv::SmdDocument doc;
        std::string err;
        if (!ptv::LoadSmdFromFile(stagePath, doc, err)) {
            std::cerr << "[FAIL] Load stage: " << err << "\n";
            return 1;
        }
        ptv::ExportOptions opts;
        ptv::ExportReport rep;
        if (!ptv::ExportStageToGlb(doc, stagePath, clientRoot, outDir, baseName, opts, rep)) {
            std::cerr << "[FAIL] Export stage: " << rep.error << "\n";
            return 1;
        }
        std::cout << "[OK] Stage exported: " << rep.primaryGlbPath
                  << " (visTris=" << rep.visualTriangles << ", colTris=" << rep.collisionTriangles
                  << ", tex=" << rep.texturesResolved << "/" << (rep.texturesResolved + rep.texturesMissing)
                  << ", align=" << std::fixed << std::setprecision(3) << rep.normalAlignmentRatio << ")\n";
        return CmdValidateGlb(rep.primaryGlbPath);
    }
    if (cmd == "convert-character") {
        if (argc < 5) { PrintUsage(); return 1; }
        const std::string inxPath = argv[2];
        const std::string clientRoot = argv[3];
        const std::string outDir = argv[4];
        std::string baseName = std::filesystem::path(inxPath).stem().string();
        ptv::ExportOptions opts;
        for (int i = 5; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--max-clips") {
                if (i + 1 >= argc) { std::cerr << "[FAIL] Missing value for --max-clips\n"; return 1; }
                try {
                    const int v = std::stoi(argv[++i]);
                    if (v < 0 || v > 10000) {
                        std::cerr << "[FAIL] Invalid --max-clips range (expected 0..10000)\n";
                        return 1;
                    }
                    opts.maxAnimationClips = v;
                } catch (const std::exception&) {
                    std::cerr << "[FAIL] Invalid --max-clips integer argument\n";
                    return 1;
                }
            } else if (!arg.empty() && arg[0] == '-') {
                std::cerr << "[FAIL] Unknown flag: " << arg << "\n";
                return 1;
            } else {
                baseName = arg;
            }
        }

        ptv::InxDocument charInx;
        std::string err;
        if (!ptv::LoadInxFromFile(inxPath, charInx, err)) {
            std::cerr << "[FAIL] Load INX: " << err << "\n";
            return 1;
        }

        const std::string modelPath = ptv::ResolveInxAssetPath(charInx.modelFileRaw, clientRoot, ".smd");
        ptv::SmdDocument modelDoc;
        if (!ptv::LoadSmdFromFile(modelPath, modelDoc, err)) {
            std::cerr << "[FAIL] Load model SMD (" << modelPath << "): " << err << "\n";
            return 1;
        }

        // Resolve animation INX & SMB (follows szAnimationFileINX chain like b001.inx -> M1Bip.inx -> m1.smb)
        ptv::InxDocument animInx = charInx;
        std::string smbPath = ptv::ResolveInxAssetPath(charInx.animationSmbRaw, clientRoot, ".smb");
        if ((smbPath.empty() || !std::filesystem::exists(smbPath)) && !charInx.animationInxRaw.empty()) {
            const std::string linkedInxPath = ptv::ResolveInxAssetPath(charInx.animationInxRaw, clientRoot, ".inx");
            if (ptv::LoadInxFromFile(linkedInxPath, animInx, err)) {
                smbPath = ptv::ResolveInxAssetPath(animInx.animationSmbRaw, clientRoot, ".smb");
            }
        }

        ptv::SmdDocument skelDoc;
        const ptv::SmdDocument* skelPtr = nullptr;
        if (!smbPath.empty() && std::filesystem::exists(smbPath)) {
            if (!ptv::LoadSmdFromFile(smbPath, skelDoc, err)) {
                std::cerr << "[FAIL] Load SMB (" << smbPath << "): " << err << "\n";
                return 1;
            }
            skelPtr = &skelDoc;
        }

        ptv::ExportReport rep;
        if (!ptv::ExportModelToGlb(modelDoc, modelPath, skelPtr, &animInx, clientRoot, outDir, baseName, opts, rep)) {
            std::cerr << "[FAIL] Export character: " << rep.error << "\n";
            return 1;
        }
        std::cout << "[OK] Character exported: " << rep.primaryGlbPath
                  << " (tris=" << rep.visualTriangles << ", bones=" << rep.bonesExported
                  << ", anims=" << rep.animationsExported
                  << ", tex=" << rep.texturesResolved << "/" << (rep.texturesResolved + rep.texturesMissing)
                  << ", align=" << std::fixed << std::setprecision(3) << rep.normalAlignmentRatio << ")\n";
        return CmdValidateGlb(rep.primaryGlbPath);
    }
    if (cmd == "convert-model") {
        if (argc < 5) { PrintUsage(); return 1; }
        const std::string modelPath = argv[2];
        const std::string clientRoot = argv[3];
        const std::string outDir = argv[4];
        std::string baseName = std::filesystem::path(modelPath).stem().string();
        std::string smbPath;
        for (int i = 5; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--smb") {
                if (i + 1 >= argc) { std::cerr << "[FAIL] Missing value for --smb\n"; return 1; }
                smbPath = argv[++i];
            } else if (!arg.empty() && arg[0] == '-') {
                std::cerr << "[FAIL] Unknown flag: " << arg << "\n";
                return 1;
            } else {
                baseName = arg;
            }
        }

        ptv::SmdDocument modelDoc;
        std::string err;
        if (!ptv::LoadSmdFromFile(modelPath, modelDoc, err)) {
            std::cerr << "[FAIL] Load model: " << err << "\n";
            return 1;
        }
        ptv::SmdDocument skelDoc;
        const ptv::SmdDocument* skelPtr = nullptr;
        if (!smbPath.empty()) {
            if (!ptv::LoadSmdFromFile(smbPath, skelDoc, err)) {
                std::cerr << "[FAIL] Load SMB: " << err << "\n";
                return 1;
            }
            skelPtr = &skelDoc;
        }

        ptv::ExportOptions opts;
        ptv::ExportReport rep;
        if (!ptv::ExportModelToGlb(modelDoc, modelPath, skelPtr, nullptr, clientRoot, outDir, baseName, opts, rep)) {
            std::cerr << "[FAIL] Export model: " << rep.error << "\n";
            return 1;
        }
        std::cout << "[OK] Model exported: " << rep.primaryGlbPath
                  << " (tris=" << rep.visualTriangles << ", tex=" << rep.texturesResolved
                  << "/" << (rep.texturesResolved + rep.texturesMissing) << ")\n";
        return CmdValidateGlb(rep.primaryGlbPath);
    }

    PrintUsage();
    return 1;
} catch (const std::exception& ex) {
    std::cerr << "[FATAL] Unhandled exception: " << ex.what() << "\n";
    return 99;
}
