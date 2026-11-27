#include "TuningSession.h"
#include "Audio/AudioInspection.h"
#include "Core/WaterWaveFade.h"
#include "Core/PlayerProne.h"
#include "Core/ConfigScan.h"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <cmath>
#include <limits>
#include <system_error>

namespace workbench {
namespace {
constexpr float maxPlayerSetting = (std::numeric_limits<float>::max)();

constexpr Descriptor Gameplay(Parameter id, const char* label, const char* key, const char* unit,
	const char* help, float minimum, float maximum, float sliderMaximum, float PlayerSettings::* setting)
{
	return {id, Group::Gameplay, label, key, "", unit, help, minimum, maximum, 0.01f,
		PlayerSettings{}.*setting, LegacyAdjustment::Add, 0, 0, 3, ValueType::Float,
		Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RuntimeOnly, nullptr, setting, sliderMaximum};
}

const std::array<Descriptor, kParameterCount> registry{{
	{Parameter::FogDensity, Group::Fog, "Base density", "UWFog_BaseDensityMult", "BaseDensity", "multiplier",
	 "Scales the underwater distance-density demand; pocket fog is unaffected.",
	 .1f, 3.f, .01f, .23f, LegacyAdjustment::Multiply, 1.1f, .9f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_base_density"},
	{Parameter::FogCameraDepth, Group::Fog, "Camera-depth gain", "UWFog_CameraDepthMult", "CamDepthMult", "multiplier",
	 "Adds camera-depth extinction to the underwater density demand.",
	 0.f, 2.f, .01f, .10f, LegacyAdjustment::Add, .05f, -.05f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_camera_depth"},
	{Parameter::FogVerticalRange, Group::Fog, "Vertical gradient range", "UWFog_VertRange", "VertRange", "world units",
	 "Depth span over which the underwater vertical fog gradient builds.",
	 50.f, 4000.f, 1.f, 1488.6f, LegacyAdjustment::Multiply, 1.1f, .9f, 1, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_vertical_range"},
	{Parameter::FogVerticalStrength, Group::Fog, "Vertical gradient strength", "UWFog_VertStrength", "VertStrength", "fog units",
	 "Adds underwater fog at the maximum vertical gradient depth.",
	 0.f, 300.f, 1.f, 85.f, LegacyAdjustment::Add, 5.f, -5.f, 1, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_vertical_strength"},
	{Parameter::FogCurve, Group::Fog, "Gradient exponent", "UWFog_CurveExp", "CurveExp", "exponent",
	 "Shapes the underwater gradient; larger values delay its initial rise.",
	 .5f, 10.f, .01f, 1.94f, LegacyAdjustment::Multiply, 1.05f, .95f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_curve"},
	{Parameter::FogCap, Group::Fog, "Fog cap addition", "UWFog_CapBase", "CapBase", "fog units",
	 "Adds to the underwater body's fog limit before the soft cap.",
	 0.f, 500.f, 1.f, 85.f, LegacyAdjustment::Add, 5.f, -5.f, 1, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_cap"},
	{Parameter::FogCameraCap, Group::Fog, "Camera-depth cap boost", "UWFog_CapCameraBoost", "CapCamBoost", "fog units",
	 "Raises the underwater soft cap as the camera descends.",
	 0.f, 200.f, 1.f, 100.f, LegacyAdjustment::Add, 5.f, -5.f, 1, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "uw_fog_camera_cap"},
	{Parameter::WavePrimary, Group::Waves, "Primary swell", "WWave1Amp", "Wave1Amp", "world units",
	 "Amplitude of the primary water-wave term; does not change its equation.",
	 0.f, 120.f, .01f, 14.58f, LegacyAdjustment::Multiply, 1.1f, .9f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "water_wave_primary"},
	{Parameter::WaveCross, Group::Waves, "Cross-wave", "WWave2Amp", "Wave2Amp", "world units",
	 "Amplitude of the secondary water-wave term.",
	 0.f, 60.f, .01f, 8.10f, LegacyAdjustment::Multiply, 1.1f, .9f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "water_wave_cross"},
	{Parameter::WaveDetail, Group::Waves, "Fine wave detail", "WWave3Amp", "Wave3Amp", "world units",
	 "Amplitude of the fine-detail water-wave term.",
	 0.f, 30.f, .01f, 5.f, LegacyAdjustment::Multiply, 1.1f, .9f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "water_wave_detail"},
	{Parameter::WaveSpeed, Group::Waves, "Wave speed", "WWaveSpeed", "WaveSpeed", "time multiplier",
	 "Scales water-wave time without changing the wave math.",
	 .1f, 4.f, .01f, .50f, LegacyAdjustment::Add, .05f, -.05f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "water_wave_speed"},
	{Parameter::SunGlare, Group::Sun, "Sun glare", "SunGlare_Master", "GlareMaster", "multiplier",
	 "Scales the fullscreen daytime sun glare; zero disables that wash.",
	 0.f, 2.f, .01f, 1.f, LegacyAdjustment::Add, .1f, -.1f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "sun_glare"},
	{Parameter::CelestialDisc, Group::Sun, "Sun / moon disc", "SunGlare_Disc", "GlareDisc", "multiplier",
	 "Scales the sky disc opacity, independently of moon RGB brightness and glow.",
	 0.f, 2.f, .01f, 1.f, LegacyAdjustment::Add, .1f, -.1f, 2, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "sun_disc_opacity"},
	{Parameter::NightWorld, Group::Night, "World brightness", "night_world_brightness", "", "%",
	 "Live at night. Night vision bypasses this world grading; does not alter daytime lighting.",
	 5, 100, 1, 22, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightDesaturation, Group::Night, "World desaturation", "night_desaturation", "", "%",
	 "Live night world/sky desaturation. Zero retains color; night vision keeps its own presentation.",
	 0, 100, 1, 85, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightSky, Group::Night, "Sky brightness", "night_sky_brightness", "", "%",
	 "Live night sky gain. Does not change the time of day or daytime sky.",
	 5, 100, 1, 60, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::MoonBrightness, Group::Night, "Moon disc brightness", "night_moon_brightness", "", "%",
	 "Live moon-only RGB gain, separate from opacity, visibility fades and halo.",
	 0, 1000, 1, 128, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::MoonGlow, Group::Night, "Moon halo strength", "night_moon_glow_strength", "", "%",
	 "Live night halo multiplier; 100 is the original halo, zero disables it. Daytime sun is unchanged.",
	 0, 1000, 1, 100, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionGain, Group::Night, "NV luminance gain", "night_vision_gain", "", "%",
	 "Live night-vision gain on scene luminance. 100 leaves the ungraded scene; higher values brighten and roll highlights off.",
	 100, 800, 1, 100, LegacyAdjustment::Add, 10, -10, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionLift, Group::Night, "NV shadow lift", "night_vision_lift", "", "%",
	 "Live night-vision shadow gamma. Zero keeps the level curve; higher values lift shadows (exponent 1 - lift/200).",
	 0, 100, 1, 60, LegacyAdjustment::Add, 5, -5, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionBloom, Group::Night, "NV halation", "night_vision_bloom", "", "%",
	 "Live glow around above-shoulder night-vision highlights (moon, sky, muzzle flash). Zero disables the gather.",
	 0, 100, 1, 30, LegacyAdjustment::Add, 5, -5, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionGrain, Group::Night, "NV grain", "night_vision_grain", "", "%",
	 "Live sensor noise; multiplicative, so black stays black. Zero disables the grain.",
	 0, 100, 1, 10, LegacyAdjustment::Add, 5, -5, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionVignette, Group::Night, "NV vignette", "night_vision_vignette", "", "%",
	 "Live edge darkening of the night-vision view. Zero leaves the frame flat.",
	 0, 100, 1, 45, LegacyAdjustment::Add, 5, -5, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionScanlines, Group::Night, "NV scanlines", "night_vision_scanlines", "", "%",
	 "Live raster-row darkening of the night-vision view. Zero disables the lines.",
	 0, 100, 1, 0, LegacyAdjustment::Add, 5, -5, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::FlashlightIntensity, Group::Flashlight, "Beam intensity", "flashlight_intensity", "", "%",
	 "Live beam gain. Zero disables illumination; requires purchased equipment, switch on and a living hunter.",
	 0, 1000, 1, 500, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::FlashlightRange, Group::Flashlight, "Beam reach", "flashlight_range", "", "world units",
	 "Live beam range; 256 world units is one terrain cell. Existing attenuation math is unchanged.",
	 256, 60000, 1, 6000, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::FlashlightInner, Group::Flashlight, "Inner half-angle", "flashlight_inner_angle", "", "degrees",
	 "Live full-strength cone. Must stay at least one degree below the outer half-angle; invalid pairs are rejected.",
	 1, 90, 1, 14, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::FlashlightOuter, Group::Flashlight, "Outer half-angle", "flashlight_outer_angle", "", "degrees",
	 "Live cone falloff edge. Must stay at least one degree above the inner half-angle.",
	 1, 90, 1, 26, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::NightVisionTintRed, Group::Night, "NV phosphor / red", "runtime.night_vision_tint_r", "", "linear RGB",
	 "Live night-vision phosphor red channel. The dark-tube floor follows this colour at 9 percent.",
	 0, 1, .01f, .20f, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "night_vision_red"},
	{Parameter::NightVisionTintGreen, Group::Night, "NV phosphor / green", "runtime.night_vision_tint_g", "", "linear RGB",
	 "Live night-vision phosphor green channel. 1.00 with 0.20 red and 0.36 blue is the stock green tube.",
	 0, 1, .01f, 1.f, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "night_vision_green"},
	{Parameter::NightVisionTintBlue, Group::Night, "NV phosphor / blue", "runtime.night_vision_tint_b", "", "linear RGB",
	 "Live night-vision phosphor blue channel. Raise red and lower blue for amber goggles.",
	 0, 1, .01f, .36f, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "night_vision_blue"},
	{Parameter::FlashlightRed, Group::Flashlight, "Beam tint / red", "runtime.flashlight_tint_r", "", "linear RGB",
	 "Red channel of the existing beam tint.",
	 0, 1, .01f, 1, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "flashlight_tint_r"},
	{Parameter::FlashlightGreen, Group::Flashlight, "Beam tint / green", "runtime.flashlight_tint_g", "", "linear RGB",
	 "Green channel of the existing beam tint.",
	 0, 1, .01f, .902f, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "flashlight_tint_g"},
	{Parameter::FlashlightBlue, Group::Flashlight, "Beam tint / blue", "runtime.flashlight_tint_b", "", "linear RGB",
	 "Blue channel of the existing beam tint.",
	 0, 1, .01f, .784f, LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::ColorChannel, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey, "flashlight_tint_b"},
	{Parameter::Env0Decay, Group::Audio, "Decay time", "env0_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[0][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env0DecayHF, Group::Audio, "HF decay ratio", "env0_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[0][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env0Diffusion, Group::Audio, "Diffusion", "env0_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[0][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env0Reverb, Group::Audio, "Late-reverb level", "env0_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[0][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env1Decay, Group::Audio, "Decay time", "env1_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[1][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env1DecayHF, Group::Audio, "HF decay ratio", "env1_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[1][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env1Diffusion, Group::Audio, "Diffusion", "env1_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[1][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env1Reverb, Group::Audio, "Late-reverb level", "env1_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[1][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env2Decay, Group::Audio, "Decay time", "env2_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[2][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env2DecayHF, Group::Audio, "HF decay ratio", "env2_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[2][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env2Diffusion, Group::Audio, "Diffusion", "env2_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[2][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env2Reverb, Group::Audio, "Late-reverb level", "env2_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[2][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env3Decay, Group::Audio, "Decay time", "env3_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[3][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env3DecayHF, Group::Audio, "HF decay ratio", "env3_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[3][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env3Diffusion, Group::Audio, "Diffusion", "env3_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[3][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env3Reverb, Group::Audio, "Late-reverb level", "env3_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[3][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env4Decay, Group::Audio, "Decay time", "env4_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[4][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env4DecayHF, Group::Audio, "HF decay ratio", "env4_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[4][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env4Diffusion, Group::Audio, "Diffusion", "env4_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[4][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env4Reverb, Group::Audio, "Late-reverb level", "env4_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[4][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env5Decay, Group::Audio, "Decay time", "env5_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[5][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env5DecayHF, Group::Audio, "HF decay ratio", "env5_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[5][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env5Diffusion, Group::Audio, "Diffusion", "env5_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[5][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env5Reverb, Group::Audio, "Late-reverb level", "env5_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[5][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env6Decay, Group::Audio, "Decay time", "env6_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[6][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env6DecayHF, Group::Audio, "HF decay ratio", "env6_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[6][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env6Diffusion, Group::Audio, "Diffusion", "env6_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[6][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env6Reverb, Group::Audio, "Late-reverb level", "env6_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[6][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env8Decay, Group::Audio, "Decay time", "env8_decay", "", "seconds",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 20, .01f, c2audio::Defaults()[8][0], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env8DecayHF, Group::Audio, "HF decay ratio", "env8_decayhf", "", "ratio",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 .1f, 2, .01f, c2audio::Defaults()[8][1], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env8Diffusion, Group::Audio, "Diffusion", "env8_diffusion", "", "fraction",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 0, 1, .01f, c2audio::Defaults()[8][2], LegacyAdjustment::Add, .01f, -.01f, 3, ValueType::Float, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::Env8Reverb, Group::Audio, "Late-reverb level", "env8_reverb", "", "mB",
	 "Live preset-bank tuning; does not select the gameplay environment. Requires OpenAL EFX; save through the workbench review.",
	 -10000, 0, 1, c2audio::Defaults()[8][3], LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::WaterMipmap, Group::Water, "Water mipmaps", "water_mipmap", "", "0 / 1",
	 "Software renderer only: 1 uses the distance mip chain, 0 keeps full-resolution water. OpenGL ignores this, but the value is saved for the software renderer.",
	 0, 1, 1, 1, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	{Parameter::WaterWaveFadeRings, Group::Water, "Wave fade distance", "water_wave_fade_rings", "", "rings",
	 "Distance over which water wave displacement fades to zero before the legacy cutoff. Zero restores the hard cutoff; both renderers share the result.",
	 kWaterWaveFadeMin, kWaterWaveFadeMax, 1, kWaterWaveFadeDefault, LegacyAdjustment::Add, 1, -1, 0, ValueType::Integer, Scope::GlobalRuntime, ApplyPolicy::Live, PersistPolicy::RecognizedConfigKey},
	Gameplay(Parameter::SprintSpeed, "Sprint speed multiplier", "sprintSpeedMultiplier", "× run speed",
		"Scales forward sprint speed. A multiplier of 1 disables sprint.", 1, maxPlayerSetting, 4, &PlayerSettings::sprintSpeedMultiplier),
	Gameplay(Parameter::SprintAcceleration, "Sprint acceleration", "sprintAcceleration", "speed / s",
		"Forward acceleration after the hunter starts moving.", 0, maxPlayerSetting, 16, &PlayerSettings::sprintAcceleration),
	Gameplay(Parameter::SprintDrain, "Stamina drain", "sprintStaminaDrain", "points / s",
		"Stamina lost while sprinting. Zero disables stamina drain.", 0, maxPlayerSetting, 100, &PlayerSettings::sprintStaminaDrain),
	Gameplay(Parameter::SprintRecovery, "Rest and walk recovery", "sprintStaminaRecovery", "points / s",
		"Recovery while resting, walking or exhausted.", 0, maxPlayerSetting, 100, &PlayerSettings::sprintStaminaRecovery),
	Gameplay(Parameter::SprintRunRecovery, "Running recovery", "sprintStaminaRunRecovery", "points / s",
		"Recovery during regular running.", 0, maxPlayerSetting, 100, &PlayerSettings::sprintStaminaRunRecovery),
	Gameplay(Parameter::SprintDelay, "Recovery delay", "sprintRecoveryDelayMs", "ms",
		"Delay after sprinting before stamina begins to recover.", 0, maxPlayerSetting, 3000, &PlayerSettings::sprintRecoveryDelayMs),
	Gameplay(Parameter::SprintExhaustion, "Exhaustion threshold", "sprintExhaustionPercent", "%",
		"Stamina at or below this value forces walking. Must be below recovery.", 0, 100.f, 100, &PlayerSettings::sprintExhaustionPercent),
	Gameplay(Parameter::SprintResume, "Recovery threshold", "sprintRecoveryPercent", "%",
		"Stamina required to recover from exhaustion. Must be above exhaustion.", 0, 100.f, 100, &PlayerSettings::sprintRecoveryPercent),
	Gameplay(Parameter::ProneSpeed, "Crawl speed", "proneSpeed", "units / ms",
		"Movement speed while fully prone.", 0, PlayerSettings::maxMovementSpeed, 1, &PlayerSettings::proneSpeed),
	Gameplay(Parameter::ProneEyeHeight, "Prone eye height", "proneEyeHeight", "world units",
		"View height above the hunter's feet while prone.", 16, PlayerProne::crouchHeight, 110, &PlayerSettings::proneEyeHeight),
	Gameplay(Parameter::ProneLowerTime, "Time to lie down", "proneLowerTimeMs", "ms",
		"Time to lower into prone. Zero makes it immediate.", 0, maxPlayerSetting, 3000, &PlayerSettings::proneLowerTimeMs),
	Gameplay(Parameter::ProneRiseTime, "Time to get up", "proneRiseTimeMs", "ms",
		"Shared rise time from prone to crouching or standing.", 0, maxPlayerSetting, 5000, &PlayerSettings::proneRiseTimeMs),
}};

bool Finite(float value) {
	// Bit test remains correct under the game's /fp:fast release policy.
	static_assert(sizeof(float) == sizeof(std::uint32_t), "32-bit float required");
	std::uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return (bits & 0x7f800000u) != 0x7f800000u;
}
bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; }
}

const std::array<Descriptor, kParameterCount>& Descriptors() { return registry; }
const Descriptor* FindDescriptor(Parameter id) {
	const auto index = static_cast<std::size_t>(id);
	return index < registry.size() ? &registry[index] : nullptr;
}
Parameter AudioParameter(int environment, int field) {
	if (environment < 0 || environment > 8 || environment == 7 || field < 0 || field > 3) return Parameter::Count;
	return static_cast<Parameter>(kAudioParameterBegin + (environment == 8 ? 7 : environment) * 4 + field);
}
int AudioEnvironment(Parameter id) {
	const auto i = static_cast<std::size_t>(id);
	if (i < kAudioParameterBegin || i >= kAudioParameterEnd) return -1;
	const int bank = static_cast<int>((i - kAudioParameterBegin) / 4);
	return bank == 7 ? 8 : bank;
}
Parameter FindParameter(std::string_view key) {
	for (const auto& d : registry) if (key == d.key) return d.id;
	return Parameter::Count;
}
const char* ConfigKey(const Descriptor& descriptor) {
	if (descriptor.persist != PersistPolicy::RecognizedConfigKey) return nullptr;
	return descriptor.configKey ? descriptor.configKey : descriptor.key;
}
Parameter FindConfigParameter(std::string_view key) {
	for (const auto& d : registry)
		if (const char* configKey = ConfigKey(d); configKey && configscan::KeyEquals(key, configKey))
			return d.id;
	return Parameter::Count;
}
Parameter LegacyParameter(int tab, int selected) {
	if (tab < 0 || tab > 2 || selected < 0) return Parameter::Count;
	const Group group = tab == 0 ? Group::Fog : tab == 1 ? Group::Waves : Group::Sun;
	for (const auto& d : registry) if (d.group == group && selected-- == 0) return d.id;
	return Parameter::Count;
}
std::size_t GroupCount(Group group) {
	std::size_t count = 0;
	for (const auto& d : registry) if (d.group == group) ++count;
	return count;
}
Values CompiledDefaults() {
	Values values{};
	for (const auto& d : registry) values[static_cast<std::size_t>(d.id)] = d.compiledDefault;
	return values;
}
const char* ErrorMessage(Error error) {
	switch (error) {
	case Error::None: return "";
	case Error::Unavailable: return "Live audio tuning requires an active OpenAL EFX backend.";
	case Error::UnknownParameter: return "Unknown tuning parameter.";
	case Error::NotLoaded: return "No loaded tuning baseline. Capture the current values first.";
	case Error::Blank: return "Enter a number; blank is not zero.";
	case Error::InvalidNumber: return "Enter a complete decimal number using a decimal point.";
	case Error::NonFinite: return "NaN and infinity cannot be applied.";
	case Error::OutOfRange: return "Value is outside this control's supported range.";
	case Error::IntegerRequired: return "This setting requires a whole number; fractions are not rounded.";
	case Error::InvalidCone: return "Inner angle must be at least one degree below outer angle.";
	case Error::InvalidStaminaThresholds: return "Exhaustion must be below the recovery threshold.";
	case Error::Comparing: return "Return to edited values before editing.";
	case Error::RuntimeChanged: return "Runtime values changed outside this session. Capture a fresh baseline before editing.";
	}
	return "Invalid tuning operation.";
}
bool SameValue(float a, float b) { return std::memcmp(&a, &b, sizeof(float)) == 0; }
bool SameValues(const Values& a, const Values& b) { return std::memcmp(a.data(), b.data(), sizeof(float) * a.size()) == 0; }
Error Validate(Parameter id, float value) {
	const auto* d = FindDescriptor(id);
	if (!d) return Error::UnknownParameter;
	if (!Finite(value)) return Error::NonFinite;
	if (value < d->minimum || value > d->maximum) return Error::OutOfRange;
	if (d->type == ValueType::Integer && !SameValue(value, static_cast<float>(static_cast<int>(value)))) return Error::IntegerRequired;
	return Error::None;
}
Error ValidateValues(const Values& values) {
	for (const auto& d : registry) {
		const auto error = Validate(d.id, values[static_cast<std::size_t>(d.id)]);
		if (error != Error::None) return error;
	}
	if (values[static_cast<std::size_t>(Parameter::FlashlightInner)] + 1 >
		values[static_cast<std::size_t>(Parameter::FlashlightOuter)]) return Error::InvalidCone;
	if (values[static_cast<std::size_t>(Parameter::SprintExhaustion)] >=
		values[static_cast<std::size_t>(Parameter::SprintResume)]) return Error::InvalidStaminaThresholds;
	return Error::None;
}
Error ParseValue(Parameter id, std::string_view text, float& value) {
	if (!FindDescriptor(id)) return Error::UnknownParameter;
	while (!text.empty() && Space(text.front())) text.remove_prefix(1);
	while (!text.empty() && Space(text.back())) text.remove_suffix(1);
	if (text.empty()) return Error::Blank;
	// from_chars deliberately ignores the process locale and leading '+'.
	if (text.front() == '+') {
		text.remove_prefix(1);
		if (text.empty() || text.front() == '+' || text.front() == '-') return Error::InvalidNumber;
	}
	float parsed = 0;
	const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
	if (result.ec == std::errc::result_out_of_range) return Error::OutOfRange;
	if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return Error::InvalidNumber;
	if (FindDescriptor(id)->type == ValueType::Integer && Finite(parsed)) {
		int integer = 0;
		const auto whole = std::from_chars(text.data(), text.data() + text.size(), integer);
		if (whole.ec == std::errc::result_out_of_range) return Error::OutOfRange;
		if (whole.ec != std::errc{} || whole.ptr != text.data() + text.size()) return Error::IntegerRequired;
		parsed = static_cast<float>(integer);
	}
	const auto error = Validate(id, parsed);
	if (error == Error::None) value = parsed;
	return error;
}
Error LegacyAdjustedValue(Parameter id, float current, bool increase, float& value) {
	const auto* d = FindDescriptor(id);
	if (!d) return Error::UnknownParameter;
	if (!Finite(current)) return Error::NonFinite;
	const float step = increase ? d->legacyIncrease : d->legacyDecrease;
	// Preserve the exact old addition/multiplication and clamp order.
	const float adjusted = d->legacyAdjustment == LegacyAdjustment::Add ? current + step : current * step;
	if (!Finite(adjusted)) return Error::NonFinite;
	value = std::clamp(adjusted, d->minimum, d->maximum);
	return Error::None;
}

void Session::Invalidate() {
	++m_generation;
	m_loaded = m_comparing = m_gesture = false;
	m_baseline = {}; m_edited = {}; m_gestureBefore = {};
	m_undo.clear(); m_redo.clear();
}
Error Session::Capture(const Values& loaded) {
	Invalidate();
	const auto error = ValidateValues(loaded);
	if (error != Error::None) return error;
	m_baseline = m_edited = loaded;
	m_loaded = true;
	return Error::None;
}
bool Session::Changed(Parameter id) const
{
	const auto index = static_cast<std::size_t>(id);
	return m_loaded && index < kParameterCount && !SameValue(m_edited[index], m_baseline[index]);
}
std::size_t Session::ChangedCount() const
{
	std::size_t count = 0;
	for (const auto& d : registry) if (Changed(d.id)) ++count;
	return count;
}
void Session::Record(const Values& before, const Values& after) {
	if (SameValues(before, after)) return;
	if (m_undo.size() == kHistoryLimit) m_undo.erase(m_undo.begin());
	m_undo.push_back({before, after});
	m_redo.clear();
}
Error Session::Replace(const Values& values) {
	if (!m_loaded) return Error::NotLoaded;
	if (m_comparing) return Error::Comparing;
	const auto error = ValidateValues(values);
	if (error != Error::None) return error;
	if (!m_gesture) Record(m_edited, values);
	m_edited = values;
	return Error::None;
}
Error Session::Edit(Parameter id, float value) {
	const auto error = Validate(id, value);
	if (error != Error::None) return error;
	auto values = m_edited;
	values[static_cast<std::size_t>(id)] = value;
	return Replace(values);
}
Error Session::EditText(Parameter id, std::string_view text) {
	float value = 0;
	const auto error = ParseValue(id, text, value);
	return error == Error::None ? Edit(id, value) : error;
}
Error Session::EditFlashlightColor(const std::array<float, 3>& color) {
	auto values = m_edited;
	for (std::size_t i = 0; i < color.size(); ++i) values[static_cast<std::size_t>(Parameter::FlashlightRed) + i] = color[i];
	return Replace(values);
}
Error Session::EditNightVisionColor(const std::array<float, 3>& color) {
	auto values = m_edited;
	for (std::size_t i = 0; i < color.size(); ++i) values[static_cast<std::size_t>(Parameter::NightVisionTintRed) + i] = color[i];
	return Replace(values);
}
Error Session::Reset(Parameter id) {
	if (!FindDescriptor(id)) return Error::UnknownParameter;
	if (!m_loaded) return Error::NotLoaded;
	return Edit(id, m_baseline[static_cast<std::size_t>(id)]);
}
Error Session::ResetGroup(Group group) {
	auto values = m_edited;
	for (const auto& d : registry) if (d.group == group) values[static_cast<std::size_t>(d.id)] = m_baseline[static_cast<std::size_t>(d.id)];
	return Replace(values);
}
Error Session::ResetAudioBank(int bank) {
	if (AudioParameter(bank, 0) == Parameter::Count) return Error::UnknownParameter;
	auto values = m_edited;
	for (int f = 0; f < 4; ++f) {
		const auto i = static_cast<std::size_t>(AudioParameter(bank, f)); values[i] = m_baseline[i];
	}
	return Replace(values);
}
Error Session::ResetAll() { return Replace(m_baseline); }
Error Session::Compare(bool loaded) {
	if (!m_loaded) return Error::NotLoaded;
	EndGesture(); m_comparing = loaded;
	return Error::None;
}
Error Session::BeginGesture() {
	if (!m_loaded) return Error::NotLoaded;
	if (m_comparing) return Error::Comparing;
	if (!m_gesture) { m_gestureBefore = m_edited; m_gesture = true; }
	return Error::None;
}
void Session::EndGesture() {
	if (!m_gesture) return;
	m_gesture = false;
	Record(m_gestureBefore, m_edited);
}
bool Session::CanUndo() const { return !m_undo.empty() || (m_gesture && !SameValues(m_gestureBefore, m_edited)); }
bool Session::CanRedo() const { return !m_redo.empty() && (!m_gesture || SameValues(m_gestureBefore, m_edited)); }
bool Session::Undo() {
	EndGesture();
	if (m_undo.empty()) return false;
	const auto command = m_undo.back(); m_undo.pop_back();
	m_edited = command.before; m_redo.push_back(command);
	return true;
}
bool Session::Redo() {
	EndGesture();
	if (m_redo.empty()) return false;
	const auto command = m_redo.back(); m_redo.pop_back();
	m_edited = command.after; m_undo.push_back(command);
	return true;
}
} // namespace workbench
