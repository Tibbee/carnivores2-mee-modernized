// ==========================================================================
// GLUtils.h: Shared helpers for OpenGL renderer files
// ==========================================================================

#pragma once

#include "Core/MathTypes.h"
#include "Core/Constants.h"
#include "Core/EngineAPI.h"
#include "Core/TerrainFog.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#ifdef _gl
#include "glad/glad.h"
#endif

#ifdef _gl
// Shared GL module handle
extern HMODULE libGL;
#endif

// ---------- constants ----------
constexpr float kModelNearClip = -16.0f;

// Depth-range slice the viewmodel is drawn into. The weapon body and its
// specular/env-map overlays are the SAME triangles at the SAME depth, so
// they must be drawn under the SAME glDepthRange: a range mismatch makes
// the overlay's window depth 20x the stored value, and GL_LEQUAL silently
// discards every overlay fragment. Keep all three call sites on this
// constant, and restore (0, 1) when the viewmodel block ends.
constexpr double kViewmodelDepthRangeMax = 0.05;

// ---------- structs ----------
struct FogSample
{
    float amount;
    Vector3d color;
};

struct ModelClipVertex
{
    Vector3d position;
    Vector2df uv;
    float light;
};

// ---------- function declarations ----------
#ifdef _gl
void* glad_get_proc(const char* name);
GLuint CompileShader(GLenum type, const char* source);
GLuint LinkProgram(GLuint vertexShader, GLuint fragmentShader);
#endif

Vector3d DecodeFogColor(int rgb);
Vector3d DecodeFogColorBGR(int rgb);
// sun-angle fog colour shift (warm/dim by sun elevation + visibility).
// Shared by the terrain fog colour (GetFogColorForMapPoint) and the
// model/water fog colour (CalcFogLevel -> CurFogColor) so the SAME
// shift reaches all three paths.  Pass sunLight <= 0.1f (or 0.0f)
// to skip the shift.  Deterministic in (fogRGB, sunLight), so calling
// it per vertex/per corner still yields a per-volume-uniform result.
int ApplySunFogColourShift(int fogRGB, float sunLight);
Vector3d GetFogColor();
Vector3d GetDistanceFogColor();
int GetFogIndexForMapPoint(int mapX, int mapY);
inline Vector2df DecodeLegacyFaceUV(float tx, float ty, int texHeight)
{
    const float h = static_cast<float>((texHeight > 1) ? texHeight : 1);
    return { tx / 256.0f, ty / h };
}

inline Vector3d TransformModelVertex(const TPoint3d& source, float x0, float y0, float z0, float cosYaw, float sinYaw, float cosPitch, float sinPitch)
{
    Vector3d outPos;
    outPos.x = source.x * cosYaw + source.z * sinYaw + x0;
    const float vz = source.z * cosYaw - source.x * sinYaw;
    outPos.y = source.y * cosPitch - vz * sinPitch + y0;
    outPos.z = vz * cosPitch + source.y * sinPitch + z0;
    return outPos;
}

