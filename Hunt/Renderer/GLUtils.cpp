// ==========================================================================
// GLUtils.cpp: Shared helper implementations for OpenGL renderer
// ==========================================================================

#include "Hunt.h"
#include "GLRenderer.h"
#include "Renderer/GLUtils.h"
#include "Core/TerrainFog.h"
#include "Core/NightLighting.h"

#ifdef _gl

#include "glad/glad.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

HMODULE libGL = nullptr;

void* glad_get_proc(const char* name)
{
    void* p = (void*)wglGetProcAddress(name);
    if (p == 0 || p == (void*)0x1 || p == (void*)0x2 || p == (void*)0x3 || p == (void*)-1) {
        p = (void*)GetProcAddress(libGL, name);
    }
    return p;
}

GLuint CompileShader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        infoLog[sizeof(infoLog) - 1] = '\0';
        LOG_ERROR("Shader compilation failed: %s", infoLog);
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint LinkProgram(GLuint vertexShader, GLuint fragmentShader)
{
    GLuint program = glCreateProgram();
    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);

    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetProgramInfoLog(program, sizeof(infoLog), nullptr, infoLog);
        infoLog[sizeof(infoLog) - 1] = '\0';
        LOG_ERROR("Program linking failed: %s", infoLog);
        glDeleteProgram(program);
        return 0;
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    return program;
}

