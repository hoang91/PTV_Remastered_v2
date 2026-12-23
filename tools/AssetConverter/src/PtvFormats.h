#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace ptv {

// ============================================================================
// Constants & Magic Headers (verified from C:\PTV Source\PTV)
// ============================================================================
inline constexpr float kPtFixedScale = 256.0f;
inline constexpr float kPtDefaultUnitsPerMeter = 25.0f;
inline constexpr int32_t kPtTicksPerFrame = 160;
inline constexpr float kPtFps = 30.0f;
inline constexpr float kPtTicksPerSecond = 4800.0f;

inline constexpr uint8_t kSmdModelHeaderEncrypted[24] = {
    0xA5, 0x82, 0xAC, 0x58, 0x15, 0x98, 0x29, 0x8C,
    0x85, 0x9F, 0x12, 0xC8, 0x84, 0x1F, 0x74, 0x8C,
    0x8F, 0x42, 0x8F, 0xA8, 0x1B, 0x84, 0xAA, 0x00
};
inline constexpr char kSmdModelHeaderOld[24] = "SMD Model data Ver 0.62";
inline constexpr char kSmdTerrainHeader1[24] = "SMD Stage data Ver 0.72";
inline constexpr char kSmdTerrainHeader2[24] = "SMD Stage data Ver 0.73";

enum MaterialFlags : uint32_t {
    kMatMove         = 0x0001,
    kMatAnimating2   = 0x0002,
    kMatAnimating4   = 0x0004,
    kMatAnimating8   = 0x0008,
    kMatAnimating16  = 0x0010,
    kMatMoveZ1       = 0x0020,
    kMatMoveZ2       = 0x0040,
    kMatMoveX1       = 0x0080,
    kMatMoveX2       = 0x0100,
    kMatWater        = 0x0200,
    kMatInvisible    = 0x0400,
    kMatSolid        = 0x0800,
    kMatWalkThrough  = 0x1000,
    kMatRenderLast   = 0x2000,
    kMatBlinking     = 0x4000,
    kMatIce          = 0x8000,
};

enum BlendType : int32_t {
    kBlendNone      = 0,
    kBlendAlpha     = 1,
    kBlendColor     = 2,
    kBlendShadow    = 3,
    kBlendLamp      = 4,
    kBlendAddColor  = 5,
    kBlendInvShadow = 6,
};

// ============================================================================
// Exact x86 (32-bit) On-Disk Struct Layouts (all pointers are uint32_t)
// ============================================================================
#pragma pack(push, 4)

struct RawSMDFrame32 {
    int32_t iStartFrame;
    int32_t iEndFrame;
    int32_t iKeyFrameStartIndex;
    int32_t iKeyFrameCount;
};
static_assert(sizeof(RawSMDFrame32) == 16, "RawSMDFrame32 size mismatch");

struct RawSMDHeader32 {
    char szHeader[24];
    int32_t iObjectCount;
    int32_t iMaterialCount;
    int32_t iFilePointerToMaterials;
    int32_t iFilePointerToFirstObject;
    int32_t iFrameCount;
    RawSMDFrame32 aFrame[32];
};
static_assert(sizeof(RawSMDHeader32) == 556, "RawSMDHeader32 size mismatch");

struct RawSMDObjectInfo32 {
    char szObjectName[32];
    int32_t iLength;
    int32_t iFilePointerToObject;
};
static_assert(sizeof(RawSMDObjectInfo32) == 40, "RawSMDObjectInfo32 size mismatch");

struct RawSMDMaterialHeader32 {
    int32_t iUnknown1;
    uint32_t paRawSMDMaterial;
    uint32_t uMaterialCount;
    int32_t iUnknown3;
    uint32_t uMaxMaterialCount;
    int32_t iUnknown4;
    char szUnknown5[64];
};
static_assert(sizeof(RawSMDMaterialHeader32) == 88, "RawSMDMaterialHeader32 size mismatch");

