// Hidden-context probe for the production night-vision shader.
//
// Unit tests pin the reference maths; this compiles the real
// shaders/night_vision.* pair and compares rendered pixels against
// Hunt/Core/NightVision.h, including the property the additive overlay could
// not have: black input renders black even at maximum gain, lift and grain.
// No game, assets, focus or OS input is used.

#include <gtest/gtest.h>

#include <winsock2.h>
#include <windows.h>
#include <glad/glad.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <string>

#include "Core/NightVision.h"
#include "Renderer/ShaderIncludes.h"

namespace {

HMODULE glLibrary = nullptr;

void* LoadGL(const char* name)
{
    auto function = wglGetProcAddress(name);
    if (!function || function == reinterpret_cast<PROC>(1) ||
        function == reinterpret_cast<PROC>(2) ||
        function == reinterpret_cast<PROC>(3) ||
        function == reinterpret_cast<PROC>(-1)) {
        function = GetProcAddress(glLibrary, name);
    }
    return reinterpret_cast<void*>(function);
}

GLuint Compile(GLenum type, const std::string& source, std::string& log)
{
    GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        log.assign(static_cast<std::size_t>((std::max)(length, 1)), '\0');
        glGetShaderInfoLog(shader, length, nullptr, log.data());
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

class NightVisionGPU : public testing::Test {
protected:
    static constexpr int kSize = 64;
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    bool glLoaded = false;
    GLuint program = 0, vao = 0, vbo = 0, input = 0;

    void SetUp() override
    {
        WNDCLASSA windowClass{};
        windowClass.style = CS_OWNDC;
        windowClass.lpfnWndProc = DefWindowProcA;
        windowClass.hInstance = GetModuleHandle(nullptr);
        windowClass.lpszClassName = "C2NightVisionHiddenTest";
        RegisterClassA(&windowClass);
        window = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            windowClass.lpszClassName, "Hidden night vision test", WS_POPUP,
            0, 0, kSize, kSize, nullptr, nullptr, windowClass.hInstance, nullptr);
        ASSERT_NE(window, nullptr);
        dc = GetDC(window);
        ASSERT_NE(dc, nullptr);
        PIXELFORMATDESCRIPTOR format{};
        format.nSize = sizeof(format);
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.iPixelType = PFD_TYPE_RGBA;
        format.cColorBits = 32;
        format.cDepthBits = 24;
        format.cStencilBits = 8;
        ASSERT_TRUE(SetPixelFormat(dc, ChoosePixelFormat(dc, &format), &format));
        context = wglCreateContext(dc);
        ASSERT_NE(context, nullptr);
        ASSERT_TRUE(wglMakeCurrent(dc, context));
        using CreateContext = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
        auto create = reinterpret_cast<CreateContext>(wglGetProcAddress("wglCreateContextAttribsARB"));
        if (!create) GTEST_SKIP() << "No OpenGL 3.3 WGL support";
        const int attributes[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
        HGLRC core = create(dc, nullptr, attributes);
        if (!core) GTEST_SKIP() << "OpenGL 3.3 core unavailable";
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context);
        context = core;
        ASSERT_TRUE(wglMakeCurrent(dc, context));
        glLibrary = LoadLibraryA("opengl32.dll");
        ASSERT_NE(glLibrary, nullptr);
        glLoaded = gladLoadGLLoader(LoadGL) != 0;
        ASSERT_TRUE(glLoaded);

        // Compile the shipped files, not a copy of the source in the test.
        const std::string root = C2_SOURCE_ROOT;
        const auto vertex = shaderinclude::ExpandFile((root + "/shaders/night_vision.vert").c_str());
        const auto fragment = shaderinclude::ExpandFile((root + "/shaders/night_vision.frag").c_str());
        ASSERT_TRUE(vertex.ok) << vertex.error;
        ASSERT_TRUE(fragment.ok) << fragment.error;
        std::string log;
        const GLuint vs = Compile(GL_VERTEX_SHADER, vertex.text, log);
        ASSERT_NE(vs, 0u) << log;
        const GLuint fs = Compile(GL_FRAGMENT_SHADER, fragment.text, log);
        ASSERT_NE(fs, 0u) << log;
        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        ASSERT_EQ(linked, GL_TRUE) << "production night_vision shader failed to link";

        const float quad[] = {
            -1.0f,  1.0f, 0.0f, 1.0f,
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f, 1.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
        };
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
            reinterpret_cast<void*>(2 * sizeof(float)));
        glBindVertexArray(0);

        glGenTextures(1, &input);
        glBindTexture(GL_TEXTURE_2D, input);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA,
            GL_UNSIGNED_BYTE, nullptr);

