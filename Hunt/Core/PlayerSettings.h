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
    float sprintSpeedMultiplier = 1.65f;
    float swimSpeed = 0.25f;
    float acceleration = 1.0f;
    float sprintAcceleration = 4.0f;
    float sprintStaminaDrain = 30.0f;
    float sprintStaminaRecovery = 20.0f;
    float sprintStaminaRunRecovery = 10.0f;
    float sprintRecoveryDelayMs = 600.0f;
    float sprintExhaustionPercent = 10.0f;
    float sprintRecoveryPercent = 35.0f;
    float startAndReverseAcceleration = 4.0f;
    float deceleration = 2.0f;
    float crouchSpeed = -1.0f; // Inherit walk speed when omitted.
    float proneSpeed = 0.12f;
    float proneEyeHeight = 50.0f;
    float proneLowerTimeMs = 350.0f;
    float proneRiseTimeMs = 1500.0f;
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

    float SprintSpeedLimit() const
    {
        return static_cast<float>(std::min(
            static_cast<double>(runSpeed) * sprintSpeedMultiplier,
            static_cast<double>(maxMovementSpeed)));
    }

    float ProneMovementScale(float forwardSpeed, float strafeSpeed) const
    {
        const float speed = std::hypot(forwardSpeed, strafeSpeed);
        return speed > proneSpeed ? proneSpeed / speed : 1.0f;
    }

    float UpdateAxisSpeed(float speed, bool forward, bool backward,
                          float seconds, float limit, float reverseMultiplier = 1.0f,
                          bool sprinting = false) const
    {
        if (!forward && !backward) {
            const float braking = seconds * deceleration;
            speed = speed > 0.0f ? std::max(0.0f, speed - braking)
                                 : std::min(0.0f, speed + braking);
        }

        // Preserve input order when both directions on an axis are held.
        if (forward) {
            const float forwardAcceleration = sprinting ? sprintAcceleration : acceleration;
            speed += seconds * (speed > 0.0f ? forwardAcceleration : startAndReverseAcceleration);
        }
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
extern PlayerSettings g_LoadedPlayerSettings;
extern PlayerHealthAccumulators g_PlayerHealthAccumulators;