struct RawSMDMaterial32 {
    int32_t iInUse;
    uint32_t uTextureCount;
    uint32_t paTexture[8];
    int32_t iaTextureStageState[8];
    int32_t iaTextureFormState[8];
    int32_t iUnknown2;
    int32_t iHasTransparency;
    int32_t iTextureType;
    int32_t iBlendType;
    int32_t iUnknown3;
    int32_t iIsTwoSided;
    int32_t iUnknown4;
    float fDiffuseRed;
    float fDiffuseGreen;
    float fDiffuseBlue;
    float fTransparency;
    float fSelfIllumination;
    int32_t iUnknown5;
    int32_t iUnknown6;
    int32_t iUnknown7;
    int32_t eMaterialType1;
    int32_t eMaterialType2;
    int32_t eMaterialType3;
    uint32_t paAnimatedTexture[32];
    uint32_t uAnimatedTextureCount;
    int32_t iUnknown13;
    int32_t iUnknown14;
    int32_t iUnknown15;
};
static_assert(sizeof(RawSMDMaterial32) == 320, "RawSMDMaterial32 size mismatch");

struct RawSMDMatrixF32 {
    float f[4][4];
};
static_assert(sizeof(RawSMDMatrixF32) == 64, "RawSMDMatrixF32 size mismatch");

struct RawSMDMatrixI32 {
    int32_t i[4][4];
};
static_assert(sizeof(RawSMDMatrixI32) == 64, "RawSMDMatrixI32 size mismatch");

struct RawSMDQuaternion32 {
    float fX;
    float fY;
    float fZ;
    float fW;
};
static_assert(sizeof(RawSMDQuaternion32) == 16, "RawSMDQuaternion32 size mismatch");

struct RawSMDVector3I32 {
    int32_t iX;
    int32_t iY;
    int32_t iZ;
};
static_assert(sizeof(RawSMDVector3I32) == 12, "RawSMDVector3I32 size mismatch");

struct RawSMDVertex32 {
    int32_t iX;
    int32_t iY;
    int32_t iZ;
    int32_t iNormalX;
    int32_t iNormalY;
    int32_t iNormalZ;
};
static_assert(sizeof(RawSMDVertex32) == 24, "RawSMDVertex32 size mismatch");

struct RawSMDTerrainVertex32 {
    int32_t iUnknown1;
    int32_t iUnknown2;
    int32_t iX;
    int32_t iY;
    int32_t iZ;
    int16_t sBlue;
    int16_t sGreen;
    int16_t sRed;
    int16_t sAlpha;
};
static_assert(sizeof(RawSMDTerrainVertex32) == 28, "RawSMDTerrainVertex32 size mismatch");

struct RawSMDFace32 {
    uint16_t saVertex[3];
    uint16_t sMaterial;
    float faUnknown[3][2];
    uint32_t pTextureLink;
};
static_assert(sizeof(RawSMDFace32) == 36, "RawSMDFace32 size mismatch");

struct RawSMDTerrainFace32 {
    int32_t iUnknown1;
    int32_t iUnknown2;
    uint16_t saVertex[3];
    uint16_t sMaterial;
    uint32_t pTextureLink;
    int16_t saNormal[4];
};
static_assert(sizeof(RawSMDTerrainFace32) == 28, "RawSMDTerrainFace32 size mismatch");

struct RawSMDTextureLink32 {
    float u[3];
    float v[3];
    int32_t iUnknown1;
    uint32_t pNext;
};
static_assert(sizeof(RawSMDTextureLink32) == 32, "RawSMDTextureLink32 size mismatch");

struct RawSMDLight32 {
    int32_t iType;
    int32_t iX;
    int32_t iY;
    int32_t iZ;
    int32_t iRange;
    int16_t sRed;
    int16_t sGreen;
    int16_t sBlue;
    int16_t sPad;
};
static_assert(sizeof(RawSMDLight32) == 28, "RawSMDLight32 size mismatch");

struct RawSMDKeyRotation32 {
    int32_t iFrame;
    float fX;
    float fY;
    float fZ;
    float fW;
};
static_assert(sizeof(RawSMDKeyRotation32) == 20, "RawSMDKeyRotation32 size mismatch");

