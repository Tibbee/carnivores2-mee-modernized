#include <gtest/gtest.h>

#include "Hunt.h"
#include "Core/HunterHearing.h"
#include "Game/CharacterAwareness.h"

#include <cstdlib>
#include <string>
#include <vector>

static_assert(sizeof(TCharacter) == 344,
              "TCharacter size changed: hearing prototype must fit alignment gaps");

BOOL _HeapFree(HANDLE, DWORD, LPVOID memory)
{
    if (memory) std::abort();
    return TRUE;
}

namespace {
bool traceOccluded = false;
bool allowHearsShots = true;
std::string lastEvent;
std::vector<THunterStimulus> recordedStimuli;
} // namespace

int TraceLook(float, float, float, float, float, float)
{
    ObjectsOnLook = 0;
    return traceOccluded ? 1 : 0;
}

THunterCapabilities GetHunterCapabilities(const TCharacter& character)
{
    return {allowHearsShots, false, AIInfo[character.Clone].sniffer};
}

bool ApplyHunterStimulus(TCharacter&, const THunterStimulus& stimulus)
{
    recordedStimuli.push_back(stimulus);
    return true;
}

void TraceHunterEvent(const TCharacter*, const char* event, float, float, float)
{
    lastEvent = event ? event : "";
}

namespace {

class HunterHearingTest : public testing::Test
{
protected:
    void SetUp() override
    {
        g_CharacterRoster.Reset();
        g_CharacterRoster.BeginDefinition(0);
        DinoInfo[0].LookK = 1.0f;
        DinoInfo[0].SmellK = 0.01f;
        DinoInfo[0].HearK = 1.0f;
        DinoInfo[0].aggress = 128;
        DinoInfo[0].defensive = FALSE;
        Characters[0] = {};
        Characters[0].Clone = AI_ALLO;
        Characters[0].Health = 100;
        Characters[0].lookx = 1.0f;
        AIInfo[AI_ALLO].sniffer = false;
        AIInfo[AI_ALLO].carnivore = true;
        ChCount = 1;
        MyHealth = 100;
        g_GameMode = GameMode::Normal;
        g_SurvivalSession = false;
        g_SightOverhaul = false;
        g_HearingOverhaul = true;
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
        traceOccluded = false;
        allowHearsShots = true;
        lastEvent.clear();
        recordedStimuli.clear();
    }

