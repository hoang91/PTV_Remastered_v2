#include "GltfValidator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <variant>

namespace ptv {

namespace {

// Minimal strict JSON DOM parser specifically for validating glTF 2.0 JSON chunk with 0 external deps.
struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data = nullptr;

    bool IsObject() const { return std::holds_alternative<JsonObject>(data); }
    bool IsArray() const { return std::holds_alternative<JsonArray>(data); }
    bool IsString() const { return std::holds_alternative<std::string>(data); }
    bool IsNumber() const { return std::holds_alternative<double>(data); }

    const JsonObject& AsObject() const { return std::get<JsonObject>(data); }
    const JsonArray& AsArray() const { return std::get<JsonArray>(data); }
    const std::string& AsString() const { return std::get<std::string>(data); }
    double AsNumber() const { return std::get<double>(data); }

    const JsonValue* Find(const std::string& key) const {
        if (!IsObject()) return nullptr;
        const auto& obj = AsObject();
        auto it = obj.find(key);
        return (it != obj.end()) ? &it->second : nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src) {}

    bool Parse(JsonValue& out, std::string& err) {
        SkipWs();
        if (!ParseValue(out, err)) return false;
        SkipWs();
        if (pos_ != s_.size()) {
            err = "Trailing characters after JSON root at byte " + std::to_string(pos_);
            return false;
        }
        return true;
    }

private:
    void SkipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) {
            ++pos_;
        }
    }

    bool ParseValue(JsonValue& out, std::string& err) {
        SkipWs();
        if (pos_ >= s_.size()) {
            err = "Unexpected end of JSON";
            return false;
        }
        const char c = s_[pos_];
        if (c == '{') return ParseObject(out, err);
        if (c == '[') return ParseArray(out, err);
        if (c == '"') {
            std::string str;
            if (!ParseString(str, err)) return false;
            out.data = std::move(str);
            return true;
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.data = true;
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.data = false;
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.data = nullptr;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber(out, err);
        }
        err = "Unexpected JSON token at byte " + std::to_string(pos_);
        return false;
    }

    bool ParseString(std::string& out, std::string& err) {
        if (s_[pos_] != '"') {
            err = "Expected '\"'";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    err = "Unterminated JSON escape";
                    return false;
                }
                char e = s_[pos_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (pos_ + 4 > s_.size()) {
                            err = "Incomplete \\u escape";
                            return false;
                        }
                        pos_ += 4;
                        out.push_back('?');
                        break;
                    default:
                        err = "Invalid JSON escape";
                        return false;
                }
            } else if (static_cast<unsigned char>(c) < 0x20) {
                err = "Unescaped control char in JSON string";
                return false;
            } else {
                out.push_back(c);
            }
        }
        err = "Unterminated JSON string";
        return false;
    }

    bool ParseNumber(JsonValue& out, std::string& err) {
        const size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        try {
            const double v = std::stod(s_.substr(start, pos_ - start));
            if (!std::isfinite(v)) {
                err = "Non-finite JSON number";
                return false;
            }
            out.data = v;
            return true;
        } catch (...) {
            err = "Malformed JSON number at byte " + std::to_string(start);
            return false;
        }
    }

    bool ParseArray(JsonValue& out, std::string& err) {
        if (++depth_ > kMaxJsonDepth) {
            err = "JSON nesting depth exceeded limit";
            return false;
        }
        ++pos_;  // '['
        JsonArray arr;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            --depth_;
            out.data = std::move(arr);
            return true;
        }
        while (pos_ < s_.size()) {
            JsonValue elem;
            if (!ParseValue(elem, err)) return false;
            arr.push_back(std::move(elem));
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                --depth_;
                out.data = std::move(arr);
                return true;
            }
            err = "Expected ',' or ']' in JSON array at byte " + std::to_string(pos_);
            return false;
        }
        err = "Unterminated JSON array";
        return false;
    }

    bool ParseObject(JsonValue& out, std::string& err) {
        if (++depth_ > kMaxJsonDepth) {
            err = "JSON nesting depth exceeded limit";
            return false;
        }
        ++pos_;  // '{'
        JsonObject obj;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            --depth_;
            out.data = std::move(obj);
            return true;
        }
        while (pos_ < s_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key, err)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                err = "Expected ':' after JSON key at byte " + std::to_string(pos_);
                return false;
            }
            ++pos_;
            JsonValue val;
            if (!ParseValue(val, err)) return false;
            obj[std::move(key)] = std::move(val);
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                --depth_;
                out.data = std::move(obj);
                return true;
            }
            err = "Expected ',' or '}' in JSON object at byte " + std::to_string(pos_);
            return false;
        }
        err = "Unterminated JSON object";
        return false;
    }

    static constexpr int kMaxJsonDepth = 64;
    const std::string& s_;
    size_t pos_ = 0;
    int depth_ = 0;
};