struct RawSMDKeyPosition32 {
    int32_t iFrame;
    float fX;
    float fY;
    float fZ;
};
static_assert(sizeof(RawSMDKeyPosition32) == 16, "RawSMDKeyPosition32 size mismatch");

struct RawSMDKeyScale32 {
    int32_t iFrame;
    int32_t iX;
    int32_t iY;
    int32_t iZ;
};
static_assert(sizeof(RawSMDKeyScale32) == 16, "RawSMDKeyScale32 size mismatch");

struct RawSMDVertexPhysique32 {
    char szName[32];
};
static_assert(sizeof(RawSMDVertexPhysique32) == 32, "RawSMDVertexPhysique32 size mismatch");

struct RawSMDObject32 {
    int32_t iUnknown1;
    uint32_t paVertex;
    uint32_t paFace;
    uint32_t paTextureLink;
    uint32_t paPhysique;
    int32_t iaUnknown6[6];
    int32_t iaUnknown7[6];
    int32_t iaUnknown8[2];
    int32_t iaUnknown9[2];
    int32_t iVertexCount;
    int32_t iFaceCount;
    int32_t iTextureLinkCount;
    int32_t iUnknown10;
    int32_t iUnknown11;
    int32_t iUnknown12[9];
    int32_t iUnknown13[8];
    char szObjectName[32];
    char szParentObjectName[32];
    int32_t iUnknown14;
    RawSMDMatrixI32 sMatrixTM;
    RawSMDMatrixI32 sInvertedMatrixTM;
    RawSMDMatrixF32 sFrameMatrix;
    RawSMDMatrixI32 sRotationMatrix;
    RawSMDMatrixI32 sWorldMatrix;
    RawSMDMatrixI32 sLocalMatrix;
    int32_t iUnknown15;
    RawSMDQuaternion32 sRotationQuaternion;
    RawSMDVector3I32 sScalingVector;
    RawSMDVector3I32 sTranslationVector;
    uint32_t paKeyRotation;
    uint32_t paKeyPosition;
    uint32_t paKeyScale;
    uint32_t paRotation;
    int32_t iKeyRotationCount;
    int32_t iKeyPositionCount;
    int32_t iKeyScaleCount;
    RawSMDFrame32 aRotationFrame[32];
    RawSMDFrame32 aTranslationFrame[32];
    RawSMDFrame32 aScalingFrame[32];
    int32_t iFrameCount;
};
static_assert(sizeof(RawSMDObject32) == 2236, "RawSMDObject32 size mismatch");

struct RawSMDTerrain32 {
    int32_t iUnknown1;
    uint32_t aaArea[256][256];
    int32_t iUnknown3;
    int32_t iUnknown4;
    int32_t iObsolete1;
    int32_t iUnknown6;
    int32_t iUnknown7;
    uint32_t paVertex;
    uint32_t paFace;
    uint32_t paTextureLink;
    uint32_t paLight;
    uint32_t pcTextureManager;
    uint32_t pcAnims;
    uint32_t pcTextureMaterial;
    int32_t iVertexCount;
    int32_t iFaceCount;
    int32_t iTextureLinkCount;
    int32_t iLightCount;
    int32_t iUnknown15;
    int32_t iContrast;
    int32_t iBrightness;
    int32_t iSunLightDirectionX;
    int32_t iSunLightDirectionY;
    int32_t iSunLightDirectionZ;
    uint32_t pAreaBuffer;
    int32_t iAreaSize;
    int32_t iTerrainRectangleLeft;
    int32_t iTerrainRectangleTop;
    int32_t iTerrainRectangleRight;
    int32_t iTerrainRectangleBottom;
};
static_assert(sizeof(RawSMDTerrain32) == 262260, "RawSMDTerrain32 size mismatch");

struct RawINXLODGroup32 {
    int32_t iCount;
    char szaObjectName[4][16];
};
static_assert(sizeof(RawINXLODGroup32) == 68, "RawINXLODGroup32 size mismatch");

