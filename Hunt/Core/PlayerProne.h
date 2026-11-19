#pragma once

#include "Core/PlayerSettings.h"

class PlayerProne
{
public:
    enum class RiseTarget { Crouch, Stand };

    static constexpr float crouchHeight = 110.0f;
    static constexpr float standingHeight = 220.0f;

    bool Active() const { return phase != Phase::Inactive; }
    bool CanCrawl() const { return phase == Phase::Prone; }
    bool RisesToCrouch() const { return riseTarget == RiseTarget::Crouch; }

    float RequiredHeadroom(RiseTarget target) const
    {
        return Active() ? RiseHeight(target) : crouchHeight;
    }

    bool Toggle(float headHeight, float headroom, RiseTarget target)
    {
        if (phase == Phase::Rising || headroom < RequiredHeadroom(target))
            return false;

        riseTarget = target;
        Begin(Active() ? Phase::Rising : Phase::Lowering, headHeight);
        return true;
    }

    bool SuppressJump(bool jumpHeld)
    {
        // A Jump press used while prone must be released before jumping.
        jumpSuppressed = jumpHeld && (Active() || jumpSuppressed);
        return jumpSuppressed;
    }

    float Advance(const PlayerSettings& settings, int milliseconds, float headHeight, float headroom)
    {
        if (!Active())
            return headHeight;
        if (phase == Phase::Prone)
            return settings.proneEyeHeight;
        if (phase == Phase::Rising && headroom < RiseHeight(riseTarget))
            Begin(Phase::Lowering, headHeight);

        const bool rising = phase == Phase::Rising;
        const float duration = rising ? settings.proneRiseTimeMs : settings.proneLowerTimeMs;
        const float target = rising ? RiseHeight(riseTarget) : settings.proneEyeHeight;
        elapsed += milliseconds;
        if (elapsed >= duration) {
            phase = rising ? Phase::Inactive : Phase::Prone;
            return target;
        }

        const float progress = static_cast<float>(elapsed / duration);
        const float blend = progress * progress * (3.0f - 2.0f * progress);
        return startHeight + (target - startHeight) * blend;
    }

private:
    enum class Phase { Inactive, Lowering, Prone, Rising };

    static constexpr float RiseHeight(RiseTarget target)
    {
        return target == RiseTarget::Crouch ? crouchHeight : standingHeight;
    }

    void Begin(Phase next, float headHeight)
    {
        phase = next;
        startHeight = headHeight;
        elapsed = 0;
    }

    Phase phase = Phase::Inactive;
    RiseTarget riseTarget = RiseTarget::Stand;
    float startHeight = standingHeight;
    double elapsed = 0.0;
    bool jumpSuppressed = false;
};

extern PlayerProne g_PlayerProne;
