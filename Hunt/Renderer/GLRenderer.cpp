// ==========================================================================
// GLRenderer.cpp: OpenGL 3.3 Core Profile renderer for Carnivores 2 ME
// ==========================================================================

#include "Hunt.h"
#include "GLRenderer.h"

#ifdef _gl

#include "glad/glad.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Renderer/GLUtils.h"
#include "Core/TerrainFog.h"
#include "Core/RendererPerfHelpers.h"
#include "Core/WaterColor.h"  // water-colour-aware depth modulation
#include "Core/UnattendedCapture.h"
#include "Workbench/WorkbenchUI.h"

#define WGL_CONTEXT_MAJOR_VERSION_ARB     0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB     0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB      0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB  0x00000001

using PFNWGLCREATECONTEXTATTRIBSARBPROC = HGLRC (WINAPI *)(HDC, HGLRC, const int*);

GLRenderer* g_GLRenderer = nullptr;

float GLRenderer::CharacterCullRadius(const TCharacter& character) const
{
    const float gameplayRadius = DinoInfo[character.CType].Radius;
    if (!character.pinfo) {
        return gameplayRadius;
    }

    float animationRadius = character.pinfo->AnimationBoundRadius *
                            std::fabs(character.scale);
    // CharacterMorph's aquatic bend mixes Y/Z with a non-orthogonal matrix;
    // its maximum possible expansion is sqrt(2). Normal character rotations
    // preserve the cached animation sphere exactly.
    if (character.bdepth != 0.0f) {
        animationRadius *= 1.41421356237f;
    }
    return (std::max)(gameplayRadius, animationRadius);
}

bool GLRenderer::SphereOutsideView(const Vector3d& viewPosition, float radius) const
{
    if (viewPosition.z > BackViewR + radius) {
        return true;
    }

    // Match BuildLegacyProjection rather than assuming a fixed 90-degree
    // frustum. In particular, widescreen makes FOVK < 1 and exposes much more
    // of the horizontal sides. For plane k*x + z = BackViewR, a sphere needs
    // radius*length(k,1) padding in the unnormalised plane equation.
    const float horizontalK = FOVK;
    const float verticalK = VideoCY > 0 ? CameraH / static_cast<float>(VideoCY) : 1.0f;
    const float horizontalLimit = -viewPosition.z + BackViewR +
        radius * std::sqrt(horizontalK * horizontalK + 1.0f);
    const float verticalLimit = -viewPosition.z + BackViewR +
        radius * std::sqrt(verticalK * verticalK + 1.0f);
    return std::fabs(viewPosition.x) * horizontalK > horizontalLimit ||
           std::fabs(viewPosition.y) * verticalK > verticalLimit;
}

GLRenderer::GLRenderer() = default;

GLRenderer::~GLRenderer()
{
    Shutdown();
}

bool GLRenderer::CreateContext()
{
    LOG_INFO("OpenGL initialization started");

    m_hwnd = hwndMain;
    if (!m_hwnd) {
        LOG_ERROR("hwndMain is null");
        return false;
    }

    m_hdc = GetDC(m_hwnd);
    if (!m_hdc) {
        LOG_ERROR("GetDC failed");
        return false;
    }

    PIXELFORMATDESCRIPTOR pfd = {
        sizeof(PIXELFORMATDESCRIPTOR),
        1,
        PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
        PFD_TYPE_RGBA,
        32,
        0, 0, 0, 0, 0, 0,
        0,
        0,
        0,
        0, 0, 0, 0,
        24,
        8,
        0,
        PFD_MAIN_PLANE,
        0,
        0, 0, 0
    };

    int pixelFormat = ChoosePixelFormat(m_hdc, &pfd);
    if (!pixelFormat) {
        LOG_ERROR("Failed to choose pixel format");
        return false;
    }

    if (!SetPixelFormat(m_hdc, pixelFormat, &pfd)) {
        LOG_ERROR("Failed to set pixel format");
        return false;
    }

    // ChoosePixelFormat can return a match with fewer stencil bits than requested.
    PIXELFORMATDESCRIPTOR actualFormat = {};
    DescribePixelFormat(m_hdc, pixelFormat, sizeof(actualFormat), &actualFormat);
    const unsigned stencilBits = (std::min)(8u, static_cast<unsigned>(actualFormat.cStencilBits));
    m_shadowStencilMask = (1u << stencilBits) - 1u;
    if (m_shadowStencilMask == 0) {
        LOG_WARN("No stencil buffer; projected shadows may darken where their triangles overlap");
    }

    HGLRC tempContext = wglCreateContext(m_hdc);
    if (!tempContext) {
        LOG_ERROR("Failed to create temporary context");
        return false;
    }

    if (!wglMakeCurrent(m_hdc, tempContext)) {
        LOG_ERROR("Failed to make temporary context current");
        wglDeleteContext(tempContext);
        return false;
    }

    PFNWGLCREATECONTEXTATTRIBSARBPROC wglCreateContextAttribsARB =
        (PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");

    if (wglCreateContextAttribsARB) {
        int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };

        m_hrc = wglCreateContextAttribsARB(m_hdc, 0, attribs);
        if (m_hrc) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(tempContext);
            wglMakeCurrent(m_hdc, m_hrc);
            LOG_INFO("OpenGL 3.3 Core Profile context created");
        } else {
            LOG_WARN("Failed to create 3.3 context; falling back to legacy");
            m_hrc = tempContext;
        }
    } else {
        LOG_WARN("wglCreateContextAttribsARB not found; using legacy context");
        m_hrc = tempContext;
    }

    if (!m_hrc) {
        LOG_ERROR("Failed to create any OpenGL context");
        return false;
    }

    libGL = LoadLibraryA("opengl32.dll");
    if (!libGL) {
        LOG_ERROR("Failed to load opengl32.dll");
        return false;
    }

    if (!gladLoadGLLoader((GLADloadproc)glad_get_proc)) {
        LOG_ERROR("Failed to initialize GLAD");
        return false;
    }

    const char* version = (const char*)glGetString(GL_VERSION);
    if (version) {
        LOG_INFO("OpenGL version: %s", version);
    }

    const char* vendor = (const char*)glGetString(GL_VENDOR);
    if (vendor) {
        LOG_INFO("OpenGL vendor: %s", vendor);
    }

    const char* rendererStr = (const char*)glGetString(GL_RENDERER);
    if (rendererStr) {
        LOG_INFO("OpenGL renderer: %s", rendererStr);
    }

    const char* glslVersion = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    if (glslVersion) {
        LOG_INFO("GLSL version: %s", glslVersion);
    }

    GLint numExtensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
    LOG_INFO("OpenGL extensions: %d", numExtensions);

    LOG_INFO("OpenGL initialization completed");

    return true;
}

bool GLRenderer::InitGLState()
{
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, WinW, WinH);
    return true;
}

void GLRenderer::LoadGLExtensions()
{
#ifdef GL_PERF_HOOKS
    glperf_init();
#endif
}

