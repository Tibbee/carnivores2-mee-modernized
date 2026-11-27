#include <gtest/gtest.h>
#include "Core/Constants.h"
#include "Core/MathTypes.h"
#include "Core/RendererPerfHelpers.h"
#include "Core/RenderTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace {
float ReferenceGetLandLt2(const EPoint (&vmap)[kViewGridSize][kViewGridSize],
                          int ccx, int ccy, float x, float y)
{
    const int cx = (static_cast<int>(x) / 512) * 2 - ccx;
    const int cy = (static_cast<int>(y) / 512) * 2 - ccy;
    const int dx = static_cast<int>(x) % 512;
    const int dy = static_cast<int>(y) % 512;

    const int h1 = vmap[cy + kViewGridCenter][cx + kViewGridCenter].Light;
    const int h2 = vmap[cy + kViewGridCenter][cx + 2 + kViewGridCenter].Light;
    const int h3 = vmap[cy + 2 + kViewGridCenter][cx + 2 + kViewGridCenter].Light;
    const int h4 = vmap[cy + 2 + kViewGridCenter][cx + kViewGridCenter].Light;

    const float h = static_cast<float>((h1 * (512 - dx) + h2 * dx)) * (512 - dy) +
                    (h4 * (512 - dx) + h3 * dx) * dy;
    return h / 512.0f / 512.0f;
}
} // namespace

TEST(RendererPerfMath, GlobalGroundLightMatchesGetLandLt2AcrossOrientations) {
    static EPoint vmap[kViewGridSize][kViewGridSize]{};
    for (int y = 0; y < kViewGridSize; y += 2) {
        for (int x = 0; x < kViewGridSize; x += 2) {
            vmap[y][x].Light = (x * 7 + y * 13 + ((x ^ y) & 31)) & 255;
        }
    }

    std::array<uint8_t, 256 * 256> packed{};
    for (int row = 0; row < 256; ++row) {
        for (int col = 0; col < 256; ++col) {
            packed[row * 256 + col] =
                static_cast<uint8_t>(std::clamp(vmap[row * 2][col * 2].Light, 0, 255));
        }
    }

    for (int halfCCX : {40, 128, 200}) {
        for (int halfCCY : {40, 128, 220}) {
            const int ccx = halfCCX * 2;
            const int ccy = halfCCY * 2;
            const int originX = (halfCCX - 128) * 512;
            const int originZ = (halfCCY - 128) * 512;

            const float centerX = static_cast<float>(halfCCX * 512 + 128);
            const float centerZ = static_cast<float>(halfCCY * 512 + 384);
            const float offsetX = centerX - static_cast<float>(originX);
            const float offsetZ = centerZ - static_cast<float>(originZ);

            for (int orientation = 0; orientation < 4; ++orientation) {
                for (float lx : {-900.0f, -512.0f, -123.0f, 0.0f, 255.0f, 1100.0f}) {
                    for (float lz : {-850.0f, -256.0f, 17.0f, 512.0f, 999.0f}) {
                        const float gpuLight = SampleGlobalGroundLightGrid(
                            packed.data(), offsetX, offsetZ, lx, lz, orientation);

                        const float caFi = std::cos(static_cast<float>(orientation) * (pi / 2.0f));
                        const float saFi = std::sin(static_cast<float>(orientation) * (pi / 2.0f));
                        const float wx = lx * caFi + lz * saFi + centerX;
                        const float wz = lz * caFi - lx * saFi + centerZ;
                        const float cpuLight = std::clamp(
                            ReferenceGetLandLt2(vmap, ccx, ccy, wx, wz) / 255.0f, 0.0f, 1.0f);

                        EXPECT_NEAR(gpuLight, cpuLight, 1e-4f)
                            << "orientation=" << orientation << " lx=" << lx << " lz=" << lz;
                    }
                }
            }
        }
    }
}

TEST(RendererPerfMath, TerrainQuadUVMatchesTriangleUV) {
    const auto sameUV = [](const Vector2df& lhs, const Vector2df& rhs) {
        return lhs.x == rhs.x && lhs.y == rhs.y;
    };

    for (bool reverse : {false, true}) {
        for (int direction = 0; direction < 4; ++direction) {
            const auto& quad = TerrainUV::GetQuad(reverse, direction);
            const auto& first = TerrainUV::Get(reverse, false, direction);
            const auto& second = TerrainUV::Get(reverse, true, direction);

            // The quad is drawn with static indices {0,1,2, 0,2,3}.
            if (reverse) {
                // Reverse quads start at the first triangle's third corner,
                // so its winding is the same cyclic sequence rotated by one.
                EXPECT_TRUE(sameUV(quad[0], first[2]));
                EXPECT_TRUE(sameUV(quad[1], first[0]));
                EXPECT_TRUE(sameUV(quad[2], first[1]));
            } else {
                EXPECT_TRUE(sameUV(quad[0], first[0]));
                EXPECT_TRUE(sameUV(quad[1], first[1]));
                EXPECT_TRUE(sameUV(quad[2], first[2]));
            }
            EXPECT_TRUE(sameUV(quad[0], second[0]));
            EXPECT_TRUE(sameUV(quad[2], second[1]));
            EXPECT_TRUE(sameUV(quad[3], second[2]));
        }
    }
}