struct RawINXAnimationV1_32 {
    int32_t iType;
    int32_t iKey1;
    int32_t iStartFrame;
    int32_t iKey2;
    int32_t iEndFrame;
    int32_t iaEventFrame[4];
    int32_t iItemIndexCount;
    int16_t saItemIndex[26];
    uint32_t uClassFlag;
    uint8_t uaSkill[8];
    int32_t iAreaType;
    int32_t iLoop;
    uint8_t uaValue[4];
    int32_t iSubFileFrameNumber;
};
static_assert(sizeof(RawINXAnimationV1_32) == 120, "RawINXAnimationV1_32 size mismatch");

struct RawINXFileV1_32 {
    char szModelFileSMD[64];
    char szAnimationFileSMB[64];
    char szDeathFileINX[64];
    RawINXLODGroup32 sHighLODGroup;
    RawINXLODGroup32 sMediumLODGroup;
    RawINXLODGroup32 sLowLODGroup;
    RawINXAnimationV1_32 saAnimation[512];
    uint32_t uAnimationCount;
    int32_t iKey1;
    int32_t iKey2;
    char szAnimationFileINX[64];
    char szTalkFileINX[64];
    char szTalkAnimationFileSMB[64];
    RawINXAnimationV1_32 saTalkAnimation[30];
    uint32_t uTalkAnimationCount;
    int32_t iaTalkUnknown1[30];
    int32_t iaTalkUnknown2[100];
    int32_t iaTalkUnknown3[30];
    int32_t iaTalkUnknown4[2][100];
};
static_assert(sizeof(RawINXFileV1_32) == 67084, "RawINXFileV1_32 size mismatch");

struct RawINXAnimation32 {
    int32_t iType;
    int32_t iKey1;
    int32_t iStartFrame;
    int32_t iKey2;
    int32_t iEndFrame;
    int32_t iaEventFrame[4];
    int32_t iItemIndexCount;
    int16_t saItemIndex[52];
    uint32_t uClassFlag;
    uint8_t uaSkill[8];
    int32_t iAreaType;
    int32_t iLoop;
    uint8_t uaValue[4];
    int32_t iSubFileFrameNumber;
};
static_assert(sizeof(RawINXAnimation32) == 172, "RawINXAnimation32 size mismatch");

struct RawINXFile32 {
    char szModelFileSMD[64];
    char szAnimationFileSMB[64];
    char szDeathFileINX[64];
    RawINXLODGroup32 sHighLODGroup;
    RawINXLODGroup32 sMediumLODGroup;
    RawINXLODGroup32 sLowLODGroup;
    RawINXAnimation32 saAnimation[512];
    uint32_t uAnimationCount;
    int32_t iKey1;
    int32_t iKey2;
    char szAnimationFileINX[64];
    char szTalkFileINX[64];
    char szTalkAnimationFileSMB[64];
    RawINXAnimation32 saTalkAnimation[30];
    uint32_t uTalkAnimationCount;
    int32_t iaTalkUnknown1[30];
    int32_t iaTalkUnknown2[100];
    int32_t iaTalkUnknown3[30];
    int32_t iaTalkUnknown4[2][100];
};
static_assert(sizeof(RawINXFile32) == 95268, "RawINXFile32 size mismatch");

#pragma pack(pop)

// ============================================================================
// Lightweight Math & Coordinate Utilities (Row-Vector Convention matching PTV)
// ============================================================================
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

// Row-major 4x4 matrix used with row vectors: v_out = v_in * M.
// Notice: contiguous memory layout [row0, row1, row2, row3] is IDENTICAL to
// glTF 2.0's column-major layout for M^T (column vector convention: v_out = M^T * v_in).
struct Mat4 {
    float m[4][4] = {
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 1.0f}
    };
};

inline std::string SafeReadCString(const char* buf, size_t maxLen) {
    size_t len = 0;
    while (len < maxLen && buf[len] != '\0') {
        ++len;
    }
    return std::string(buf, len);
}

