#pragma once

#include <algorithm>
#include "Core/PlayerSettings.h"

class PlayerSprint
{
public:
    void LeaveGround()
    {
        hasGroundSupport = false;
        sprinting = false;
    }

    void UpdateGroundSupport(float heightAboveGround, float verticalSpeed)
    {
        // Keep support through small downhill gaps. A jump or a larger drop
        // requires contact with the floor before sprint can resume.
        if (verticalSpeed > 0.0f || heightAboveGround >= groundClearance)
            LeaveGround();
        else if (heightAboveGround <= 0.0f)
            hasGroundSupport = true;
    }

    bool Advance(const PlayerSettings& settings, int milliseconds,
                 bool sprintHeld, bool canSprint, bool running)
    {
        if (!sprintHeld)
            needsRelease = false;

        if (sprintHeld && canSprint && hasGroundSupport && !exhausted && !needsRelease) {
            recoveryDelay = settings.sprintRecoveryDelayMs;
            effort = (std::min)(1.0f, effort + milliseconds / fullEffortMs);
            const double threshold = settings.sprintExhaustionPercent * unitsPerPercent;
            reserve = (std::max)(threshold, reserve - UnitsPerMillisecond(settings.sprintStaminaDrain) * milliseconds);
            sprinting = reserve > threshold;
            if (sprinting)
                return true;

            exhausted = true;
            needsRelease = true;
            return false;
        }

        sprinting = false;
        effort = (std::max)(0.0f, effort - milliseconds / settleMs);
        const double delayUsed = (std::min)(recoveryDelay, static_cast<double>(milliseconds));
        recoveryDelay -= delayUsed;
        const float recoveryRate = running && !exhausted
            ? settings.sprintStaminaRunRecovery : settings.sprintStaminaRecovery;
        reserve = (std::min)(capacity, reserve + (milliseconds - delayUsed) * UnitsPerMillisecond(recoveryRate));
        if (exhausted && reserve >= settings.sprintRecoveryPercent * unitsPerPercent)
            exhausted = false;
        return false;
    }

    double StaminaPercent() const { return reserve / unitsPerPercent; }
    bool Exhausted() const { return exhausted; }
    bool CanSprintAtHeight(float headHeight, float standingHeight) const
    {
        return headHeight == standingHeight ||
            (sprinting && headHeight >= standingHeight - landingHeadDip);
    }
    float AimSway() const { return effort * 0.8f; }

private:
    // Keep sprint through gaps smaller than half a terrain tile.
    static constexpr float groundClearance = 128.0f;
    static constexpr float landingHeadDip = 20.0f;
    // Keep the default rates exact at millisecond resolution while allowing
    // fractional percentages per second in mod data.
    static constexpr double unitsPerPercent = 100.0;
    static constexpr double capacity = 100.0 * unitsPerPercent;
    static double UnitsPerMillisecond(float percentPerSecond)
    {
        return percentPerSecond * (unitsPerPercent / 1000.0);
    }
    static constexpr float fullEffortMs = 3000.0f;
    static constexpr float settleMs = 1800.0f;

    double reserve = capacity;
    double recoveryDelay = 0.0;
    float effort = 0.0f;
    bool exhausted = false;
    bool needsRelease = false;
    bool hasGroundSupport = true;
    bool sprinting = false;
};

extern PlayerSprint g_PlayerSprint;