TEST(RendererPerfMath, CloudShadowLUTMatchesLegacyBilinearExpression) {
    unsigned char skyMap[128 * 128]{};
    for (int i = 0; i < 128 * 128; ++i) {
        skyMap[i] = static_cast<unsigned char>((i * 29 + (i >> 4) * 17) & 255);
    }

    for (int realTime : {0, 123, 511, 65536, 987654}) {
        const int skyDTime = realTime >> 1;
        const int kx = skyDTime & 255;
        const int ky = skyDTime & 255;
        const int skyDt = skyDTime >> 8;

        unsigned char lut[128][128]{};
        BuildCloudShadowDeltaLUT(skyMap, skyDt, kx, ky, lut);

        for (int yy = 0; yy < 256; yy += 13) {
            for (int xx = 0; xx < 256; xx += 17) {
                const int shmx = (xx + skyDt) & 127;
                const int shmy = (yy + skyDt) & 127;
                const int db1 = skyMap[shmy * 128 + shmx];
                const int db2 = skyMap[shmy * 128 + ((shmx + 1) & 127)];
                const int db3 = skyMap[((shmy + 1) & 127) * 128 + shmx];
                const int db4 = skyMap[((shmy + 1) & 127) * 128 + ((shmx + 1) & 127)];
                int expected = (db1 * (256 - kx) + db2 * kx) * (256 - ky) +
                               (db3 * (256 - kx) + db4 * kx) * ky;
                expected >>= 17;
                expected -= 40;
                if (expected < 0) expected = 0;
                if (expected > 48) expected = 48;

                EXPECT_EQ(static_cast<int>(lut[yy & 127][xx & 127]), expected);
            }
        }
    }
}

TEST(RendererPerfMath, OrientationYawCosSinMatchesTrigonometricFormula) {
    for (float alpha : {0.0f, 0.37f, 1.5707963f, 2.8f, 4.9f, -1.2f}) {
        const float camCos = std::cos(alpha);
        const float camSin = std::sin(alpha);
        for (int fi = 0; fi < 4; ++fi) {
            float c = 0.0f, s = 0.0f;
            OrientationYawCosSin(camCos, camSin, fi, c, s);
            const float angle = alpha + static_cast<float>(fi) * 2.0f * pi / 4.0f;
            EXPECT_NEAR(c, std::cos(angle), 1e-6f);
            EXPECT_NEAR(s, std::sin(angle), 1e-6f);
        }
    }
}

TEST(RendererPerfMath, SunOcclusionQuadAndSampleResolution) {
    constexpr int w = 2560;
    constexpr int h = 1440;
    constexpr int offsets[9][2] = {
        {0, 0}, {10, 0}, {-10, 0}, {0, 10}, {0, -10},
        {8, 8}, {8, -8}, {-8, 8}, {-8, -8}
    };

    for (const auto& off : offsets) {
        const int px = 1280 + off[0];
        const int py = 720 + off[1];
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        BuildSunOcclusionQuadNDC(px, py, w, h, x0, y0, x1, y1);
        EXPECT_LT(x0, x1);
        EXPECT_LT(y0, y1);
        const float cx = ((x0 + x1) * 0.5f + 1.0f) * 0.5f * static_cast<float>(w);
        const float cy = ((y0 + y1) * 0.5f + 1.0f) * 0.5f * static_cast<float>(h);
        EXPECT_NEAR(cx, static_cast<float>(px) + 0.5f, 1e-3f);
        EXPECT_NEAR(cy, static_cast<float>(py) + 0.5f, 1e-3f);
    }

    float cx0 = 0.0f, cy0 = 0.0f, cx1 = 0.0f, cy1 = 0.0f;
    BuildSunOcclusionQuadNDC(-50, 5000, w, h, cx0, cy0, cx1, cy1);
    EXPECT_GE(cx0, -1.0f);
    EXPECT_LE(cy1, 1.0f);

    EXPECT_FLOAT_EQ(ResolveSunOcclusionSamples(0, 9, 1), 0.0f);
    EXPECT_NEAR(ResolveSunOcclusionSamples(5, 9, 1), 5.0f / 9.0f, 1e-5f);
    EXPECT_NEAR(ResolveSunOcclusionSamples(18, 9, 4), 0.5f, 1e-5f);
    EXPECT_FLOAT_EQ(ResolveSunOcclusionSamples(999, 9, 4), 1.0f);
}