inline bool ShouldCullModelFace(WORD flags, const Vector3d& p0, const Vector3d& p1, const Vector3d& p2)
{
    if ((flags & (sfDarkBack | sfNeedVC)) == 0) {
        return false;
    }

    const Vector3d edge1 = {p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
    const Vector3d edge2 = {p2.x - p0.x, p2.y - p0.y, p2.z - p0.z};
    const Vector3d normal = {
        edge1.y * edge2.z - edge1.z * edge2.y,
        edge1.z * edge2.x - edge1.x * edge2.z,
        edge1.x * edge2.y - edge1.y * edge2.x
    };

    const float facing = normal.x * p0.x + normal.y * p0.y + normal.z * p0.z;
    return facing < 0.0f;
}
float DistanceToWaterPlane(const Vector3d& position);
ModelClipVertex InterpolateClipVertex(const ModelClipVertex& a, const ModelClipVertex& b, float t);
void ClipTriangleAgainstWater(const ModelClipVertex& a,
    const ModelClipVertex& b,
    const ModelClipVertex& c,
    std::vector<ModelClipVertex>& output);

// Ensure the scene-copy texture exists and matches window size
#ifdef _gl
void EnsureNightSceneTex(GLuint& tex, int& texW, int& texH, int winW, int winH);
#endif
WORD Conv565to555(WORD c);

// Clipping / fog helpers. Point is camera-relative WORLD space (before
// camera rotation). The full sampler includes CPU horizon fog for consumers
// without shader distance fog (screen-space particles). World models and
// shadows use the pocket-only sampler because their fragment shader applies
// the common distance ramp.
FogSample SampleFogAtPoint(const Vector3d& point, bool disableFog);
FogSample SamplePocketFogAtPoint(const Vector3d& point, bool disableFog);

// Single implementation for the public APIs and hot exact/legacy model loops.
// The compile-time policy removes CPU horizon work from shader-fog consumers.
template<bool DistanceFallback>
__forceinline FogSample SampleFogAtPointInline(const Vector3d& point, bool disableFog)
{
    if (disableFog) {
        return {0.0f, GetDistanceFogColor()};
    }

    // Preserve the existing underwater model treatment.
    if (IsUnderwater()) {
        float d = VectorLength(point);
        const TFogEntity& fog = FogsList[127];
        float fla = -(point.y + CameraY - fog.YBegin * ctHScale) / ctHScale;
        float flb = -(CameraY - fog.YBegin * ctHScale) / ctHScale;
        float fl = 0.0f;
        if (!(fla < 0.0f && flb < 0.0f)) {
            if (fla < 0.0f) { d *= flb / (flb - fla); fla = 0.0f; }
            if (flb < 0.0f) { d *= fla / (fla - flb); flb = 0.0f; }
            fl = std::clamp((fla + flb) * (d + fog.Transp * 0.5f) / fog.Transp,
                            0.0f, fog.FLimit);
        }

        if (fl <= 0.0f) {
            fl = (d + fog.Transp * 0.5f) / fog.Transp;
        }

        static bool uwInit = false;
        static float uwLastDepth = -1.0f;
        static float uwExt35 = 0.0f;
        static float uwExt20 = 0.0f;
        if (!uwInit || CameraWaterDepthFactor != uwLastDepth) {
            uwExt35 = 1.0f - std::exp(-CameraWaterDepthFactor * 3.5f);
            uwExt20 = 1.0f - std::exp(-CameraWaterDepthFactor * 2.0f);
            uwLastDepth = CameraWaterDepthFactor;
            uwInit = true;
        }

        fl *= 1.0f + uwExt35 * 0.5f;

        const float vertDepth = (std::max)(0.0f, fog.YBegin * ctHScale - (point.y + CameraY));
        const float vertFactor = std::clamp(vertDepth / 512.0f, 0.0f, 1.0f);
        fl *= 1.0f + vertFactor * 2.5f;

        const float capBoost = uwExt20 * 50.0f;
        fl = (std::min)(fl, fog.FLimit + capBoost);

        const float amount = std::clamp(fl / 255.0f, 0.0f, (fog.FLimit + capBoost) / 255.0f);
        return {amount, DecodeFogColorBGR(fog.fogRGB)};
    }

    if (FOGON) {
        const int worldX = static_cast<int>(point.x + CameraX);
        const int worldZ = static_cast<int>(point.z + CameraZ);
        const int mapFogIndex = FogsMap[(worldZ >> 9) & 511][(worldX >> 9) & 511];
        // Preserve zero-index camera-pocket traversal, but skip the otherwise
        // side-effect-free CalcFogLevel clear-cell return.
        if (mapFogIndex != 0 || CAMERAINFOG) {
            const float amount = std::clamp(CalcFogLevel(point, mapFogIndex) / 255.0f, 0.0f, 1.0f);
            if (amount > 0.0f) {
                return {amount, DecodeFogColor(CurFogColor)};
            }
        }
    }

    if constexpr (!DistanceFallback) {
        return {0.0f, GetDistanceFogColor()};
    } else {
        const float d = VectorLength(point);
        const float fogDistance = static_cast<float>(ctViewR) * 256.0f;
        const float fogFadeStart = static_cast<float>(ctViewR) * 192.0f;
        const float fadeRange = fogDistance - fogFadeStart;
        const float distanceFog = std::clamp(
            (d - fogFadeStart) / (fadeRange > 1.0f ? fadeRange : 1.0f), 0.0f, 1.0f);
        return {distanceFog, GetDistanceFogColor()};
    }
}

// Terrain / water helpers
inline float VertexDistanceSq(const Vector3d& point)
{
    return point.x * point.x + point.y * point.y + point.z * point.z;
}

// Phase 5: overload with cached isUnderwater to avoid per-call global load.
inline float CalcTerrainAlpha(float distanceSq, float fadeStart, float fadeStartSq, float fadeEnd, bool isUnderwater)
{
    (void)fadeStart;
    if (isUnderwater) {
        return 1.0f;
    }

    if (distanceSq <= fadeStartSq) {
        return 1.0f;
    }

    const float maxDist = fadeEnd + 765.0f;
    const float maxDistSq = maxDist * maxDist;
    if (distanceSq >= maxDistSq) {
        return 0.0f;
    }

    const float distance = std::sqrt(distanceSq);
    const float fadeZone = maxDist - fadeEnd;
    const float t = std::clamp((distance - fadeEnd) / fadeZone, 0.0f, 1.0f);
    if (fadeZone < 256.0f) {
        return 1.0f - t;
    }
    return 1.0f - (t * t * (3.0f - 2.0f * t));
}

inline float CalcTerrainAlpha(float distanceSq, float fadeStart, float fadeStartSq, float fadeEnd)
{
    return CalcTerrainAlpha(distanceSq, fadeStart, fadeStartSq, fadeEnd, IsUnderwater());
}

inline float GetTerrainFogAmountForMapPoint(int fogIndex, int legacyFog, bool isUnderwater)
{
    return ResolveTerrainFogAmount(fogIndex, legacyFog, FOGON != 0,
        isUnderwater, CAMERAINFOG != 0, CameraFogI);
}

inline float GetTerrainFogAmountForMapPoint(int fogIndex, int legacyFog)
{
    return GetTerrainFogAmountForMapPoint(fogIndex, legacyFog, IsUnderwater());
}
