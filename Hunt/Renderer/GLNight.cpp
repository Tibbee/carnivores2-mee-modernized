// ==========================================================================
// GLNight.cpp: Night vision presentation and night-lighting uniforms
//
// Night vision is a single fullscreen pass over the composed frame, not an
// additive overlay. The old additive rectangle added a fixed amount of green
// to every pixel, lifting blacks to a flat mid-green and clipping highlights;
// this pass grades by luminance, so black stays black and the effect reads as
// a phosphor tube instead of a green filter. See Hunt/Core/NightVision.h for
// the tested reference maths and shaders/night_vision.frag for the look.
// ==========================================================================

#include "Hunt.h"
#include "GLRenderer.h"
#include "Renderer/GLUtils.h"
#include "Core/NightLighting.h"
#include "Core/NightVision.h"

#ifdef _gl

#include "glad/glad.h"
#include <algorithm>

#ifdef GL_PERF_HOOKS
#include "Renderer/GLPerf.h"
#endif

bool GLRenderer::InitializeNightVision()
{
    if (!m_nightVisionProgram.LoadFromFile("shaders/night_vision.vert",
            "shaders/night_vision.frag")) {
        // Night vision is optional equipment: a failed shader must not take
        // the renderer down. RenderNightVision() reports failure and ShowVideo
        // keeps the legacy additive wash as its fallback.
        LOG_ERROR("Night vision shader compilation failed; keeping the legacy green overlay");
        return false;
    }
    LOG_INFO("Night vision shader compilation succeeded");

    const GLuint program = m_nightVisionProgram.GetProgramID();
    auto& locations = m_nightVisionLocations;
    locations.texture = glGetUniformLocation(program, "uSceneTexture");
    locations.texelSize = glGetUniformLocation(program, "uTexelSize");
    locations.rasterScale = glGetUniformLocation(program, "uRasterScale");
    locations.gain = glGetUniformLocation(program, "uGain");
    locations.lift = glGetUniformLocation(program, "uLift");
    locations.bloom = glGetUniformLocation(program, "uBloom");
    locations.grain = glGetUniformLocation(program, "uGrain");
    locations.vignette = glGetUniformLocation(program, "uVignette");
    locations.scanlines = glGetUniformLocation(program, "uScanlines");
    locations.seed = glGetUniformLocation(program, "uSeed");
    locations.shadowTint = glGetUniformLocation(program, "uShadowTint");
    locations.phosphorTint = glGetUniformLocation(program, "uPhosphorTint");

    m_nightVisionProgram.Use();
    glUniform1i(locations.texture, 0);
    return true;
}

void GLRenderer::ShutdownNightVision()
{
    if (m_nightSceneTex && m_hrc) {
        glDeleteTextures(1, &m_nightSceneTex);
        m_nightSceneTex = 0;
    }
    // m_nightVisionProgram destroyed by the GLShader destructor, which needs
    // the context still current; Shutdown() releases this before the context.
    m_nightTexWidth = 0;
    m_nightTexHeight = 0;
    m_nightVisionLocations = NightVisionUniformLocations{};
}

bool GLRenderer::RenderNightVision()
{
    if (!m_nightVisionProgram.IsValid() || m_nightVisionLocations.texture < 0) return false;
    // The pass draws through the shared UI quad; without it there is nothing
    // to sample into and ShowVideo's additive fallback is the safe path.
    if (!m_uiVAO || WinW <= 0 || WinH <= 0) return false;

    // One full-frame copy per displayed frame while the accessory is on. It is
    // a GPU blit, not a CPU readback, and only happens with night vision on.
    EnsureNightSceneTex(m_nightSceneTex, m_nightTexWidth, m_nightTexHeight, WinW, WinH);
    glBindTexture(GL_TEXTURE_2D, m_nightSceneTex);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_nightSceneTex);
#endif
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, WinW, WinH);

    GLint blendSaved = 0;
    glGetIntegerv(GL_BLEND, &blendSaved);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    m_nightVisionProgram.Use();
    const auto& locations = m_nightVisionLocations;
    const NightVisionSettings& settings = NightVisionOptions();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_nightSceneTex);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_nightSceneTex);
