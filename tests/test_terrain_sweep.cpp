#include <gtest/gtest.h>
#include "TerrainSweep.h"
#include "TerrainTileCull.h"
#include <array>

namespace {
constexpr int kSize = 512;
constexpr int kCenter = 256;
using Rows = std::array<terrain_sweep::RowSpan, kSize>;

// Independently enumerate the original RenderGround paired-row loop, not
// visitSpans, to guard the extraction as well as the footprint projection.
void checkReads(const terrain_sweep::Bounds& b, const Rows& rows) {
    const int yLo = (std::max)(0, static_cast<int>(std::ceil(b.ccy + b.residualY - b.radius)));
    const int yHi = (std::min)(b.mapSize - 1, static_cast<int>(std::floor(b.ccy + b.residualY + b.radius)));
    int y = yLo;
    auto check = [&](int left, int right, int width) {
        for (int x = left; x <= right; x += width) {
            // Includes the map-edge 1x1 fallbacks. Invalid map vertices are
            // never read by either collector.
            for (int j = 0; j <= width && y + j < b.mapSize; ++j) {
                for (int i = 0; i <= width && x + i < b.mapSize; ++i) {
                    const int gy = y + j - b.ccy + kCenter;
                    ASSERT_GE(gy, 0); ASSERT_LT(gy, kSize);
                    ASSERT_TRUE(rows[gy].contains(x + i - b.ccx))
                        << "vertex " << x + i - b.ccx << "," << y + j - b.ccy;
                }
            }
        }
    };
    for (; y + 1 <= yHi; y += 2) {
        float lo0, hi0, lo1, hi1;
        const bool ok0 = b.rowRange(y, lo0, hi0);
        const bool ok1 = b.rowRange(y + 1, lo1, hi1);
        if (!ok0 && !ok1) continue;
        float lo = ok0 ? lo0 : lo1, hi = ok0 ? hi0 : hi1;
        if (ok0 && ok1) { lo = (std::min)(lo, lo1); hi = (std::max)(hi, hi1); }
        check((std::max)(0, b.ccx + static_cast<int>(std::floor(lo))),
              (std::min)(b.mapSize - 1, b.ccx + static_cast<int>(std::ceil(hi))), 2);
    }
    if (y <= yHi) {
        float lo, hi;
        if (b.rowRange(y, lo, hi)) {
            check((std::max)(0, b.ccx + static_cast<int>(std::floor(lo))),
                  (std::min)(b.mapSize - 1, b.ccx + static_cast<int>(std::ceil(hi))), 1);
        }
    }
}
}

TEST(TerrainSweep, CoversPairedRowsAndCornersDuringCameraMotion) {
    // All requested radii, cardinal/near-parallel directions, steep pitch,
    // wide/narrow FOV, map edges, and both sides of the even-cell CCX snap.
    for (int r : {73, 196, 230}) {
        for (int origin : {0, 512, 1022}) {
            for (float residual : {-0.5f, 0.0f, 1.499f}) {
                for (float yaw : {0.0f, 0.7853982f, 1.5707963f, 2.3561945f, 3.1415927f, 4.7123890f}) {
                    for (float pitch : {-1.4f, -0.2f, 0.0f, 0.2f, 1.4f}) {
                        for (float fov : {0.5f, 1.0f, 2.0f}) {
                            terrain_sweep::Bounds b(origin, origin, 1024, r,
                                (origin + 0.5f + residual) * 256.0f,
                                (origin + 0.5f + residual) * 256.0f, 2048.0f, 32,
                                std::cos(yaw), std::sin(yaw), std::cos(pitch), std::sin(pitch), fov, 1800.0f);
                            Rows rows{};
                            terrain_sweep::includeReadFootprints(b, rows, kCenter);
                            checkReads(b, rows);
                        }
                    }
                }
            }
        }
    }
}

TEST(TerrainSweep, RejectedVertexRowStillNeedsCorners) {
    terrain_sweep::Bounds b(512, 512, 1024, 230,
        512.5f * 256.0f, 512.5f * 256.0f, 2048.0f, 32,
        -1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 320.0f);
    Rows rows{};
    terrain_sweep::includeReadFootprints(b, rows, kCenter);
    float lo, hi;
    ASSERT_FALSE(b.rowRange(743, lo, hi)); // outside the disk
    EXPECT_FALSE(rows[kCenter + 231].empty()); // corner of the last chunk
    // Old sweep's same-row disk term was empty here regardless of +2.5 X
    // slack. The read footprint must be propagated vertically instead.
}