    void TearDown() override
    {
        g_SightOverhaul = false;
        g_HearingOverhaul = false;
        g_SurvivalSession = false;
        g_GameMode = GameMode::Normal;
        ChCount = 0;
        g_CharacterRoster.Reset();
    }
};

TEST_F(HunterHearingTest, DisabledByDefaultProducesNoReaction)
{
    g_HearingOverhaul = false;
    NotifyHunterMovementNoise({-600.0f, 0.0f, 0.0f}, 3600.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());
    EXPECT_EQ(Characters[0].hearSuspicion, 0);
    EXPECT_EQ(Characters[0].hearGlance, 0);
    EXPECT_TRUE(lastEvent.empty());
}

TEST_F(HunterHearingTest, ModerateStepGlancesIdlePredatorThenDecaysWhenSilent)
{
    auto& creature = Characters[0];
    creature.tgx = 500.0f;
    creature.tgz = 1000.0f;
    creature.tgalpha = 0.5f;

    // 1100 units behind an Allosaurus with baseRange 2000 gives strength 0.45 (glance, not immediate).
    const Vector3d soundPos = {-1100.0f, 0.0f, 0.0f};
    NotifyHunterMovementNoise(soundPos, 2000.0f, "hear_step");

    EXPECT_TRUE(recordedStimuli.empty());
    EXPECT_EQ(lastEvent, "hear_glance");
    EXPECT_GT(creature.hearSuspicion, 0);
    EXPECT_NE(creature.hearGlance, 0);
    EXPECT_EQ(creature.hearGlanceTimer, kHearingGlanceDurationMs);
    EXPECT_EQ(creature.hunterAwareness, HunterAwarenessState::None);

    ApplyHunterSightGlance(creature);
    EXPECT_NEAR(creature.tgalpha, 3.141593f, 0.01f);
    EXPECT_FLOAT_EQ(creature.tgx, 500.0f);
    EXPECT_FLOAT_EQ(creature.tgz, 1000.0f);

    // Silence drains both suspicion and the glance hold timer via CheckAfraid.
    for (int frame = 0; frame < 18; ++frame)
        CheckAfraid(0.0f);
    EXPECT_EQ(creature.hearSuspicion, 0);
    EXPECT_EQ(creature.hearGlance, 0);
    EXPECT_EQ(creature.hearGlanceTimer, 0);
}

TEST_F(HunterHearingTest, SightGlanceTakesPriorityOverHearingGlance)
{
    auto& creature = Characters[0];
    g_SightOverhaul = true;
    creature.sightGlance = static_cast<std::uint16_t>(1 + 1.0f * 1024.0f);
    creature.hearGlance = static_cast<std::uint16_t>(1 + 3.0f * 1024.0f);
    creature.hearGlanceTimer = kHearingGlanceDurationMs;

    ApplyHunterSightGlance(creature);
    EXPECT_NEAR(creature.tgalpha, 1.0f, 0.01f);
}

TEST_F(HunterHearingTest, RepeatedStepsEscalateToFixedMovementStimulus)
{
    const Vector3d stepPos = {-1100.0f, 0.0f, 0.0f};
    NotifyHunterMovementNoise(stepPos, 2000.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());
    NotifyHunterMovementNoise(stepPos, 2000.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());
    NotifyHunterMovementNoise(stepPos, 2000.0f, "hear_step");

    ASSERT_EQ(recordedStimuli.size(), 1u);
    EXPECT_EQ(recordedStimuli[0].kind, HunterStimulusKind::MovementHeard);
    EXPECT_FLOAT_EQ(recordedStimuli[0].position.x, stepPos.x);
    EXPECT_FLOAT_EQ(recordedStimuli[0].position.z, stepPos.z);
    EXPECT_FLOAT_EQ(recordedStimuli[0].soundRange, 2000.0f);
    EXPECT_STREQ(recordedStimuli[0].soundLabel, "hear_step");
    EXPECT_EQ(Characters[0].hearSuspicion, 0);
    EXPECT_EQ(Characters[0].hearGlance, 0);
}

TEST_F(HunterHearingTest, CloseSprintAlertsImmediatelyUnlessOccludedByRidge)
{
    const Vector3d sprintPos = {-800.0f, 0.0f, 0.0f};
    traceOccluded = true;
    NotifyHunterMovementNoise(sprintPos, 3600.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());
    EXPECT_EQ(lastEvent, "hear_glance");

    Characters[0].hearSuspicion = 0;
    Characters[0].hearGlance = 0;
    Characters[0].hearGlanceTimer = 0;
    traceOccluded = false;
    NotifyHunterMovementNoise(sprintPos, 3600.0f, "hear_step");
    ASSERT_EQ(recordedStimuli.size(), 1u);
    EXPECT_EQ(recordedStimuli[0].kind, HunterStimulusKind::MovementHeard);
    EXPECT_STREQ(recordedStimuli[0].soundLabel, "hear_step");
}

TEST_F(HunterHearingTest, PreservesEventLabelsAndRespectsIneligibility)
{
    NotifyHunterMovementNoise({-700.0f, 0.0f, 0.0f}, 3000.0f, "hear_splash");
    ASSERT_EQ(recordedStimuli.size(), 1u);
    EXPECT_STREQ(recordedStimuli[0].soundLabel, "hear_splash");

    NotifyHunterMovementNoise({-500.0f, 0.0f, 0.0f}, 2800.0f, "hear_land");
    ASSERT_EQ(recordedStimuli.size(), 2u);
    EXPECT_STREQ(recordedStimuli[1].soundLabel, "hear_land");

    recordedStimuli.clear();
    Characters[0].hunterAwareness = HunterAwarenessState::TrackingHunter;
    NotifyHunterMovementNoise({-500.0f, 0.0f, 0.0f}, 3600.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());

    Characters[0].hunterAwareness = HunterAwarenessState::None;
    allowHearsShots = false;
    NotifyHunterMovementNoise({-500.0f, 0.0f, 0.0f}, 3600.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());

    allowHearsShots = true;
    g_SurvivalSession = true;
    NotifyHunterMovementNoise({-500.0f, 0.0f, 0.0f}, 3600.0f, "hear_step");
    EXPECT_TRUE(recordedStimuli.empty());
}

TEST_F(HunterHearingTest, FootstepsAccumulateAcrossCheckAfraidInShotStates)
{
    for (const auto state : {HunterAwarenessState::InvestigatingShot,
                             HunterAwarenessState::FleeingFromShot}) {
        SCOPED_TRACE(static_cast<int>(state));
        Characters[0] = {};
        Characters[0].Clone = AI_ALLO;
        Characters[0].Health = 100;
        Characters[0].lookx = 1.0f;
        Characters[0].hunterAwareness = state;
        Characters[0].AfraidTime = 5000;
        Characters[0].State = 2;
        recordedStimuli.clear();

        // 500 units with baseRange 2000 gives strength 0.75 (impulse 754, non-immediate).
        const Vector3d stepPos = {-500.0f, 0.0f, 0.0f};
        NotifyHunterMovementNoise(stepPos, 2000.0f, "hear_step");
        EXPECT_TRUE(recordedStimuli.empty());
        EXPECT_GT(Characters[0].hearSuspicion, 0);

        // One production AI tick (100ms) must decay suspicion rather than clearing it.
        CheckAfraid(0.0f);
        EXPECT_GT(Characters[0].hearSuspicion, 0);

        NotifyHunterMovementNoise(stepPos, 2000.0f, "hear_step");
        ASSERT_EQ(recordedStimuli.size(), 1u);
        EXPECT_EQ(recordedStimuli[0].kind, HunterStimulusKind::MovementHeard);
        EXPECT_EQ(Characters[0].hearSuspicion, 0);
    }

    // TrackingHunter remains ineligible and CheckAfraid must still clear leftover suspicion.
    Characters[0].hunterAwareness = HunterAwarenessState::TrackingHunter;
    Characters[0].hearSuspicion = 500;
    CheckAfraid(0.0f);
    EXPECT_EQ(Characters[0].hearSuspicion, 0);
}

TEST(HunterHearingMath, StanceWaterLandingAndSensitivityScaleRanges)
{
    EXPECT_FLOAT_EQ(FootstepNoiseRange(0.0f, 0.7f, false, false), 0.0f);
    const float crouch = FootstepNoiseRange(0.3f, 0.7f, true, false);
    const float walk = FootstepNoiseRange(0.3f, 0.7f, false, false);
    const float run = FootstepNoiseRange(0.7f, 0.7f, false, false);
    const float sprint = FootstepNoiseRange(2.1f, 0.7f, false, false);
    EXPECT_LT(crouch, walk);
    EXPECT_LT(walk, run);
    EXPECT_LT(run, sprint);

    EXPECT_GT(FootstepNoiseRange(0.3f, 0.7f, true, true), crouch);
    EXPECT_GT(FootstepNoiseRange(0.7f, 0.7f, false, true), run);

    EXPECT_LT(LandingNoiseRange(700.0f, false), LandingNoiseRange(1400.0f, false));
    EXPECT_GT(LandingNoiseRange(800.0f, true), LandingNoiseRange(800.0f, false));
    EXPECT_FLOAT_EQ(WeaponHandlingNoiseRange(), 800.0f);

    const float normal = EffectiveMovementHearingRange(2000.0f, 1.0f, 1.0f, 18432.0f);
    EXPECT_FLOAT_EQ(normal, 2000.0f);
    EXPECT_FLOAT_EQ(EffectiveMovementHearingRange(2000.0f, 0.5f, 1.0f, 18432.0f), 1000.0f);
    EXPECT_GT(EffectiveMovementHearingRange(2000.0f, 1.0f, 0.7f, 18432.0f), normal);
    EXPECT_FLOAT_EQ(EffectiveMovementHearingRange(4000.0f, 1.0f, 1.0f, 1500.0f), 1500.0f);

    EXPECT_FLOAT_EQ(MovementSoundStrength(2000.0f, 2000.0f, false), 0.0f);
    const float clear = MovementSoundStrength(1000.0f, 2000.0f, false);
    const float muffled = MovementSoundStrength(1000.0f, 2000.0f, true);
    EXPECT_FLOAT_EQ(clear, 0.5f);
    EXPECT_NEAR(muffled, 0.325f, 0.001f);
}

TEST(HunterHearingMath, TemperamentThresholdsDecayAndReactionTimes)
{
    auto stepsToAlert = [](SightTemperament temperament) {
        std::uint16_t suspicion = 0;
        for (int step = 1; step <= 10; ++step) {
            if (AdvanceHunterHearing(suspicion, temperament, 0.35f, false) == HearingResponse::Alert)
                return step;
        }
        return 11;
    };
    EXPECT_LE(stepsToAlert(SightTemperament::Skittish), stepsToAlert(SightTemperament::Predator));
    EXPECT_LE(stepsToAlert(SightTemperament::Predator), stepsToAlert(SightTemperament::Defensive));

    std::uint16_t suspicion = 800;
    std::uint16_t glance = 512;
    std::uint16_t timer = 1000;
    DecayHunterHearing(suspicion, glance, timer, 500);
    EXPECT_LT(suspicion, 800);
    EXPECT_EQ(glance, 512);
    EXPECT_EQ(timer, 500);
    DecayHunterHearing(suspicion, glance, timer, 600);
    EXPECT_EQ(timer, 0);
    EXPECT_EQ(glance, 0);

    EXPECT_EQ(MovementNoiseReactionTime(0.0f, 2000.0f, 0.5f, true, false), 12000);
    EXPECT_EQ(MovementNoiseReactionTime(2000.0f, 2000.0f, 0.5f, true, false), 6000);
    EXPECT_EQ(MovementNoiseReactionTime(3000.0f, 4000.0f, 0.1f, false, false), 18000);
    EXPECT_EQ(MovementNoiseReactionTime(3000.0f, 4000.0f, 0.1f, false, true), 25000);
}

} // namespace
