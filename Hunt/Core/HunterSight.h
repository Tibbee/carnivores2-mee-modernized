#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

enum class SightTemperament { Skittish, Defensive, Predator };
enum class SightResponse { None, Glance, Identified };

inline SightTemperament HunterSightTemperament(bool tyrannosaur, int aggression,
                                              bool defensive, bool carnivore)
{
    if (tyrannosaur) return SightTemperament::Predator;
    if (aggression <= 0) return SightTemperament::Skittish;
    return carnivore && !defensive ? SightTemperament::Predator
                                  : SightTemperament::Defensive;
}

// Lower values make the hunter easier to see. The existing range,
// camouflage, and species eyesight still set the scale of the check.
inline float HunterSightCost(float range, float facing, float headHeight,
                            float speed, float runSpeed, float camouflage,
                            float eyesight)
{
    const float away = (1.0f - std::clamp(facing, -1.0f, 1.0f)) * 0.5f;
    const float angle = 0.7f + 3.1f * away * away;
    const float lowStance = std::clamp((110.0f - headHeight) / 60.0f, 0.0f, 1.0f);
    const float highStance = std::clamp((headHeight - 110.0f) / 110.0f, 0.0f, 1.0f);
    const float posture = 1.20f + 0.35f * lowStance - 0.40f * highStance;
    const float pace = std::clamp(speed / (std::max)(0.1f, runSpeed), 0.0f, 2.0f);
    const float motion = 1.0f + 0.32f * pace;
    return range * angle * posture * camouflage / (eyesight * motion);
}

inline float HunterSightCoverCost(float cost, bool bodyBlocked, int coverObjects)
{
    if (bodyBlocked) cost *= 1.35f;
    return cost * (1.0f + static_cast<float>(coverObjects) / 6.0f);
}

inline bool IsClearCloseSighting(float cost, float distance, float facing, bool bodyBlocked)
{
    return !bodyBlocked && distance <= 1536.0f && facing > 0.4f && cost <= 0.30f;
}

// Exposure is stored in thirty-seconds of a millisecond so that normal
// frame rates give similar results while the character layout stays intact.
inline SightResponse AdvanceHunterSight(std::uint16_t& exposure, SightTemperament temperament,
                                       int elapsedMs, float cost, bool clearClose,
                                       bool alreadyTracking)
{
    constexpr int unitsPerMs = 32;
    const bool visible = cost < 1.0f;
    if (!visible) {
        const int decay = std::clamp(elapsedMs, 0, 1000) * unitsPerMs * 5 / 4;
        exposure = static_cast<std::uint16_t>((std::max)(0, exposure - decay));
        return SightResponse::None;
    }
    if (clearClose || alreadyTracking) {
        exposure = 0;
        return SightResponse::Identified;
    }

    const int neededMs = temperament == SightTemperament::Skittish ? 350
        : temperament == SightTemperament::Predator ? 500 : 650;
    const int needed = neededMs * unitsPerMs;
    const float rate = 0.22f + 0.78f * (1.0f - cost);
    const int elapsed = std::clamp(elapsedMs, 0, 100);
    const int total = exposure + static_cast<int>(std::lround(rate * elapsed * unitsPerMs));
    if (total >= needed) {
        exposure = 0;
        return SightResponse::Identified;
    }
    exposure = static_cast<std::uint16_t>(total);
    return total >= needed / 3 ? SightResponse::Glance : SightResponse::None;
}
