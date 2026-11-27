// Night-vision presentation policy: config parsing and the reference maths for
// shaders/night_vision.frag. These tests cannot show that the look is right;
// they pin the curve, the black point and the accepted setting ranges.

#include <gtest/gtest.h>

#include "Core/NightVision.h"

#include <cmath>
#include <limits>

TEST(NightVision, DefaultsDescribeTheTunedTubeLook) {
    const NightVisionSettings settings;
    EXPECT_EQ(settings.gainPct, 100);       // scene luminance unchanged
    EXPECT_EQ(settings.liftPct, 60);        // exponent 0.7
    EXPECT_EQ(settings.bloomPct, 30);
    EXPECT_EQ(settings.grainPct, 10);
    EXPECT_EQ(settings.vignettePct, 45);
    EXPECT_EQ(settings.scanlinesPct, 0);
    EXPECT_FLOAT_EQ(settings.red, 0.20f);   // stock green phosphor
    EXPECT_FLOAT_EQ(settings.green, 1.00f);
    EXPECT_FLOAT_EQ(settings.blue, 0.36f);
    EXPECT_FLOAT_EQ(NightVisionExponent(settings), 0.7f);
    EXPECT_EQ(NightVisionPhosphorTint(settings),
        (std::array<float, 3>{0.20f, 1.00f, 0.36f}));
}

TEST(NightVision, BlackStaysBlackInsteadOfLiftingToGreen) {
    NightVisionSettings settings;
    for (int gain : {100, 200, 400, 800}) {
        for (int lift : {0, 60, 100}) {
            settings.gainPct = gain;
            settings.liftPct = lift;
            EXPECT_EQ(GradeNightVision({0.0f, 0.0f, 0.0f}, settings),
                (std::array<float, 3>{0.0f, 0.0f, 0.0f}))
                << "gain " << gain << " lift " << lift;
        }
    }
}

TEST(NightVision, LevelIsMonotonicAndStaysInRange) {
    NightVisionSettings settings;
    float previous = -1.0f;
    for (int step = 0; step <= 100; ++step) {
        const float luminance = static_cast<float>(step) / 100.0f;
        const float level = NightVisionLevel(luminance, settings);
        EXPECT_GE(level, 0.0f);
        EXPECT_LE(level, 1.0f);
        EXPECT_GE(level, previous) << "luminance " << luminance;
        previous = level;
    }
    EXPECT_GT(NightVisionLevel(0.5f, settings), NightVisionLuminance({0.5f, 0.5f, 0.5f}));
}

