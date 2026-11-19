#include <gtest/gtest.h>
#include "Core/PlayerProne.h"

using RiseTarget = PlayerProne::RiseTarget;
static constexpr PlayerSettings stock;

TEST(PlayerProne, CrawlsOnlyBetweenTheLoweringAndRisingTransitions)
{
    PlayerProne stance;
    constexpr float clear = 300.0f;
    EXPECT_FALSE(stance.Active());
    EXPECT_FALSE(stance.CanCrawl());
    ASSERT_TRUE(stance.Toggle(PlayerProne::standingHeight, clear, RiseTarget::Stand));
    EXPECT_TRUE(stance.Active());
    EXPECT_FALSE(stance.CanCrawl());

    float height = stance.Advance(stock, 175, PlayerProne::standingHeight, clear);
    EXPECT_GT(height, stock.proneEyeHeight);
    EXPECT_LT(height, PlayerProne::standingHeight);
    height = stance.Advance(stock, 175, height, clear);
    EXPECT_FLOAT_EQ(height, stock.proneEyeHeight);
    EXPECT_TRUE(stance.Active());
    EXPECT_TRUE(stance.CanCrawl());

    ASSERT_TRUE(stance.Toggle(height, clear, RiseTarget::Crouch));
    EXPECT_FALSE(stance.CanCrawl());
    height = stance.Advance(stock, 1000, height, clear);
    EXPECT_GT(height, stock.proneEyeHeight);
    EXPECT_LT(height, PlayerProne::crouchHeight);
    EXPECT_TRUE(stance.Active());
    EXPECT_FALSE(stance.CanCrawl());
    height = stance.Advance(stock, 499, height, clear);
    EXPECT_TRUE(stance.Active());
    EXPECT_FALSE(stance.Toggle(height, clear, RiseTarget::Stand));
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1, height, clear), PlayerProne::crouchHeight);
    EXPECT_FALSE(stance.Active());
    EXPECT_FALSE(stance.CanCrawl());
    EXPECT_TRUE(stance.RisesToCrouch());
}

TEST(PlayerProne, RequiresCrouchClearanceThroughoutTheRise)
{
    PlayerProne stance;
    constexpr float crouchClearance = 180.0f;
    constexpr float lowCeiling = 100.0f;
    constexpr float crouchHeight = PlayerProne::crouchHeight;
    EXPECT_FALSE(stance.Toggle(crouchHeight, lowCeiling, RiseTarget::Stand));
    EXPECT_FALSE(stance.Active());

    ASSERT_TRUE(stance.Toggle(crouchHeight, crouchClearance, RiseTarget::Stand));
    float height = stance.Advance(stock, 350, crouchHeight, crouchClearance);
    EXPECT_FLOAT_EQ(height, stock.proneEyeHeight);
    EXPECT_FALSE(stance.Toggle(height, lowCeiling, RiseTarget::Crouch));
    EXPECT_TRUE(stance.Active());
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1500, height, lowCeiling), stock.proneEyeHeight);

    ASSERT_TRUE(stance.Toggle(height, crouchClearance, RiseTarget::Crouch));
    height = stance.Advance(stock, 750, height, crouchClearance);
    EXPECT_GT(height, stock.proneEyeHeight);
    height = stance.Advance(stock, 350, height, lowCeiling);
    EXPECT_FLOAT_EQ(height, stock.proneEyeHeight);
    EXPECT_TRUE(stance.Active());
    EXPECT_TRUE(stance.CanCrawl());

    ASSERT_TRUE(stance.Toggle(height, crouchClearance, RiseTarget::Crouch));
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1500, height, crouchClearance), crouchHeight);
    EXPECT_FALSE(stance.Active());
}

