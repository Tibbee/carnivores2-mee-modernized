#include <gtest/gtest.h>

#include "Core/TrophySave.h"

#include <array>
#include <limits>

TEST(TrophySave, WeaponIndexBoundariesMatchTheFixedMetadataArray)
{
	EXPECT_FALSE(IsValidTrophyWeaponIndex(-1));
	EXPECT_TRUE(IsValidTrophyWeaponIndex(0));
	EXPECT_TRUE(IsValidTrophyWeaponIndex(kTrophyWeaponCapacity - 1));
	EXPECT_FALSE(IsValidTrophyWeaponIndex(kTrophyWeaponCapacity));
}

TEST(TrophySave, ValidMetadataAndEmptySlotsRemainUnchanged)
{
	TTrophyRoom2 room{};
	for (int slot = 0; slot < TROPHY2_COUNT; ++slot) {
		room.Body[slot].ctype = slot + 1;
		room.Body[slot].weapon = slot % kTrophyWeaponCapacity;
		room.Body[slot].score = 1000 + slot;
	}
	room.Body[TROPHY2_COUNT - 1] = {};
	room.Body[TROPHY2_COUNT - 1].weapon = 99;

	EXPECT_EQ(NormalizeTrophyWeaponIndices(room), 0);
	for (int slot = 0; slot < TROPHY2_COUNT - 1; ++slot) {
		EXPECT_EQ(room.Body[slot].ctype, slot + 1);
		EXPECT_EQ(room.Body[slot].weapon, slot % kTrophyWeaponCapacity);
		EXPECT_EQ(room.Body[slot].score, 1000 + slot);
	}
	EXPECT_EQ(room.Body[TROPHY2_COUNT - 1].ctype, 0);
	EXPECT_EQ(room.Body[TROPHY2_COUNT - 1].weapon, 99);
}

TEST(TrophySave, OccupiedSlotsWithInvalidWeaponsBecomeUnknown)
{
	constexpr std::array<int, 6> invalid = {
		(std::numeric_limits<int>::min)(), -2, kTrophyWeaponCapacity,
		kTrophyWeaponCapacity + 1, 99, (std::numeric_limits<int>::max)()
	};
	TTrophyRoom2 room{};
	for (std::size_t slot = 0; slot < invalid.size(); ++slot) {
		room.Body[slot].ctype = static_cast<int>(slot) + 1;
		room.Body[slot].weapon = invalid[slot];
		room.Body[slot].score = 2000 + static_cast<int>(slot);
	}
	room.Body[invalid.size()].ctype = 7;
	room.Body[invalid.size()].weapon = kUnknownTrophyWeapon;

	EXPECT_EQ(NormalizeTrophyWeaponIndices(room), static_cast<int>(invalid.size()));
	for (std::size_t slot = 0; slot < invalid.size(); ++slot) {
		EXPECT_EQ(room.Body[slot].weapon, kUnknownTrophyWeapon);
		EXPECT_EQ(room.Body[slot].ctype, static_cast<int>(slot) + 1);
		EXPECT_EQ(room.Body[slot].score, 2000 + static_cast<int>(slot));
	}

	// Already-normalized input is stable and is not reported as a new repair.
	EXPECT_EQ(NormalizeTrophyWeaponIndices(room), 0);
}
