#pragma once

#include <cstring>

// SessionCapabilities.h -- stable session identity for startup policy.
//
// GameMode is a single mutable slot: movement, overlays, pause and the exit
// countdown all replace it. Session-lifetime rules (does this launch require a
// weapon, is the trophy room in use, is this an observer or Survival session)
// must not read that slot after initialization. They are derived once from the
// stable inputs: the project name, the trophy mode flag, the observer flag and
// the Survival flag.
//
// This header is pure and has no engine dependencies so the startup policy can
// be unit-tested without a window, renderer or game loop.

enum class SessionKind : unsigned int {
    Hunt = 0,
    TrophyRoom,
    Observer,
    Survival,
};

struct SessionCapabilities {
    SessionKind kind = SessionKind::Hunt;
    bool trophyRoom = false;
    bool observer = false;
    bool survival = false;
    // A weapon-free session is intentional: trophy room or observer. Ordinary
    // hunts and Survival still require an explicit weapon selection.
    bool allowsWeaponFree = false;
    bool requiresWeapon = true;
    // The trophy room has no hunting map; every other session does.
    bool usesMap = true;
};

// ProjectName is stable for the whole session. The substring rule matches the
// production loader's trophy-room detection (see InTrophyRoomMap()).
inline bool IsTrophyRoomProjectName(const char* projectName)
{
    return projectName != nullptr && std::strstr(projectName, "trophy") != nullptr;
}

// Classify a session from its stable identity inputs. `trophyMode` is the
// initial GameMode::TrophyMode value; callers must pass it before the mode slot
// is cleared or replaced by an overlay.
inline SessionCapabilities ClassifySession(const char* projectName,
                                           bool trophyMode,
                                           bool observer,
                                           bool survival)
{
    SessionCapabilities caps;
    caps.trophyRoom = trophyMode || IsTrophyRoomProjectName(projectName);
    caps.observer = observer;
    caps.survival = survival;
    caps.allowsWeaponFree = caps.trophyRoom || caps.observer;
    caps.requiresWeapon = !caps.allowsWeaponFree;
    caps.usesMap = !caps.trophyRoom;

    if (survival)
        caps.kind = SessionKind::Survival;
    else if (caps.trophyRoom)
        caps.kind = SessionKind::TrophyRoom;
    else if (caps.observer)
        caps.kind = SessionKind::Observer;
    else
        caps.kind = SessionKind::Hunt;

    return caps;
}