inline Vec3 Vec3Sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline Vec3 Vec3Add(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline Vec3 Vec3Scale(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}

inline float Vec3Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 Vec3Cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline float Vec3Len(const Vec3& v) {
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

inline Vec3 Vec3Normalize(const Vec3& v, const Vec3& fallback = {0.0f, 1.0f, 0.0f}) {
    const float len = Vec3Len(v);
    if (!std::isfinite(len) || len < 1e-8f) {
        return fallback;
    }
    return {v.x / len, v.y / len, v.z / len};
}

inline Mat4 Mat4Identity() {
    return Mat4{};
}

inline Mat4 Mat4FromRawI(const RawSMDMatrixI32& raw) {
    Mat4 out;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out.m[r][c] = static_cast<float>(raw.i[r][c]) / kPtFixedScale;
        }
    }
    // Enforce clean affine last column (raw integer matrices sometimes leave [3][3]=256 and others 0)
    out.m[0][3] = 0.0f;
    out.m[1][3] = 0.0f;
    out.m[2][3] = 0.0f;
    out.m[3][3] = 1.0f;
    return out;
}

inline Mat4 Mat4FromRawF(const RawSMDMatrixF32& raw) {
    Mat4 out;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out.m[r][c] = raw.f[r][c];
        }
    }
    out.m[0][3] = 0.0f;
    out.m[1][3] = 0.0f;
    out.m[2][3] = 0.0f;
    out.m[3][3] = 1.0f;
    return out;
}

inline Mat4 Mat4Mul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[row][k] * b.m[k][col];
            }
            r.m[row][col] = sum;
        }
    }
    return r;
}

inline Vec3 Mat4TransformPoint(const Vec3& p, const Mat4& M) {
    return {
        p.x * M.m[0][0] + p.y * M.m[1][0] + p.z * M.m[2][0] + M.m[3][0],
        p.x * M.m[0][1] + p.y * M.m[1][1] + p.z * M.m[2][1] + M.m[3][1],
        p.x * M.m[0][2] + p.y * M.m[1][2] + p.z * M.m[2][2] + M.m[3][2]
    };
}

inline Vec3 Mat4TransformDir(const Vec3& d, const Mat4& M) {
    return {
        d.x * M.m[0][0] + d.y * M.m[1][0] + d.z * M.m[2][0],
        d.x * M.m[0][1] + d.y * M.m[1][1] + d.z * M.m[2][1],
        d.x * M.m[0][2] + d.y * M.m[1][2] + d.z * M.m[2][2]
    };
}

inline bool Mat4Invert(const Mat4& src, Mat4& dst) {
    const float* m = &src.m[0][0];
    float inv[16];

    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] +
             m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] -
             m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] +
             m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] -
              m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];

    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] -
             m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] +
             m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] -
             m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] +
              m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];

    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] +
             m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] -
             m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] +
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] -
              m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];

    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
             m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
              m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!std::isfinite(det) || std::fabs(det) < 1e-12f) {
        dst = Mat4Identity();
        return false;
    }

    const float invDet = 1.0f / det;
    float* out = &dst.m[0][0];
    for (int i = 0; i < 16; ++i) {
        out[i] = inv[i] * invDet;
    }
    return true;
}

// Change of basis C: 3ds Max Right-Handed Z-up (x, y, z) -> glTF 2.0 Right-Handed Y-up (x, z, -y).
// det(C) = +1 (proper rotation -90 deg around X).
inline Mat4 BasisMaxToGltf() {
    Mat4 C{};
    C.m[0][0] = 1.0f; C.m[0][1] = 0.0f; C.m[0][2] = 0.0f; C.m[0][3] = 0.0f;
    C.m[1][0] = 0.0f; C.m[1][1] = 0.0f; C.m[1][2] = -1.0f; C.m[1][3] = 0.0f;
    C.m[2][0] = 0.0f; C.m[2][1] = 1.0f; C.m[2][2] = 0.0f; C.m[2][3] = 0.0f;
    C.m[3][0] = 0.0f; C.m[3][1] = 0.0f; C.m[3][2] = 0.0f; C.m[3][3] = 1.0f;
    return C;
}

