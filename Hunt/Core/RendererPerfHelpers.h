// RendererPerfHelpers.h: pure CPU/GPU-parity helpers for renderer optimizations.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

inline void OrientationYawCosSin(float camCos, float camSin, int orientation,
                                 float& outCos, float& outSin) noexcept
{
    switch (orientation & 3) {
    case 1:
        outCos = -camSin;
        outSin = camCos;
        break;
    case 2:
        outCos = -camCos;
        outSin = -camSin;
        break;
    case 3:
        outCos = camSin;
        outSin = -camCos;
        break;
    default:
        outCos = camCos;
        outSin = camSin;
        break;
    }
}

inline void BuildCloudShadowDeltaLUT(const unsigned char* skyMap128x128,
                                     int skyDt, int kx, int ky,
                                     unsigned char (&out)[128][128]) noexcept
{
    const int invKx = 256 - kx;
    const int invKy = 256 - ky;
    for (int sy = 0; sy < 128; ++sy) {
        const int shmy = (sy + skyDt) & 127;
        const int row0 = shmy * 128;
        const int row1 = ((shmy + 1) & 127) * 128;
        for (int sx = 0; sx < 128; ++sx) {
            const int shmx = (sx + skyDt) & 127;
            const int nextX = (shmx + 1) & 127;
            const int db1 = skyMap128x128[row0 + shmx];
            const int db2 = skyMap128x128[row0 + nextX];
            const int db3 = skyMap128x128[row1 + shmx];
            const int db4 = skyMap128x128[row1 + nextX];
            int db = (db1 * invKx + db2 * kx) * invKy +
                     (db3 * invKx + db4 * kx) * ky;
            db >>= 17;
            db -= 40;
            if (db < 0) db = 0;
            if (db > 48) db = 48;
            out[sy][sx] = static_cast<unsigned char>(db);
        }
    }
}

// Mirrors shaders/instanced_model.vert mode 3 bilinear lookup against the
// 256x256 even-stride VMap.Light byte grid.
inline float SampleGlobalGroundLightGrid(const uint8_t* packedGrid256x256,
                                         float originOffsetX, float originOffsetZ,
                                         float localX, float localZ,
                                         int orientation) noexcept
{
    float rotX = localX;
    float rotZ = localZ;
    switch (orientation & 3) {
    case 1:
        rotX = localZ;
        rotZ = -localX;
        break;
    case 2:
        rotX = -localX;
        rotZ = -localZ;
        break;
    case 3:
        rotX = -localZ;
        rotZ = localX;
        break;
    default:
        break;
    }

    const float gx = std::floor(originOffsetX + rotX);
    const float gz = std::floor(originOffsetZ + rotZ);
    const int cx = std::clamp(static_cast<int>(std::floor(gx / 512.0f)), 0, 254);
    const int cz = std::clamp(static_cast<int>(std::floor(gz / 512.0f)), 0, 254);
    const float ux = (gx - static_cast<float>(cx) * 512.0f) / 512.0f;
    const float uz = (gz - static_cast<float>(cz) * 512.0f) / 512.0f;

    const auto fetch = [packedGrid256x256](int col, int row) -> float {
        return static_cast<float>(packedGrid256x256[row * 256 + col]) / 255.0f;
    };
    const float l00 = fetch(cx, cz);
    const float l10 = fetch(cx + 1, cz);
    const float l01 = fetch(cx, cz + 1);
    const float l11 = fetch(cx + 1, cz + 1);
    const float top = l00 + (l10 - l00) * ux;
    const float bottom = l01 + (l11 - l01) * ux;
    return std::clamp(top + (bottom - top) * uz, 0.0f, 1.0f);
}

// Map a screen pixel coordinate (px, py in GL bottom-left viewport space)
// to a 1x1 pixel quad in clip NDC [-1, 1] for async sun occlusion queries.
inline void BuildSunOcclusionQuadNDC(int px, int py, int winW, int winH,
                                     float& x0, float& y0, float& x1, float& y1) noexcept
{
    const int clampedX = std::clamp(px, 0, (std::max)(winW - 1, 0));
    const int clampedY = std::clamp(py, 0, (std::max)(winH - 1, 0));
    const float invW = winW > 0 ? (2.0f / static_cast<float>(winW)) : 0.0f;
    const float invH = winH > 0 ? (2.0f / static_cast<float>(winH)) : 0.0f;
    x0 = static_cast<float>(clampedX) * invW - 1.0f;
    x1 = static_cast<float>(clampedX + 1) * invW - 1.0f;
    y0 = static_cast<float>(clampedY) * invH - 1.0f;
    y1 = static_cast<float>(clampedY + 1) * invH - 1.0f;
}

