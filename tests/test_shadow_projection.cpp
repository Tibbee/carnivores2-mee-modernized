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