TEST(NightVision, ShoulderRollsHighlightsInsteadOfClipping) {
    EXPECT_FLOAT_EQ(NightVisionShoulderCurve(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(NightVisionShoulderCurve(kNightVisionShoulder), kNightVisionShoulder);
    // Continuous at the knee: a small step over the knee is a small step out.
    const float below = NightVisionShoulderCurve(kNightVisionShoulder - 1e-4f);
    const float above = NightVisionShoulderCurve(kNightVisionShoulder + 1e-4f);
    EXPECT_NEAR(above - below, 2e-4f, 1e-5f);
    // Above the knee the curve keeps growing but stays under the ceiling.
    // A very large input rounds the asymptote to exactly 1.0 in float, so
    // the strict comparison uses a value where the gap is still visible.
    EXPECT_GT(NightVisionShoulderCurve(1.5f), NightVisionShoulderCurve(1.0f));
    EXPECT_LT(NightVisionShoulderCurve(4.0f), 1.0f);
    EXPECT_GT(NightVisionShoulderCurve(4.0f), 0.99f);
    EXPECT_LE(NightVisionShoulderCurve(100.0f), 1.0f);
}

TEST(NightVision, GainAndLiftAreClampedToTheParsedRanges) {
    NightVisionSettings settings;
    settings.gainPct = 800;
    const float atMax = NightVisionLevel(0.5f, settings);
    settings.gainPct = 10000; // only reachable through a direct struct write
    EXPECT_FLOAT_EQ(NightVisionLevel(0.5f, settings), atMax);

    settings.gainPct = 100;
    settings.liftPct = 0;
    EXPECT_FLOAT_EQ(NightVisionExponent(settings), 1.0f);
    settings.liftPct = 100;
    EXPECT_FLOAT_EQ(NightVisionExponent(settings), 0.5f);
    settings.liftPct = 500;
    EXPECT_FLOAT_EQ(NightVisionExponent(settings), 0.5f);
}

TEST(NightVision, OutputIsMonochromeAndGreenDominant) {
    NightVisionSettings settings;
    // Equal luminance is carried only by the tint: red and green inputs of the
    // same luma grade identically.
    const auto red = GradeNightVision({0.587f, 0.0f, 0.0f}, settings);
    const auto green = GradeNightVision({0.0f, 0.299f, 0.0f}, settings);
    for (std::size_t i = 0; i < red.size(); ++i)
        EXPECT_NEAR(red[i], green[i], 1e-6f);

    const auto lit = GradeNightVision({0.8f, 0.4f, 0.1f}, settings);
    EXPECT_GT(lit[1], lit[0]);
    EXPECT_GT(lit[1], lit[2]);
    for (const float channel : lit) {
        EXPECT_GE(channel, 0.0f);
        EXPECT_LE(channel, 1.0f);
    }
}

TEST(NightVision, BrightnessOrderSurvivesTheTint) {
    NightVisionSettings settings;
    const auto dark = NightVisionLuminance(GradeNightVision({0.05f, 0.05f, 0.05f}, settings));
    const auto mid = NightVisionLuminance(GradeNightVision({0.25f, 0.25f, 0.25f}, settings));
    const auto bright = NightVisionLuminance(GradeNightVision({0.85f, 0.85f, 0.85f}, settings));
    EXPECT_LT(dark, mid);
    EXPECT_LT(mid, bright);
}

TEST(NightVision, SettingsAreStrictAndPreserveEarlierValidValues) {
    NightVisionSettings settings;
    const auto defaults = settings;
    // Leading/trailing space never reaches here: the config scanner trims
    // the token before the strict parser sees it, and strtol skips it.
    for (const char* invalid : {"-1", "nan", "100junk", "", "99999999999999999999"}) {
        for (const auto option : {NightVisionOption::Lift, NightVisionOption::Bloom,
                 NightVisionOption::Grain, NightVisionOption::Vignette,
                 NightVisionOption::Scanlines}) {
            EXPECT_FALSE(ParseNightVisionOption(option, invalid, settings)) << invalid;
            EXPECT_EQ(settings.liftPct, defaults.liftPct);
            EXPECT_EQ(settings.bloomPct, defaults.bloomPct);
            EXPECT_EQ(settings.grainPct, defaults.grainPct);
            EXPECT_EQ(settings.vignettePct, defaults.vignettePct);
            EXPECT_EQ(settings.scanlinesPct, defaults.scanlinesPct);
        }
    }
    // The phosphor channels are float-typed and have their own strict parser.
    for (const char* invalid : {"-0.1", "1.5", "nan", "0.5junk", "", "99999999999999999999"}) {
        for (const auto channel : {NightVisionTintChannel::Red, NightVisionTintChannel::Green,
                 NightVisionTintChannel::Blue}) {
            EXPECT_FALSE(ParseNightVisionTint(channel, invalid, settings)) << invalid;
        }
        EXPECT_FLOAT_EQ(settings.red, defaults.red);
        EXPECT_FLOAT_EQ(settings.green, defaults.green);
        EXPECT_FLOAT_EQ(settings.blue, defaults.blue);
    }
    EXPECT_TRUE(ParseNightVisionTint(NightVisionTintChannel::Red, "0.1234567", settings));
    EXPECT_FLOAT_EQ(settings.red, 0.1234567f);
    EXPECT_FALSE(ParseNightVisionTint(static_cast<NightVisionTintChannel>(99), "0.5", settings));
    // Gain has its own floor and ceiling because it is the only multiplier.
    EXPECT_FALSE(ParseNightVisionOption(NightVisionOption::Gain, "99", settings));
    EXPECT_FALSE(ParseNightVisionOption(NightVisionOption::Gain, "801", settings));
    EXPECT_EQ(settings.gainPct, defaults.gainPct);
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Gain, "100", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Gain, "800", settings));
    EXPECT_EQ(settings.gainPct, 800);
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Lift, "0", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Scanlines, "100", settings));
    EXPECT_FALSE(ParseNightVisionOption(NightVisionOption::Lift, "101", settings));
    EXPECT_EQ(settings.liftPct, 0);
    EXPECT_EQ(settings.scanlinesPct, 100);
    EXPECT_FALSE(ParseNightVisionOption(NightVisionOption::Bloom, nullptr, settings));
    EXPECT_FALSE(ParseNightVisionOption(static_cast<NightVisionOption>(99), "10", settings));
}

