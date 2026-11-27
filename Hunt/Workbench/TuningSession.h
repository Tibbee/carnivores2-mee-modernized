#pragma once

// UI-independent W1 tuning model. No window, renderer, engine-global or file I/O.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#include "Core/PlayerSettings.h"

namespace workbench {

enum class Parameter : std::size_t {
	FogDensity, FogCameraDepth, FogVerticalRange, FogVerticalStrength,
	FogCurve, FogCap, FogCameraCap,
	WavePrimary, WaveCross, WaveDetail, WaveSpeed,
	SunGlare, CelestialDisc,
	NightWorld, NightDesaturation, NightSky, MoonBrightness, MoonGlow,
	NightVisionGain, NightVisionLift, NightVisionBloom,
	NightVisionGrain, NightVisionVignette, NightVisionScanlines,
	FlashlightIntensity, FlashlightRange, FlashlightInner, FlashlightOuter,
	NightVisionTintRed, NightVisionTintGreen, NightVisionTintBlue,
	FlashlightRed, FlashlightGreen, FlashlightBlue,
	Env0Decay, Env0DecayHF, Env0Diffusion, Env0Reverb,
	Env1Decay, Env1DecayHF, Env1Diffusion, Env1Reverb,
	Env2Decay, Env2DecayHF, Env2Diffusion, Env2Reverb,
	Env3Decay, Env3DecayHF, Env3Diffusion, Env3Reverb,
	Env4Decay, Env4DecayHF, Env4Diffusion, Env4Reverb,
	Env5Decay, Env5DecayHF, Env5Diffusion, Env5Reverb,
	Env6Decay, Env6DecayHF, Env6Diffusion, Env6Reverb,
	Env8Decay, Env8DecayHF, Env8Diffusion, Env8Reverb,
	WaterMipmap, WaterWaveFadeRings,
	SprintSpeed, SprintAcceleration, SprintDrain, SprintRecovery, SprintRunRecovery,
	SprintDelay, SprintExhaustion, SprintResume, ProneSpeed, ProneEyeHeight, ProneLowerTime, ProneRiseTime,
	Count
};
// New groups are appended so existing numeric group IDs used by the probes
// stay stable. The UI chooses its own tab order.
enum class Group { Fog, Waves, Sun, Night, Flashlight, Audio, Collision, Water, Gameplay };
enum class ValueType { Float, Integer, ColorChannel };
enum class Scope { GlobalRuntime };
enum class ApplyPolicy { Live };
enum class PersistPolicy { RuntimeDumpOnly, RecognizedConfigKey, RuntimeOnly };
enum class LegacyAdjustment { Multiply, Add };
enum class Error {
	None, UnknownParameter, NotLoaded, Blank, InvalidNumber, NonFinite,
	OutOfRange, Comparing, RuntimeChanged, IntegerRequired, InvalidCone, Unavailable, InvalidStaminaThresholds
};

constexpr std::size_t kParameterCount = static_cast<std::size_t>(Parameter::Count);
constexpr std::size_t kLegacyParameterCount = 13;
constexpr std::size_t kGameplayParameterBegin = static_cast<std::size_t>(Parameter::SprintSpeed);
constexpr std::size_t kAudioParameterBegin = 34;
constexpr std::size_t kAudioParameterCount = 32;
constexpr std::size_t kAudioParameterEnd = kAudioParameterBegin + kAudioParameterCount;
static_assert(kAudioParameterEnd == static_cast<std::size_t>(Parameter::Env8Reverb) + 1,
	"audio bank range must stay contiguous");
static_assert(static_cast<std::size_t>(Parameter::WaterMipmap) == kAudioParameterEnd,
	"water descriptors follow the audio bank range");
Parameter AudioParameter(int environment, int field);
int AudioEnvironment(Parameter id);
constexpr std::size_t kHistoryLimit = 128;
using Values = std::array<float, kParameterCount>;

struct Descriptor {
	Parameter id;
	Group group;
	const char* label;
	const char* key;
	const char* legacyLabel;
	const char* unit;
	const char* help;
	float minimum;
	float maximum;
	float sliderStep;
	float compiledDefault;
	LegacyAdjustment legacyAdjustment;
	float legacyIncrease;
	float legacyDecrease;
	int dumpDecimals;
	ValueType type = ValueType::Float;
	Scope scope = Scope::GlobalRuntime;
	ApplyPolicy apply = ApplyPolicy::Live;
	PersistPolicy persist = PersistPolicy::RuntimeDumpOnly;
	const char* configKey = nullptr; // Overrides the existing identifier for the config reader and writer.
	float PlayerSettings::* playerSetting = nullptr;
	float sliderMaximum = 0.0f; // Practical slider range when exact entry accepts larger values.
};

const char* ConfigKey(const Descriptor& descriptor);
Parameter FindConfigParameter(std::string_view key);
const std::array<Descriptor, kParameterCount>& Descriptors();
const Descriptor* FindDescriptor(Parameter id);
Parameter FindParameter(std::string_view key);
Parameter LegacyParameter(int tab, int selected);
std::size_t GroupCount(Group group);
Values CompiledDefaults();
const char* ErrorMessage(Error error);
bool SameValue(float a, float b);
bool SameValues(const Values& a, const Values& b);
Error Validate(Parameter id, float value);
Error ValidateValues(const Values& values);
Error ParseValue(Parameter id, std::string_view text, float& value);
Error LegacyAdjustedValue(Parameter id, float current, bool increase, float& value);

class Session {
public:
	// Capture is all-or-nothing. A failed/new capture invalidates old history,
	// comparison and gestures, so a restart can never replay the previous hunt.
	Error Capture(const Values& loaded);
	void Invalidate();
	bool IsLoaded() const { return m_loaded; }
	std::uint64_t Generation() const { return m_generation; }
	Values Loaded() const { return m_baseline; }
	Values Edited() const { return m_edited; }
	Values Effective() const { return m_comparing ? m_baseline : m_edited; }
	bool IsComparing() const { return m_comparing; }
	bool Changed(Parameter id) const;
	std::size_t ChangedCount() const;

	Error Edit(Parameter id, float value);
	Error EditText(Parameter id, std::string_view text);
	Error EditFlashlightColor(const std::array<float, 3>& color);
	Error EditNightVisionColor(const std::array<float, 3>& color);
	Error Reset(Parameter id);
	Error ResetGroup(Group group);
	Error ResetAudioBank(int bank);
	Error ResetAll();
	Error Compare(bool loaded);
	Error BeginGesture();
	void EndGesture();
	bool CanUndo() const;
	bool CanRedo() const;
	bool Undo();
	bool Redo();

private:
	struct Command { Values before, after; };
	Error Replace(const Values& values);
	void Record(const Values& before, const Values& after);
	bool m_loaded = false;
	bool m_comparing = false;
	bool m_gesture = false;
	std::uint64_t m_generation = 0;
	Values m_baseline{}, m_edited{}, m_gestureBefore{};
	std::vector<Command> m_undo, m_redo;
};

} // namespace workbench
