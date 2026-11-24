#include <gtest/gtest.h>

#include "Hunt.h"
#include "Core/HunterSight.h"
#include "Game/CharacterAwareness.h"

#include <string_view>

namespace {
bool headBlocked = false;
std::string_view lastEvent;
}

// The sight pass runs with real engine state. These seams replace map traces
// and event handling so the same encounter can run with and without cover.
int TraceLook(float, float, float, float, float height, float)
{
    ObjectsOnLook = 0;
    return headBlocked && height == PlayerY + HeadY;
}

THunterCapabilities GetHunterCapabilities(const TCharacter& character)
{
    return {false, false, AIInfo[character.Clone].sniffer};
}

bool ApplyHunterStimulus(TCharacter&, const THunterStimulus&) { return false; }

void TraceHunterEvent(const TCharacter*, const char* event, float, float, float)
{
    lastEvent = event;
}

namespace {

class HunterSightTest : public testing::Test
{
protected:
    void SetUp() override
    {
        g_CharacterRoster.Reset();
        g_CharacterRoster.BeginDefinition(0);
        DinoInfo[0].LookK = 1.0f;
        DinoInfo[0].SmellK = 0.01f;
        DinoInfo[0].aggress = 0;
        Characters[0] = {};
        Characters[0].Clone = AI_PARA;
        Characters[0].Health = 1;
        Characters[0].lookx = 1.0f;
        AIInfo[AI_PARA].sniffer = true;
        AIInfo[AI_TREX].sniffer = true;
        ChCount = 1;
        MyHealth = 1;
        g_GameMode = GameMode::Normal;
        g_SurvivalSession = false;
        g_SightOverhaul = true;
        DEBUG = 0;
        ObservMode = 0;
        Multiplayer = false;
        ProjectName[0] = '\0';
        HeadY = 220.0f;
        OptSens = 128;
        ctViewR = 72;
        TimeDt = 100;
        CamoMode = false;
        ScentMode = false;
        Wind = {};
        SetDistance(7800.0f);
        headBlocked = false;
        lastEvent = {};
    }

    void TearDown() override
    {
        g_SightOverhaul = false;
        g_SurvivalSession = false;
        g_GameMode = GameMode::Normal;
        ChCount = 0;
        g_CharacterRoster.Reset();
    }

    void SetDistance(float distance)
    {
        PlayerPos = {distance, 0.0f, 0.0f};
        PlayerX = PlayerPos.x;
        PlayerY = 0.0f;
        PlayerZ = 0.0f;
    }

