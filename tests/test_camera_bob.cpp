#include <gtest/gtest.h>
#include "Core/CameraBob.h"

TEST(CameraBob, PaceDropEasesCameraHeight)
{
    CameraBob bob;
    bob.Advance(503, 1.15f, 0.0f, false);
    bob.Advance(503, 1.15f, 0.0f, false);
    const auto crest = bob.Advance(126, 1.15f, 0.0f, false);
    ASSERT_NEAR(crest.height, 22.0f, 0.01f);

    const auto walking = bob.Advance(8, 0.30f, 0.0f, false);
    EXPECT_GT(walking.height, 20.0f);
    EXPECT_LT(walking.height, crest.height);
    EXPECT_FALSE(walking.footfall);

    const auto stopped = bob.Advance(1000, 0.0f, 0.0f, false);
    EXPECT_NEAR(stopped.height, 0.0f, 0.001f);
    EXPECT_FALSE(stopped.footfall);
}

TEST(CameraBob, FootstepsFollowPhaseAcrossPaceChanges)
{
    CameraBob steady;
    CameraBob changing;
    int footsteps = 0;
    for (int frame = 0; frame < 300; ++frame) {
        const auto control = steady.Advance(8, 0.7f, 0.0f, false);
        const float speed = frame % 15 < 7 ? 1.15f : 0.3f;
        const auto varied = changing.Advance(8, speed, 0.0f, false);
        ASSERT_EQ(varied.footfall, control.footfall);
        if (varied.footfall)
            ++footsteps;
    }
    EXPECT_EQ(footsteps, 5);
}

TEST(CameraBob, SwitchingToSwimmingCarriesPhaseAndEasesHeight)
{
    CameraBob bob;
    bob.Advance(503, 0.7f, 0.0f, false);
    const auto land = bob.Advance(126, 0.7f, 0.0f, false);
    const auto water = bob.Advance(8, 0.25f, 0.0f, true);
    EXPECT_NEAR(water.height, land.height, 1.0f);

    CameraBob swimming;
    EXPECT_FALSE(swimming.Advance(565, 0.0f, 0.0f, true).footfall);
    EXPECT_TRUE(swimming.Advance(1, 0.0f, 0.0f, true).footfall);
    EXPECT_FALSE(swimming.Advance(8, 0.0f, 0.0f, true).footfall);
}

TEST(CameraBob, LongSessionKeepsChangingAtHighFrameRates)
{
    CameraBob bob;
    auto previous = bob.Advance(0, 1.0f, 0.0f, false);
    for (int second = 0; second < 25 * 24 * 60 * 60; ++second)
        previous = bob.Advance(1000, 1.0f, 0.0f, false);

    int repeats = 0;
    for (int frame = 1; frame <= 240; ++frame) {
        const int milliseconds = frame * 1000 / 120 - (frame - 1) * 1000 / 120;
        const auto current = bob.Advance(milliseconds, 1.0f, 0.0f, false);
        ASSERT_LE(std::fabs(current.height - previous.height), 2.5f);
        if (current.height == previous.height)
            ++repeats;
        previous = current;
    }
    EXPECT_EQ(repeats, 0);
}