bool GLRenderer::Initialize()
{
    m_nightLocations.clear();
    m_flashlightLocations.clear();
    m_perFrameUpload.invalidate();
    LOG_INFO("GLRenderer::Initialize called");

    if (!CreateContext()) {
        LOG_ERROR("GLRenderer initialization failed in CreateContext");
        return false;
    }

    if (!InitGLState()) {
        LOG_ERROR("GLRenderer initialization failed in InitGLState");
        return false;
    }

    LoadGLExtensions();

    if (!m_terrainShader.LoadFromFile("shaders/terrain.vert", "shaders/terrain.frag")) {
        return false;
    }
    const GLuint terrainProgram = m_terrainShader.GetProgramID();
    m_locTerrainCamFogColor = glGetUniformLocation(terrainProgram, "uCamFogColor");
    m_locTerrainCamFogAmount = glGetUniformLocation(terrainProgram, "uCamFogAmount");

    if (!m_modelShader.LoadFromFile("shaders/model.vert", "shaders/model.frag")) {
        return false;
    }

    // Phase 2.3+2.4: instanced model shader for geometry instancing.
    if (!m_instancedModelShader.LoadFromFile("shaders/instanced_model.vert", "shaders/instanced_model.frag")) {
        return false;
    }

    if (!m_gpuTerrainShader.LoadFromFile("shaders/gpu_terrain.vert", "shaders/terrain.frag")) {
        LOG_WARN("GPU terrain shader failed to load; using CPU terrain path");
    }

    if (!InitializeTerrainPipeline()) {
        return false;
    }

    if (!InitializeModelPipeline()) {
        return false;
    }

    // Phase 2.3 fix: StaticMeshPipeline must initialize before
    // InstancingPipeline so m_instanceVAO can reference m_staticMeshVBO
    // (which doesn't exist yet if the order is reversed).
    if (!InitializeStaticMeshPipeline()) {
        return false;
    }

    if (!InitializeInstancingPipeline()) {
        return false;
    }

    InitializeSkyPipeline();
    InitializeHudPipeline();
    // Optional accessory: a failed shader load keeps the legacy green overlay
    // rather than failing renderer startup (see RenderNightVision).
    InitializeNightVision();
    InitializeLevelMapResources();
    InitializeGpuTerrainPipeline();

    m_modelShader.Use();
    glUniform1i(glGetUniformLocation(m_modelShader.GetProgramID(), "uModelTexture"), 0);
    glUniform1f(glGetUniformLocation(m_modelShader.GetProgramID(), "uTintByFogColor"), 0.0f);

    // Phase 2.3: set instanced model shader's texture uniforms.
    m_instancedModelShader.Use();
    glUniform1i(glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uModelTexture"), 0);
    {
        const GLint locHMap = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uHMap");
        if (locHMap >= 0) {
            glUniform1i(locHMap, 2);
        }
        const GLint locFogsMap = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uFogsMap");
        if (locFogsMap >= 0) {
            glUniform1i(locFogsMap, 3);
        }
        const GLint locLMap = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uLMap");
        if (locLMap >= 0) {
            glUniform1i(locLMap, 4);
        }
        const GLint locCloudDelta = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uCloudDelta");
        if (locCloudDelta >= 0) {
            glUniform1i(locCloudDelta, 5);
        }
    }

    m_terrainShader.Use();
    glUniform1i(glGetUniformLocation(m_terrainShader.GetProgramID(), "uTerrainArray"), 0);

    if (m_gpuTerrainShader.IsValid()) {
        const GLuint gpuProg = m_gpuTerrainShader.GetProgramID();
        m_gpuTerrainShader.Use();
        const struct { const char* name; GLint unit; } samplers[] = {
            {"uTerrainArray", 0}, {"uHMap", 1}, {"uLMap", 2}, {"uTMap1", 3},
            {"uFMap", 4}, {"uFogsMap", 5}, {"uCloudDelta", 6}, {"uWMap", 7}, {"uWaterWave", 8}
        };
        for (const auto& s : samplers) {
            const GLint loc = glGetUniformLocation(gpuProg, s.name);
            if (loc >= 0) {
                glUniform1i(loc, s.unit);
            }
        }
        m_locGpuTerrainPassMode = glGetUniformLocation(gpuProg, "uGpuPassMode");
        m_locGpuTerrainSunDir = glGetUniformLocation(gpuProg, "uSunDirection");
        m_locGpuTerrainSunVis = glGetUniformLocation(gpuProg, "uSunVisibility");
        m_locGpuTerrainFogScatter = glGetUniformLocation(gpuProg, "uFogScatter");
        m_locGpuTerrainCamFogColor = glGetUniformLocation(gpuProg, "uCamFogColor");
        m_locGpuTerrainCamFogAmount = glGetUniformLocation(gpuProg, "uCamFogAmount");
    }

    Vector3d fogColor = GetDistanceFogColor();
    glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);

    m_uploadedTerrainTextures.fill(nullptr);

    // ---- Phase 1.1: PerFrame UBO (binding 0) shared by terrain, model, and sky shaders.
    // Create the UBO once and bind all three shaders' PerFrame blocks to binding 0.
    EnsurePerFrameUBO();
    if (m_perFrameUBO) {
        const GLuint perFrameBlock_terrain = glGetUniformBlockIndex(m_terrainShader.GetProgramID(), "PerFrame");
        if (perFrameBlock_terrain != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_terrainShader.GetProgramID(), perFrameBlock_terrain, 0);
        }
        const GLuint perFrameBlock_model = glGetUniformBlockIndex(m_modelShader.GetProgramID(), "PerFrame");
        if (perFrameBlock_model != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_modelShader.GetProgramID(), perFrameBlock_model, 0);
        }
        // Phase 2.3: bind instanced model shader's PerFrame UBO.
        const GLuint perFrameBlock_instanced = glGetUniformBlockIndex(m_instancedModelShader.GetProgramID(), "PerFrame");
        if (perFrameBlock_instanced != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_instancedModelShader.GetProgramID(), perFrameBlock_instanced, 0);
        }
        const GLuint perFrameBlock_sky = glGetUniformBlockIndex(m_skyShader.GetProgramID(), "PerFrame");
        if (perFrameBlock_sky != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_skyShader.GetProgramID(), perFrameBlock_sky, 0);
        }
        if (m_gpuTerrainShader.IsValid()) {
            const GLuint perFrameBlock_gpuTerrain = glGetUniformBlockIndex(m_gpuTerrainShader.GetProgramID(), "PerFrame");
            if (perFrameBlock_gpuTerrain != GL_INVALID_INDEX) {
                glUniformBlockBinding(m_gpuTerrainShader.GetProgramID(), perFrameBlock_gpuTerrain, 0);
            }
        }
        // Bind the UBO to binding 0 once. The binding persists for the
        // program's lifetime; we update the data with glBufferSubData.
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, m_perFrameUBO);
    }
    if (m_gpuFogUBO) {
        const GLuint gpuFogBlock = glGetUniformBlockIndex(m_instancedModelShader.GetProgramID(), "GpuPocketFog");
        if (gpuFogBlock != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_instancedModelShader.GetProgramID(), gpuFogBlock, 1);
        }
        if (m_gpuTerrainShader.IsValid()) {
            const GLuint gpuFogBlockTerrain = glGetUniformBlockIndex(m_gpuTerrainShader.GetProgramID(), "GpuPocketFog");
            if (gpuFogBlockTerrain != GL_INVALID_INDEX) {
                glUniformBlockBinding(m_gpuTerrainShader.GetProgramID(), gpuFogBlockTerrain, 1);
            }
        }
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, m_gpuFogUBO);
    }
    if (m_gpuTerrainUBO && m_gpuTerrainShader.IsValid()) {
        const GLuint gpuTerrainBlock = glGetUniformBlockIndex(m_gpuTerrainShader.GetProgramID(), "GpuTerrainFrame");
        if (gpuTerrainBlock != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_gpuTerrainShader.GetProgramID(), gpuTerrainBlock, 2);
        }
        glBindBufferBase(GL_UNIFORM_BUFFER, 2, m_gpuTerrainUBO);
    }

    // ---- Phase 1.6, 1.9: cache uniform locations to eliminate per-draw
    // glGetUniformLocation calls. Sampler uniforms (uModelTexture, uTerrainArray,
    // uSkyTexture) are set once at init; tint/light uniforms are set per draw
    // using the cached location.
    m_locModelTexture    = glGetUniformLocation(m_modelShader.GetProgramID(), "uModelTexture");
    m_locModelTint       = glGetUniformLocation(m_modelShader.GetProgramID(), "uTintByFogColor");
    m_locModelCamFogColor = glGetUniformLocation(m_modelShader.GetProgramID(), "uCamFogColor");
    m_locModelCamFogAmount = glGetUniformLocation(m_modelShader.GetProgramID(), "uCamFogAmount");
    m_locInstancedExactShade = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uExactShade");
    m_locInstancedExactBaseVertex = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uExactBaseVertex");
    m_locInstancedCamFogColor = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uCamFogColor");
    m_locInstancedCamFogAmount = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uCamFogAmount");
    m_locInstancedUseGpuGroundLight = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uUseGpuGroundLight");
    m_locInstancedCloudsOn = glGetUniformLocation(m_instancedModelShader.GetProgramID(), "uCloudsOn");
    m_locSkyTexture      = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyTexture");
    m_locSkyViewport     = glGetUniformLocation(m_skyShader.GetProgramID(), "uViewport");
    m_locSkyVideoCenter  = glGetUniformLocation(m_skyShader.GetProgramID(), "uVideoCenter");
    m_locSkyQ            = glGetUniformLocation(m_skyShader.GetProgramID(), "uQ");
    m_locSkyP            = glGetUniformLocation(m_skyShader.GetProgramID(), "uP");
    m_locSkyR            = glGetUniformLocation(m_skyShader.GetProgramID(), "uR");
    m_locSkyFogReferenceQ = glGetUniformLocation(m_skyShader.GetProgramID(), "uFogReferenceQ");
    m_locSkyFogReferenceP = glGetUniformLocation(m_skyShader.GetProgramID(), "uFogReferenceP");
    m_locSkyFogReferenceR = glGetUniformLocation(m_skyShader.GetProgramID(), "uFogReferenceR");
    m_locSkyFogReferenceZoom = glGetUniformLocation(m_skyShader.GetProgramID(), "uFogReferenceZoom");
    m_locSkyTime         = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyTime");
    m_locSkyVBias        = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyVBias");
    m_locSkyMode         = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyMode");
    m_locSkyDomeScale    = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyDomeScale");
    m_locSkyPlaneScale   = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyPlaneScale");
    m_locSkyPlaneDrop    = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyPlaneDrop");
    m_locSkyPlaneAnchor  = glGetUniformLocation(m_skyShader.GetProgramID(), "uSkyPlaneAnchor");
    m_locSkyFogBase      = glGetUniformLocation(m_skyShader.GetProgramID(), "uFogBase");
    m_locSkyUnderwaterDepth = glGetUniformLocation(m_skyShader.GetProgramID(), "uUnderwaterDepth");
    m_locSkyWaterLineY     = glGetUniformLocation(m_skyShader.GetProgramID(), "uWaterLineY");
    m_locSkySunScreenPos   = glGetUniformLocation(m_skyShader.GetProgramID(), "uSunScreenPos");
    m_locSkySunVisibility  = glGetUniformLocation(m_skyShader.GetProgramID(), "uSunVisibility");
    m_locSkySunGlow        = glGetUniformLocation(m_skyShader.GetProgramID(), "uSunGlow");
    m_locSkyBodyIsMoon     = glGetUniformLocation(m_skyShader.GetProgramID(), "uBodyIsMoon");
    m_locSkyPocketFog      = glGetUniformLocation(m_skyShader.GetProgramID(), "uPocketFog");
    m_locSkyPocketFogColor = glGetUniformLocation(m_skyShader.GetProgramID(), "uPocketFogColor");
    m_locSkyCamRight       = glGetUniformLocation(m_skyShader.GetProgramID(), "uCamRight");
    m_locSkyCamUp          = glGetUniformLocation(m_skyShader.GetProgramID(), "uCamUp");
    m_locSkyCamForward     = glGetUniformLocation(m_skyShader.GetProgramID(), "uCamForward");

    m_Initialized = true;
    // Hidden captures need the same attached backend as ordinary hunts, even
    // when closed. CaptureMouse and ReconcileInput retain no-desktop-input guards.
    {
        char configPath[MAX_PATH];
        GetEngineConfigPath(configPath, sizeof(configPath));
        workbench::SetConfigPath(configPath);
    }
    if (!workbench::InitializeUI(m_hwnd, [](bool ownsInput) {
        KeyFlags = 0;
        for (auto& key : KeyboardState) key &= 127; // Release downs, retain toggle bits.
        rav = rbv = 0.0f;
        alreadyFired = false;
        CaptureMouse(!ownsInput && blActive && _GameState && !IsPaused());
    }, PrintLog)) {
        LOG_WARN("Workbench initialization failed; retaining legacy F10 panel");
    }
    LOG_INFO("GLRenderer initialization completed successfully");
    return true;
}

void GLRenderer::Shutdown()
{
    m_perFrameUpload.invalidate();
#ifdef GL_PERF_HOOKS
    glperf_shutdown();
#endif

    if (!m_Initialized && !m_hrc) return;

    // Backend GPU/font objects must die before the owning context does.
    workbench::DetachUI();
    ShutdownGpuTerrainPipeline();
    ShutdownTerrainPipeline();
    ShutdownModelPipeline();
    ShutdownInstancingPipeline();
    ShutdownStaticMeshPipeline();
    ShutdownSkyPipeline();
    ShutdownHudPipeline();
    ShutdownNightVision();
    ShutdownLevelMapResources();
    if (m_perFrameUBO) {
        glDeleteBuffers(1, &m_perFrameUBO);
        m_perFrameUBO = 0;
    }
    m_perFrameUBOInitialized = false;

    if (m_hrc) {
        if (wglGetCurrentContext() == m_hrc) {
            wglMakeCurrent(nullptr, nullptr);
        }
        wglDeleteContext(m_hrc);
        m_hrc = nullptr;
    }

    if (m_hdc && m_hwnd) {
        ReleaseDC(m_hwnd, m_hdc);
        m_hdc = nullptr;
    }

    if (libGL) {
        FreeLibrary(libGL);
        libGL = nullptr;
    }

    m_Initialized = false;
}

void GLRenderer::DestroyContext()
{
    workbench::DetachUI();
    m_perFrameUpload.invalidate();
    if (m_hrc) {
        if (wglGetCurrentContext() == m_hrc) {
            wglMakeCurrent(nullptr, nullptr);
        }
        wglDeleteContext(m_hrc);
        m_hrc = nullptr;
    }

    if (m_hdc && m_hwnd) {
        ReleaseDC(m_hwnd, m_hdc);
        m_hdc = nullptr;
    }

    if (libGL) {
        FreeLibrary(libGL);
        libGL = nullptr;
    }
}