TEST(RendererPerfMath, GpuPocketFogMatchesLegacyCases) {
    constexpr float hScale = 64.0f;
    std::array<GpuFogEntityPacked, 256> table{};
    const float yBegin = 20.0f;
    const float baseTransp = 800.0f;
    const float breathe1 = ComputePocketFogBreatheFactor(1, 1200);
    table[1] = {yBegin * hScale, baseTransp / breathe1, 200.0f, 0.0f, 0.4f, 0.5f, 0.6f, 0.0f};
    const float breathe2 = ComputePocketFogBreatheFactor(2, 1200);
    table[2] = {30.0f * hScale, 1000.0f / breathe2, 180.0f, 0.0f, 0.2f, 0.3f, 0.4f, 0.0f};

    int resolved = -1;
    // Clear cell outside any camera pocket -> 0.
    EXPECT_FLOAT_EQ(EvaluateGpuPocketFogAmount(1000.0f, 500.0f, 1000.0f,
                                               0.0f, 1500.0f, 0.0f,
                                               hScale, true, 0, false, 0, 20, table.data(), resolved),
                    0.0f);
    EXPECT_EQ(resolved, 0);

    // Clear cell while camera is in pocket 1 (vinfog=false clamps positive fla to 0).
    const float inCamPocketClear = EvaluateGpuPocketFogAmount(
        2000.0f, 500.0f, 0.0f,
        0.0f, 500.0f, 0.0f,
        hScale, true, 0, true, 1, 20, table.data(), resolved);
    EXPECT_EQ(resolved, 1);
    EXPECT_GT(inCamPocketClear, 0.0f);
    EXPECT_LE(inCamPocketClear, 200.0f / 255.0f + 1e-5f);

    // Camera above pocket 1 looking down into pocket 1 with terrain-follow undulation.
    const float aboveAmt = EvaluateGpuPocketFogAmount(
        1500.0f, 400.0f, 0.0f,
        0.0f, 3000.0f, 0.0f,
        hScale, true, 1, false, 0, 30, table.data(), resolved);
    EXPECT_EQ(resolved, 1);
    EXPECT_GT(aboveAmt, 0.0f);
    EXPECT_LE(aboveAmt, 200.0f / 255.0f + 1e-5f);

    // Camera inside own pocket 1: envelope boost stays bounded by FLimit.
    const float insideOwn = EvaluateGpuPocketFogAmount(
        1200.0f, 400.0f, 0.0f,
        0.0f, 400.0f, 0.0f,
        hScale, true, 1, true, 1, 20, table.data(), resolved);
    EXPECT_EQ(resolved, 1);
    EXPECT_GT(insideOwn, inCamPocketClear);

    // Camera inside pocket 1 looking at foreign pocket 2 while camera sits above pocket 2:
    // foreign pocket ignores camera's positive depth term.
    const float foreignPocket = EvaluateGpuPocketFogAmount(
        1200.0f, 800.0f, 0.0f,
        0.0f, 1500.0f, 0.0f,
        hScale, true, 2, true, 1, 30, table.data(), resolved);
    EXPECT_EQ(resolved, 2);
    EXPECT_GT(foreignPocket, 0.0f);
}

TEST(RendererPerfMath, HighFogIndicesUseTheAuthoredFlatVolume) {
    constexpr float scale = 64.0f;
    std::array<GpuFogEntityPacked, 256> table{};
    table[128] = table[255] = {20.0f * scale, 1000.0f, 200.0f};
    for (int index : {128, 255}) {
        for (uint8_t terrain : {uint8_t{0}, uint8_t{255}}) {
            int resolved = -1;
            // Camera is 10 units above the floor; vertex is 10 below.
            // The ray spends half its length in the fog, with no boost.
            const float halfDistance = 0.5f * std::hypot(1000.0f, 20.0f * scale);
            const float expected = 10.0f * (halfDistance + 500.0f) / 1000.0f / 255.0f;
            EXPECT_NEAR(EvaluateGpuPocketFogAmount(1000.0f, 10.0f * scale, 0.0f,
                0.0f, 30.0f * scale, 0.0f, scale, true, index, false, 0,
                terrain, table.data(), resolved), expected, 1e-6f);
            EXPECT_EQ(resolved, index);
            EXPECT_FLOAT_EQ(ComputePocketFogBreatheFactor(index, 1200), 1.0f);
        }
    }
}

TEST(RendererPerfMath, TerrainVertexLightMatchesLegacyCloudFormula) {
    for (int lmap = 0; lmap <= 255; lmap += 17) {
        for (int db = 0; db <= 48; db += 12) {
            const int expectedOff = (std::max)(64, lmap);
            const int expectedOn = (std::max)(64, lmap - db);
            EXPECT_EQ(ComputeTerrainVertexLight(static_cast<uint8_t>(lmap), static_cast<uint8_t>(db), false),
                      expectedOff);
            EXPECT_EQ(ComputeTerrainVertexLight(static_cast<uint8_t>(lmap), static_cast<uint8_t>(db), true),
                      expectedOn);
        }
    }
}

TEST(RendererPerfMath, ViewOptToCtViewRSupportsGLCapWhilePreservingLegacyDefault) {
    EXPECT_EQ(kViewDistanceMax, 230);
    EXPECT_EQ(ViewOptToCtViewR(255), kViewDistanceMax);
    EXPECT_EQ(ViewOptToCtViewR(255, kViewDistanceMaxGL), kViewDistanceMaxGL);
    EXPECT_EQ(ViewOptToCtViewR(0, kViewDistanceMaxGL), 42);
    EXPECT_EQ(ViewOptToCtViewR(127, kViewDistanceMaxGL), 72);
}