#endif
    // One draw per frame: every value is uploaded, no cache needed. The
    // per-draw caches elsewhere exist for hundreds of draws per frame.
    glUniform2f(locations.texelSize, 1.0f / static_cast<float>(WinW),
        1.0f / static_cast<float>(WinH));
    glUniform1f(locations.rasterScale, (std::max)(WinH / 1080.0f, 1.0f));
    glUniform1f(locations.gain, std::clamp(settings.gainPct, 100, 800) / 100.0f);
    glUniform1f(locations.lift, NightVisionExponent(settings));
    glUniform1f(locations.bloom, std::clamp(settings.bloomPct, 0, 100) / 100.0f);
    glUniform1f(locations.grain, std::clamp(settings.grainPct, 0, 100) / 100.0f);
    glUniform1f(locations.vignette, std::clamp(settings.vignettePct, 0, 100) / 100.0f);
    glUniform1f(locations.scanlines, std::clamp(settings.scanlinesPct, 0, 100) / 100.0f);
    // Redraw the grain about 30 times a second: at frame rate it reads as
    // per-frame static, and slower looks like a frozen texture.
    glUniform1f(locations.seed, static_cast<float>((RealTime / 33) % 1000));
    glUniform3fv(locations.shadowTint, 1, NightVisionShadowTint(settings).data());
    glUniform3fv(locations.phosphorTint, 1, NightVisionPhosphorTint(settings).data());

    glBindVertexArray(m_uiVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(2);
#endif
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    if (blendSaved) glEnable(GL_BLEND);
    return true;
}

void GLRenderer::ApplyNightLightingUniforms(unsigned int program, NightDrawKind kind, bool moonBody)
{
    if (program == 0) return;
    auto cached = m_nightLocations.find(program);
    if (cached == m_nightLocations.end()) {
        const NightUniformLocations fresh = {
            glGetUniformLocation(program, "uNightStrength"),
            glGetUniformLocation(program, "uNightSettings"),
            glGetUniformLocation(program, "uNightPresentation"),
            glGetUniformLocation(program, "uMoonBrightness"),
        };
        cached = m_nightLocations.emplace(program, fresh).first;
    }
    // Evaluate every draw, but upload only on first use or a value change.
    // The first non-moon draw still resets a moon gain to 1; subsequent world,
    // held-model and overlay draws reuse it without another driver call.
    if (cached->second.moonBrightness >= 0) {
        const float moonGain = NightMoonBrightnessGain(OptDayNight, moonBody, NightLightingOptions());
        if (cached->second.moonBrightnessValue.shouldUpload(moonGain))
            glUniform1f(cached->second.moonBrightness, moonGain);
    }
    // Compute desired state every draw; changed values (including resets) upload.
    const auto presentation = NightPresentationParameters(OptDayNight, NightVisionOn != 0,
        FlashlightEnabled(), NightLightingOptions(), kind);
    if (cached->second.presentation >= 0 &&
        cached->second.presentationValue.shouldUpload(presentation))
        glUniform3fv(cached->second.presentation, 1, presentation.data());
    // Modded/older shaders without the new uniform keep their world grade.
    const bool presentationEnabled = cached->second.presentation >= 0 && presentation[2] > 0.5f;
    const float strength = kind != NightDrawKind::Unaffected &&
        !presentationEnabled && OptDayNight == 2 && !NightVisionOn ? 1.0f : 0.0f;
    if (cached->second.strength >= 0 && cached->second.strengthValue.shouldUpload({strength}))
        glUniform1f(cached->second.strength, strength);
    if (cached->second.settings >= 0) {
        const auto parameters = NightLightingParameters(OptDayNight, NightVisionOn != 0,
            NightLightingOptions());
        if (cached->second.settingsValue.shouldUpload(parameters))
            glUniform4fv(cached->second.settings, 1, parameters.data());
    }
}

#endif // _gl