bool TryGetNonNegSize(const JsonValue* v, size_t& out) {
    if (!v || !v->IsNumber()) return false;
    const double d = v->AsNumber();
    if (!std::isfinite(d) || d < 0.0 || d > 4294967295.0) return false;
    out = static_cast<size_t>(d);
    return true;
}

uint32_t ReadU32(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

size_t ComponentByteSize(int componentType) {
    switch (componentType) {
        case 5120: case 5121: return 1;
        case 5122: case 5123: return 2;
        case 5125: case 5126: return 4;
        default: return 0;
    }
}

size_t TypeComponentCount(const std::string& type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT2") return 4;
    if (type == "MAT3") return 9;
    if (type == "MAT4") return 16;
    return 0;
}

}  // namespace

bool ValidateGlbMemory(const std::vector<uint8_t>& bytes, GlbValidationReport& outReport) {
    outReport = GlbValidationReport{};

    if (bytes.size() < 20) {
        outReport.errors.push_back("GLB file smaller than 20 bytes");
        return false;
    }

    const uint32_t magic = ReadU32(bytes.data() + 0);
    const uint32_t version = ReadU32(bytes.data() + 4);
    const uint32_t length = ReadU32(bytes.data() + 8);

    outReport.gltfVersion = version;
    outReport.totalLength = length;

    if (magic != 0x46546C67u) {  // "glTF"
        outReport.errors.push_back("Invalid GLB magic header (expected 'glTF')");
        return false;
    }
    if (version != 2u) {
        outReport.errors.push_back("GLB version is not 2");
        return false;
    }
    if (length != bytes.size()) {
        outReport.errors.push_back("GLB header length mismatch with actual file size");
        return false;
    }
    if ((length % 4u) != 0u) {
        outReport.errors.push_back("GLB total length not 4-byte aligned");
        return false;
    }

    // Chunk 0: JSON
    const uint32_t jsonLen = ReadU32(bytes.data() + 12);
    const uint32_t jsonType = ReadU32(bytes.data() + 16);
    outReport.jsonChunkLength = jsonLen;

    if (jsonType != 0x4E4F534Au) {  // "JSON"
        outReport.errors.push_back("First GLB chunk is not JSON");
        return false;
    }
    if ((jsonLen % 4u) != 0u || 20ull + jsonLen > bytes.size()) {
        outReport.errors.push_back("Invalid or truncated JSON chunk");
        return false;
    }

    std::string jsonStr(reinterpret_cast<const char*>(bytes.data() + 20), jsonLen);
    JsonValue root;
    std::string jsonErr;
    JsonParser parser(jsonStr);
    if (!parser.Parse(root, jsonErr) || !root.IsObject()) {
        outReport.errors.push_back("JSON parse error: " + jsonErr);
        return false;
    }

    // Optional Chunk 1: BIN
    const uint8_t* binPtr = nullptr;
    size_t binSize = 0;
    const size_t chunk1Off = 20u + jsonLen;
    if (chunk1Off < bytes.size()) {
        if (chunk1Off + 8u > bytes.size()) {
            outReport.errors.push_back("Truncated BIN chunk header");
            return false;
        }
        const uint32_t binLen = ReadU32(bytes.data() + chunk1Off);
        const uint32_t binType = ReadU32(bytes.data() + chunk1Off + 4);
        outReport.binChunkLength = binLen;
        if (binType != 0x004E4942u) {  // "BIN\0"
            outReport.errors.push_back("Second GLB chunk is not BIN");
            return false;
        }
        if ((binLen % 4u) != 0u || chunk1Off + 8ull + binLen != bytes.size()) {
            outReport.errors.push_back("BIN chunk size mismatch or misaligned");
            return false;
        }
        binPtr = bytes.data() + chunk1Off + 8u;
        binSize = binLen;
    }

    // Validate asset.version == "2.0"
    const JsonValue* asset = root.Find("asset");
    if (!asset || !asset->Find("version") || !asset->Find("version")->IsString() ||
        asset->Find("version")->AsString() != "2.0") {
        outReport.errors.push_back("Missing or invalid asset.version != '2.0'");
    }

    // Validate bufferViews
    struct BV {
        size_t offset = 0;
        size_t length = 0;
        size_t stride = 0;
        bool valid = false;
    };
    std::vector<BV> bufferViews;
    if (const JsonValue* bvs = root.Find("bufferViews"); bvs && bvs->IsArray()) {
        for (size_t i = 0; i < bvs->AsArray().size(); ++i) {
            const auto& bvJson = bvs->AsArray()[i];
            BV bv;
            bool okFields = true;
            if (auto* v = bvJson.Find("byteOffset")) {
                if (!TryGetNonNegSize(v, bv.offset)) okFields = false;
            }
            if (auto* v = bvJson.Find("byteLength")) {
                if (!TryGetNonNegSize(v, bv.length)) okFields = false;
            } else {
                okFields = false;
            }
            if (auto* v = bvJson.Find("byteStride")) {
                if (!TryGetNonNegSize(v, bv.stride)) okFields = false;
            }
            if (!okFields || bv.offset > binSize || bv.length > binSize - bv.offset) {
                outReport.errors.push_back("bufferView #" + std::to_string(i) + " invalid or exceeds BIN chunk");
            } else {
                bv.valid = true;
            }
            bufferViews.push_back(bv);
        }
    }

    // Validate accessors
    struct Acc {
        size_t bvIdx = 0;
        size_t byteOffset = 0;
        int componentType = 0;
        size_t count = 0;
        std::string type;
        std::vector<double> minVals;
        std::vector<double> maxVals;
        bool valid = false;
    };
    std::vector<Acc> accessors;
    if (const JsonValue* accs = root.Find("accessors"); accs && accs->IsArray()) {
        for (size_t i = 0; i < accs->AsArray().size(); ++i) {
            const auto& a = accs->AsArray()[i];
            Acc acc;
            bool okFields = true;
            if (!TryGetNonNegSize(a.Find("bufferView"), acc.bvIdx)) okFields = false;
            if (auto* v = a.Find("byteOffset")) {
                if (!TryGetNonNegSize(v, acc.byteOffset)) okFields = false;
            }
            if (auto* v = a.Find("componentType"); v && v->IsNumber() && v->AsNumber() >= 0.0 && v->AsNumber() <= 65535.0) {
                acc.componentType = static_cast<int>(v->AsNumber());
            } else {
                okFields = false;
            }
            if (!TryGetNonNegSize(a.Find("count"), acc.count)) okFields = false;
            if (auto* v = a.Find("type"); v && v->IsString()) acc.type = v->AsString();
            if (auto* v = a.Find("min"); v && v->IsArray()) {
                for (const auto& x : v->AsArray()) {
                    if (x.IsNumber()) acc.minVals.push_back(x.AsNumber());
                }
            }
            if (auto* v = a.Find("max"); v && v->IsArray()) {
                for (const auto& x : v->AsArray()) {
                    if (x.IsNumber()) acc.maxVals.push_back(x.AsNumber());
                }
            }

            const size_t compSize = ComponentByteSize(acc.componentType);
            const size_t compCount = TypeComponentCount(acc.type);
            if (!okFields || acc.bvIdx >= bufferViews.size() || !bufferViews[acc.bvIdx].valid || compSize == 0 || compCount == 0) {
                outReport.errors.push_back("Invalid accessor #" + std::to_string(i));
            } else {
                const auto& bv = bufferViews[acc.bvIdx];
                const size_t elemSize = compSize * compCount;
                const size_t stride = (bv.stride > 0) ? bv.stride : elemSize;
                if (stride < elemSize) {
                    outReport.errors.push_back("Accessor #" + std::to_string(i) + " stride smaller than element size");
                } else if ((bv.offset + acc.byteOffset) % compSize != 0) {
                    outReport.errors.push_back("Accessor #" + std::to_string(i) + " misaligned for componentType");
                } else if (acc.byteOffset > bv.length) {
                    outReport.errors.push_back("Accessor #" + std::to_string(i) + " byteOffset overflows bufferView");
                } else {
                    const size_t avail = bv.length - acc.byteOffset;
                    bool fits = true;
                    if (acc.count > 0) {
                        if (elemSize > avail) {
                            fits = false;
                        } else if (acc.count > 1 && (acc.count - 1) > (avail - elemSize) / stride) {
                            fits = false;
                        }
                    }
                    if (!fits) {
                        outReport.errors.push_back("Accessor #" + std::to_string(i) + " overflows bufferView");
                    } else {
                        acc.valid = true;
                        // Check every float in float accessors for NaN/Inf
                        if (acc.componentType == 5126 && binPtr) {
                            for (size_t e = 0; e < acc.count; ++e) {
                                const uint8_t* ep = binPtr + bv.offset + acc.byteOffset + e * stride;
                                for (size_t c = 0; c < compCount; ++c) {
                                    float val = 0.0f;
                                    std::memcpy(&val, ep + c * 4u, 4u);
                                    if (!std::isfinite(val)) {
                                        ++outReport.nanOrInfFloatCount;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            accessors.push_back(std::move(acc));
        }
    }

    // Validate embedded PNG images
    if (const JsonValue* imgs = root.Find("images"); imgs && imgs->IsArray()) {
        outReport.imageCount = imgs->AsArray().size();
        for (size_t i = 0; i < imgs->AsArray().size(); ++i) {
            const auto& img = imgs->AsArray()[i];
            if (auto* bvVal = img.Find("bufferView")) {
                size_t bvIdx = 0;
                if (!TryGetNonNegSize(bvVal, bvIdx) || bvIdx >= bufferViews.size() ||
                    !bufferViews[bvIdx].valid || bufferViews[bvIdx].length < 8 || !binPtr) {
                    ++outReport.invalidPngImageCount;
                    outReport.errors.push_back("Image #" + std::to_string(i) + " has invalid bufferView");
                } else {
                    const uint8_t* p = binPtr + bufferViews[bvIdx].offset;
                    static constexpr uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
                    if (std::memcmp(p, kPngSig, 8) != 0) {
                        ++outReport.invalidPngImageCount;
                        outReport.errors.push_back("Image #" + std::to_string(i) + " does not have valid PNG signature");
                    }
                }
            }
        }
    }

    if (const JsonValue* mats = root.Find("materials"); mats && mats->IsArray()) {
        outReport.materialCount = mats->AsArray().size();
    }
    if (const JsonValue* nodes = root.Find("nodes"); nodes && nodes->IsArray()) {
        outReport.nodeCount = nodes->AsArray().size();
    }
    if (const JsonValue* skins = root.Find("skins"); skins && skins->IsArray()) {
        outReport.skinCount = skins->AsArray().size();
    }
    if (const JsonValue* anims = root.Find("animations"); anims && anims->IsArray()) {
        outReport.animationCount = anims->AsArray().size();
    }

    // Validate meshes, positions, bounds, normals, indices, skin weights
    float globalMin[3] = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                          std::numeric_limits<float>::max()};
    float globalMax[3] = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                          -std::numeric_limits<float>::max()};

    if (const JsonValue* meshes = root.Find("meshes"); meshes && meshes->IsArray()) {
        outReport.meshCount = meshes->AsArray().size();
        for (size_t m = 0; m < meshes->AsArray().size(); ++m) {
            const auto* prims = meshes->AsArray()[m].Find("primitives");
            if (!prims || !prims->IsArray()) continue;
            for (const auto& prim : prims->AsArray()) {
                ++outReport.primitiveCount;
                const auto* attrs = prim.Find("attributes");
                if (!attrs || !attrs->IsObject()) {
                    outReport.errors.push_back("Mesh primitive missing attributes");
                    continue;
                }
                const auto* posAccVal = attrs->Find("POSITION");
                size_t posIdx = 0;
                if (!TryGetNonNegSize(posAccVal, posIdx)) {
                    outReport.errors.push_back("Mesh primitive missing or invalid POSITION attribute");
                    continue;
                }
                if (posIdx >= accessors.size() || !accessors[posIdx].valid ||
                    accessors[posIdx].componentType != 5126 || accessors[posIdx].type != "VEC3") {
                    outReport.errors.push_back("Invalid POSITION accessor index or type");
                    continue;
                }
                const Acc& posAcc = accessors[posIdx];
                outReport.totalVertices += posAcc.count;

                // Verify POSITION min/max matches actual data
                if (posAcc.minVals.size() != 3 || posAcc.maxVals.size() != 3) {
                    outReport.errors.push_back("POSITION accessor missing required 3D min/max bounds");
                } else if (binPtr && posAcc.count > 0) {
                    const auto& bv = bufferViews[posAcc.bvIdx];
                    const size_t stride = (bv.stride > 0) ? bv.stride : 12u;
                    float actualMin[3] = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                                          std::numeric_limits<float>::max()};
                    float actualMax[3] = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                                          -std::numeric_limits<float>::max()};
                    for (size_t v = 0; v < posAcc.count; ++v) {
                        float xyz[3];
                        std::memcpy(xyz, binPtr + bv.offset + posAcc.byteOffset + v * stride, 12u);
                        for (int k = 0; k < 3; ++k) {
                            actualMin[k] = std::min(actualMin[k], xyz[k]);
                            actualMax[k] = std::max(actualMax[k], xyz[k]);
                            globalMin[k] = std::min(globalMin[k], xyz[k]);
                            globalMax[k] = std::max(globalMax[k], xyz[k]);
                        }
                    }
                    outReport.hasBounds = true;
                    for (int k = 0; k < 3; ++k) {
                        if (std::fabs(actualMin[k] - static_cast<float>(posAcc.minVals[static_cast<size_t>(k)])) > 1e-3f ||
                            std::fabs(actualMax[k] - static_cast<float>(posAcc.maxVals[static_cast<size_t>(k)])) > 1e-3f) {
                            outReport.errors.push_back("POSITION accessor min/max does not match actual vertices");
                            break;
                        }
                    }
                }

                // Verify unit-length normals
                if (const auto* nrmVal = attrs->Find("NORMAL")) {
                    size_t nIdx = 0;
                    if (TryGetNonNegSize(nrmVal, nIdx) && nIdx < accessors.size() &&
                        accessors[nIdx].valid && accessors[nIdx].componentType == 5126 &&
                        accessors[nIdx].type == "VEC3" && binPtr) {
                        const Acc& nAcc = accessors[nIdx];
                        const auto& bv = bufferViews[nAcc.bvIdx];
                        const size_t stride = (bv.stride > 0) ? bv.stride : 12u;
                        for (size_t v = 0; v < nAcc.count; ++v) {
                            float n[3];
                            std::memcpy(n, binPtr + bv.offset + nAcc.byteOffset + v * stride, 12u);
                            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                            if (!std::isfinite(len) || len < 0.98f || len > 1.02f) {
                                ++outReport.badNormalCount;
                            }
                        }
                    }
                }

                // Verify skin weights sum == 1.0
                if (const auto* wVal = attrs->Find("WEIGHTS_0")) {
                    size_t wIdx = 0;
                    if (TryGetNonNegSize(wVal, wIdx) && wIdx < accessors.size() &&
                        accessors[wIdx].valid && accessors[wIdx].componentType == 5126 &&
                        accessors[wIdx].type == "VEC4" && binPtr) {
                        const Acc& wAcc = accessors[wIdx];
                        const auto& bv = bufferViews[wAcc.bvIdx];
                        const size_t stride = (bv.stride > 0) ? bv.stride : 16u;
                        for (size_t v = 0; v < wAcc.count; ++v) {
                            float w[4];
                            std::memcpy(w, binPtr + bv.offset + wAcc.byteOffset + v * stride, 16u);
                            const float sum = w[0] + w[1] + w[2] + w[3];
                            if (!std::isfinite(sum) || std::fabs(sum - 1.0f) > 1e-3f) {
                                ++outReport.badSkinWeightCount;
                            }
                        }
                    }
                }

                // Verify triangle indices within [0, vertexCount)
                if (const auto* idxVal = prim.Find("indices")) {
                    size_t iIdx = 0;
                    if (TryGetNonNegSize(idxVal, iIdx) && iIdx < accessors.size() &&
                        accessors[iIdx].valid && accessors[iIdx].type == "SCALAR" && binPtr) {
                        const Acc& iAcc = accessors[iIdx];
                        if (iAcc.componentType != 5121 && iAcc.componentType != 5123 && iAcc.componentType != 5125) {
                            outReport.errors.push_back("Invalid index accessor componentType");
                        } else {
                            outReport.totalTriangles += iAcc.count / 3u;
                            const auto& bv = bufferViews[iAcc.bvIdx];
                            const size_t elemSz = ComponentByteSize(iAcc.componentType);
                            const size_t stride = (bv.stride > 0) ? bv.stride : elemSz;
                            const uint8_t* p = binPtr + bv.offset + iAcc.byteOffset;
                            for (size_t k = 0; k < iAcc.count; ++k) {
                                uint32_t vtx = 0;
                                if (iAcc.componentType == 5121) {
                                    vtx = p[k * stride];
                                } else if (iAcc.componentType == 5123) {
                                    uint16_t u16 = 0;
                                    std::memcpy(&u16, p + k * stride, 2u);
                                    vtx = u16;
                                } else {
                                    std::memcpy(&vtx, p + k * stride, 4u);
                                }
                                if (vtx >= posAcc.count) {
                                    ++outReport.outOfBoundsIndexCount;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (outReport.hasBounds) {
        for (int k = 0; k < 3; ++k) {
            outReport.minPos[k] = globalMin[k];
            outReport.maxPos[k] = globalMax[k];
        }
    }

    if (outReport.nanOrInfFloatCount > 0) {
        outReport.errors.push_back("Detected " + std::to_string(outReport.nanOrInfFloatCount) + " NaN/Inf floats");
    }
    if (outReport.badNormalCount > 0) {
        outReport.errors.push_back("Detected " + std::to_string(outReport.badNormalCount) + " non-unit normals");
    }
    if (outReport.outOfBoundsIndexCount > 0) {
        outReport.errors.push_back("Detected " + std::to_string(outReport.outOfBoundsIndexCount) + " out-of-bounds indices");
    }
    if (outReport.badSkinWeightCount > 0) {
        outReport.errors.push_back("Detected " + std::to_string(outReport.badSkinWeightCount) + " invalid skin weights");
    }

    outReport.valid = outReport.errors.empty();
    return outReport.valid;
}

bool ValidateGlbFile(const std::string& glbPath, GlbValidationReport& outReport) {
    std::ifstream ifs(glbPath, std::ios::binary | std::ios::ate);
    if (!ifs) {
        outReport = GlbValidationReport{};
        outReport.errors.push_back("Cannot open GLB file: " + glbPath);
        return false;
    }
    const std::streamsize size = ifs.tellg();
    constexpr std::streamsize kMaxGlbFileBytes = 512LL * 1024LL * 1024LL;
    if (size < 0 || size > kMaxGlbFileBytes) {
        outReport = GlbValidationReport{};
        outReport.errors.push_back("Invalid or oversized GLB file (> 512MB): " + glbPath);
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (size > 0 && !ifs.read(reinterpret_cast<char*>(bytes.data()), size)) {
        outReport = GlbValidationReport{};
        outReport.errors.push_back("Failed reading GLB file: " + glbPath);
        return false;
    }
    return ValidateGlbMemory(bytes, outReport);
}

}  // namespace ptv
