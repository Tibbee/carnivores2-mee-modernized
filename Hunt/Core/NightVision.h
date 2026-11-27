#pragma once

// OpenGL night-vision presentation policy.
//
// Night vision used to be an additive green fullscreen rectangle: a fixed
// amount of green light was added to every pixel, so the darkest shadow
// started at a mid-green and bright areas clipped. The image lost its
// contrast, and because the world kept its full colour under the wash,
// saturated surfaces read as muddy patches.
//
// The replacement grades the composed frame by luminance in one fullscreen
// pass (shaders/night_vision.frag): gain -> soft shoulder -> shadow-lift
// gamma, then a dark-tube to phosphor tint, highlight halation, grain,
// vignette and optional raster lines. Black input stays black.
//
// This header is the tested reference for that shader's level and tint
// maths; keep the two in step. Settings are config.cfg scalars, not profile
// data, and are reset with the other night options on engine init.

#include "ConfigParse.h"
#include <algorithm>
#include <array>
#include <cmath>

// The phosphor colour is the highlight end of the ramp. The dark-tube floor is
// a fixed fraction of it, so one three-channel choice drives the whole image
// (amber goggles are amber in the shadows too) instead of needing a second tint.
inline constexpr float kNightVisionShadowScale = 0.09f;

// Linear below the knee, exponential shoulder above it: highlights roll toward
// white instead of clipping. Mirrored by kShoulder in night_vision.frag.
inline constexpr float kNightVisionShoulder = 0.72f;

struct NightVisionSettings {
    int gainPct = 100;     // 100..800 percent of scene luminance.
    int liftPct = 60;      // 0..100 shadow lift; the gamma exponent is 1 - lift/200.
    int bloomPct = 30;     // 0..100 halation around above-shoulder pixels.
    int grainPct = 10;     // 0..100 sensor noise.
    int vignettePct = 45;  // 0..100 edge darkening.
    int scanlinesPct = 0;  // 0..100 raster-row darkening.
    float red = 0.20f;     // 0..1 phosphor red channel (linear).
    float green = 1.00f;   // 0..1 phosphor green channel.
    float blue = 0.36f;    // 0..1 phosphor blue channel.
};

inline NightVisionSettings& NightVisionOptions() {
    static NightVisionSettings settings;
    return settings;
}

enum class NightVisionOption { Gain, Lift, Bloom, Grain, Vignette, Scanlines };
// Tint channels are linear 0..1 because they come from the workbench colour
// picker, which formats and persists floats (like the beam tint).
enum class NightVisionTintChannel { Red, Green, Blue };

// Strict scalar parsing, like the other night settings: a rejected value
// leaves the previous setting in place. Gain has its own range because it is
// the only multiplier that may exceed 100 percent.
inline bool ParseNightVisionOption(NightVisionOption option, const char* text,
    NightVisionSettings& settings) {
    int value = 0;
    const int maximum = option == NightVisionOption::Gain ? 800 : 100;
    const int minimum = option == NightVisionOption::Gain ? 100 : 0;
    if (!ParseConfigInt(text, minimum, maximum, value)) return false;
    switch (option) {
    case NightVisionOption::Gain: settings.gainPct = value; break;
    case NightVisionOption::Lift: settings.liftPct = value; break;
    case NightVisionOption::Bloom: settings.bloomPct = value; break;
    case NightVisionOption::Grain: settings.grainPct = value; break;
    case NightVisionOption::Vignette: settings.vignettePct = value; break;
    case NightVisionOption::Scanlines: settings.scanlinesPct = value; break;
    default: return false;
    }
    return true;
}

// Strict float parsing for the phosphor channels. Kept separate from the
// percent options so neither parser silently accepts the other's units.
inline bool ParseNightVisionTint(NightVisionTintChannel channel, const char* text,
    NightVisionSettings& settings) {
    float value = 0.0f;
    if (!ParseConfigFloat(text, 0.0f, 1.0f, value)) return false;
    switch (channel) {
    case NightVisionTintChannel::Red: settings.red = value; break;
    case NightVisionTintChannel::Green: settings.green = value; break;
    case NightVisionTintChannel::Blue: settings.blue = value; break;
    default: return false;
    }
    return true;
}

// Gamma exponent for shadow detail: 0 percent keeps 1.0 (no lift), 100 percent
// halves it. Anything outside the range is clamped rather than rejected here;
// the parser is what rejects authored values.
inline float NightVisionExponent(const NightVisionSettings& settings) {
    return 1.0f - std::clamp(settings.liftPct, 0, 100) / 200.0f;
}

inline float NightVisionLuminance(const std::array<float, 3>& color) {
    return color[0] * 0.299f + color[1] * 0.587f + color[2] * 0.114f;
}

// Highlight end of the ramp, from the configured channel values.
inline std::array<float, 3> NightVisionPhosphorTint(const NightVisionSettings& settings) {
    return {std::clamp(settings.red, 0.0f, 1.0f),
        std::clamp(settings.green, 0.0f, 1.0f),
        std::clamp(settings.blue, 0.0f, 1.0f)};
}

// Dark-tube floor: the same colour, scaled down. Its ratio to the phosphor is
// mirrored by the tint uniforms in Hunt/Renderer/GLNight.cpp.
inline std::array<float, 3> NightVisionShadowTint(const NightVisionSettings& settings) {
    std::array<float, 3> tint = NightVisionPhosphorTint(settings);
    for (float& channel : tint) channel *= kNightVisionShadowScale;
    return tint;
}

// Reference of Shoulder() in night_vision.frag.
inline float NightVisionShoulderCurve(float value) {
    if (value <= kNightVisionShoulder) return value;
    const float span = 1.0f - kNightVisionShoulder;
    return kNightVisionShoulder + span * (1.0f - std::exp(-(value - kNightVisionShoulder) / span));
}

// Reference of Level() in night_vision.frag: gain, shoulder, gamma lift.
inline float NightVisionLevel(float luminance, const NightVisionSettings& settings) {
    const float gain = std::clamp(settings.gainPct, 100, 800) / 100.0f;
    const float gained = (std::max)(luminance, 0.0f) * gain;
    return std::pow(std::clamp(NightVisionShoulderCurve(gained), 0.0f, 1.0f),
        NightVisionExponent(settings));
}

// Presentation grade without the frame-space effects (halation, grain,
// vignette, raster lines), which need pixel neighbourhoods and cannot be
// expressed per pixel.
inline std::array<float, 3> GradeNightVision(const std::array<float, 3>& scene,
    const NightVisionSettings& settings) {
    const float level = NightVisionLevel(NightVisionLuminance(scene), settings);
    const auto shadow = NightVisionShadowTint(settings);
    const auto phosphor = NightVisionPhosphorTint(settings);
    std::array<float, 3> graded{};
    for (std::size_t i = 0; i < graded.size(); ++i) {
        const float tint = shadow[i] * (1.0f - level) + phosphor[i] * level;
        graded[i] = tint * level;
    }
    return graded;
}
