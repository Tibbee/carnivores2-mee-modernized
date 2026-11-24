#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Core/HunterSight.h"

enum class HearingResponse { None, Glance, Alert };

inline constexpr std::uint16_t kHearingGlanceDurationMs = 1800;

inline float FootstepNoiseRange(float horizontalSpeed, float runSpeed,
                                bool crouching, bool inWater)
{
    if (horizontalSpeed <= 0.01f)
        return 0.0f;

    const float pace = std::clamp(horizontalSpeed / (std::max)(0.1f, runSpeed), 0.0f, 3.0f);
    float dryRange = 0.0f;
    if (crouching)
        dryRange = 450.0f * std::clamp(pace / 0.45f, 0.5f, 1.25f);
    else if (pace <= 1.0f)
        dryRange = 300.0f + 1700.0f * pace;
    else
        dryRange = 2000.0f + 1300.0f * (std::min)(pace - 1.0f, 2.0f);

    if (inWater)
        return (std::min)(5200.0f, (std::max)(dryRange * 1.5f, crouching ? 1100.0f : 1500.0f));
    return dryRange;
}

inline float LandingNoiseRange(float downwardSpeed, bool inWater)
{
    if (downwardSpeed <= 0.0f)
        return 0.0f;

    const float excess = std::clamp((downwardSpeed - 600.0f) / 800.0f, 0.0f, 1.0f);
    const float base = 2200.0f + 1400.0f * excess;
    return inWater ? base * 1.5f : base;
}

inline float WeaponHandlingNoiseRange()
{
    return 800.0f;
}

inline float EffectiveMovementHearingRange(float baseRange, float hearK,
                                           float sensitivity, float maxWorldRange)
{
    if (baseRange <= 0.0f || hearK <= 0.0f || maxWorldRange <= 0.0f)
        return 0.0f;

    const float sensScale = 1.0f / (std::max)(0.25f, sensitivity);
    return (std::min)(baseRange * hearK * sensScale, maxWorldRange);
}

inline float MovementSoundStrength(float distance, float effectiveRange, bool occluded)
{
    if (effectiveRange <= 0.0f || distance >= effectiveRange)
        return 0.0f;

    float strength = 1.0f - distance / effectiveRange;
    if (occluded)
        strength *= 0.65f;
    return std::clamp(strength, 0.0f, 1.0f);
}

inline bool IsImmediateLoudMovementAlert(float strength, float baseRange, bool occluded)
{
    return !occluded && baseRange >= 2200.0f && strength >= 0.65f;
}

inline HearingResponse AdvanceHunterHearing(std::uint16_t& suspicion,
                                            SightTemperament temperament,
                                            float strength,
                                            bool immediateAlert)
{
    if (strength <= 0.0f)
        return HearingResponse::None;
    if (immediateAlert) {
        suspicion = 0;
        return HearingResponse::Alert;
    }

    const int needed = temperament == SightTemperament::Skittish ? 1000
        : temperament == SightTemperament::Predator ? 1400 : 1700;
    const int impulse = static_cast<int>(std::lround((0.35f + 0.65f * strength) * 900.0f));
    const int total = static_cast<int>(suspicion) + impulse;
    if (total >= needed) {
        suspicion = 0;
        return HearingResponse::Alert;
    }

    suspicion = static_cast<std::uint16_t>(total);
    return total >= needed / 3 ? HearingResponse::Glance : HearingResponse::None;
}

inline void DecayHunterHearing(std::uint16_t& suspicion, std::uint16_t& glance,
                               std::uint16_t& glanceTimer, int elapsedMs)
{
    const int clamped = std::clamp(elapsedMs, 0, 1000);
    const int decay = clamped * 86 / 100;
    suspicion = static_cast<std::uint16_t>((std::max)(0, static_cast<int>(suspicion) - decay));
    if (glanceTimer > 0) {
        glanceTimer = static_cast<std::uint16_t>((std::max)(0, static_cast<int>(glanceTimer) - clamped));
        if (glanceTimer == 0)
            glance = 0;
    }
}

inline int MovementNoiseReactionTime(float distance, float hearingRange,
                                     float travelSpeed, bool flees, bool isTRex)
{
    const float closeness = hearingRange > 0.0f
        ? std::clamp(1.0f - distance / hearingRange, 0.0f, 1.0f) : 0.0f;
    int baseMs = 6000 + static_cast<int>(std::lround(closeness * 6000.0f));
    if (!flees && travelSpeed > 0.05f) {
        const int travelMs = static_cast<int>(std::lround(distance / travelSpeed)) + 3000;
        const int capMs = isTRex ? 25000 : 18000;
        baseMs = (std::min)(capMs, (std::max)(baseMs, travelMs));
    }
    return baseMs;
}