        glViewport(0, 0, kSize, kSize);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_SCISSOR_TEST);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        ASSERT_EQ(glGetError(), GL_NO_ERROR);
    }

    void TearDown() override
    {
        if (glLoaded) {
            if (program) glDeleteProgram(program);
            if (input) glDeleteTextures(1, &input);
            if (vbo) glDeleteBuffers(1, &vbo);
            if (vao) glDeleteVertexArrays(1, &vao);
        }
        if (context) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(context);
        }
        if (dc) ReleaseDC(window, dc);
        if (window) DestroyWindow(window);
        if (glLibrary) {
            FreeLibrary(glLibrary);
            glLibrary = nullptr;
        }
    }

    // Renders one constant-colour input and returns the centre pixel. Bloom,
    // grain, vignette and scanlines are forced to the given values so the
    // per-pixel reference remains comparable.
    std::array<int, 3> Render(const std::array<int, 3>& scene,
        const NightVisionSettings& settings, float bloom = 0.0f,
        float grain = 0.0f)
    {
        std::array<unsigned char, kSize * kSize * 4> pixels{};
        for (int i = 0; i < kSize * kSize; ++i) {
            pixels[static_cast<std::size_t>(i) * 4 + 0] = static_cast<unsigned char>(scene[0]);
            pixels[static_cast<std::size_t>(i) * 4 + 1] = static_cast<unsigned char>(scene[1]);
            pixels[static_cast<std::size_t>(i) * 4 + 2] = static_cast<unsigned char>(scene[2]);
            pixels[static_cast<std::size_t>(i) * 4 + 3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D, input);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kSize, kSize, GL_RGBA,
            GL_UNSIGNED_BYTE, pixels.data());

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(program);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, input);
        glUniform1i(glGetUniformLocation(program, "uSceneTexture"), 0);
        glUniform2f(glGetUniformLocation(program, "uTexelSize"),
            1.0f / static_cast<float>(kSize), 1.0f / static_cast<float>(kSize));
        glUniform1f(glGetUniformLocation(program, "uRasterScale"), 1.0f);
        glUniform1f(glGetUniformLocation(program, "uGain"),
            std::clamp(settings.gainPct, 100, 800) / 100.0f);
        glUniform1f(glGetUniformLocation(program, "uLift"), NightVisionExponent(settings));
        glUniform1f(glGetUniformLocation(program, "uBloom"), bloom);
        glUniform1f(glGetUniformLocation(program, "uGrain"), grain);
        glUniform1f(glGetUniformLocation(program, "uVignette"), 0.0f);
        glUniform1f(glGetUniformLocation(program, "uScanlines"), 0.0f);
        glUniform1f(glGetUniformLocation(program, "uSeed"), 0.0f);
        const auto shadowTint = NightVisionShadowTint(settings);
        const auto phosphorTint = NightVisionPhosphorTint(settings);
        glUniform3fv(glGetUniformLocation(program, "uShadowTint"), 1, shadowTint.data());
        glUniform3fv(glGetUniformLocation(program, "uPhosphorTint"), 1, phosphorTint.data());
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);

        std::array<unsigned char, 4> out{};
        glReadPixels(kSize / 2, kSize / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
        return {out[0], out[1], out[2]};
    }
};

TEST_F(NightVisionGPU, TerrainAndInstancedModelLinkWithTheFullFogTable)
{
    const std::string root = std::string(C2_SOURCE_ROOT) + "/shaders/";
    for (const std::string vertexName : {"gpu_terrain.vert", "instanced_model.vert"}) {
        SCOPED_TRACE(vertexName);
        const auto vertex = shaderinclude::ExpandFile((root + vertexName).c_str());
        const auto fragment = shaderinclude::ExpandFile((root +
            (vertexName == "gpu_terrain.vert" ? "terrain.frag" : "instanced_model.frag")).c_str());
        ASSERT_TRUE(vertex.ok) << vertex.error;
        ASSERT_TRUE(fragment.ok) << fragment.error;
        std::string log;
        const GLuint vs = Compile(GL_VERTEX_SHADER, vertex.text, log);
        EXPECT_NE(vs, 0u) << log;
        const GLuint fs = Compile(GL_FRAGMENT_SHADER, fragment.text, log);
        EXPECT_NE(fs, 0u) << log;
        const GLuint linkedProgram = glCreateProgram();
        if (vs) glAttachShader(linkedProgram, vs);
        if (fs) glAttachShader(linkedProgram, fs);
        glLinkProgram(linkedProgram);
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        GLint linked = GL_FALSE;
        glGetProgramiv(linkedProgram, GL_LINK_STATUS, &linked);
        EXPECT_EQ(linked, GL_TRUE);
        if (linked == GL_TRUE) {
            const GLuint block = glGetUniformBlockIndex(linkedProgram, "GpuPocketFog");
            EXPECT_NE(block, GL_INVALID_INDEX);
            GLint bytes = 0;
            if (block != GL_INVALID_INDEX)
                glGetActiveUniformBlockiv(linkedProgram, block, GL_UNIFORM_BLOCK_DATA_SIZE, &bytes);
            EXPECT_EQ(bytes, 16 * (2 + 2 * 256));
        }
        glDeleteProgram(linkedProgram);
    }
}

