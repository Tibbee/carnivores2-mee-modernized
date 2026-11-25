#pragma once

#include "Core/GameTypes.h"

// WeapInfo is a fixed ten-element array. A trophy save is external input, so
// its persisted weapon index cannot be used until it passes this boundary.
inline constexpr int kTrophyWeaponCapacity = 10;
inline constexpr int kUnknownTrophyWeapon = -1;

inline bool IsValidTrophyWeaponIndex(int weapon)
{
	return weapon >= 0 && weapon < kTrophyWeaponCapacity;
}

// Preserve the mount and its other metadata. An unknown weapon is honest on
// the plaque and avoids inventing a kill with weapon zero. Empty slots retain
// their bytes; normal trophy placement overwrites all fields when claimed.
inline int NormalizeTrophyWeaponIndices(TTrophyRoom2& room)
{
	int repaired = 0;
	for (TTrophyItem2& body : room.Body) {
		if (!body.ctype || body.weapon == kUnknownTrophyWeapon ||
			IsValidTrophyWeaponIndex(body.weapon))
			continue;
		body.weapon = kUnknownTrophyWeapon;
		++repaired;
	}
	return repaired;
}