inline Mat4 BasisGltfToMax() {
    Mat4 Ci{};
    Ci.m[0][0] = 1.0f; Ci.m[0][1] = 0.0f; Ci.m[0][2] = 0.0f; Ci.m[0][3] = 0.0f;
    Ci.m[1][0] = 0.0f; Ci.m[1][1] = 0.0f; Ci.m[1][2] = 1.0f; Ci.m[1][3] = 0.0f;
    Ci.m[2][0] = 0.0f; Ci.m[2][1] = -1.0f; Ci.m[2][2] = 0.0f; Ci.m[2][3] = 0.0f;
    Ci.m[3][0] = 0.0f; Ci.m[3][1] = 0.0f; Ci.m[3][2] = 0.0f; Ci.m[3][3] = 1.0f;
    return Ci;
}

// Convert 3ds Max position (in PT units) -> glTF position (in meters).
inline Vec3 MaxToGltfPos(const Vec3& maxPos, float meterScale) {
    return {maxPos.x * meterScale, maxPos.z * meterScale, -maxPos.y * meterScale};
}

inline Vec3 MaxToGltfDir(const Vec3& maxDir) {
    return {maxDir.x, maxDir.z, -maxDir.y};
}

// Convert PTV Stage World LH Y-up position (in PT units) -> glTF RH Y-up position (in meters).
inline Vec3 PtWorldToGltfPos(const Vec3& ptPos, float meterScale) {
    return {ptPos.x * meterScale, ptPos.y * meterScale, -ptPos.z * meterScale};
}

inline Vec3 PtWorldToGltfDir(const Vec3& ptDir) {
    return {ptDir.x, ptDir.y, -ptDir.z};
}

// Convert a 3ds Max row-vector transform matrix (translation in PT units) to glTF (translation in meters).
inline Mat4 MaxMatrixToGltf(const Mat4& maxMat, float meterScale) {
    Mat4 g = Mat4Mul(Mat4Mul(BasisGltfToMax(), maxMat), BasisMaxToGltf());
    g.m[3][0] *= meterScale;
    g.m[3][1] *= meterScale;
    g.m[3][2] *= meterScale;
    g.m[0][3] = 0.0f;
    g.m[1][3] = 0.0f;
    g.m[2][3] = 0.0f;
    g.m[3][3] = 1.0f;
    return g;
}

// Construct row-vector rotation matrix from PTV quaternion (EXEMatrixFromQuaterion in EXEMatrix.cpp:401).
inline Mat4 PtMatrixFromQuat(float x, float y, float z, float w) {
    const float xx = x * x, yy = y * y, zz = z * z;
    const float xy = x * y, xz = x * z, yz = y * z;
    const float wx = w * x, wy = w * y, wz = w * z;

    Mat4 s = Mat4Identity();
    s.m[0][0] = 1.0f - 2.0f * (yy + zz);
    s.m[0][1] = 2.0f * (xy - wz);
    s.m[0][2] = 2.0f * (xz + wy);

    s.m[1][0] = 2.0f * (xy + wz);
    s.m[1][1] = 1.0f - 2.0f * (xx + zz);
    s.m[1][2] = 2.0f * (yz - wx);

    s.m[2][0] = 2.0f * (xz - wy);
    s.m[2][1] = 2.0f * (yz + wx);
    s.m[2][2] = 1.0f - 2.0f * (xx + yy);
    return s;
}