TEST_F(NightVisionGPU, InstancedSceneryHonorsPerFaceCullInFogAndClearAir)
{
    const std::string path = std::string(C2_SOURCE_ROOT) + "/shaders/instanced_model.vert";
    const auto source = shaderinclude::ExpandFile(path.c_str());
    ASSERT_TRUE(source.ok) << source.error;
    std::string log;
    const GLuint vertex = Compile(GL_VERTEX_SHADER, source.text, log);
    ASSERT_NE(vertex, 0u) << log;
    glDeleteProgram(program);
    program = glCreateProgram();
    glAttachShader(program, vertex);
    const char* outputs[] = {"vFaceVisible", "vCutout", "vVolumetricFog"};
    glTransformFeedbackVaryings(program, 3, outputs, GL_INTERLEAVED_ATTRIBS);
    glLinkProgram(program);
    glDeleteShader(vertex);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    ASSERT_EQ(linked, GL_TRUE);
    glUseProgram(program);

    std::array<float, 44> frame{};
    for (int i = 0; i < 4; ++i) {
        frame[i * 5] = 1.0f;      // Projection matrix.
        frame[28 + i * 5] = 1.0f; // View matrix.
    }
    std::array<float, 8 + 256 * 8> fog{};
    fog[3] = 64.0f;
    fog[16] = 96.0f; // Slot 1 fog ceiling, transparency and opacity cap.
    fog[17] = 512.0f;
    fog[18] = 60.0f;

    GLuint buffers[4]{};
    glGenBuffers(4, buffers);
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[0]);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(frame), frame.data(), GL_STATIC_DRAW);
    glUniformBlockBinding(program, glGetUniformBlockIndex(program, "PerFrame"), 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, buffers[0]);
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[1]);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(fog), fog.data(), GL_DYNAMIC_DRAW);
    glUniformBlockBinding(program, glGetUniformBlockIndex(program, "GpuPocketFog"), 1);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, buffers[1]);

    GLuint maps[2]{};
    glGenTextures(2, maps);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maps[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    std::array<unsigned char, 16> cells{};
    cells.fill(1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, 4, 4, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, cells.data());
    for (const char* sampler : {"uHMap", "uFogsMap", "uLMap", "uCloudDelta"}) {
        glUniform1i(glGetUniformLocation(program, sampler), 1);
    }
    glUniform1i(glGetUniformLocation(program, "uUseGpuGroundLight"), 1);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_BUFFER, maps[1]);
    glBindBuffer(GL_TEXTURE_BUFFER, buffers[3]);
    // The exact-shade record sets visibility to zero even for an unflagged face.
    const std::array<float, 8> exact = {1.0f, 0.125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    glBufferData(GL_TEXTURE_BUFFER, sizeof(exact), exact.data(), GL_STATIC_DRAW);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, buffers[3]);
    glUniform1i(glGetUniformLocation(program, "uExactShade"), 0);

    glBindVertexArray(vao);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glVertexAttrib3f(0, 0.0f, 0.0f, 0.0f);
    glVertexAttrib3f(1, 0.0f, 0.0f, 1.0f);
    glVertexAttrib4f(5, 0.0f, 1.0f, 0.0f, 0.0f);
    glVertexAttrib4f(7, 0.0f, 0.0f, -0.5f, 1.0f);
    glVertexAttrib4f(10, 128.0f, 0.0f, 128.0f, 0.0f);
    glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, buffers[2]);
    std::array<float, 3> values{};
    glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, sizeof(values), nullptr, GL_STREAM_READ);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, buffers[2]);
    glEnable(GL_RASTERIZER_DISCARD);
    for (float fogOn : {0.0f, 1.0f}) {
        glBufferSubData(GL_UNIFORM_BUFFER, 6 * sizeof(float), sizeof(float), &fogOn);
        glVertexAttrib4f(9, 0.0f, 0.0f, 0.25f * fogOn, 1.0f);
        for (int mode : {0, 1, 2, 3, 4}) {
            glVertexAttrib4f(14, static_cast<float>(mode), 0.0f, 0.0f, 0.0f);
            for (float axis : {1.0f, -1.0f}) {
                glVertexAttrib4f(4, axis, 0.0f, 0.0f, 0.0f);
                glVertexAttrib4f(6, 0.0f, 0.0f, axis, 0.0f);
                for (int faceFlags : {0, 1, 2, 3}) {
                    SCOPED_TRACE(testing::Message() << fogOn << " " << mode << " " << axis << " " << faceFlags);
                    glVertexAttrib1f(15, static_cast<float>(faceFlags));
                    glBeginTransformFeedback(GL_POINTS);
                    glDrawArrays(GL_POINTS, 0, 1);
                    glEndTransformFeedback();
                    glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, sizeof(values), values.data());
                    EXPECT_EQ(glGetError(), GL_NO_ERROR);
                    const bool hidden = mode == 2 || (axis > 0.0f && (faceFlags & 2) != 0);
                    EXPECT_FLOAT_EQ(values[0], hidden ? 0.0f : 1.0f);
                    EXPECT_FLOAT_EQ(values[1], static_cast<float>(faceFlags & 1));
                    if (mode == 2 || fogOn > 0.0f) EXPECT_GT(values[2], 0.0f);
                    else EXPECT_FLOAT_EQ(values[2], 0.0f);
                }
            }
        }
    }
    glDisable(GL_RASTERIZER_DISCARD);
    glDeleteBuffers(4, buffers);
    glDeleteTextures(2, maps);
}

