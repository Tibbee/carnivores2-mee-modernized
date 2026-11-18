#pragma once

#include <algorithm>
#include <cmath>

struct PlayerSettings
{
    static constexpr float maxMovementSpeed = 8.0f;
    static constexpr float defaultBinocularMin = 1.5f;
    static constexpr float defaultBinocularMax = 3.0f;

    float walkSpeed = 0.30f;
    float runSpeed = 0.70f;
    float swimSpeed = 0.25f;
    float acceleration = 1.0f;
    float startAndReverseAcceleration = 4.0f;
    float deceleration = 2.0f;
    float crouchSpeed = -1.0f; // Inherit walk speed when omitted.
    float backwardSpeedMultiplier = 1.0f;
    float jumpStrength = 600.0f;
    float landGravity = 3000.0f;
    float binocularMin = defaultBinocularMin;
    float binocularMax = defaultBinocularMax;
    float binocularZoomRate = 1.0f;
    float underwaterHealthDrain = 12000.0f;
    float mortalFogHealthDrain = 64000.0f;
    float healthRegeneration = 4000.0f;

    float SpeedLimit(bool swimming, bool canRun, bool crouching = false) const
    {
        if (swimming)
            return swimSpeed;
        if (crouching && crouchSpeed >= 0.0f)
            return crouchSpeed;
        return canRun ? runSpeed : walkSpeed;
    }

    float UpdateAxisSpeed(float speed, bool forward, bool backward,
                          float seconds, float limit, float reverseMultiplier = 1.0f) const
    {
        if (!forward && !backward) {
            const float braking = seconds * deceleration;
            speed = speed > 0.0f ? std::max(0.0f, speed - braking)
                                 : std::min(0.0f, speed + braking);
        }

        // Preserve input order when both directions on an axis are held.
        if (forward)
            speed += seconds * (speed > 0.0f ? acceleration : startAndReverseAcceleration);
        if (backward)
            speed -= seconds * (speed < 0.0f ? acceleration : startAndReverseAcceleration);

        const float reverseLimit = static_cast<float>(std::min(
            static_cast<double>(limit) * reverseMultiplier, static_cast<double>(maxMovementSpeed)));
        return std::clamp(speed, -reverseLimit, limit);
    }

    float JumpVelocity(float forwardSpeed) const
    {
        return jumpStrength + std::fabs(forwardSpeed) * jumpStrength;
    }

    float UpdateBinocularZoom(float power, bool zoomIn, bool zoomOut, int milliseconds) const
    {
        const float elapsed = static_cast<float>(milliseconds);
        if (zoomIn)
            power += power * elapsed / 4000.0f * binocularZoomRate;
        if (zoomOut)
            power -= power * elapsed / 4000.0f * binocularZoomRate;
        return std::clamp(power, binocularMin, binocularMax);
    }
};

// Preserve fractional health changes across frames while keeping MyHealth
// integral for the HUD and existing death handling.
class PlayerHealthRate
{
public:
    int Advance(float unitsPerSecond, int milliseconds, int limit)
    {
        const double total = remainder + static_cast<double>(unitsPerSecond) * milliseconds;
        if (total >= static_cast<double>(limit) * 1000.0) {
            remainder = 0.0;
            return limit;
        }

        const int units = static_cast<int>(total / 1000.0);
        remainder = total - units * 1000.0;
        return units;
    }

private:
    double remainder = 0.0;
};

struct PlayerHealthAccumulators
{
    PlayerHealthRate underwater;
    PlayerHealthRate mortalFog;
    PlayerHealthRate regeneration;
};

extern PlayerSettings g_PlayerSettings;
extern PlayerHealthAccumulators g_PlayerHealthAccumulators;
