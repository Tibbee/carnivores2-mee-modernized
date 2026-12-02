#include <gtest/gtest.h>

#include "Core/ShadowProjection.h"

namespace {
using namespace shadow_projection;

float Area(const Polygon& p)
{
    float twiceArea = 0.0f;
    for (int i = 1; i + 1 < p.count; ++i) {
        twiceArea += TwiceArea(p.points[0], p.points[i], p.points[i + 1]);
    }
    return std::abs(twiceArea) * 0.5f;
}

TEST(ShadowProjection, CrossingCellAndDiagonalPreservesFootprintInEitherWinding)
{
    Triangle face = {{{188.0f, 36.0f}, {536.0f, 279.0f}, {235.0f, 305.0f}}};
    for (bool reverse : {false, true}) {
        for (int winding = 0; winding < 2; ++winding) {
            float area = 0.0f;
            for (int z = 0; z != 2; ++z) {
                for (int x = 0; x != 3; ++x) {
                    const auto cell = ClipToCell(face, {x * kCellSize, z * kCellSize});
                    for (bool first : {false, true}) {
                        const auto half = ClipToReceiver(cell, reverse, first);
                        area += Area(half);
                        for (int i = 0; i < half.count; ++i) {
                            const Point p = half.points[i];
                            EXPECT_GE(p.x, 0.0f);
                            EXPECT_GE(p.z, 0.0f);
                            EXPECT_LE(p.x, 1.0f);
                            EXPECT_LE(p.z, 1.0f);
                            const float side = reverse ? 1.0f - p.x - p.z : p.x - p.z;
                            EXPECT_GE(first ? side : -side, -1.0e-6f);
                        }
                    }
                }
            }
            const float expected = std::abs(TwiceArea(face[0], face[1], face[2])) /
                (2.0f * kCellSize * kCellSize);
            EXPECT_NEAR(area, expected, 1.0e-6f);
            std::swap(face[0], face[1]);
        }
    }
}

TEST(ShadowProjection, SelectiveCellClippingMatchesAllFourEdges)
{
    const Triangle faces[] = {
        {{{0, 20}, {32, 0}, {256, 30}}},
        {{{12, 5}, {48, 128}, {100, 280}}},
        {{{-200, -12}, {-1, 200}, {0, 48}}},
        {{{100, -300}, {320, 125}, {20, 420}}},
    };
    for (const auto& face : faces) {
        for (float x : {-256.0f, 0.0f, 256.0f}) {
            Polygon local;
            local.count = 3;
            for (int i = 0; i < 3; ++i) {
                local.points[i] = {(face[i].x - x) / kCellSize, face[i].z / kCellSize};
            }
            const auto reference = Clip(Clip(Clip(Clip(local, 1, 0, 0), -1, 0, 1), 0, 1, 0), 0, -1, 1);
            const auto clipped = ClipToCell(face, {x, 0});
            ASSERT_EQ(clipped.count, reference.count);
            for (int i = 0; i < clipped.count; ++i) {
                EXPECT_FLOAT_EQ(clipped.points[i].x, reference.points[i].x);
                EXPECT_FLOAT_EQ(clipped.points[i].z, reference.points[i].z);
            }
        }
    }
}

TEST(ShadowProjection, ReceiverClassificationKeepsDiagonalCornersInTheOccupiedHalf)
{
    const auto bottom = ClipToCell({{{0, 0}, {256, 0}, {128, 128}}}, {0, 0});
    const auto top = ClipToCell({{{256, 256}, {0, 256}, {128, 128}}}, {0, 0});
    const auto crossing = ClipToCell({{{0, 0}, {256, 0}, {64, 256}}}, {0, 0});
    for (bool reverse : {false, true}) {
        EXPECT_EQ(ReceiverHalves(bottom, reverse), kFirstHalf);
        EXPECT_EQ(ReceiverHalves(top, reverse), kSecondHalf);
        EXPECT_EQ(ReceiverHalves(crossing, reverse), kBothHalves);
    }
}

TEST(ShadowProjection, FollowsBothTerrainPlanesInsteadOfBridgingOverATerrace)
{
    // A saddle has a raised or lowered diagonal depending on the map flag.
    const Heights saddle{0.0f, 128.0f, 128.0f, 0.0f};
    for (bool first : {false, true}) {
        EXPECT_FLOAT_EQ(ReceiverHeight({0.5f, 0.5f}, saddle, false, first), 0.0f);
        EXPECT_FLOAT_EQ(ReceiverHeight({0.5f, 0.5f}, saddle, true, first), 128.0f);
    }
    EXPECT_FLOAT_EQ(ReceiverHeight({0.75f, 0.5f}, saddle, false, true), 32.0f);
    EXPECT_FLOAT_EQ(ReceiverHeight({0.75f, 0.5f}, saddle, true, false), 96.0f);
}

TEST(ShadowProjection, AdjacentCellsAgreeOnTheirSharedSlope)
{
    const Heights left{5.0f, 30.0f, 8.0f, 70.0f};
    const Heights right{30.0f, 80.0f, 70.0f, 98.0f};
    for (bool reverse : {false, true}) {
        for (float z : {0.0f, 0.25f, 0.75f, 1.0f}) {
            EXPECT_FLOAT_EQ(ReceiverHeight({1.0f, z}, left, reverse, !reverse),
                            ReceiverHeight({0.0f, z}, right, reverse, reverse));
        }
    }
}

} // namespace