TEST(PlayerProne, CanReverseDescentFromTheCurrentHeight)
{
    PlayerProne stance;
    ASSERT_TRUE(stance.Toggle(220.0f, 300.0f, RiseTarget::Stand));
    const float height = stance.Advance(stock, 175, 220.0f, 300.0f);
    ASSERT_TRUE(stance.Toggle(height, 300.0f, RiseTarget::Crouch));
    EXPECT_FLOAT_EQ(stance.Advance(stock, 0, height, 300.0f), height);
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1500, height, 300.0f), PlayerProne::crouchHeight);
    EXPECT_FALSE(stance.Active());
}

TEST(PlayerProne, FullRiseTakesTheSameTimeAndRequiresStandingClearance)
{
    PlayerProne stance;
    constexpr float clear = 300.0f;
    constexpr float crouchClearance = 180.0f;
    ASSERT_TRUE(stance.Toggle(PlayerProne::standingHeight, clear, RiseTarget::Stand));
    float height = stance.Advance(stock, 350, PlayerProne::standingHeight, clear);
    EXPECT_FALSE(stance.Toggle(height, crouchClearance, RiseTarget::Stand));
    EXPECT_TRUE(stance.CanCrawl());

    ASSERT_TRUE(stance.Toggle(height, clear, RiseTarget::Stand));
    height = stance.Advance(stock, 750, height, clear);
    EXPECT_GT(height, PlayerProne::crouchHeight);
    height = stance.Advance(stock, 350, height, crouchClearance);
    EXPECT_FLOAT_EQ(height, stock.proneEyeHeight);
    EXPECT_TRUE(stance.CanCrawl());

    ASSERT_TRUE(stance.Toggle(height, clear, RiseTarget::Stand));
    height = stance.Advance(stock, 1499, height, clear);
    EXPECT_TRUE(stance.Active());
    EXPECT_FALSE(stance.CanCrawl());
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1, height, clear), PlayerProne::standingHeight);
    EXPECT_FALSE(stance.Active());
    EXPECT_FALSE(stance.RisesToCrouch());
}

TEST(PlayerProne, HoldingJumpThroughTheRiseRequiresAReleaseBeforeJumping)
{
    PlayerProne stance;
    constexpr float clear = 300.0f;
    ASSERT_TRUE(stance.Toggle(PlayerProne::standingHeight, clear, RiseTarget::Stand));
    const float height = stance.Advance(stock, 350, PlayerProne::standingHeight, clear);
    EXPECT_TRUE(stance.SuppressJump(true));
    ASSERT_TRUE(stance.Toggle(height, clear, RiseTarget::Stand));
    EXPECT_FLOAT_EQ(stance.Advance(stock, 1500, height, clear), PlayerProne::standingHeight);
    EXPECT_FALSE(stance.Active());
    EXPECT_TRUE(stance.SuppressJump(true));
    EXPECT_FALSE(stance.SuppressJump(false));
    EXPECT_FALSE(stance.SuppressJump(true));
}

TEST(PlayerProne, UsesConfiguredEyeHeightAndTransitionTimes)
{
    PlayerSettings settings;
    settings.proneEyeHeight = 65.0f;
    settings.proneLowerTimeMs = 0.0f;
    settings.proneRiseTimeMs = 500.0f;
    for (auto target : {RiseTarget::Crouch, RiseTarget::Stand}) {
        PlayerProne stance;
        constexpr float clear = 300.0f;
        ASSERT_TRUE(stance.Toggle(PlayerProne::standingHeight, clear, RiseTarget::Stand));
        float height = stance.Advance(settings, 8, PlayerProne::standingHeight, clear);
        EXPECT_FLOAT_EQ(height, 65.0f);
        ASSERT_TRUE(stance.CanCrawl());

        ASSERT_TRUE(stance.Toggle(height, clear, target));
        height = stance.Advance(settings, 499, height, clear);
        EXPECT_TRUE(stance.Active());
        EXPECT_FLOAT_EQ(stance.Advance(settings, 1, height, clear),
                        target == RiseTarget::Crouch ? PlayerProne::crouchHeight
                                                     : PlayerProne::standingHeight);
        EXPECT_FALSE(stance.Active());
    }
}