    int FramesToIdentify()
    {
        for (int frame = 1; frame <= 20; ++frame) {
            CheckAfraid(0.3f);
            if (Characters[0].hunterAwareness == HunterAwarenessState::TrackingHunter)
                return frame;
        }
        return 21;
    }
};

TEST_F(HunterSightTest, PartialSightingTurnsAnIdleHerbivoreWithoutTracking)
{
    auto& creature = Characters[0];
    creature.tgx = 500.0f;
    creature.tgz = 1000.0f;
    creature.tgalpha = 1.2f;
    CheckAfraid(0.3f);
    CheckAfraid(0.3f);
    EXPECT_EQ(lastEvent, "sight_glance");
    EXPECT_EQ(creature.hunterAwareness, HunterAwarenessState::None);
    EXPECT_EQ(creature.State, 0);
    EXPECT_EQ(creature.AfraidTime, 0);
    ApplyHunterSightGlance(creature);
    EXPECT_NEAR(creature.tgalpha, 0.0f, 0.001f);
    EXPECT_FLOAT_EQ(creature.tgx, 500.0f);
    EXPECT_FLOAT_EQ(creature.tgz, 1000.0f);

    headBlocked = true;
    for (int frame = 0; frame < 10; ++frame) CheckAfraid(2.1f);
    EXPECT_EQ(creature.sightExposure, 0);
    EXPECT_EQ(creature.sightGlance, 0);
    EXPECT_EQ(creature.hunterAwareness, HunterAwarenessState::None);
}

TEST_F(HunterSightTest, TemperamentUsesSpeciesFlagsIncludingTheTRexException)
{
    EXPECT_EQ(HunterSightTemperament(false, 0, false, false), SightTemperament::Skittish);
    EXPECT_EQ(HunterSightTemperament(false, 60, true, true), SightTemperament::Defensive);
    EXPECT_EQ(HunterSightTemperament(false, 200, false, true), SightTemperament::Predator);
    EXPECT_EQ(HunterSightTemperament(true, 0, false, false), SightTemperament::Predator);
    const TCharacter initial = Characters[0];
    const int skittishFrames = FramesToIdentify();
    EXPECT_EQ(lastEvent, "sight");

    Characters[0] = initial;
    Characters[0].Clone = AI_TREX;
    const int predatorFrames = FramesToIdentify();
    EXPECT_GT(predatorFrames, skittishFrames);
    EXPECT_EQ(Characters[0].State, 2); // T-Rex authored look cue.

    Characters[0] = initial;
    DinoInfo[0].aggress = 60;
    DinoInfo[0].defensive = true;
    const int defensiveFrames = FramesToIdentify();
    EXPECT_GT(defensiveFrames, predatorFrames);
    EXPECT_LT(defensiveFrames, 21);
}

TEST_F(HunterSightTest, CloseSightingScentAndLegacyAcquireImmediately)
{
    Characters[0].Clone = AI_TREX;
    const TCharacter initial = Characters[0];
    SetDistance(900.0f);
    CheckAfraid(0.0f);
    EXPECT_EQ(lastEvent, "sight");
    EXPECT_EQ(Characters[0].State, 2);
    EXPECT_EQ(Characters[0].hunterAwareness, HunterAwarenessState::TrackingHunter);

    Characters[0] = initial;
    SetDistance(7800.0f);
    headBlocked = true;
    DinoInfo[0].SmellK = 1.0f;
    CheckAfraid(2.1f);
    EXPECT_EQ(lastEvent, "scent");
    EXPECT_EQ(Characters[0].State, 3); // T-Rex authored smell cue.
    EXPECT_EQ(Characters[0].hunterAwareness, HunterAwarenessState::TrackingHunter);

    Characters[0] = initial;
    g_SightOverhaul = false;
    headBlocked = false;
    DinoInfo[0].SmellK = 0.01f;
    CheckAfraid(0.0f);
    EXPECT_EQ(lastEvent, "sight");
    EXPECT_EQ(Characters[0].hunterAwareness, HunterAwarenessState::TrackingHunter);
}

TEST_F(HunterSightTest, SurvivalAndFamiliesWithoutPassiveSensesKeepTheirRules)
{
    AIInfo[AI_PARA].sniffer = false;
    CheckAfraid(2.1f);
    EXPECT_EQ(Characters[0].sightExposure, 0);
    EXPECT_EQ(Characters[0].hunterAwareness, HunterAwarenessState::None);

    AIInfo[AI_PARA].sniffer = true;
    g_SurvivalSession = true;
    g_GameMode = GameMode::SurvivalMode;
    headBlocked = true;
    SetDistance(90000.0f);
    CheckAfraid(0.0f);
    EXPECT_EQ(Characters[0].hunterAwareness, HunterAwarenessState::TrackingHunter);
    EXPECT_EQ(Characters[0].sightExposure, 0);
}

TEST_F(HunterSightTest, RearBlindSpotPreventsVisualDetectionBehindCreature)
{
    auto& trex = Characters[0];
    trex.Clone = AI_TREX;
    trex.lookx = 1.0f;
    trex.lookz = 0.0f;
    DinoInfo[0].SmellK = 0.01f;
    DinoInfo[0].LookK = 1.0f;

    // Stand close directly behind the T-Rex (downwind/low smell).
    SetDistance(-900.0f);
    for (int frame = 0; frame < 10; ++frame)
        CheckAfraid(2.1f);
    EXPECT_EQ(trex.sightExposure, 0);
    EXPECT_EQ(trex.sightGlance, 0);
    EXPECT_EQ(trex.hunterAwareness, HunterAwarenessState::None);
}

TEST(HunterSightMath, MotionPostureFacingAndCoverChangeVisualExposure)
{
    const auto cost = [](float facing, float height, float pace,
                         SightTemperament temperament = SightTemperament::Predator) {
        return HunterSightCost(temperament, 0.7f, facing, height, pace, 0.7f, 1.0f, 1.0f);
    };
    EXPECT_LT(cost(1.0f, 220.0f, 2.1f), cost(1.0f, 220.0f, 0.7f));
    EXPECT_LT(cost(1.0f, 220.0f, 0.7f), cost(1.0f, 220.0f, 0.3f));
    EXPECT_LT(cost(1.0f, 220.0f, 0.3f), cost(1.0f, 110.0f, 0.3f));
    EXPECT_LT(cost(1.0f, 110.0f, 0.3f), cost(1.0f, 50.0f, 0.12f));
    EXPECT_LT(cost(1.0f, 220.0f, 0.3f), cost(0.0f, 220.0f, 0.3f));
    EXPECT_LT(cost(0.0f, 220.0f, 0.3f), cost(-1.0f, 220.0f, 0.3f));

    // Predators (210 deg FOV) are blind past +/-105 deg; herbivores (270 deg) see to +/-135 deg.
    EXPECT_TRUE(IsWithinSightCone(SightTemperament::Predator, 0.0f));
    EXPECT_FALSE(IsWithinSightCone(SightTemperament::Predator, -0.3f));
    EXPECT_FLOAT_EQ(cost(-0.3f, 220.0f, 2.1f, SightTemperament::Predator), kSightBlindCost);
    EXPECT_TRUE(IsWithinSightCone(SightTemperament::Skittish, -0.5f));
    EXPECT_LT(cost(-0.5f, 220.0f, 0.3f, SightTemperament::Skittish), kSightBlindCost);
    EXPECT_FALSE(IsWithinSightCone(SightTemperament::Skittish, -0.8f));
    EXPECT_FLOAT_EQ(cost(-0.8f, 220.0f, 2.1f, SightTemperament::Defensive), kSightBlindCost);

    EXPECT_GT(HunterSightCoverCost(0.6f, true, 2), HunterSightCoverCost(0.6f, false, 0));
    EXPECT_FALSE(IsClearCloseSighting(0.2f, 900.0f, -1.0f, false));
    EXPECT_FALSE(IsClearCloseSighting(0.2f, 900.0f, 1.0f, true));
}

TEST(HunterSightMath, SuspicionAccumulatesInSimulationTime)
{
    const auto identifyAt = [](int timestep) {
        std::uint16_t exposure = 0;
        for (int elapsed = timestep; elapsed <= 3000; elapsed += timestep) {
            if (AdvanceHunterSight(exposure, SightTemperament::Predator, timestep,
                0.7f, false, false) == SightResponse::Identified)
                return elapsed;
        }
        return 3000;
    };
    EXPECT_NEAR(identifyAt(32), identifyAt(7), 32);
    EXPECT_LT(identifyAt(32), 1500);
}

} // namespace