// Decompose a glTF row-vector matrix (whose transpose is the glTF column-vector matrix)
// into glTF TRS: translation, unit quaternion (x,y,z,w), scale.
inline void DecomposeGltfTRS(const Mat4& rowMat, Vec3& outT, Vec4& outQ, Vec3& outS) {
    outT = {rowMat.m[3][0], rowMat.m[3][1], rowMat.m[3][2]};

    // Rows 0,1,2 of rowMat are columns 0,1,2 of column-vector M_col = rowMat^T.
    Vec3 c0 = {rowMat.m[0][0], rowMat.m[0][1], rowMat.m[0][2]};
    Vec3 c1 = {rowMat.m[1][0], rowMat.m[1][1], rowMat.m[1][2]};
    Vec3 c2 = {rowMat.m[2][0], rowMat.m[2][1], rowMat.m[2][2]};

    float sx = Vec3Len(c0);
    float sy = Vec3Len(c1);
    float sz = Vec3Len(c2);

    if (sx < 1e-7f) sx = 1.0f;
    if (sy < 1e-7f) sy = 1.0f;
    if (sz < 1e-7f) sz = 1.0f;

    Vec3 r0 = Vec3Scale(c0, 1.0f / sx);
    Vec3 r1 = Vec3Scale(c1, 1.0f / sy);
    Vec3 r2 = Vec3Scale(c2, 1.0f / sz);

    // Handle reflection (det < 0) by negating one scale axis so rotation is proper SO(3).
    const float det = Vec3Dot(Vec3Cross(r0, r1), r2);
    if (det < 0.0f) {
        sx = -sx;
        r0 = Vec3Scale(r0, -1.0f);
    }

    // Re-orthonormalize (Gram-Schmidt) to absorb fixed-point quantization drift.
    r0 = Vec3Normalize(r0, {1.0f, 0.0f, 0.0f});
    r1 = Vec3Normalize(Vec3Sub(r1, Vec3Scale(r0, Vec3Dot(r0, r1))), {0.0f, 1.0f, 0.0f});
    r2 = Vec3Cross(r0, r1);

    outS = {sx, sy, sz};

    // Column-vector rotation matrix R has columns (r0, r1, r2), so:
    // R(row, col) = [r0.x r1.x r2.x; r0.y r1.y r2.y; r0.z r1.z r2.z]
    const float m00 = r0.x, m01 = r1.x, m02 = r2.x;
    const float m10 = r0.y, m11 = r1.y, m12 = r2.y;
    const float m20 = r0.z, m21 = r1.z, m22 = r2.z;

    const float trace = m00 + m11 + m22;
    float qx, qy, qz, qw;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        qw = 0.25f * s;
        qx = (m21 - m12) / s;
        qy = (m02 - m20) / s;
        qz = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        qw = (m21 - m12) / s;
        qx = 0.25f * s;
        qy = (m01 + m10) / s;
        qz = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        qw = (m02 - m20) / s;
        qx = (m01 + m10) / s;
        qy = 0.25f * s;
        qz = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        qw = (m10 - m01) / s;
        qx = (m02 + m20) / s;
        qy = (m12 + m21) / s;
        qz = 0.25f * s;
    }

    const float qlen = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (qlen > 1e-8f && std::isfinite(qlen)) {
        outQ = {qx / qlen, qy / qlen, qz / qlen, qw / qlen};
    } else {
        outQ = {0.0f, 0.0f, 0.0f, 1.0f};
    }
}

// Reconstruct glTF row-vector matrix from TRS (for mathematical invariant unit tests).
inline Mat4 ComposeGltfTRS(const Vec3& t, const Vec4& q, const Vec3& s) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    const float xx = x * x, yy = y * y, zz = z * z;
    const float xy = x * y, xz = x * z, yz = y * z;
    const float wx = w * x, wy = w * y, wz = w * z;

    // Column-vector rotation R:
    // col0 = (1-2(yy+zz), 2(xy+wz), 2(xz-wy))
    // col1 = (2(xy-wz), 1-2(xx+zz), 2(yz+wx))
    // col2 = (2(xz+wy), 2(yz-wx), 1-2(xx+yy))
    // Stored as rows 0, 1, 2 of row-vector matrix (which is M_col^T).
    Mat4 r = Mat4Identity();
    r.m[0][0] = (1.0f - 2.0f * (yy + zz)) * s.x;
    r.m[0][1] = (2.0f * (xy + wz)) * s.x;
    r.m[0][2] = (2.0f * (xz - wy)) * s.x;

    r.m[1][0] = (2.0f * (xy - wz)) * s.y;
    r.m[1][1] = (1.0f - 2.0f * (xx + zz)) * s.y;
    r.m[1][2] = (2.0f * (yz + wx)) * s.y;

    r.m[2][0] = (2.0f * (xz + wy)) * s.z;
    r.m[2][1] = (2.0f * (yz - wx)) * s.z;
    r.m[2][2] = (1.0f - 2.0f * (xx + yy)) * s.z;

    r.m[3][0] = t.x;
    r.m[3][1] = t.y;
    r.m[3][2] = t.z;
    return r;
}

}  // namespace ptv
