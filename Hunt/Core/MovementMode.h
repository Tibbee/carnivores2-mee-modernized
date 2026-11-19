#pragma once

#include "Core/ConfigScan.h"

enum class MovementMode { Modern, Classic };

// The renderer and the standalone menu each load this installation setting.
extern MovementMode g_MovementMode;

inline bool ParseMovementMode(std::string_view value, MovementMode& mode)
{
    if (configscan::KeyEquals(value, "modern")) {
        mode = MovementMode::Modern;
        return true;
    }
    if (configscan::KeyEquals(value, "classic")) {
        mode = MovementMode::Classic;
        return true;
    }
    return false;
}