inline float ResolveSunOcclusionSamples(uint32_t samplesPassed, int pointCount, int msaaSamples) noexcept
{
    const int safePoints = pointCount > 0 ? pointCount : 1;
    const int safeMsaa = msaaSamples > 0 ? msaaSamples : 1;
    const float maxSamples = static_cast<float>(safePoints) * static_cast<float>(safeMsaa);
    return std::clamp(static_cast<float>(samplesPassed) / maxSamples, 0.0f, 1.0f);
}

struct GpuFogEntityPacked {
    float yBeginScaled;
    float effectiveTransp;
    float fLimit;
    float pad0;
    float r;
    float g;
    float b;
    float terrainRgbPacked;
};
static_assert(sizeof(GpuFogEntityPacked) == 32, "GpuFogEntityPacked must match std140 vec4[2]");

inline float ComputePocketFogBreatheFactor(int fogIndex, int realTime) noexcept
{
    if (fogIndex <= 0 || fogIndex >= 127) {
        return 1.0f;
    }
    const float period = 8.0f + static_cast<float>(fogIndex & 7);
    const float phase = static_cast<float>(fogIndex) * 137.5f;
    return 1.0f + 0.08f * std::sin(static_cast<float>(realTime) / (period * 60.0f) + phase);
}

// Mirrors shaders/instanced_model.vert Mode 4 pocket-fog evaluation.
inline float EvaluateGpuPocketFogAmount(float worldX, float worldY, float worldZ,
                                        float camX, float camY, float camZ,
                                        float hScale, bool fogOn,
                                        int mapFogIdx, bool cameraInFog, int cameraFogIdx,
                                        uint8_t terrainHeightByte,
                                        const GpuFogEntityPacked* entities,
                                        int& outResolvedFogIndex) noexcept
{
    if (!fogOn || !entities) {
        outResolvedFogIndex = 0;
        return 0.0f;
    }

    int cf = mapFogIdx;
    bool vinfog = true;
    if (cf == 0 && cameraInFog) {
        cf = cameraFogIdx;
        vinfog = false;
    }
    outResolvedFogIndex = cf;
    if (cf <= 0 || cf == 127 || cf >= 256) {
        return 0.0f;
    }

    const GpuFogEntityPacked& e = entities[cf];
    const bool modulated = cf < 127;
    float fogFloorY = e.yBeginScaled;
    if (modulated) {
        const float heightDelta = static_cast<float>(terrainHeightByte) - e.yBeginScaled / hScale;
        fogFloorY += std::clamp(heightDelta * 0.15f, -2.0f, 2.0f) * hScale;
    }

    float fla = -(worldY - fogFloorY) / hScale;
    if (!vinfog && fla > 0.0f) {
        fla = 0.0f;
    }

    float flb = -(camY - fogFloorY) / hScale;
    if (!cameraInFog || cf != cameraFogIdx) {
        flb = (std::min)(flb, 0.0f);
    }

    if (fla < 0.0f && flb < 0.0f) {
        return 0.0f;
    }

    const float dx = worldX - camX;
    const float dy = worldY - camY;
    const float dz = worldZ - camZ;
    float d = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (fla < 0.0f) {
        d *= flb / (flb - fla);
        fla = 0.0f;
    }
    if (flb < 0.0f) {
        if (modulated && fla > 0.0f) {
            const float viewRatio = std::fabs(flb) / (std::max)(fla, 1.0f);
            const float columnBoost = (std::min)(viewRatio * 0.3f, 2.0f);
            fla *= (1.0f + columnBoost);
        }
        d *= fla / (fla - flb);
        flb = 0.0f;
    }

    const float effT = (std::max)(e.effectiveTransp, 1e-4f);
    float fl = (fla + flb) * ((d + effT * 0.5f) / effT);
    if (modulated && flb > 0.0f && fla > 0.0f) {
        const float opacity = std::clamp(fl / (std::max)(e.fLimit, 1e-4f), 0.0f, 1.0f);
        fl *= 1.0f + 0.6f * (1.0f - opacity);
    }

    const float capped = (std::min)(fl, e.fLimit);
    return std::clamp(capped / 255.0f, 0.0f, 1.0f);
}

inline int ComputeTerrainVertexLight(uint8_t lmapValue, uint8_t cloudDeltaValue,
                                     bool cloudsEnabled) noexcept
{
    const int db = cloudsEnabled ? static_cast<int>(cloudDeltaValue) : 0;
    return (std::max)(64, static_cast<int>(lmapValue) - db);
}