TEST_F(NightVisionGPU, ProductionShaderKeepsBlackBlackAtEveryExtreme)
{
    NightVisionSettings settings;
    settings.gainPct = 800;
    settings.liftPct = 100;
    settings.bloomPct = 100;
    settings.grainPct = 100;
    // Bloom has no above-shoulder scene luminance to gather and grain is
    // multiplicative, so a black frame must survive the whole pass.
    EXPECT_EQ(Render({0, 0, 0}, settings, 1.0f, 1.0f),
        (std::array<int, 3>{0, 0, 0}));
    settings.grainPct = 0;
    EXPECT_EQ(Render({0, 0, 0}, settings, 1.0f, 0.0f),
        (std::array<int, 3>{0, 0, 0}));
}

TEST_F(NightVisionGPU, RenderedLevelAndTintMatchTheTestedReference)
{
    for (const int gain : {100, 300, 800}) {
        for (const int lift : {0, 60, 100}) {
            NightVisionSettings settings;
            settings.gainPct = gain;
            settings.liftPct = lift;
            for (const int grey : {0, 32, 128, 240}) {
                const auto rendered = Render({grey, grey, grey}, settings);
                const auto expected = GradeNightVision(
                    {grey / 255.0f, grey / 255.0f, grey / 255.0f}, settings);
                for (std::size_t i = 0; i < expected.size(); ++i) {
                    const int reference = static_cast<int>(
                        std::lround(expected[i] * 255.0f));
                    EXPECT_NEAR(rendered[i], reference, 2)
                        << "gain " << gain << " lift " << lift
                        << " grey " << grey << " channel " << i;
                }
            }
        }
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(NightVisionGPU, HalationRaisesOnlyAboveShoulderInput)
{
    NightVisionSettings settings;
    settings.gainPct = 100;
    settings.liftPct = 0;
    const auto dark = Render({32, 32, 32}, settings, 0.0f);
    const auto darkBloom = Render({32, 32, 32}, settings, 1.0f);
    EXPECT_EQ(dark, darkBloom) << "the gather must ignore below-shoulder pixels";
    const auto bright = Render({255, 255, 255}, settings, 0.0f);
    const auto brightBloom = Render({255, 255, 255}, settings, 1.0f);
    EXPECT_LT(bright[1], brightBloom[1]) << "highlights should halate";
}

TEST_F(NightVisionGPU, DefaultHalationPreservesDistinctHighlightsAtMaximumGain)
{
    NightVisionSettings settings;
    settings.gainPct = 800;
    const float bloom = settings.bloomPct / 100.0f;
    const auto lower = Render({51, 51, 51}, settings, bloom);
    const auto upper = Render({64, 64, 64}, settings, bloom);
    EXPECT_LT(lower[1], upper[1]);
}

TEST_F(NightVisionGPU, PhosphorTintChangesTheRenderedHue)
{
    NightVisionSettings settings;
    settings.gainPct = 100;
    settings.liftPct = 0;
    const auto green = Render({128, 128, 128}, settings);
    EXPECT_GT(green[1], green[0]);

    // Amber goggles: the stock green channel gives way to red, and blue is off.
    settings.red = 1.0f;
    settings.green = 0.6f;
    settings.blue = 0.0f;
    const auto amber = Render({128, 128, 128}, settings);
    EXPECT_GT(amber[0], amber[1]);
    EXPECT_EQ(amber[2], 0);
    // The tinted ramp still follows the tested reference.
    const auto expected = GradeNightVision({128 / 255.0f, 128 / 255.0f, 128 / 255.0f}, settings);
    for (std::size_t i = 0; i < expected.size(); ++i)
        EXPECT_NEAR(amber[i], static_cast<int>(std::lround(expected[i] * 255.0f)), 2)
            << "channel " << i;
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}