Vector3d DecodeFogColor(int rgb)
{
    return {
        static_cast<float>(rgb & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f
    };
}

Vector3d DecodeFogColorBGR(int rgb)
{
    return {
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(rgb & 0xFF) / 255.0f
    };
}

// Sun-angle fog colour shift: warm by sun elevation (warmth)
// and dimmed by low sun visibility (shadowDim).  Factored out of the
// inline CalcFogLevel block so the SAME shift is applied to BOTH the
// terrain fog colour (via GetFogColorForMapPoint) and the model/water
// fog colour (via CurFogColor in CalcFogLevel).  Called per fog volume
// (per corner at most), so the result is uniform across a volume's
// vertices, not per-vertex.  sunLight is GLRenderer::GetSunLight();
// pass 0.0f to skip the shift entirely.
int ApplySunFogColourShift(int fogRGB, float sunLight)
{
    // Moonlight must not inherit the golden sunlight palette. Classic/NV
    // retain the previous fog treatment; software never calls this helper.
    if (sunLight <= 0.1f || UseMoonlitNight(OptDayNight, NightVisionOn != 0)) {
        return fogRGB;
    }
    // Sun elevation is constant for the fixed sun position; hoist the sqrt
    // out of the (per-volume) call path, it is a compile-time constant.
    static const float kSunElevation =
        4048.0f / std::sqrt(2048.0f * 2048.0f + 4048.0f * 4048.0f + 2048.0f * 2048.0f);
    const float warmth       = std::clamp(1.0f - kSunElevation, 0.0f, 0.5f);
    const float rBoost       = 1.0f + warmth * 0.15f;
    const float gBoost       = 1.0f + warmth * 0.05f;
    const float bBoost       = 1.0f - warmth * 0.10f;
    const float sunVisibility = std::clamp(sunLight / kMaxSunLight, 0.0f, 1.0f);
    const float shadowDim    = 0.6f + 0.4f * sunVisibility;
    const float r = static_cast<float>(fogRGB & 0xFF) / 255.0f;
    const float g = static_cast<float>((fogRGB >> 8) & 0xFF) / 255.0f;
    const float b = static_cast<float>((fogRGB >> 16) & 0xFF) / 255.0f;
    const int sr = static_cast<int>(std::min(1.0f, r * rBoost * shadowDim) * 255.0f) & 0xFF;
    const int sg = static_cast<int>(std::min(1.0f, g * gBoost * shadowDim * 0.9f) * 255.0f) & 0xFF;
    const int sb = static_cast<int>(std::max(0.0f, b * bBoost * shadowDim * 0.8f) * 255.0f) & 0xFF;
    return sr | (sg << 8) | (sb << 16);
}

Vector3d GetFogColor()
{
    if (IsUnderwater() && FogsList[127].fogRGB) {
        return DecodeFogColorBGR(FogsList[127].fogRGB);
    }

    if (CAMERAINFOG && CameraFogI > 0) {
        return DecodeFogColor(FogsList[CameraFogI].fogRGB);
    }

    return {
        static_cast<float>(SkyR) / 255.0f,
        static_cast<float>(SkyG) / 255.0f,
        static_cast<float>(SkyB) / 255.0f
    };
}

Vector3d GetDistanceFogColor()
{
    if (IsUnderwater() && FogsList[127].fogRGB) {
        return DecodeFogColorBGR(FogsList[127].fogRGB);
    }

    return {
        static_cast<float>(SkyR) / 255.0f,
        static_cast<float>(SkyG) / 255.0f,
        static_cast<float>(SkyB) / 255.0f
    };
}

int GetFogIndexForMapPoint(int mapX, int mapY)
{
    const int fogX = (mapX & (ctMapSize - 1)) >> 1;
    const int fogY = (mapY & (ctMapSize - 1)) >> 1;
    return FogsMap[fogY][fogX];
}

float DistanceToWaterPlane(const Vector3d& position)
{
    const float dx = position.x - waterclipbase.x;
    const float dy = position.y - waterclipbase.y;
    const float dz = position.z - waterclipbase.z;
    return dx * ClipW.nv.x + dy * ClipW.nv.y + dz * ClipW.nv.z;
}

ModelClipVertex InterpolateClipVertex(const ModelClipVertex& a, const ModelClipVertex& b, float t)
{
    return {
        { a.position.x + (b.position.x - a.position.x) * t,
          a.position.y + (b.position.y - a.position.y) * t,
          a.position.z + (b.position.z - a.position.z) * t },
        { a.uv.x + (b.uv.x - a.uv.x) * t,
          a.uv.y + (b.uv.y - a.uv.y) * t },
        a.light + (b.light - a.light) * t
    };
}

void ClipTriangleAgainstWater(const ModelClipVertex& a,
    const ModelClipVertex& b,
    const ModelClipVertex& c,
    std::vector<ModelClipVertex>& output)
{
    output.clear();
    output.reserve(4);

    const std::array<ModelClipVertex, 3> input = {a, b, c};

    const float da = DistanceToWaterPlane(a.position);
    const float db = DistanceToWaterPlane(b.position);
    const float dc = DistanceToWaterPlane(c.position);

    const bool aIn = da >= 0.0f;
    const bool bIn = db >= 0.0f;
    const bool cIn = dc >= 0.0f;

    const int inCount = (aIn ? 1 : 0) + (bIn ? 1 : 0) + (cIn ? 1 : 0);

    auto emit = [&](const ModelClipVertex& v) {
        output.push_back(v);
    };

    auto clipEdge = [&](const ModelClipVertex& v1, const ModelClipVertex& v2, float d1, float d2) -> ModelClipVertex {
        const float t = d1 / (d1 - d2);
        return InterpolateClipVertex(v1, v2, t);
    };

    if (inCount == 3) {
        emit(a); emit(b); emit(c);
    } else if (inCount == 2) {
        const ModelClipVertex *in1, *in2, *out1;
        float d_in1, d_in2, d_out1;
        if (!aIn) { out1 = &a; d_out1 = da; in1 = &b; d_in1 = db; in2 = &c; d_in2 = dc; }
        else if (!bIn) { out1 = &b; d_out1 = db; in1 = &a; d_in1 = da; in2 = &c; d_in2 = dc; }
        else { out1 = &c; d_out1 = dc; in1 = &a; d_in1 = da; in2 = &b; d_in2 = db; }
        emit(*in1);
        emit(*in2);
        emit(clipEdge(*in1, *out1, d_in1, d_out1));
        emit(clipEdge(*in2, *out1, d_in2, d_out1));
    } else if (inCount == 1) {
        const ModelClipVertex *in1, *out1, *out2;
        float d_in1, d_out1, d_out2;
        if (aIn) { in1 = &a; d_in1 = da; out1 = &b; d_out1 = db; out2 = &c; d_out2 = dc; }
        else if (bIn) { in1 = &b; d_in1 = db; out1 = &a; d_out1 = da; out2 = &c; d_out2 = dc; }
        else { in1 = &c; d_in1 = dc; out1 = &a; d_out1 = da; out2 = &b; d_out2 = db; }
        emit(*in1);
        emit(clipEdge(*in1, *out1, d_in1, d_out1));
        emit(clipEdge(*in1, *out2, d_in1, d_out2));
    }
}

void BindNightSceneTex(GLuint& tex, int& texW, int& texH, int winW, int winH)
{
    const bool newTexture = tex == 0;
    if (newTexture) glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (newTexture) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // Linear sampling: the centre tap is 1:1 either way, but the night-
        // vision halation taps read offset texels and would look blocky with
        // nearest filtering.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    if (newTexture || texW != winW || texH != winH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, winW, winH, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        texW = winW;
        texH = winH;
    }
}

WORD Conv565to555(WORD c)
{
    int r = (c >> 11) & 0x1F;
    int g = (c >> 5) & 0x3F;
    int b = c & 0x1F;
    return (r << 10) | ((g >> 1) << 5) | b;
}

#endif // _gl
