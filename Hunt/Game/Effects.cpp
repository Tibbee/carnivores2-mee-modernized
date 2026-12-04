// ==========================================================================
// Effects.cpp
// ==========================================================================

#include "Hunt.h"
#include "Core/WaterWaveFade.h"
#include "Core/WaterWaveCache.h"
#include "Core/TerrainSweep.h"
#include "Core/RendererPerfHelpers.h"
#ifdef _gl
#include "Renderer/GLRenderer.h"
#endif
#include <array>
#include <cmath>

void PreCashGroundModel()
{
  SKYDTime = RealTime>>1;
  int x,y;

  int kx = SKYDTime & 255;
  int ky = SKYDTime & 255;
  int SKYDT = SKYDTime>>8;

  int VideoCX16 = VideoCX * 16;
  int VideoCY16 = VideoCY * 16;
  float CameraW16 = CameraW * 16;
  float CameraH16 = CameraH * 16;

  BOOL FogFound = false;
  NeedWater = false;
#ifdef GL_PERF_HOOKS
  PrecachePointsSwept = 0;
  PrecacheWaterCells = 0;
  terrain_sweep::refreshedRows.fill({});
#endif

  static water_wave::Cache waves;
  waves.update(RealTime, RandomMap, {WWave1Amp, WWave2Amp, WWave3Amp, WWaveSpeed});

  if (Clouds) {
    BuildCloudShadowDeltaLUT(SkyMap, SKYDT, kx, ky, CloudDeltaLUT);
  }

#if defined(_gl)
  if (g_GLRenderer && g_GLRenderer->IsGpuTerrainActive() &&
      g_GLRenderer->PrepareGpuTerrainFrame(&waves)) {
    return;
  }
#endif

  // All CPU grid consumers must see the same bounded radius.
  if (ctViewR > kViewDistanceMax) {
    ctViewR = kViewDistanceMax;
    ReconcileViewDistance();
  }
  MapMinY = 10241024;
  Vector3d rv;

  // Cache the camera basis used by RotateVector for the entire ground precache
  // sweep. The globals are fixed for this call; keeping them local removes
  // thousands of function calls/global loads from the terrain+water grid pass.
  const float localCa = ca;
  const float localSa = sa;
  const float localCb = cb;
  const float localSb = sb;
  auto rotateCached = [localCa, localSa, localCb, localSb](const Vector3d& in) {
    Vector3d out;
    const float vx = in.x * localCa + in.z * localSa;
    const float vz = in.z * localCa - in.x * localSa;
    out.x = vx;
    out.y = in.y * localCb - vz * localSb;
    out.z = vz * localCb + in.y * localSb;
    return out;
  };

  // The square sweep revisits every X column for every Y row. Cache the
  // wrapped map coordinate, camera-relative position and yaw products once
  // per axis; terrain points can then combine them without repeating the
  // same conversions and multiplies ~200K times. Animated water still uses
  // rotateCached() after applying its per-point wave offsets.
  std::array<int, kViewGridSize> mapX{};
  std::array<int, kViewGridSize> mapY{};
  std::array<float, kViewGridSize> worldX{};
  std::array<float, kViewGridSize> worldZ{};
  std::array<float, kViewGridSize> xCa{};
  std::array<float, kViewGridSize> xSa{};
  std::array<float, kViewGridSize> zCa{};
  std::array<float, kViewGridSize> zSa{};
#if defined(_gl)
  // Ceil(center span) plus the last 2x2 chunk can read positive offsets
  // ctViewR+3/+4 after an even-cell camera snap. Refresh those .v values
  // too; the old attribute-write square remains ctViewR+3 below.
  static_assert(kViewDistanceMax + 5 <= kViewGridCenter);
  const int gridRadius = ctViewR + 5;
#else
  const int gridRadius = ctViewR + 3;
#endif
  for (int offset = -gridRadius; offset < gridRadius; ++offset) {
    const int grid = kViewGridCenter + offset;
    mapX[grid] = (CCX + offset) & 1023;
    mapY[grid] = (CCY + offset) & 1023;
    worldX[grid] = static_cast<float>(mapX[grid] * 256) - CameraX;
    worldZ[grid] = static_cast<float>(mapY[grid] * 256) - CameraZ;
    xCa[grid] = worldX[grid] * localCa;
    xSa[grid] = worldX[grid] * localSa;
    zCa[grid] = worldZ[grid] * localCa;
    zSa[grid] = worldZ[grid] * localSa;
  }

  const bool underwater = IsUnderwater();
  const float invUnderwaterWaterScale = 160.0f / (220.0f * static_cast<float>(ctViewR));
  const float underwaterWaterFog = underwater
      ? static_cast<float>(static_cast<int>((1.0f - std::exp(-CameraWaterDepthFactor * 3.5f)) * 200.0f))
      : 0.0f;

#if defined(_gl)
  // GL sweeps the union of the actual terrain/water read footprints and
  // the +1600 attribute-write cone. Do NOT approximate the footprint with
  // each vertex row's own rowRange plus horizontal slack: the walk unions
  // two tile rows and reads three vertex rows, even when a vertex row's own
  // disk/frustum intersection is empty. That left stale .v corners during
  // camera motion. Include the whole rounded chunk footprint on every row.
  const terrain_sweep::Bounds walkBounds(CCX, CCY, ctMapSize, ctViewR,
      CameraX, CameraZ, CameraY, ctHScale, ca, sa, cb, sb, FOVK, BackViewR);
  std::array<terrain_sweep::RowSpan, kViewGridSize> readSpans{};
  terrain_sweep::includeReadFootprints(walkBounds, readSpans, kViewGridCenter);

  // Keep attribute writes/NeedWater/FOGON discovery outside the walk too.
  // These bounds preserve the legacy gated writes; .v reads are covered
  // independently above, including the sweep's rounding slack.
  const float fovk = FOVK;
  const float wyMin2 = 0.0f - CameraY;
  const float wyMax2 = 255.0f * static_cast<float>(ctHScale) - CameraY;
  const float wyEff2 = (sb > 0.0f) ? wyMin2 : (sb < 0.0f ? wyMax2 : 0.0f);
  const float coneCr = (1600.0f - wyEff2 * sb) / 256.0f;
  const float coneCl = -coneCr;
  const float coneAr = ca * fovk - sa * cb;
  const float coneBr = sa * fovk + ca * cb;
  const float coneAl = ca * fovk + sa * cb;
  const float coneBl = sa * fovk - ca * cb;
  const float coneRightSlack = std::fabs(coneAr) + std::fabs(coneBr);
  const float coneLeftSlack = std::fabs(coneAl) + std::fabs(coneBl);
  const float residualX = CameraX / 256.0f - (static_cast<float>(CCX) + 0.5f);
  const float residualY = CameraZ / 256.0f - (static_cast<float>(CCY) + 0.5f);
  const int squareLo = -(ctViewR + 3);
  const int squareHi = (ctViewR + 3) - 1;
  auto reducedRowXRange = [&](int yOff, int& loOut, int& hiOut) {
    const float dy = static_cast<float>(yOff) - residualY;
    const auto& reads = readSpans[kViewGridCenter + yOff];
    float lo = reads.empty() ? 1.0e30f : static_cast<float>(reads.lo);
    float hi = reads.empty() ? -1.0e30f : static_cast<float>(reads.hi);
    const float expandedCr = coneCr + coneRightSlack;
    const float rhsR = expandedCr - coneBr * dy;
    float coneLo = -1.0e30f;
    float coneHi = 1.0e30f;
    bool coneOk = true;
    if (coneAr > 1e-12f)       coneHi = (std::min)(coneHi, rhsR / coneAr + residualX);
    else if (coneAr < -1e-12f) coneLo = (std::max)(coneLo, rhsR / coneAr + residualX);
    else if (coneBr * dy > expandedCr) coneOk = false;
    const float expandedCl = coneCl - coneLeftSlack;
    const float rhsL = expandedCl - coneBl * dy;
    if (coneOk) {
      if (coneAl > 1e-12f)       coneLo = (std::max)(coneLo, rhsL / coneAl + residualX);
      else if (coneAl < -1e-12f) coneHi = (std::min)(coneHi, rhsL / coneAl + residualX);
      else if (coneBl * dy < expandedCl) coneOk = false;
    }
    if (coneOk && yOff >= squareLo && yOff <= squareHi) {
      coneLo = (std::max)(static_cast<float>(squareLo), coneLo);
      coneHi = (std::min)(static_cast<float>(squareHi), coneHi);
      if (coneLo <= coneHi) {
        lo = (std::min)(lo, coneLo);
        hi = (std::max)(hi, coneHi);
      }
    }
    if (lo > hi) {
      loOut = 1;
      hiOut = 0;
      return;
    }
    loOut = (std::max)(-gridRadius, static_cast<int>(std::floor(lo)));
    hiOut = (std::min)(gridRadius - 1, static_cast<int>(std::ceil(hi)));
  };
#endif

  for (y=-gridRadius; y<gridRadius; y++)
  {
#if defined(_gl)
    int sweepXLo, sweepXHi;
    reducedRowXRange(y, sweepXLo, sweepXHi);
    if (sweepXLo > sweepXHi) continue;
#ifdef GL_PERF_HOOKS
    terrain_sweep::refreshedRows[kViewGridCenter + y] = {sweepXLo, sweepXHi};
#endif
#else
    const int sweepXLo = -(ctViewR + 3);
    const int sweepXHi = (ctViewR + 3) - 1;
#endif
    // Row-constant map, light, fog and view-grid slices. Hoisted once per row
    // so the inner loop only advances an x offset.
    const int gridY = kViewGridCenter + y;
    const int yy = mapY[gridY];
    const unsigned char* hmapRow = HMap[yy];
    const unsigned char* lmapRow = LMap[yy];
    const unsigned short* fmapRow = FMap[yy];
    const unsigned char* wmapRow = WMap[yy];
    const unsigned char* fogRow = FogsMap[yy >> 1];
    const unsigned char* cloudRow = Clouds ? CloudDeltaLUT[yy & 127] : nullptr;
    EPoint* vmapRow = VMap[gridY];
    EPoint* vmap2Row = VMap2[gridY];
    const float rowWorldZ = worldZ[gridY];
    const float rowZCa = zCa[gridY];
    const float rowZSa = zSa[gridY];
    const bool rowInAttr = (y >= -(ctViewR + 3) && y < ctViewR + 3);
    const int absY = y < 0 ? -y : y;
    for (x=sweepXLo; x<=sweepXHi; x++)
    {
#ifdef GL_PERF_HOOKS
      ++PrecachePointsSwept;
#endif

      const int absX = x < 0 ? -x : x;
      const int r = absY > absX ? absY : absX;

      const int gridX = kViewGridCenter + x;
      const int xx = mapX[gridX];
      const bool inAttributeSquare = rowInAttr && x >= -(ctViewR + 3) && x < ctViewR + 3;

      v[0].x = worldX[gridX];
      v[0].z = rowWorldZ;
      v[0].y = static_cast<float>(hmapRow[xx]) * ctHScale - CameraY;

      const float terrainVx = xCa[gridX] + rowZSa;
      const float terrainVz = rowZCa - xSa[gridX];
      const int fogIndex = fogRow[xx >> 1];
      const unsigned short flags = fmapRow[xx];
      const bool waterCorner = (flags & fmWaterA) != 0;
      const int wi = wmapRow[xx];
      const float waterY = waterCorner ? WaterList[wi].wlevel * ctHScale - CameraY : v[0].y;
#if defined(_gl)
      const bool sampleAirFog = !underwater && FOGON && (fogIndex != 0 || CAMERAINFOG);
      const float surfaceFog = waterCorner && inAttributeSquare && sampleAirFog
          ? CalcFogLevel({v[0].x, waterY, v[0].z}, fogIndex)
          : 0.0f;
#endif

//========= water section ===========//

      //if (RunMode)
      if (waterCorner)
      {
        // Reuse the phase cache built above: per-cell constants refresh
        // when RandomMap changes, and time-dependent pairs refresh each
        // frame. No per-vertex trigonometry is needed here.
        float wdelta = waves.lighting[yy & 31][xx & 31];

        // Wave displacement. The legacy gate was a hard cutoff (r < ctViewR-4),
        // which stepped straight from full amplitude to zero and left a seam
        // where the last displaced ring met flat water. WaterWaveFade ramps the
        // amplitude to zero across OptWaterWaveFadeRings rings before that
        // boundary instead; at 0 rings it reproduces the legacy gate exactly.
        // Shared engine state: VMap2 feeds the OpenGL and software renderers
        // alike, so this affects both.
        const float waveFade = WaterWaveFade(r, ctViewR, OptWaterWaveFadeRings);

        if ( (fmapRow[xx] & fmWater) && waveFade > 0.0f)
        {
          // Multi-component wave displacement from cache, faded by distance.
          const water_wave::Surface& wc = waves.surface[yy & 31][xx & 31];
          rv.x = v[0].x + (wc.wx[0] + wc.wx[1] + wc.wx[2]) * waveFade;
          rv.y = waterY + (wc.wy[0] + wc.wy[1] + wc.wy[2]) * waveFade;
          rv.z = v[0].z + (wc.wz[0] + wc.wz[1] + wc.wz[2]) * waveFade;
          rv = rotateCached(rv);
        }
        else
        {
          rv.x = terrainVx;
          rv.y = waterY * localCb - terrainVz * localSb;
          rv.z = terrainVz * localCb + waterY * localSb;
        }
        vmap2Row[gridX].v = rv;

        // FOVK-scaled like the terrain VMap test below: without it wide FOV
        // (FOVK < 1) drops visible side water vertices, leaving stale
        // Light/ALPHA/Fog (or zero ALPHA, which skips the tile) and possibly
        // a false NeedWater=false for the whole frame.
        if (!inAttributeSquare || fabs(rv.x * FOVK) > -rv.z + 1524)
        {
#if !defined(_gl)
          vmap2Row[gridX].DFlags = 128;
#endif
        }
        else
        {
          NeedWater = true;
#ifdef GL_PERF_HOOKS
          ++PrecacheWaterCells;
#endif
          vmap2Row[gridX].Light = 168-static_cast<int>((wdelta*24));

          const float rvLen = std::sqrt(rv.x * rv.x + rv.y * rv.y + rv.z * rv.z);
          float Alpha;
          if (underwater)
          {
            Alpha = 160.0f - rvLen * invUnderwaterWaterScale;
            if (Alpha<10) Alpha=10;
          }
          else if (r < ctViewR+2)
          {
            Alpha = static_cast<float>(((WaterList[wi].wlevel - hmapRow[xx])*2+4))*WaterList[wi].transp;
            Alpha += rvLen * (1.0f / 256.0f);
            Alpha+=wdelta*2;
            if (Alpha<0) Alpha=0;
            float vay = 0.0f;
            if (v[0].y < 0.0f) {
              const float vLen = std::sqrt(v[0].x * v[0].x + v[0].y * v[0].y + v[0].z * v[0].z);
              if (vLen > 0.0f) {
                vay = -v[0].y / vLen;
              }
            }
            Alpha *= 6.f / (vay + 0.1f);
            if (Alpha>255) Alpha=255.f;
          }
          else Alpha = 255.f;

          vmap2Row[gridX].ALPHA=static_cast<int>(Alpha);

          // Water surface fog: apply depth-based fog when underwater
          // so the surface fades out at depth (matching terrain fog behavior).
#if defined(_gl)
          vmap2Row[gridX].Fog = underwater ? underwaterWaterFog : surfaceFog;
#else
          vmap2Row[gridX].Fog = underwaterWaterFog;
#endif

#if !defined(_gl)
          if (rv.z>-256.0) vmap2Row[gridX].DFlags=128;
          else
          {
#ifdef _soft
            vmap2Row[gridX].scrx = VideoCX - static_cast<int>((rv.x / rv.z * CameraW));
            vmap2Row[gridX].scry = VideoCY + static_cast<int>((rv.y / rv.z * CameraH));

            int DF = 0;
            if (vmap2Row[gridX].scrx < 0)     DF+=1;
            if (vmap2Row[gridX].scrx > WinEX) DF+=2;
            if (vmap2Row[gridX].scry < 0)     DF+=4;
            if (vmap2Row[gridX].scry > WinEY) DF+=8;
#else
            vmap2Row[gridX].scrx = VideoCX16 - static_cast<int>((rv.x / rv.z * CameraW16));
            vmap2Row[gridX].scry = VideoCY16 + static_cast<int>((rv.y / rv.z * CameraH16));

            int DF = 0;
            if (vmap2Row[gridX].scrx < 0)        DF+=1;
            if (vmap2Row[gridX].scrx > WinEX*16) DF+=2;
            if (vmap2Row[gridX].scry < 0)        DF+=4;
            if (vmap2Row[gridX].scry > WinEY*16) DF+=8;
#endif
            vmap2Row[gridX].DFlags = DF;

          }
#endif
        }
      }

#ifdef _soft
#else
#endif

      rv.x = terrainVx;
      rv.y = v[0].y * localCb - terrainVz * localSb;
      rv.z = terrainVz * localCb + v[0].y * localSb;

      if (!inAttributeSquare || fabs(rv.x * FOVK) > -rv.z + 1600)
      {
        vmapRow[gridX].v = rv;
#if !defined(_gl)
        vmapRow[gridX].DFlags = 128;
#endif
        continue;
      }

      if (HARD3D) {
#if defined(_gl)
        if (underwater) {
          vmapRow[gridX].Fog = CalcFogLevel(v[0], -1);
        } else if (sampleAirFog) {
          // Only the air column above the waterline contributes pocket fog
          // to the bed when it is seen through the translucent surface.
          const bool belowWaterline = (flags & fmWater) != 0 && v[0].y < waterY;
          vmapRow[gridX].Fog = belowWaterline ? surfaceFog : CalcFogLevel(v[0], fogIndex);
        } else {
          vmapRow[gridX].Fog = 0.0f;
        }
#else
        if (((fmapRow[xx] & fmWater) == 0) || underwater) {
          if (underwater) {
            vmapRow[gridX].Fog = CalcFogLevel(v[0], -1);
          } else if (FOGON) {
            vmapRow[gridX].Fog = (fogIndex != 0 || CAMERAINFOG)
                ? CalcFogLevel(v[0], fogIndex)
                : 0.0f;
          } else {
            vmapRow[gridX].Fog = 0.0f;
          }
        } else {
          vmapRow[gridX].Fog = 0.0f;
        }
#endif
      }

#if !defined(_gl)
      vmapRow[gridX].ALPHA = 255;
#endif

      v[0]=rv;

      if (!FogFound && v[0].z < 1024 && FOGENABLE)
        if (fogIndex) FogFound = true;

      vmapRow[gridX].v = v[0];

      int  DF = 0;
      int  db = 0;

      if (v[0].z<256)
      {
        if (Clouds)
        {
          db = cloudRow[xx & 127];
        }

        int clt = lmapRow[xx];
        clt= MAX(64, clt-db);
        vmapRow[gridX].Light = clt;
      }

#if !defined(_gl)
      if (v[0].z>-256.0) DF+=128;
      else
      {

#ifdef _soft
        vmapRow[gridX].scrx = VideoCX - static_cast<int>((v[0].x / v[0].z * CameraW));
        vmapRow[gridX].scry = VideoCY + static_cast<int>((v[0].y / v[0].z * CameraH));

        if (vmapRow[gridX].scrx < 0)        DF+=1;
        if (vmapRow[gridX].scrx > WinEX)    DF+=2;
        if (vmapRow[gridX].scry < 0)        DF+=4;
        if (vmapRow[gridX].scry > WinEY)    DF+=8;
#else
        vmapRow[gridX].scrx = VideoCX16 - static_cast<int>((v[0].x / v[0].z * CameraW16));
        vmapRow[gridX].scry = VideoCY16 + static_cast<int>((v[0].y / v[0].z * CameraH16));

        if (vmapRow[gridX].scrx < 0)        DF+=1;
        if (vmapRow[gridX].scrx > WinEX*16) DF+=2;
        if (vmapRow[gridX].scry < 0)        DF+=4;
        if (vmapRow[gridX].scry > WinEY*16) DF+=8;
#endif

      }

      vmapRow[gridX].DFlags = DF;
#endif
    }
  }

  FOGON = FogFound || IsUnderwater();
#ifdef GL_PERF_HOOKS
  PrecacheFogOn = FOGON ? 1 : 0;
#endif
}

void AddShadowCircle(int x, int y, int R, int D)
{
  if (IsUnderwater()) return;

  int cx = x / 256;
  int cy = y / 256;
  int cr = 1 + R / 256;
  for (int yy=-cr; yy<=cr; yy++)
    for (int xx=-cr; xx<=cr; xx++)
    {
      int tx = (cx+xx)*256;
      int ty = (cy+yy)*256;
      int r = static_cast<int>(sqrt(static_cast<float>(((tx-x)*(tx-x) + (ty-y)*(ty-y))) ));
      if (r>R) continue;
      const int gx = cx + xx - CCX + kViewGridCenter;
      const int gy = cy + yy - CCY + kViewGridCenter;
      if (gx >= 0 && gx < kViewGridSize && gy >= 0 && gy < kViewGridSize) {
        VMap[gy][gx].Light -= D * (R - r) / R;
        if (VMap[gy][gx].Light < 32)
          VMap[gy][gx].Light = 32;
      }
    }
}