// ==========================================================================
// PerFrame UBO (Phase 1.1 + Phase 2.4)
// Shared by terrain and model shaders. std140 layout:
//   offset 0   : mat4  uProjection           (64 bytes)
//   offset 64  : vec2  uFogRange             ( 8 bytes)  (fadeStart, distance)
//   offset 72  :        (pad to vec3 align)  ( 8 bytes)
//   offset 80  : vec3  uDistanceFogColor     (12 bytes)
//   offset 92  : float uForceFog             ( 4 bytes)
//   offset 96  : vec3  uFogColor             (12 bytes)
//   offset 108 :        (pad to mat4 align)  ( 4 bytes), Phase 2.4
//   offset 112 : mat4  uView                 (64 bytes), Phase 2.4
//   total 192 bytes.
// Phase 2.4: uView is identity for legacy shaders (they receive view-
// space vertices).  The instanced shader uses it as a placeholder for
// the world→view split; currently identity, to be refined in 2.5+.
// ==========================================================================

void GLRenderer::InitializeLevelMapResources()
{
    auto initIntTex = [](GLuint& tex, GLenum internalFormat, GLenum pixelType, int width, int height) {
        if (!tex) {
            glGenTextures(1, &tex);
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0,
                     GL_RED_INTEGER, pixelType, nullptr);
    };

    initIntTex(m_hmapTexture, GL_R8UI, GL_UNSIGNED_BYTE, ctMapSize, ctMapSize);
    initIntTex(m_lmapTexture, GL_R8UI, GL_UNSIGNED_BYTE, ctMapSize, ctMapSize);
    initIntTex(m_tmapTexture, GL_R16UI, GL_UNSIGNED_SHORT, ctMapSize, ctMapSize);
    initIntTex(m_fmapTexture, GL_R16UI, GL_UNSIGNED_SHORT, ctMapSize, ctMapSize);
    initIntTex(m_wmapTexture, GL_R8UI, GL_UNSIGNED_BYTE, ctMapSize, ctMapSize);
    initIntTex(m_fogsMapTexture, GL_R8UI, GL_UNSIGNED_BYTE, 512, 512);
    initIntTex(m_cloudDeltaTexture, GL_R8UI, GL_UNSIGNED_BYTE, 128, 128);

    if (!m_waterWaveTexture) {
        glGenTextures(1, &m_waterWaveTexture);
    }
    glBindTexture(GL_TEXTURE_2D, m_waterWaveTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 32, 32, 0, GL_RGBA, GL_FLOAT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (!m_gpuFogUBO) {
        glGenBuffers(1, &m_gpuFogUBO);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, m_gpuFogUBO);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(sizeof(m_gpuFogStaging)),
                 nullptr, GL_DYNAMIC_DRAW);

    if (!m_gpuTerrainUBO) {
        glGenBuffers(1, &m_gpuTerrainUBO);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, m_gpuTerrainUBO);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(sizeof(m_gpuTerrainStaging)),
                 nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    m_levelMapTexturesValid = false;
    m_needGpuPocketFog = false;
    m_gpuFogLastTime = -1;
    m_gpuFogLastSunLight = -1.0f;
    m_gpuFogTableDirty = true;
    m_waterListUBODirty = true;
    m_terrainChunksValid = false;
    m_cloudDeltaLastTime = -1;
    m_cloudDeltaLastEnabled = false;
    m_waterWaveLastTime = -1;
    m_waterWaveCachePtr = nullptr;
}

void GLRenderer::ShutdownLevelMapResources()
{
    auto delTex = [](GLuint& tex) {
        if (tex) {
            glDeleteTextures(1, &tex);
            tex = 0;
        }
    };
    delTex(m_hmapTexture);
    delTex(m_lmapTexture);
    delTex(m_tmapTexture);
    delTex(m_fmapTexture);
    delTex(m_wmapTexture);
    delTex(m_fogsMapTexture);
    delTex(m_cloudDeltaTexture);
    delTex(m_waterWaveTexture);

    if (m_gpuFogUBO) {
        glDeleteBuffers(1, &m_gpuFogUBO);
        m_gpuFogUBO = 0;
    }
    if (m_gpuTerrainUBO) {
        glDeleteBuffers(1, &m_gpuTerrainUBO);
        m_gpuTerrainUBO = 0;
    }
    m_levelMapTexturesValid = false;
    m_needGpuPocketFog = false;
    m_gpuFogLastTime = -1;
    m_gpuFogLastSunLight = -1.0f;
    m_gpuFogTableDirty = true;
    m_waterListUBODirty = true;
    m_terrainChunksValid = false;
    m_cloudDeltaLastTime = -1;
    m_cloudDeltaLastEnabled = false;
    m_waterWaveLastTime = -1;
    m_waterWaveCachePtr = nullptr;
}

void GLRenderer::InvalidateLevelMapResources()
{
    m_levelMapTexturesValid = false;
    m_gpuFogTableDirty = true;
    m_waterListUBODirty = true;
    m_terrainChunksValid = false;
    m_cloudDeltaLastTime = -1;
    m_cloudDeltaLastEnabled = false;
    m_waterWaveLastTime = -1;
}

