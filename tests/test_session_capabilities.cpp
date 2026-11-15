// test_session_capabilities.cpp -- stable session identity for startup policy.
//
// GameMode is a mutable overlay slot; these tests pin the capability matrix
// that startup code must use instead of re-reading the mode after init.

#include <gtest/gtest.h>

#include "Core/SessionCapabilities.h"
#include "Core/WeaponSelection.h"

TEST(SessionCapabilities, OrdinaryHuntRequiresWeaponAndUsesMap)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/areas/area1", false, false, false);

    EXPECT_EQ(caps.kind, SessionKind::Hunt);
    EXPECT_FALSE(caps.trophyRoom);
    EXPECT_FALSE(caps.observer);
    EXPECT_FALSE(caps.survival);
    EXPECT_FALSE(caps.allowsWeaponFree);
    EXPECT_TRUE(caps.requiresWeapon);
    EXPECT_TRUE(caps.usesMap);
}

TEST(SessionCapabilities, TrophyRoomByNameIsWeaponFreeAndHasNoMap)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/trophy", false, false, false);

    EXPECT_EQ(caps.kind, SessionKind::TrophyRoom);
    EXPECT_TRUE(caps.trophyRoom);
    EXPECT_TRUE(caps.allowsWeaponFree);
    EXPECT_FALSE(caps.requiresWeapon);
    EXPECT_FALSE(caps.usesMap);
}

TEST(SessionCapabilities, TrophyModeFlagClassifiesWithoutProjectName)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/areas/area1", true, false, false);

    EXPECT_EQ(caps.kind, SessionKind::TrophyRoom);
    EXPECT_TRUE(caps.trophyRoom);
    EXPECT_TRUE(caps.allowsWeaponFree);
    EXPECT_FALSE(caps.usesMap);
}

TEST(SessionCapabilities, ObserverIsWeaponFreeButKeepsTheMap)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/areas/area4", false, true, false);

    EXPECT_EQ(caps.kind, SessionKind::Observer);
    EXPECT_TRUE(caps.observer);
    EXPECT_TRUE(caps.allowsWeaponFree);
    EXPECT_FALSE(caps.requiresWeapon);
    EXPECT_TRUE(caps.usesMap);
}

TEST(SessionCapabilities, SurvivalRequiresAWeaponAndUsesTheMap)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/areas/area1", false, false, true);

    EXPECT_EQ(caps.kind, SessionKind::Survival);
    EXPECT_TRUE(caps.survival);
    EXPECT_FALSE(caps.allowsWeaponFree);
    EXPECT_TRUE(caps.requiresWeapon);
    EXPECT_TRUE(caps.usesMap);
}

TEST(SessionCapabilities, SurvivalTakesPrecedenceOverTrophyIdentity)
{
    const SessionCapabilities caps =
        ClassifySession("huntdat/trophy", true, false, true);

    EXPECT_EQ(caps.kind, SessionKind::Survival);
    EXPECT_TRUE(caps.trophyRoom);
    EXPECT_TRUE(caps.survival);
    EXPECT_TRUE(caps.allowsWeaponFree);
}

TEST(SessionCapabilities, WeaponSelectionPolicyMatchesCapabilities)
{
    const SessionCapabilities hunt =
        ClassifySession("huntdat/areas/area1", false, false, false);
    const SessionCapabilities trophy =
        ClassifySession("huntdat/trophy", false, false, false);
    const SessionCapabilities observer =
        ClassifySession("huntdat/areas/area1", false, true, false);

    EXPECT_EQ(ResolveInitialWeaponIndex(-1, hunt.trophyRoom, hunt.observer), -1);
    EXPECT_EQ(ResolveInitialWeaponIndex(-1, trophy.trophyRoom, trophy.observer), 0);
    EXPECT_EQ(ResolveInitialWeaponIndex(-1, observer.trophyRoom, observer.observer), 0);
    EXPECT_EQ(ResolveInitialWeaponIndex(3, hunt.trophyRoom, hunt.observer), 3);
}