TEST(NightVision, EveryOptionWritesItsOwnField) {
    NightVisionSettings settings;
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Gain, "250", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Lift, "40", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Bloom, "55", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Grain, "15", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Vignette, "65", settings));
    EXPECT_TRUE(ParseNightVisionOption(NightVisionOption::Scanlines, "25", settings));
    EXPECT_TRUE(ParseNightVisionTint(NightVisionTintChannel::Red, "0.9", settings));
    EXPECT_TRUE(ParseNightVisionTint(NightVisionTintChannel::Green, "0.55", settings));
    EXPECT_TRUE(ParseNightVisionTint(NightVisionTintChannel::Blue, "0.05", settings));
    EXPECT_EQ(settings.gainPct, 250);
    EXPECT_EQ(settings.liftPct, 40);
    EXPECT_EQ(settings.bloomPct, 55);
    EXPECT_EQ(settings.grainPct, 15);
    EXPECT_EQ(settings.vignettePct, 65);
    EXPECT_EQ(settings.scanlinesPct, 25);
    EXPECT_FLOAT_EQ(settings.red, 0.9f);
    EXPECT_FLOAT_EQ(settings.green, 0.55f);
    EXPECT_FLOAT_EQ(settings.blue, 0.05f);
}

TEST(NightVision, PhosphorTintDrivesTheWholeRamp) {
    NightVisionSettings settings;
    const auto stock = GradeNightVision({0.5f, 0.5f, 0.5f}, settings);
    EXPECT_GT(stock[1], stock[0]);
    EXPECT_GT(stock[1], stock[2]);

    // Amber goggles: red takes over from green, and the shadow floor follows
    // the same hue instead of staying green.
    settings.red = 1.0f;
    settings.green = 0.6f;
    settings.blue = 0.0f;
    const auto amber = GradeNightVision({0.5f, 0.5f, 0.5f}, settings);
    EXPECT_GT(amber[0], amber[1]);
    EXPECT_FLOAT_EQ(amber[2], 0.0f);
    const auto shadow = NightVisionShadowTint(settings);
    const auto phosphor = NightVisionPhosphorTint(settings);
    for (std::size_t i = 0; i < shadow.size(); ++i)
        EXPECT_FLOAT_EQ(shadow[i], phosphor[i] * kNightVisionShadowScale);

    // A white tube produces equal channels and is still bounded.
    settings.red = settings.green = settings.blue = 1.0f;
    const auto white = GradeNightVision({0.5f, 0.5f, 0.5f}, settings);
    EXPECT_FLOAT_EQ(white[0], white[1]);
    EXPECT_FLOAT_EQ(white[1], white[2]);
    for (const float channel : white) EXPECT_LE(channel, 1.0f);
}

TEST(NightVision, HugeAndNegativeLuminanceDoNotWrap) {
    NightVisionSettings settings;
    settings.gainPct = 800;
    EXPECT_FLOAT_EQ(NightVisionLevel(-1.0f, settings), 0.0f);
    EXPECT_LE(NightVisionLevel((std::numeric_limits<float>::max)(), settings), 1.0f);
    EXPECT_GE(NightVisionLevel((std::numeric_limits<float>::max)(), settings), 0.99f);
    const auto graded = GradeNightVision({-1.0f, -1.0f, -1.0f}, settings);
    EXPECT_EQ(graded, (std::array<float, 3>{0.0f, 0.0f, 0.0f}));
}