void GLRenderer::EnsureLevelMapTexturesUploaded()
{
    if (m_levelMapTexturesValid || !m_hmapTexture || !m_fogsMapTexture) {
        return;
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glBindTexture(GL_TEXTURE_2D, m_hmapTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ctMapSize, ctMapSize,
                    GL_RED_INTEGER, GL_UNSIGNED_BYTE, HMap);
    if (m_lmapTexture) {
        glBindTexture(GL_TEXTURE_2D, m_lmapTexture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ctMapSize, ctMapSize,
                        GL_RED_INTEGER, GL_UNSIGNED_BYTE, LMap);
    }
    if (m_tmapTexture) {
        std::vector<uint16_t> sanitizedTMap(static_cast<size_t>(ctMapSize) * ctMapSize);
        const WORD* srcTMap = &TMap1[0][0];
        for (size_t idx = 0; idx < sanitizedTMap.size(); ++idx) {
            const WORD layer = srcTMap[idx];
            sanitizedTMap[idx] = (layer < kMaxTerrainTextureLayers && Textures[layer]) ? layer : 0xFFFFu;
        }
        glBindTexture(GL_TEXTURE_2D, m_tmapTexture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ctMapSize, ctMapSize,
                        GL_RED_INTEGER, GL_UNSIGNED_SHORT, sanitizedTMap.data());
    }
    if (m_fmapTexture) {
        glBindTexture(GL_TEXTURE_2D, m_fmapTexture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ctMapSize, ctMapSize,
                        GL_RED_INTEGER, GL_UNSIGNED_SHORT, FMap);
    }
    if (m_wmapTexture) {
        glBindTexture(GL_TEXTURE_2D, m_wmapTexture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ctMapSize, ctMapSize,
                        GL_RED_INTEGER, GL_UNSIGNED_BYTE, WMap);
    }
    glBindTexture(GL_TEXTURE_2D, m_fogsMapTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 512, 512,
                    GL_RED_INTEGER, GL_UNSIGNED_BYTE, FogsMap);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    m_levelMapTexturesValid = true;
    m_gpuFogTableDirty = true;
    m_waterListUBODirty = true;
}

void GLRenderer::UpdateGpuPocketFogUBO()
{
    if (!m_gpuFogUBO) {
        return;
    }

    m_gpuFogStaging[0] = CameraX;
    m_gpuFogStaging[1] = CameraY;
    m_gpuFogStaging[2] = CameraZ;
    m_gpuFogStaging[3] = static_cast<float>(ctHScale);
    m_gpuFogStaging[4] = CAMERAINFOG ? 1.0f : 0.0f;
    m_gpuFogStaging[5] = static_cast<float>(CameraFogI);
    m_gpuFogStaging[6] = FOGON ? 1.0f : 0.0f;
    m_gpuFogStaging[7] = 0.0f;

    const bool refreshTable =
        m_gpuFogTableDirty || m_gpuFogLastTime != RealTime || m_gpuFogLastSunLight != m_sunLight;
    if (refreshTable) {
        static_assert(kGpuFogEntries == sizeof(FogsList) / sizeof(FogsList[0]));
        for (int cf = 0; cf < kGpuFogEntries; ++cf) {
            float* entry = &m_gpuFogStaging[8 + cf * 8];
            if (cf == 0 || cf == 127) {
                entry[0] = 0.0f;
                entry[1] = 1.0f;
                entry[2] = 1.0f;
                entry[3] = 0.0f;
                entry[4] = 0.0f;
                entry[5] = 0.0f;
                entry[6] = 0.0f;
                entry[7] = 0.0f;
            } else {
                const bool modulated = cf < 127;
                const float breathe = modulated ? ComputePocketFogBreatheFactor(cf, RealTime) : 1.0f;
                const float effTransp = (std::max)(FogsList[cf].Transp / breathe, 1e-4f);
                const float yBeginScaled = FogsList[cf].YBegin * static_cast<float>(ctHScale);
                const float fLimit = FogsList[cf].FLimit;
                const int rgb = FogsList[cf].fogRGB;
                const int terrainRgb = ApplySunFogColourShift(rgb, m_sunLight);
                const Vector3d col = DecodeFogColor(modulated ? terrainRgb : rgb);
                entry[0] = yBeginScaled;
                entry[1] = effTransp;
                entry[2] = fLimit;
                entry[3] = 0.0f;
                entry[4] = col.x;
                entry[5] = col.y;
                entry[6] = col.z;
                // CPU terrain applies sun tint to every authored volume;
                // model fog only tints indices 1..126. Pack terrain's RGB
                // into the spare float (all 24 bits are exact).
                entry[7] = static_cast<float>(terrainRgb & 0xffffff);
            }
        }
        m_gpuFogLastTime = RealTime;
        m_gpuFogLastSunLight = m_sunLight;
        m_gpuFogTableDirty = false;
    }

    glBindBuffer(GL_UNIFORM_BUFFER, m_gpuFogUBO);
    const GLsizeiptr uploadBytes = refreshTable
        ? static_cast<GLsizeiptr>(sizeof(m_gpuFogStaging))
        : static_cast<GLsizeiptr>(8 * sizeof(float));
    glBufferSubData(GL_UNIFORM_BUFFER, 0, uploadBytes, m_gpuFogStaging.data());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void GLRenderer::EnsurePerFrameUBO()
{
    if (m_perFrameUBOInitialized) {
        return;
    }
    m_perFrameUpload.invalidate(); // Newly allocated storage has unknown contents.
    constexpr GLsizeiptr kUBOBytes = 240;  // Phase 2.4: +64 for uView, +16 for uWaterAlphaFade, +48 for the water-depth/wavelength block
    glGenBuffers(1, &m_perFrameUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_perFrameUBO);
    glBufferData(GL_UNIFORM_BUFFER, kUBOBytes, nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    m_perFrameUBOInitialized = true;
}

void GLRenderer::UpdatePerFrameUBO()
{
    UpdatePerFrameUBO(BuildLegacyProjection());
}

void GLRenderer::UpdatePerFrameUBO(const std::array<float, 16>& projection,
                                   float waterAlphaEnabled,
                                   float waterAlphaFadeStart,
                                   float waterAlphaFadeEnd,
                                   float waterAlphaFadeStep)
{
    if (!m_perFrameUBO || !m_perFrameUBOInitialized) {
        return;
    }

    // Caller-provided projection. World passes use BuildLegacyProjection();
    // near-model passes (weapon viewmodel + its Phong/env effects) use the
    // cached near-model projection from RenderNearModel; NDC-space passes
    // (full-screen glare, HUD circles) use the identity matrix. Previously
    // the no-arg overload was the only entry point and the caller-supplied
    // projection in DrawModelVertices was ignored, which broke the env-map
    // alignment on the weapon and the sun glare overlay (regression from
    // 6bda7780).
    // near-model path (wind/compass/weapon viewmodels) changes between
    // draws. BuildLegacyProjection is cheap enough that recomputing per
    // draw costs microseconds, vs. the visual regression of a stale
    // matrix.
    m_cachedProjection = projection;

    // Fog range only depends on ctViewR, but ctViewR can change at runtime
    // (widescreen FOV), so we recompute unconditionally too.
    m_cachedFogStart    = static_cast<float>(ctViewR) * 192.0f;
    m_cachedFogDistance = static_cast<float>(ctViewR) * 256.0f;

    // Distance fog color is read fresh from GetDistanceFogColor() (it can
    // change every frame as the smoothed sky color updates).
    const Vector3d distFogColor = GetDistanceFogColor();
    m_cachedDistanceFogColor[0] = distFogColor.x;
    m_cachedDistanceFogColor[1] = distFogColor.y;
    m_cachedDistanceFogColor[2] = distFogColor.z;

    // Sky fog color tracks the smoothed value in m_smoothedSkyFogColor.
    m_cachedFogColor[0] = m_smoothedSkyFogColor.x;
    m_cachedFogColor[1] = m_smoothedSkyFogColor.y;
    m_cachedFogColor[2] = m_smoothedSkyFogColor.z;

    // uForceFog is no longer referenced by any shader (the sky now uses
    // CameraWaterDepthFactor/uUnderwaterDepth and the 3dfx fog formula).
    // It is kept at offset 92 for UBO layout compatibility until all
    // PerFrame UBO declarations are updated in lockstep.
    m_cachedForceFog = 0.0f;

    // Phase 2.4: pack into a 60-float (240-byte) buffer.
    //   offset 0   : mat4 uProjection           (16 floats)
    //   offset 64  : vec2 uFogRange             ( 2 floats)
    //   offset 72  :        (pad to vec3 align) ( 2 floats)
    //   offset 80  : vec3 uDistanceFogColor     ( 3 floats)
    //   offset 92  : float uForceFog            ( 1 float), DEPRECATED, kept for layout
    //   offset 96  : vec3 uFogColor             ( 3 floats)
    //   offset 108 :        (pad to mat4 align) ( 1 float), Phase 2.4
    //   offset 112 : mat4 uView                 (16 floats), Phase 2.4
    //   offset 176 : vec4 uWaterAlphaFade       ( 4 floats), x=start, y=end, z=enabled, w=fade step
    //   offset 192 : float uWaterDepthFactor    ( 1 float)
    //   offset 196 : float uCloudCover           ( 1 float)
    std::array<float, 60> data{};
    std::memcpy(&data[0],  m_cachedProjection.data(), 16 * sizeof(float));
    data[16] = m_cachedFogStart;     // uFogRange.x
    data[17] = m_cachedFogDistance;  // uFogRange.y
    data[18] = 0.0f;                 // pad to vec3 alignment
    data[19] = 0.0f;                 // pad to vec3 alignment
    data[20] = m_cachedDistanceFogColor[0];
    data[21] = m_cachedDistanceFogColor[1];
    data[22] = m_cachedDistanceFogColor[2];
    data[23] = m_cachedForceFog;
    data[24] = m_cachedFogColor[0];
    data[25] = m_cachedFogColor[1];
    data[26] = m_cachedFogColor[2];
    data[27] = 0.0f;                 // pad to mat4 alignment (Phase 2.4)
    data[28] = 1.0f; data[29] = 0.0f; data[30] = 0.0f; data[31] = 0.0f;  // col0
    data[32] = 0.0f; data[33] = 1.0f; data[34] = 0.0f; data[35] = 0.0f;  // col1
    data[36] = 0.0f; data[37] = 0.0f; data[38] = 1.0f; data[39] = 0.0f;  // col2
    data[40] = 0.0f; data[41] = 0.0f; data[42] = 0.0f; data[43] = 1.0f;  // col3
    // Phase 2.4: uWaterAlphaFade packed after uView.
    data[44] = waterAlphaFadeStart;   // uWaterAlphaFade.x
    data[45] = waterAlphaFadeEnd;     // uWaterAlphaFade.y
    data[46] = waterAlphaEnabled;     // uWaterAlphaFade.z
    data[47] = waterAlphaFadeStep;    // uWaterAlphaFade.w
    // wavelength attenuation on terrain
    data[48] = m_isUnderwater ? CameraWaterDepthFactor : 0.0f;  // uWaterDepthFactor
    // cloud colour temperature, overcast (low sun visibility) shifts
    // terrain light cool/blue.  clamp(1 - traceK*1.2, 0, 1): fully clear at
    // traceK≈0.83+, fully overcast at traceK=0.
    data[49] = (std::max)(0.0f, (std::min)(1.0f, 1.0f - m_skyTraceK * 1.2f));  // uCloudCover

    // All current inputs and pass-specific matrices were repacked above.
    // Equality is against actual last full contents, not a frame/time stamp.
    if (!m_perFrameUpload.shouldUpload(data)) return;

    glBindBuffer(GL_UNIFORM_BUFFER, m_perFrameUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, data.size() * sizeof(float), data.data());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void GLRenderer::ApplyModelDistanceFade(const Vector3d& rpos)
{
    const float distanceSq = VectorLengthSq(rpos);
    // Use the same fade range as terrain (smoothstep curve)
    const float modelFadeStart = static_cast<float>((ctViewR - 8) << 8);
    const float modelFadeEnd = 256.0f * static_cast<float>(ctViewR - 4);

    m_modelDistanceAlpha = CalcTerrainAlpha(distanceSq, modelFadeStart,
                                            modelFadeStart * modelFadeStart,
                                            modelFadeEnd, m_isUnderwater);
    // Keep GlassL = 0 for the GL path (legacy renderers still use it)
    GlassL = 0;
}

void GLRenderer::Render3DHardwarePosts()
{
#ifdef GL_PERF_HOOKS
    GL_PERF_SCOPE("Render3DHardwarePosts");
#endif

    // ── Characters (dinosaurs, hunters) ──────────────────────────────
    for (int c = 0; c < ChCount; c++) {
        TCharacter* cptr = &Characters[c];
        cptr->rpos.x = cptr->pos.x - CameraX;
        cptr->rpos.y = cptr->pos.y - CameraY;
        cptr->rpos.z = cptr->pos.z - CameraZ;

        const float distanceSq = VectorLengthSq(cptr->rpos);
        // Reject distant centres before the more expensive morph. Side-plane
        // visibility below is extent-aware; distance fading intentionally
        // remains based on the character's authored origin.
        const float extendedViewR = ctViewR * 256.0f + 765.0f;
        if (distanceSq > extendedViewR * extendedViewR) continue;

        cptr->rpos = RotateVector(cptr->rpos);
        if (SphereOutsideView(cptr->rpos, CharacterCullRadius(*cptr))) continue;

        // Morph the character model
        CreateChMorphedModel(cptr);

        // Use CalcTerrainAlpha for smoothstep model fade
        const float modelFadeStart = static_cast<float>((ctViewR - 8) << 8);
        const float modelFadeEnd = 256.0f * static_cast<float>(ctViewR - 4);
        m_modelDistanceAlpha = CalcTerrainAlpha(distanceSq, modelFadeStart,
                                                modelFadeStart * modelFadeStart,
                                                modelFadeEnd, m_isUnderwater);
        GlassL = 0;  // Legacy compatibility

        // Cull fully transparent models
        if (m_modelDistanceAlpha <= 0.005f) continue;

        waterclip = false;

        if (cptr->rpos.z > -256.0f * 10.0f)
            RenderModelClip(cptr->pinfo->mptr.get(),
                            cptr->rpos.x, cptr->rpos.y, cptr->rpos.z, 210, 0,
                            -cptr->alpha + pi / 2.0f + CameraAlpha,
                            CameraBeta);
        else
            RenderModel(cptr->pinfo->mptr.get(),
                        cptr->rpos.x, cptr->rpos.y, cptr->rpos.z, 210, 0,
                        -cptr->alpha + pi / 2.0f + CameraAlpha,
                        CameraBeta);
    }

    // ── Multiplayer players ──────────────────────────────────────────
    if (Multiplayer) {
        for (int c = 0; c < 1; c++) {
            TCharacter* cptr = &MPlayers[c];
            cptr->rpos.x = cptr->pos.x - CameraX;
            cptr->rpos.y = cptr->pos.y - CameraY;
            cptr->rpos.z = cptr->pos.z - CameraZ;

            const float distanceSq = VectorLengthSq(cptr->rpos);
            const float extendedViewR = ctViewR * 256.0f + 765.0f;
            if (distanceSq > extendedViewR * extendedViewR) continue;

            cptr->rpos = RotateVector(cptr->rpos);
            if (SphereOutsideView(cptr->rpos, CharacterCullRadius(*cptr))) continue;

            CreateChMorphedModel(cptr);

            // Use CalcTerrainAlpha for smoothstep model fade
            const float modelFadeStart = static_cast<float>((ctViewR - 8) << 8);
            const float modelFadeEnd = 256.0f * static_cast<float>(ctViewR - 4);
            m_modelDistanceAlpha = CalcTerrainAlpha(distanceSq, modelFadeStart,
                                                    modelFadeStart * modelFadeStart,
                                                    modelFadeEnd, m_isUnderwater);
            GlassL = 0;  // Legacy compatibility

            // Cull fully transparent models
            if (m_modelDistanceAlpha <= 0.005f) continue;

            waterclip = false;

            if (cptr->rpos.z > -256.0f * 10.0f)
                RenderModelClip(cptr->pinfo->mptr.get(),
                                cptr->rpos.x, cptr->rpos.y, cptr->rpos.z, 210, 0,
                                -cptr->alpha + pi / 2.0f + CameraAlpha,
                                CameraBeta);
            else
                RenderModel(cptr->pinfo->mptr.get(),
                            cptr->rpos.x, cptr->rpos.y, cptr->rpos.z, 210, 0,
                            -cptr->alpha + pi / 2.0f + CameraAlpha,
                            CameraBeta);
        }
    }

    // ── Ship ─────────────────────────────────────────────────────────
    Ship.rpos.x = Ship.pos.x - CameraX;
    Ship.rpos.y = Ship.pos.y - CameraY;
    Ship.rpos.z = Ship.pos.z - CameraZ;
    {
        float r = static_cast<float>((std::max)(fabs(Ship.rpos.x), fabs(Ship.rpos.z)));
        int ri = -1 + static_cast<int>(r / 256.0f + 0.2f);
        if (ri < 0) ri = 0;
        if (ri < ctViewR) {
            Ship.rpos = RotateVector(Ship.rpos);
            if (Ship.rpos.z <= BackViewR &&
                fabs(Ship.rpos.x) <= -Ship.rpos.z + BackViewR) {
                if (Ship.State != -1) {
                    ApplyModelDistanceFade(Ship.rpos);

                    CreateMorphedModel(ShipModel.mptr.get(), &ShipModel.Animation[0], Ship.FTime, 1.0);

                    if (fabs(Ship.rpos.z) < 4000.0f)
                        RenderModelClip(ShipModel.mptr.get(),
                                        Ship.rpos.x, Ship.rpos.y, Ship.rpos.z, 210, 0,
                                        -Ship.alpha - pi / 2.0f + CameraAlpha, CameraBeta);
                    else
                        RenderModel(ShipModel.mptr.get(),
                                    Ship.rpos.x, Ship.rpos.y, Ship.rpos.z, 210, 0,
                                    -Ship.alpha - pi / 2.0f + CameraAlpha, CameraBeta);
                }
            }
        }
    }

    // ── Super Ship ───────────────────────────────────────────────────
    SShip.rpos.x = SShip.pos.x - CameraX;
    SShip.rpos.y = SShip.pos.y - CameraY;
    SShip.rpos.z = SShip.pos.z - CameraZ;
    {
        float r = static_cast<float>((std::max)(fabs(SShip.rpos.x), fabs(SShip.rpos.z)));
        int ri = -1 + static_cast<int>(r / 256.0f + 0.2f);
        if (ri < 0) ri = 0;
        if (ri < ctViewR) {
            SShip.rpos = RotateVector(SShip.rpos);
            if (SShip.rpos.z <= BackViewR &&
                fabs(SShip.rpos.x) <= -SShip.rpos.z + BackViewR) {
                if (SShip.State >= 1) {
                    ApplyModelDistanceFade(SShip.rpos);

                    CreateMorphedModelBetaGamma(SShipModel.mptr.get(), &SShipModel.Animation[0],
                                                SShip.FTime, 1.0, SShip.beta, SShip.gamma);

                    if (fabs(SShip.rpos.z) < 4000.0f)
                        RenderModelClip(SShipModel.mptr.get(),
                                        SShip.rpos.x, SShip.rpos.y, SShip.rpos.z, 210, 0,
                                        -SShip.alpha - pi / 2.0f + CameraAlpha, CameraBeta);
                    else
                        RenderModel(SShipModel.mptr.get(),
                                    SShip.rpos.x, SShip.rpos.y, SShip.rpos.z, 210, 0,
                                    -SShip.alpha - pi / 2.0f + CameraAlpha, CameraBeta);
                }
            }
        }
    }

    // ── Ammo Bag ─────────────────────────────────────────────────────
    AmmoBag.rpos.x = AmmoBag.pos.x - CameraX;
    AmmoBag.rpos.y = AmmoBag.pos.y - CameraY;
    AmmoBag.rpos.z = AmmoBag.pos.z - CameraZ;
    {
        float r = static_cast<float>((std::max)(fabs(AmmoBag.rpos.x), fabs(AmmoBag.rpos.z)));
        int ri = -1 + static_cast<int>(r / 256.0f + 0.2f);
        if (ri < 0) ri = 0;
        if (ri < ctViewR) {
            AmmoBag.rpos = RotateVector(AmmoBag.rpos);
            if (AmmoBag.rpos.z <= BackViewR &&
                fabs(AmmoBag.rpos.x) <= -AmmoBag.rpos.z + BackViewR) {
                if (AmmoBag.State >= 1) {
                    ApplyModelDistanceFade(AmmoBag.rpos);

                    CreateMorphedModel(BagModel.mptr.get(), &BagModel.Animation[0], AmmoBag.FTime, 1.0);

                    if (fabs(AmmoBag.rpos.z) < 4000.0f)
                        RenderModelClip(BagModel.mptr.get(),
                                        AmmoBag.rpos.x, AmmoBag.rpos.y, AmmoBag.rpos.z, 210, 0,
                                        -pi / 2.0f + CameraAlpha, CameraBeta);
                    else
                        RenderModel(BagModel.mptr.get(),
                                    AmmoBag.rpos.x, AmmoBag.rpos.y, AmmoBag.rpos.z, 210, 0,
                                    -pi / 2.0f + CameraAlpha, CameraBeta);
                }
            }
        }
    }

    // ── Bullets ──────────────────────────────────────────────────────
    for (int b = 0; b < bulletCh; b++) {
        if (!WeapInfo[bullet[b].parent].bullet) continue;

        bullet[b].rpos.x = bullet[b].a.x - CameraX;
        bullet[b].rpos.y = bullet[b].a.y - CameraY;
        bullet[b].rpos.z = bullet[b].a.z - CameraZ;
        float r = static_cast<float>((std::max)(fabs(bullet[b].rpos.x), fabs(bullet[b].rpos.z)));
        int ri = -1 + static_cast<int>(r / 256.0f + 0.2f);
        if (ri < 0) ri = 0;
        if (ri < ctViewR) {
            bullet[b].rpos = RotateVector(bullet[b].rpos);
            if (bullet[b].rpos.z <= BackViewR &&
                fabs(bullet[b].rpos.x) <= -bullet[b].rpos.z + BackViewR) {
                ApplyModelDistanceFade(bullet[b].rpos);

                CreateMorphedModelBetaGamma(Weapon.Bullet[bullet[b].parent].mptr.get(),
                                            &Weapon.Bullet[bullet[b].parent].Animation[0],
                                            bullet[b].FTime, 1.0, bullet[b].beta, 0.0f);

                // Same formula as ships (which are authored long-axis-in-Z just
                // like these projectiles, verified from the .car extents) and
                // as the untouched vanilla software path below: the morph above
                // already baked the trajectory pitch into the vertices, so the
                // render adds only yaw + camera pitch. The -beta - pi/2 that
                // was here tilted bolts off-axis (double pitch + quarter turn),
                // so stuck bolts visibly swung with the camera.
                if (fabs(bullet[b].rpos.z) < 4000.0f)
                    RenderModelClip(Weapon.Bullet[bullet[b].parent].mptr.get(),
                                    bullet[b].rpos.x, bullet[b].rpos.y, bullet[b].rpos.z, 210, 0,
                                    -bullet[b].alpha - pi / 2.0f + CameraAlpha,
                                    CameraBeta);
                else
                    RenderModel(Weapon.Bullet[bullet[b].parent].mptr.get(),
                                bullet[b].rpos.x, bullet[b].rpos.y, bullet[b].rpos.z, 210, 0,
                                -bullet[b].alpha - pi / 2.0f + CameraAlpha,
                                CameraBeta);
            }
        }
    }

    // Flush all queued models (characters, ships, bullets) to GPU
    RenderWorldModels();
}

// Underwater full-screen overlay: restores the missing colour wash
// that both legacy C2 renderers (D3D and 3DFX) applied when submerged.
// The overlay uses CurFogColor (already set to WaterList[w].fogRGB by
// Controls.cpp) for dynamic per-water-body colouring, and darkens with
// CameraWaterDepthFactor.  Called from ShowVideo() (GLUI.cpp) like the
// legacy renderers.
void GLRenderer::DrawUnderwaterOverlay()
{
    if (!m_isUnderwater) return;

    float depth = CameraWaterDepthFactor;          // 0 at surface, 1 at ~1024u

    // CurFogColor is the depth-modulated water fog colour, refreshed every
    // frame by Controls.cpp (via FogsList[127].fogRGB).  It is packed
    // BGR: bits 0-7 = Blue, 8-15 = Green, 16-23 = Red (DecodeFogColorBGR).
    int baseB = CurFogColor & 0xFF;
    int baseG = (CurFogColor >> 8) & 0xFF;
    int baseR = (CurFogColor >> 16) & 0xFF;

    // Base alpha matches original C2 D3D: ~44%, deeper at depth.
    float alpha = 0.44f + depth * 0.30f;           // up to ~0.74 at max depth

    // The per-water-body depth tint is already baked into CurFogColor,
    // so the overlay simply washes that (correctly hued) colour over the
    // scene.  No extra blue-biased channel attenuation here, the old code
    // forced brown swamp water toward blue at depth even after the tint had
    // already tinted it correctly.
    // RenderFSRect decodes the packed colour as r = bits 16-23, g = bits 8-15,
    // b = bits 0-7 (i.e. red in the HIGH byte, blue in the LOW byte), so the
    // physical channels must be placed accordingly.  CurFogColor is BGR
    // (low byte = Blue, high byte = Red), hence baseR is the high byte and
    // baseB is the low byte below.
    uint32_t packed =
        (std::clamp(baseR, 0, 255) << 16) |
        (std::clamp(baseG, 0, 255) <<  8) |
        (std::clamp(baseB, 0, 255))       |
        (std::clamp(static_cast<int>(alpha * 255.0f), 0, 255) << 24);

    // Standard blend (not additive): overlay recolours and dims toward the
    // water body's own depth colour.
    RenderFSRect(packed, false);
}

// ── 2.17 Elements batching ──────────────────────────────────────────────
// Builds one element "circle" (octagon, matching D3D/3DFX) into `out` using the
// exact geometry/colour/depth math of RenderCircle(). Shared by the batched
// instanced path (RenderElements) so the optimised and fallback paths cannot
// diverge. RenderCircle() itself is left untouched as the per-element fallback.
void GLRenderer::BuildElementOctagon(std::vector<ModelVertex>& out,
                                float cx, float cy, float z,
                                float R, uint32_t RGBA, uint32_t RGBA2)
{
    auto unpackABGR = [](uint32_t c, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
        a = static_cast<uint8_t>((c >> 24) & 0xFF);
        b = static_cast<uint8_t>((c >> 16) & 0xFF);
        g = static_cast<uint8_t>((c >> 8) & 0xFF);
        r = static_cast<uint8_t>(c & 0xFF);
    };
    uint8_t cr, cg, cb, ca;
    uint8_t er, eg, eb, ea;
    unpackABGR(RGBA, cr, cg, cb, ca);
    unpackABGR(RGBA2, er, eg, eb, ea);

    float r  = floorf(R * 16.0f) / 16.0f;
    float r2 = floorf(0.65f * R * 16.0f) / 16.0f;

    float ndcX = (cx - VideoCX) / VideoCX;
    float ndcY = (VideoCY - cy) / VideoCY;

    const float nearPlane = 16.0f;
    const float farPlane  = static_cast<float>(ctViewR) * 256.0f + 4096.0f;
    const float fpn = farPlane + nearPlane;
    const float fmn = farPlane - nearPlane;
    float ndcZ_depth = 1.0f;
    if (z < 0.0f) {
        ndcZ_depth = fpn / fmn + (2.0f * farPlane * nearPlane) / (fmn * z);
        if (ndcZ_depth < -1.0f) ndcZ_depth = -1.0f;
        if (ndcZ_depth >  1.0f) ndcZ_depth =  1.0f;
    }

    const uint8_t lightByte  = 255;
    const uint8_t fogByte    = 255;
    const uint8_t cutoutByte = 0;

    auto makeCircleVertex = [&](float x, float y, uint8_t vr, uint8_t vg,
                                uint8_t vb, uint8_t va) -> ModelVertex {
        return {x, y, ndcZ_depth, 0.0f, 0.0f,
                lightByte, fogByte, va, cutoutByte,
                vr, vg, vb, {0,0,0,0,0}};
    };

    const float dx[8] = { 0.0f,  r2,  r,  r2,  0.0f, -r2, -r, -r2 };
    const float dy[8] = { -r,   -r2, 0.0f, r2,   r,    r2,  0.0f, -r2 };

    for (int i = 0; i < 8; i++) {
        int next = (i + 1) % 8;
        out.push_back(makeCircleVertex(ndcX, ndcY, cr, cg, cb, ca));
        float ex1 = ndcX + dx[i] / VideoCX;
        float ey1 = ndcY - dy[i] / VideoCY;
        out.push_back(makeCircleVertex(ex1, ey1, er, eg, eb, ea));
        float ex2 = ndcX + dx[next] / VideoCX;
        float ey2 = ndcY - dy[next] / VideoCY;
        out.push_back(makeCircleVertex(ex2, ey2, er, eg, eb, ea));
    }
}

// Draws a whole batch of element octagons in ONE call (2.17). Replicates
// RenderCircle()'s exact GL state setup/teardown so behaviour is identical to
// the per-element path, just with a single draw + buffer orphan.
void GLRenderer::DrawElementBatch(const std::vector<ModelVertex>& batch)
{
    if (batch.empty()) return;

    const std::array<float, 16> identity = {
        1.0f,0.0f,0.0f,0.0f, 0.0f,1.0f,0.0f,0.0f, 0.0f,0.0f,1.0f,0.0f, 0.0f,0.0f,0.0f,1.0f
    };
    UpdatePerFrameUBO(identity);
    m_modelShader.Use();
    // Projected world particles: reset presentation state left by held models.
    ApplyNightLightingUniforms(m_modelShader.GetProgramID());
    // No geometric beam for these NDC vertices (see RenderCircle).
    ApplyFlashlightUniforms(m_modelShader.GetProgramID(), false);
    glUniform1f(m_locModelTint, 0.0f);
    if (m_locModelCamFogAmount >= 0) {
        glUniform1f(m_locModelCamFogAmount, 0.0f);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_whiteTexture);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_whiteTexture);
#endif
    glBindVertexArray(m_modelVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_modelVBO);
    const GLsizeiptr vertexSize = static_cast<GLsizeiptr>(batch.size() * sizeof(ModelVertex));
    glBufferData(GL_ARRAY_BUFFER, vertexSize, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertexSize, batch.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(static_cast<uint32_t>(batch.size()) / 3);
#endif
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void GLRenderer::RenderCircle(float cx, float cy, float z, float R, uint32_t RGBA, uint32_t RGBA2)
{
    // The game stores colors in ABGR format (R in bits 0-7, B in bits 16-23).
    // D3D vertex colors are ARGB, so D3D inherently swaps R↔B when reading.
    // We must do the same: extract ABGR and pass as-is to the shader.
    auto unpackABGR = [](uint32_t c, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
        a = static_cast<uint8_t>((c >> 24) & 0xFF);
        b = static_cast<uint8_t>((c >> 16) & 0xFF);
        g = static_cast<uint8_t>((c >> 8) & 0xFF);
        r = static_cast<uint8_t>(c & 0xFF);
    };

    uint8_t cr, cg, cb, ca;
    uint8_t er, eg, eb, ea;
    unpackABGR(RGBA, cr, cg, cb, ca);
    unpackABGR(RGBA2, er, eg, eb, ea);

    // Clamp radius to sub-pixel precision (matching D3D)
    float r  = floorf(R * 16.0f) / 16.0f;
    float r2 = floorf(0.65f * R * 16.0f) / 16.0f;

    // Convert screen-space position to NDC (-1 to 1)
    float ndcX = (cx - VideoCX) / VideoCX;
    float ndcY = (VideoCY - cy) / VideoCY;

    // Compute proper NDC depth from camera-space z so particles are
    // correctly occluded by scene geometry. The hard-coded z=0.0001
    // mapped every particle to the middle of the depth buffer, causing
    // them to draw in front of almost everything.
    const float nearPlane = 16.0f;
    const float farPlane  = static_cast<float>(ctViewR) * 256.0f + 4096.0f;
    const float fpn = farPlane + nearPlane;
    const float fmn = farPlane - nearPlane;
    float ndcZ_depth = 1.0f;          // default: far plane (behind everything)
    if (z < 0.0f) {
        // Standard OpenGL perspective projection of view-space z into NDC [-1,1].
        ndcZ_depth = fpn / fmn + (2.0f * farPlane * nearPlane) / (fmn * z);
        if (ndcZ_depth < -1.0f) ndcZ_depth = -1.0f;
        if (ndcZ_depth >  1.0f) ndcZ_depth =  1.0f;
    }

    // Use the packed ModelVertex layout (Phase 1.4: 32 bytes, color
    // attributes are uint8 normalized). The model VAO's attribute
    // pointers expect this layout; the old CircleVertex used floats
    // for color fields, which the driver read as raw bytes, producing
    // garbage colors (same regression as RenderFSRect, fixed in d3c7d25).
    //
    // fog=255 (normalized to 1.0) makes the model shader output the
    // fog color (our desired particle color) instead of the texture.
    const uint8_t lightByte  = 255;
    const uint8_t fogByte    = 255;
    const uint8_t cutoutByte = 0;

    // 8 triangles forming an octagon with alternating outer/inner radius
    // Matches D3D: angle 0=R, 45=R2, 90=R, 135=R2, ...
    std::vector<ModelVertex> vertices;
    vertices.reserve(24);

    auto makeCircleVertex = [&](float x, float y, uint8_t vr, uint8_t vg,
                               uint8_t vb, uint8_t va) -> ModelVertex {
        return {x, y, ndcZ_depth, 0.0f, 0.0f,
                lightByte, fogByte, va, cutoutByte,
                vr, vg, vb, {0,0,0,0,0}};
    };

    // 8 screen-space offsets matching D3D/3DFX octagon layout.
    // The diagonals are at (±R2, ±R2) giving effective radius ≈0.919·R,
    // producing a much smoother octagon than the old polar code that
    // placed diagonal vertices at only 0.65·R (making them look pointy).
    const float dx[8] = { 0.0f,  r2,  r,  r2,  0.0f, -r2, -r, -r2 };
    const float dy[8] = { -r,   -r2, 0.0f, r2,   r,    r2,  0.0f, -r2 };

    for (int i = 0; i < 8; i++) {
        int next = (i + 1) % 8;

        // Triangle: center, vertex i, vertex i+1
        vertices.push_back(makeCircleVertex(ndcX, ndcY, cr, cg, cb, ca));

        float ex1 = ndcX + dx[i] / VideoCX;
        float ey1 = ndcY - dy[i] / VideoCY;
        vertices.push_back(makeCircleVertex(ex1, ey1, er, eg, eb, ea));

        float ex2 = ndcX + dx[next] / VideoCX;
        float ey2 = ndcY - dy[next] / VideoCY;
        vertices.push_back(makeCircleVertex(ex2, ey2, er, eg, eb, ea));
    }

    // 2D HUD circles: vertices are in NDC space. Upload the identity
    // projection to the UBO so gl_Position = projection * vec4(pos, 1)
    // passes the NDC coordinates through unchanged.
    const std::array<float, 16> identity = {
        1.0f,0.0f,0.0f,0.0f, 0.0f,1.0f,0.0f,0.0f, 0.0f,0.0f,1.0f,0.0f, 0.0f,0.0f,0.0f,1.0f
    };

    UpdatePerFrameUBO(identity);
    m_modelShader.Use();
    // These projected world effects must not inherit held-model presentation.
    ApplyNightLightingUniforms(m_modelShader.GetProgramID());
    // NDC coordinates cannot drive the geometric beam.
    ApplyFlashlightUniforms(m_modelShader.GetProgramID(), false);
    glUniform1f(m_locModelTint, 0.0f);
    if (m_locModelCamFogAmount >= 0) {
        glUniform1f(m_locModelCamFogAmount, 0.0f);
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif
    // uProjection in PerFrame UBO (Phase 1.1)

    glEnable(GL_DEPTH_TEST);
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif
    glEnable(GL_BLEND);
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_whiteTexture);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_whiteTexture);
#endif
    glBindVertexArray(m_modelVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_modelVBO);
    const GLsizeiptr vertexSize = static_cast<GLsizeiptr>(vertices.size() * sizeof(ModelVertex));
    glBufferData(GL_ARRAY_BUFFER, vertexSize, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertexSize, vertices.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(static_cast<uint32_t>(vertices.size()) / 3);
#endif
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// Blend an ABGR color (R in bits 0-7, B in 16-23, A in 24-31) toward the
// current fog color at the given world position, preserving the source
// alpha. Used to fog particles, blood trails, and snow, the legacy D3D/3DFX
// renderers pre-baked fog into the element RGBA, but the GL
// pipeline doesn't reuse that, so we apply the fog here at draw time using
// the same CalcFogLevel() the rest of the scene uses.
static uint32_t ApplyFogSampleToABGR(uint32_t abgr, const FogSample& fog)
{
    if (fog.amount <= 0.0f) {
        return abgr;
    }

    const float a = static_cast<float>((abgr >> 24) & 0xFF) / 255.0f;
    const float b = static_cast<float>((abgr >> 16) & 0xFF) / 255.0f;
    const float g = static_cast<float>((abgr >> 8) & 0xFF) / 255.0f;
    const float r = static_cast<float>(abgr & 0xFF) / 255.0f;

    const float k = fog.amount;
    const float outR = r * (1.0f - k) + fog.color.x * k;
    const float outG = g * (1.0f - k) + fog.color.y * k;
    const float outB = b * (1.0f - k) + fog.color.z * k;

    const uint32_t A = static_cast<uint32_t>(a * 255.0f);
    const uint32_t R = static_cast<uint32_t>(outR * 255.0f);
    const uint32_t G = static_cast<uint32_t>(outG * 255.0f);
    const uint32_t B = static_cast<uint32_t>(outB * 255.0f);

    return (A << 24) | (B << 16) | (G << 8) | R;
}

void GLRenderer::RenderElements()
{
#ifdef GL_PERF_HOOKS
    GL_PERF_SCOPE("RenderElements");
#endif

    // 2.17: when GPUF_ELEMENTS_INSTANCING is on, accumulate all element
    // octagons into one vertex buffer and draw them in a single call
    // (DrawElementBatch) instead of one draw per element. The original
    // per-element RenderCircle() path is kept as the fallback and is used
    // when the feature is off (disable via config.cfg "gpufeatures 0").
    const bool elementsInstanced = GpuFeatureEnabled(GPUF_ELEMENTS_INSTANCING);
    m_elementBatch.clear();
    if (m_elementBatch.capacity() < 1024) {
        m_elementBatch.reserve(1024);
    }

    // ── Regular elements (muzzle flashes, impact sparks, etc.) ─────
    for (int eg = 0; eg < ElCount; eg++) {
        for (int e = 0; e < Elements[eg].ECount; e++) {
            TElement* el = &Elements[eg].EList[e];
            Vector3d worldRelPos;
            worldRelPos.x = el->pos.x - CameraX;
            worldRelPos.y = el->pos.y - CameraY;
            worldRelPos.z = el->pos.z - CameraZ;
            float r = el->R;

            const Vector3d rpos = RotateVector(worldRelPos);
            if (rpos.z > -64) continue;
            if (fabs(rpos.x) > -rpos.z) continue;
            if (fabs(rpos.y) > -rpos.z) continue;

            // Sample fog once per surviving particle before rotation coords are lost.
            const FogSample fog = SampleFogAtPoint(worldRelPos, false);
            const uint32_t fogRGBA = ApplyFogSampleToABGR(Elements[eg].RGBA, fog);
            const uint32_t fogRGBA2 = ApplyFogSampleToABGR(Elements[eg].RGBA2, fog);

            float sx = VideoCX - static_cast<int>((CameraW * rpos.x / rpos.z * 16)) / 16.0f;
            float sy = VideoCY + static_cast<int>((CameraH * rpos.y / rpos.z * 16)) / 16.0f;
            if (elementsInstanced)
                BuildElementOctagon(m_elementBatch, sx, sy, rpos.z, -r * CameraW * 0.64f / rpos.z, fogRGBA, fogRGBA2);
            else
                RenderCircle(sx, sy, rpos.z, -r * CameraW * 0.64f / rpos.z,
                             fogRGBA, fogRGBA2);
        }
    }

    // ── Blood trails ──────────────────────────────────────────────
    for (int b = 0; b < BloodTrail.Count; b++) {
        Vector3d worldRelPos = BloodTrail.Trail[b].pos;
        worldRelPos.x = worldRelPos.x - CameraX;
        worldRelPos.y = worldRelPos.y - CameraY;
        worldRelPos.z = worldRelPos.z - CameraZ;

        const Vector3d rpos = RotateVector(worldRelPos);
        if (rpos.z > -64) continue;
        if (fabs(rpos.x) > -rpos.z) continue;
        if (fabs(rpos.y) > -rpos.z) continue;

        uint32_t A1 = (0xE0 * BloodTrail.Trail[b].LTime / 20000);
        if (A1 > 0xE0) A1 = 0xE0;
        uint32_t A2 = (0x20 * BloodTrail.Trail[b].LTime / 20000);
        if (A2 > 0x20) A2 = 0x20;

        // Blood colors are constructed in ARGB format (R<<16 | G<<8 | B).
        // conv_xGx processes them but returns unchanged in daytime.
        // RenderCircle expects ABGR, so convert: swap R and B channels.
        int dr = DinoInfo[BloodTrail.Trail[b].Owner].bloodRed;
        int dg = DinoInfo[BloodTrail.Trail[b].Owner].bloodGreen;
        int db = DinoInfo[BloodTrail.Trail[b].Owner].bloodBlue;
        uint32_t centerColor = (A1 << 24) | conv_xGx((db << 16) | (dg << 8) | dr);
        uint32_t edgeColor   = (A2 << 24) | conv_xGx((db/2 << 16) | (dg/2 << 8) | dr/2);

        const FogSample fog = SampleFogAtPoint(worldRelPos, false);
        const uint32_t fogCenter = ApplyFogSampleToABGR(centerColor, fog);
        const uint32_t fogEdge   = ApplyFogSampleToABGR(edgeColor, fog);

        float sx = VideoCX - static_cast<int>((CameraW * rpos.x / rpos.z * 16)) / 16.0f;
        float sy = VideoCY + static_cast<int>((CameraH * rpos.y / rpos.z * 16)) / 16.0f;

        if (elementsInstanced)
            BuildElementOctagon(m_elementBatch, sx, sy, rpos.z, -12.0f * CameraW * 0.64f / rpos.z, fogCenter, fogEdge);
        else
            RenderCircle(sx, sy, rpos.z, -12.0f * CameraW * 0.64f / rpos.z,
                         fogCenter, fogEdge);
    }

    // ── Snow particles ────────────────────────────────────────────
    for (int st = 0; st < SnowCh; st++) {
        for (int s = SnowInfo[st].addr; s < SnowInfo[st].addr + SnowInfo[st].SnCount; s++) {
            Vector3d worldRelPos = Snow[s].pos;
            worldRelPos.x = worldRelPos.x - CameraX;
            worldRelPos.y = worldRelPos.y - CameraY;
            worldRelPos.z = worldRelPos.z - CameraZ;

            const Vector3d rpos = RotateVector(worldRelPos);
            if (rpos.z > -64) continue;
            if (fabs(rpos.x) > -rpos.z) continue;
            if (fabs(rpos.y) > -rpos.z) continue;

            uint32_t A11 = SnowInfo[st].snow_a;
            if (Snow[s].ftime) {
                A11 = A11 * (2000 - Snow[s].ftime) / 2000;
            }

            // Snow colors use conv_xGx which expects ABGR (R in bits 0-7)
            uint32_t centerColor = (A11 << 24) |
                conv_xGx((SnowInfo[st].snow_b << 16) |
                (SnowInfo[st].snow_g << 8) |
                SnowInfo[st].snow_r);

            uint32_t edgeColor = ((A11 / 7) << 24) |
                conv_xGx((SnowInfo[st].snow_b / 2 << 16) |
                (SnowInfo[st].snow_g / 2 << 8) |
                SnowInfo[st].snow_r / 2);

            const FogSample fog = SampleFogAtPoint(worldRelPos, false);
            const uint32_t fogCenter = ApplyFogSampleToABGR(centerColor, fog);
            const uint32_t fogEdge   = ApplyFogSampleToABGR(edgeColor, fog);

            float sx = VideoCX - static_cast<int>((CameraW * rpos.x / rpos.z * 16)) / 16.0f;
            float sy = VideoCY + static_cast<int>((CameraH * rpos.y / rpos.z * 16)) / 16.0f;

            if (elementsInstanced)
                BuildElementOctagon(m_elementBatch, sx, sy, rpos.z,
                                   -8.0f * CameraW * 0.64f / rpos.z * SnowInfo[st].snow_rad,
                                   fogCenter, fogEdge);
            else
                RenderCircle(sx, sy, rpos.z,
                             -8.0f * CameraW * 0.64f / rpos.z * SnowInfo[st].snow_rad,
                             fogCenter, fogEdge);
        }
    }

    if (elementsInstanced && !m_elementBatch.empty()) {
        DrawElementBatch(m_elementBatch);
    }
}

unsigned int GLRenderer::Expand1555to8888(unsigned short c)
{
    if (c == 0) return 0x00000000;

    unsigned int r = (c >> 10) & 0x1F;
    unsigned int g = (c >> 5) & 0x1F;
    unsigned int b = c & 0x1F;

    r = (r << 3) | (r >> 2);
    g = (g << 3) | (g >> 2);
    b = (b << 3) | (b >> 2);

    return 0xFF000000 | (b << 16) | (g << 8) | r;
}

std::array<float, 16> GLRenderer::BuildLegacyProjection()
{
    const float nearPlane = 16.0f;
    const float farPlaneCandidate = static_cast<float>(ctViewR * 256 + 4096);
    const float farPlane = nearPlane + 1.0f > farPlaneCandidate ? nearPlane + 1.0f : farPlaneCandidate;
    const float left = -nearPlane * static_cast<float>(VideoCX) / CameraW;
    const float right = nearPlane * static_cast<float>(WinW - VideoCX) / CameraW;
    const float top = nearPlane * static_cast<float>(VideoCY) / CameraH;
    const float bottom = -nearPlane * static_cast<float>(WinH - VideoCY) / CameraH;

    return {
        (2.0f * nearPlane) / (right - left), 0.0f, 0.0f, 0.0f,
        0.0f, (2.0f * nearPlane) / (top - bottom), 0.0f, 0.0f,
        (right + left) / (right - left), (top + bottom) / (top - bottom), -(farPlane + nearPlane) / (farPlane - nearPlane), -1.0f,
        0.0f, 0.0f, -(2.0f * farPlane * nearPlane) / (farPlane - nearPlane), 0.0f
    };
}

Vector3d GLRenderer::DecodeFogColor(int rgb)
{
    return {
        static_cast<float>(rgb & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
        static_cast<float>((rgb >> 16) & 0xFF) / 255.0f
    };
}

Vector3d GLRenderer::GetCurrentFogColor()
{
    if (IsUnderwater() && FogsList[127].fogRGB) {
        return DecodeFogColorBGR(FogsList[127].fogRGB);
    }

    if (CAMERAINFOG && CameraFogI > 0) {
        return DecodeFogColor(FogsList[CameraFogI].fogRGB);
    }

    // When not in a fog volume, always return the sky color.
    // The previous code fell through to CurFogColor (a CalcFogLevel
    // side-effect) which could be a stale fog pocket color from a
    // terrain vertex lookup, causing a color mismatch with the sky.
    return {
        static_cast<float>(SkyR) / 255.0f,
        static_cast<float>(SkyG) / 255.0f,
        static_cast<float>(SkyB) / 255.0f
    };
}

Vector3d GLRenderer::GetFogColorForMapPoint(int mapX, int mapY)
{
    return GetFogColorForMapPoint(GetFogIndexForMapPoint(mapX, mapY));
}

// Phase 2.x: fogIndex overload: caller already computed GetFogIndexForMapPoint.
// Eliminates the duplicate FogsMap lookup when both fog amount and fog color
// are needed for the same (x,y) corner.
Vector3d GLRenderer::GetFogColorForMapPoint(int fogIndex)
{
    if (IsUnderwater()) {
        return GetDistanceFogColor();
    }

    // Clear terrain inherits the camera pocket's calculated fog amount, so
    // its colour must inherit the same volume rather than use the sky colour.
    fogIndex = ResolveTerrainFogIndex(fogIndex, CAMERAINFOG != 0, CameraFogI);
    if (FOGON && fogIndex > 0) {
        const float sunLight = g_GLRenderer ? g_GLRenderer->GetSunLight() : 0.0f;
        return DecodeFogColor(ApplySunFogColourShift(FogsList[fogIndex].fogRGB, sunLight));
    }

    return GetDistanceFogColor();
}

void GLRenderer::ResolveTerrainFogColor(int fogIndex)
{
    if (fogIndex < 0 || fogIndex >= static_cast<int>(m_terrainFogColorCache.size())) {
        fogIndex = 0;
    }

    const size_t index = static_cast<size_t>(fogIndex);
    if (!m_terrainFogColorValid[index]) {
        // All inputs used by GetFogColorForMapPoint are stable between the
        // terrain and water passes in one rendered frame: underwater state,
        // FOGON, camera pocket state, sky colour, fog records, and sun visibility.
        // Index 0 now caches the camera-pocket colour while inside fog. Resolve
        // each index once instead of decoding it for every terrain corner.
        const Vector3d color = GetFogColorForMapPoint(fogIndex);
        m_terrainFogColorCache[index] = color;
        m_terrainFogColorBytes[index] = {
            Float01ToByte(color.x),
            Float01ToByte(color.y),
            Float01ToByte(color.z)
        };
        m_terrainFogColorValid[index] = 1;
    }
}

void GLRenderer::UpdateCameraFogEnvelope()
{
    // compute the *target* envelope for this frame, then smooth the
    // actual values toward it so entering/leaving a fog volume fades the
    // global envelope in/out instead of snapping.  flb is low-passed
    // (m_camEnvFlbSmooth) so head-bob, which oscillates CameraY and thus flb
    // does not flip the check on/off every bob.
    float targetAmount = 0.0f;
    float targetViewmodelAmount = 0.0f;
    Vector3d targetColor = {0.0f, 0.0f, 0.0f};

    if (FOGON && !IsUnderwater() && CAMERAINFOG && CameraFogI > 0 && CameraFogI < 127) {
        const TFogEntity& fog = FogsList[CameraFogI];

        // CAMERAINFOG is set from the camera's map cell (Controls.cpp), so it
        // is true whenever the camera is horizontally inside a fog volume
        // regardless of eye height.  flb is the fog top relative to the eye:
        // >0 = top above the eye (tall fog), <0 = a shorter ground/body-level
        // layer the player still stands in.  Only a truly foot-level puddle
        // (flb far below the feet) is excluded (see kFootCut).
        // flb = how far the eye sits below the fog top (fog units).  Low-passed
        // into m_camEnvFlbSmooth so head-bob, which oscillates CameraY and
        // thus flb, cannot flip the submersion gate on/off every bob.
        const float flb = (fog.YBegin * ctHScale - CameraY) / ctHScale;
        constexpr float kFlbSmooth = 0.05f;   // low-pass on flb (kills head-bob)
        m_camEnvFlbSmooth += (flb - m_camEnvFlbSmooth) * kFlbSmooth;

        // Envelope strength now tracks the volume's REAL density.  fog.FLimit is
        // the max opacity the engine assigns the volume (0..255), so a light /
        // low-FLimit pocket only ever produces a light global envelope instead
        // of the old fixed 0.5 floor that over-fogged thin volumes.  flb is
        // used purely as the submersion GATE: the envelope engages only while
        // the eye is actually below the fog top, so a foot-level puddle (or any
        // volume the eye sits above) stays clear.
        if (m_camEnvFlbSmooth > 0.0f) {
            // FLimit is the ceiling; Transp is the OTHER half of "how dense
            // the fog is", the distance-ramp speed (smaller = builds up
            // faster = reads denser).  Fold Transp in as a gentle, bounded
            // strength nudge so a fast-building volume fogs harder globally and
            // a soft one fogs lighter, matching how the in-scene fog already
            // uses Transp.  Bounded by the clamp so a light volume still
            // stays light (no return of the over-fogging bug).  kRefTransp is a
            // typical Transp; tune it against the map's actual fog values.
            constexpr float kRefTransp = 160.0f;   // typical Transp (tune)
            const float transpFactor = std::clamp(
                kRefTransp / std::max(fog.Transp, 1.0f), 0.5f, 1.5f);
            // Clamped to 1.0: every consumer mix()es with this amount, and
            // anything above 1.0 extrapolates past the fog colour (inverted
            // skies) and clips to white (blowout) instead of fogging fully.
            targetAmount = std::min((fog.FLimit / 255.0f) * transpFactor, 1.0f);
            // Tie viewmodel/3D-HUD fog to local optical density and submersion
            // depth, staying strictly below the fog on nearby world geometry
            // (3 tiles away) so the weapon never reads foggier than trees right
            // behind the barrel.
            constexpr float kViewmodelProbeDist = 2048.0f;
            constexpr float kNearTreeDist = 768.0f;
            const float effectiveTransp = (std::max)(fog.Transp, 1.0f);
            const float depthFactor = std::clamp(m_camEnvFlbSmooth / 2.5f, 0.0f, 1.0f);
            const float localFog = (std::max)(
                0.0f,
                (std::min)(2.0f * m_camEnvFlbSmooth * (kViewmodelProbeDist / effectiveTransp),
                           fog.FLimit));
            const float localFogFrac = localFog / 255.0f;
            const float nearTreeVertexFog = (std::max)(
                0.0f,
                (std::min)(2.0f * m_camEnvFlbSmooth * ((kNearTreeDist + 0.5f * effectiveTransp) / effectiveTransp),
                           fog.FLimit)) / 255.0f;
            const float nearTreeEnv = targetAmount * 0.25f;
            const float nearTreeTotal = (std::min)(
                1.0f - (1.0f - nearTreeVertexFog) * (1.0f - nearTreeEnv),
                1.0f);
            const float candidate = (std::max)(localFogFrac, nearTreeEnv * 1.35f * depthFactor);
            targetViewmodelAmount = (std::min)(
                (std::min)(candidate, nearTreeTotal * 0.95f),
                0.45f);
            targetColor  = GetFogColorForMapPoint(CameraFogI);
        }
    }

    // Temporal smoothing (per-frame lerp).  Gentle fade in/out.
    // Tunable: higher = snappier, lower = slower.
    constexpr float kSmooth = 0.05f;
    if (m_camEnvelopeAmount < 0.001f && m_camViewmodelFogAmount < 0.001f && targetAmount > 0.0f) {
        m_camEnvelopeColor = targetColor;
    } else if (targetAmount > 0.0f) {
        m_camEnvelopeColor.x += (targetColor.x - m_camEnvelopeColor.x) * kSmooth;
        m_camEnvelopeColor.y += (targetColor.y - m_camEnvelopeColor.y) * kSmooth;
        m_camEnvelopeColor.z += (targetColor.z - m_camEnvelopeColor.z) * kSmooth;
    }
    m_camEnvelopeAmount += (targetAmount - m_camEnvelopeAmount) * kSmooth;
    m_camViewmodelFogAmount += (targetViewmodelAmount - m_camViewmodelFogAmount) * kSmooth;
}

float GLRenderer::Clamp01(float value)
{
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

float GetTerrainFogAmountForMapPoint(int mapX, int mapY, int legacyFog)
{
    return GetTerrainFogAmountForMapPoint(GetFogIndexForMapPoint(mapX, mapY), legacyFog);
}

// Phase 2.x: fogIndex overload: caller already computed GetFogIndexForMapPoint.
// Eliminates the duplicate FogsMap lookup when both fog amount and fog color
// are needed for the same (x,y) corner.

void GLRenderer::DrawVertexBatch(const TerrainVertex* vertices, size_t count, const char* drawScopeName)
{
    (void)drawScopeName;
    if (count == 0 || !m_terrainVBO) {
        return;
    }

    const GLsizeiptr vertexSize = static_cast<GLsizeiptr>(count * sizeof(TerrainVertex));
    const bool persistentReady = m_usePersistentTerrainVBO && EnsureTerrainStreamCapacity(count) && m_terrainMappedPtr;
    glBindVertexArray(m_terrainVAO);
    if (persistentReady) {
        const size_t slice = m_terrainStreamNextSlice;
        m_terrainStreamNextSlice = (m_terrainStreamNextSlice + 1) % kTerrainStreamSlices;

        GLsync& fence = m_terrainStreamFences[slice];
        if (fence) {
            GLenum wait = glClientWaitSync(fence, 0, 0);
            if (wait == GL_TIMEOUT_EXPIRED) {
                wait = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
            }
            (void)wait;
            glDeleteSync(fence);
            fence = nullptr;
        }

        const size_t byteOffset = slice * m_terrainStreamSliceBytes;
        std::memcpy(static_cast<unsigned char*>(m_terrainMappedPtr) + byteOffset, vertices, static_cast<size_t>(vertexSize));
        {
            GL_PERF_SCOPE(drawScopeName);
            glDrawArrays(GL_TRIANGLES, static_cast<GLint>(slice * m_terrainStreamSliceVertices), static_cast<GLsizei>(count));
        }
        fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    } else {
        glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
        glBufferData(GL_ARRAY_BUFFER, vertexSize, nullptr, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vertexSize, vertices);
        {
            GL_PERF_SCOPE(drawScopeName);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(count));
        }
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(static_cast<uint32_t>(count) / 3);
#endif
}

void GLRenderer::DrawFrame(const RenderFrameContext& ctx)
{
    // Phase 2.1: forward to the full rendering pipeline.
    // DrawScene() calls PreCashGroundModel (updates VMap/VMap2 from
    // current camera position), then renders sky, terrain, water,
    // models, vegetation, shadows, and UI elements.
    // Future: replace global reads with ctx.WinW, ctx.fogColor, etc.
    (void)ctx;
    ::DrawScene();
}

void GLRenderer::DrawScene()
{
    RenderGround();
    RenderWater();
}

void GLRenderer::ClearVideoBuf()
{
    // NOTE: do NOT reset m_uploadedTerrainTextures here: ClearVideoBuf is
    // called every frame from RenderSkyPlane(). Invalidating the cache
    // per-frame forces RenderTerrain() and RenderWaterSurface() to re-upload
    // every terrain texture layer on every draw (~10-20 glTexSubImage3D
    // calls per frame), which tanks CPU and GPU performance.
    const Vector3d fogColor = GetDistanceFogColor();
    glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void GLRenderer::WaitRetrace()
{
}

void GLRenderer::PostProcess()
{
    if (m_hdc && m_hwnd) {
#ifdef GL_PERF_HOOKS
        glperf_swap_begin();
#endif
        SwapBuffers(m_hdc);
#ifdef GL_PERF_HOOKS
        glperf_swap_end();
#endif
    }
}

// Copy picture pixels directly to lpVideoBuf (matching C1 and D3D/3DFX approach).
// lpVideoBuf is a 16-bit DIB section, pictures are already in 565 format after conv_pic.

// Phase 2.20: upload lpVideoBuf directly as GL_RGB5 texture.
// lpVideoBuf is 16-bit X1R5G5B5, top-down, stride = VideoPitch.
// The fragment shader converts 555→RGBA8 and handles transparency.

void GLRenderer::SetVideoMode(int w, int h)
{
    glViewport(0, 0, w, h);
}

void GLRenderer::SetFullScreen()
{
}

bool GLRenderer::IsSoftwareStyle() const
{
    return false;
}

#endif // _gl