TEST(TerrainSweep, MovingAcrossSnapCanReadPastOldSquare) {
    terrain_sweep::Bounds b(512, 512, 1024, 230,
        513.999f * 256.0f, 513.999f * 256.0f, 2048.0f, 32,
        0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 320.0f);
    Rows rows{};
    terrain_sweep::includeReadFootprints(b, rows, kCenter);
    bool pastOldSquare = false;
    for (const auto& row : rows) {
        if (!row.empty() && row.hi > 232) pastOldSquare = true;
    }
    EXPECT_TRUE(pastOldSquare);
    checkReads(b, rows);
}

TEST(TerrainTileCull, KeepsArea7HillsideWhenLookingUp) {
    // Height samples from AREA7.MAP tile (264, 84), in 00, 10, 01, 11
    // order. The tile has no object, so its post-load HMapO is zero.
    // Keep the fixture local so the test does not require installed assets.
    constexpr float toRad = 3.14159265358979323846f / 180.0f;
    constexpr float pitch = -35.0f * toRad;
    constexpr float yaw = 17.011f * toRad;
    constexpr float aspect = 16.0f / 9.0f;
    const float verticalK = FovScaleFromDegrees(49);
    const float fovk = verticalK / aspect;
    const float backR = (320.0f - 1024.0f * std::sin(pitch)) * (aspect / (4.0f / 3.0f));
    constexpr float range = 96.0f * 256.0f;
    const auto view = [=](float tileX, float height, float tileZ) {
        const float x = tileX * 256.0f - 60416.0f;
        const float y = height * ctHScale - 5852.0f;
        const float z = tileZ * 256.0f - 26368.0f;
        const float forward = z * std::cos(yaw) - x * std::sin(yaw);
        return Vector3d{x * std::cos(yaw) + z * std::sin(yaw),
                        y * std::cos(pitch) - forward * std::sin(pitch),
                        forward * std::cos(pitch) + y * std::sin(pitch)};
    };

    const auto oldSample = view(264.5f, 0.0f, 84.5f);
    ASSERT_LT(oldSample.z, 0.0f);
    ASSERT_GT(std::fabs(oldSample.x) * fovk, -oldSample.z + 2.0f * backR + 2048.0f);

    const auto center = view(264.5f, 196.5f, 84.5f);
    ASSERT_LT(center.z, 0.0f);
    ASSERT_NEAR(center.x * fovk / -center.z, 0.741f, 0.001f);
    ASSERT_LT(std::fabs(center.y) * verticalK, -center.z);
    EXPECT_EQ(terrain_tile::Classify(view(264, 185, 84), view(265, 208, 84),
                                    view(264, 185, 85), view(265, 208, 85),
                                    fovk, backR, range * range),
              terrain_tile::Cull::Visible);
}

TEST(TerrainTileCull, SideRejectionRequiresAllCornersOutsideTheSamePlane) {
    constexpr Vector3d left{-200, 0, -100};
    constexpr Vector3d right{200, 0, -100};
    constexpr Vector3d inside{0, 0, -100};

    const auto classify = [](const Vector3d& a, const Vector3d& b,
                             const Vector3d& c, const Vector3d& d) {
        return terrain_tile::Classify(a, b, c, d, 1.0f, 0.0f, 1000000.0f);
    };

    EXPECT_EQ(classify(right, right, inside, right), terrain_tile::Cull::Visible);
    EXPECT_EQ(classify(left, right, left, right), terrain_tile::Cull::Visible);
    EXPECT_EQ(classify(right, right, right, right), terrain_tile::Cull::Side);
    EXPECT_EQ(classify(left, left, left, left), terrain_tile::Cull::Side);
}

TEST(TerrainSweep, RowSpanUnionsEmptyAndDisjointRanges) {
    terrain_sweep::RowSpan span;
    span.include(4, 3);
    EXPECT_TRUE(span.empty());
    span.include(-4, -2);
    span.include(1, 9);
    EXPECT_EQ(span.lo, -4);
    EXPECT_EQ(span.hi, 9);
}
