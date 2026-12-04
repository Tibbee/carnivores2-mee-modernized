#version 330 core
layout (location = 0) in vec4 aTileLocal;    // x=localX (0..15), y=localY (0..15), z=cornerIdx (0..3)
layout (location = 1) in vec2 aChunkOrigin;  // per-instance chunk origin (cell X, cell Y)

uniform PerFrame {
   mat4 uProjection;
   vec2 uFogRange;
   vec3 uDistanceFogColor;
   float uForceFog;
   vec3 uFogColor;
   mat4 uView;
   vec4 uWaterAlphaFade;
   float uWaterDepthFactor;
   float uCloudCover;
};

layout(std140) uniform GpuPocketFog {
   vec4 uGpuFogCamera;      // xyz = CameraXYZ, w = ctHScale
   vec4 uGpuFogState;       // x = cameraInFog, y = cameraFogIdx, z = fogOn, w = unused
   vec4 uGpuFogTable[512];  // 256 entries x 2 vec4: [2*i]=(yBeginScaled, effTransp, fLimit, 0), [2*i+1]=(model RGB, packed terrain RGB)
};

layout(std140) uniform GpuTerrainFrame {
   vec4 uTerrainCamPosHScale;   // CameraX, CameraY, CameraZ, ctHScale
   vec4 uTerrainCamBasis;       // ca, sa, cb, sb
   vec4 uTerrainViewParams;     // ctViewR, viewDistSq, fadeStartSq, fadeEnd
   vec4 uTerrainCullParams;     // BackViewR, FOVK, CCX, CCY
   vec4 uTerrainFlags;          // isUnderwater, cloudsEnabled, fogOn, optWaterWaveFadeRings
   vec4 uWaterUwParams;         // underwaterFresnel, invUwWaterScale, underwaterWaterFogNorm, uwBaseDensityMult
   vec4 uUwFogParams1;          // uwCameraDepthMult, uwVertRange, uwCurveExp, uwVertStrength
   vec4 uUwFogParams2;          // uwCapBase, uwCapCameraBoost, uwExt35, uwExt20
   vec4 uUwFogEntity;           // uwYBeginScaled, uwTransp, uwFLimit, 0.0
   vec4 uWaterFadeSqParams;     // fadeStart, waterFadeStartSq, 0.0, 0.0
   vec4 uWaterList[256];        // wlevel, tindex, transp, 0.0
};

uniform int uGpuPassMode;        // 1 = terrain, 2 = water
uniform usampler2D uHMap;
uniform usampler2D uLMap;
uniform usampler2D uTMap1;
uniform usampler2D uFMap;
uniform usampler2D uFogsMap;
uniform usampler2D uCloudDelta;
uniform usampler2D uWMap;
uniform sampler2D uWaterWave;

out vec2 vTexCoord;
flat out int vLayer;
out float vLight;
out float vFog;
out vec3 vFogColor;
out float vAlpha;
out float vViewZ;
out float vViewDistance;
out float vRadialDist;
out float vWaterAlphaFade;
out vec3 vViewPos;

vec3 RotatePointToView(vec3 worldRel) {
   float ca = uTerrainCamBasis.x;
   float sa = uTerrainCamBasis.y;
   float cb = uTerrainCamBasis.z;
   float sb = uTerrainCamBasis.w;
   float vx = worldRel.x * ca + worldRel.z * sa;
   float vz = worldRel.z * ca - worldRel.x * sa;
   return vec3(vx, worldRel.y * cb - vz * sb, vz * cb + worldRel.y * sb);
}

vec2 GetTerrainQuadUV(bool reverse, int dir, int cornerIdx) {
   const float kMin = 62024.0 / (128.0 * 65536.0);
   const float kMax = (128.0 * 65536.0 - 62024.0) / (128.0 * 65536.0);
   int shift = reverse ? 3 : 4;
   int idx = (shift - dir + cornerIdx) & 3;
   if (idx == 0) return vec2(kMin, kMin);
   if (idx == 1) return vec2(kMax, kMin);
   if (idx == 2) return vec2(kMax, kMax);
   return vec2(kMin, kMax);
}

float CalcTerrainAlphaGPU(float distSq, bool isUnderwater) {
   if (isUnderwater) return 1.0;
   float fadeStartSq = uTerrainViewParams.z;
   if (distSq <= fadeStartSq) return 1.0;
   float fadeEnd = uTerrainViewParams.w;
   float maxDist = fadeEnd + 765.0;
   if (distSq >= maxDist * maxDist) return 0.0;
   float dist = sqrt(distSq);
   float fadeZone = maxDist - fadeEnd;
   float t = clamp((dist - fadeEnd) / fadeZone, 0.0, 1.0);
   if (fadeZone < 256.0) return 1.0 - t;
   return 1.0 - (t * t * (3.0 - 2.0 * t));
}

float EvalTerrainFogAmount(int cx, int cy, vec3 worldRel, int mapFogIdx, bool isUnderwater, bool fogOn) {
   float hScale = uTerrainCamPosHScale.w;
   vec3 camPos = uTerrainCamPosHScale.xyz;
   if (isUnderwater) {
      vec3 worldPos = worldRel + camPos;
      float uwYBegin = uUwFogEntity.x;
      float uwTransp = max(uUwFogEntity.y, 1e-4);
      float uwFLimit = uUwFogEntity.z;
      float fla = -(worldPos.y - uwYBegin) / hScale;
      float flb = -(camPos.y - uwYBegin) / hScale;
      float fl = 0.0;
      if (!(fla < 0.0 && flb < 0.0)) {
         float d = length(worldRel);
         if (fla < 0.0) {
            d *= flb / (flb - fla);
            fla = 0.0;
         }
         if (flb < 0.0) {
            d *= fla / (fla - flb);
            flb = 0.0;
         }
         fl = (fla + flb) * (d + uwTransp * 0.5) / uwTransp;
      }
      fl *= uWaterUwParams.w;
      if (uUwFogParams1.x > 0.01) {
         fl *= 1.0 + uUwFogParams2.z * uUwFogParams1.x;
      }
      float vertDepth = max(0.0, uwYBegin - worldPos.y);
      float vertFactor = clamp(vertDepth / max(uUwFogParams1.y, 1e-4), 0.0, 1.0);
      if (vertFactor > 0.0) {
         vertFactor = pow(vertFactor, uUwFogParams1.z);
      }
      fl += vertFactor * uUwFogParams1.w;
      float softCap = uwFLimit + uUwFogParams2.x + uUwFogParams2.w * uUwFogParams2.y;
      return floor(clamp(min(fl, softCap), 0.0, 255.0)) / 255.0;
   }

   if (!fogOn) return 0.0;

   bool camInFog = uGpuFogState.x > 0.5;
   int camFogI = int(uGpuFogState.y + 0.5);
   int cf = mapFogIdx;
   bool vinfog = true;
   if (cf == 0 && camInFog) {
      cf = camFogI;
      vinfog = false;
   }
   if (cf <= 0 || cf == 127 || cf >= 256) return 0.0;
   bool modulated = cf < 127;

   vec4 fogA = uGpuFogTable[cf * 2];
   float fogFloorY = fogA.x;
   if (modulated) {
      float terrainH = float(texelFetch(uHMap, ivec2(cx, cy), 0).r) * hScale;
      fogFloorY += clamp(((terrainH - fogA.x) / hScale) * 0.15, -2.0, 2.0) * hScale;
   }
   vec3 worldPos = worldRel + camPos;
   float fla = -(worldPos.y - fogFloorY) / hScale;
   if (!vinfog && fla > 0.0) fla = 0.0;
   float flb = -(camPos.y - fogFloorY) / hScale;
   if (!camInFog || cf != camFogI) flb = min(flb, 0.0);
   if (fla < 0.0 && flb < 0.0) return 0.0;

   float d = length(worldRel);
   if (fla < 0.0) {
      d *= flb / (flb - fla);
      fla = 0.0;
   }
   if (flb < 0.0) {
      if (modulated && fla > 0.0) {
         float viewRatio = abs(flb) / max(fla, 1.0);
         float columnBoost = min(viewRatio * 0.3, 2.0);
         fla *= (1.0 + columnBoost);
      }
      d *= fla / (fla - flb);
      flb = 0.0;
   }
   float effT = max(fogA.y, 1e-4);
   float fl = (fla + flb) * (d + effT * 0.5) / effT;
   if (modulated && flb > 0.0 && fla > 0.0) {
      float opacity = clamp(fl / max(fogA.z, 1e-4), 0.0, 1.0);
      fl *= 1.0 + 0.6 * (1.0 - opacity);
   }
   return floor(clamp(min(fl, fogA.z), 0.0, 255.0)) / 255.0;
}

vec3 ResolveFogColorByIdx(int fogIdx, bool isUnderwater, bool fogOn) {
   if (isUnderwater) return uDistanceFogColor;
   bool camInFog = uGpuFogState.x > 0.5;
   int camFogI = int(uGpuFogState.y + 0.5);
   int resolved = (fogIdx == 0 && camInFog) ? camFogI : fogIdx;
   if (fogOn && resolved > 0 && resolved != 127 && resolved < 256) {
      uint rgb = uint(uGpuFogTable[resolved * 2 + 1].w);
      return vec3(uvec3(rgb & 255u, (rgb >> 8u) & 255u, (rgb >> 16u) & 255u)) / 255.0;
   }
   return uDistanceFogColor;
}

// Corners are ordered (0,0), (1,0), (0,1), (1,1) for both passes.
ivec4 ReadTileFogIndices(int x, int y) {
   int fx0 = (x & 1023) >> 1;
   int fx1 = ((x + 1) & 1023) >> 1;
   int fy0 = (y & 1023) >> 1;
   int fy1 = ((y + 1) & 1023) >> 1;
   int fg00 = int(texelFetch(uFogsMap, ivec2(fx0, fy0), 0).r);
   int fg10 = (fx1 == fx0) ? fg00 : int(texelFetch(uFogsMap, ivec2(fx1, fy0), 0).r);
   int fg01 = (fy1 == fy0) ? fg00 : int(texelFetch(uFogsMap, ivec2(fx0, fy1), 0).r);
   int fg11 = (fy1 == fy0) ? fg10 : ((fx1 == fx0) ? fg01 : int(texelFetch(uFogsMap, ivec2(fx1, fy1), 0).r));
   return ivec4(fg00, fg10, fg01, fg11);
}

vec3 ResolveTileFogColor(ivec4 fogIndices, int corner, bool isUnderwater, bool fogOn) {
   if (isUnderwater || !fogOn) return uDistanceFogColor;
   if (all(equal(fogIndices, fogIndices.xxxx))) {
      return ResolveFogColorByIdx(fogIndices.x, false, fogOn);
   }
   vec3 c00 = ResolveFogColorByIdx(fogIndices.x, false, fogOn);
   vec3 c10 = ResolveFogColorByIdx(fogIndices.y, false, fogOn);
   vec3 c01 = ResolveFogColorByIdx(fogIndices.z, false, fogOn);
   vec3 c11 = ResolveFogColorByIdx(fogIndices.w, false, fogOn);
   vec3 avg = 0.25 * (c00 + c10 + c01 + c11);
   vec3 myColor = corner == 0 ? c00 : (corner == 1 ? c10 : (corner == 2 ? c01 : c11));
   return mix(myColor, avg, 0.5);
}

float ComputeWaterCornerAlpha(int wx, int wy, vec3 viewRel, vec3 worldCornerRel,
                              float terrainH, int wi, float waveLighting,
                              bool isUnderwater, int r) {
   float alpha;
   if (isUnderwater) {
      alpha = 160.0 - length(viewRel) * uWaterUwParams.y;
      if (alpha < 10.0) alpha = 10.0;
   } else if (r < int(uTerrainViewParams.x + 0.5) + 2) {
      vec4 wl = uWaterList[wi];
      float levelDiff = wl.x - terrainH;
      alpha = (levelDiff * 2.0 + 4.0) * wl.z;
      alpha += length(viewRel) * (1.0 / 256.0);
      alpha += waveLighting * 2.0;
      if (alpha < 0.0) alpha = 0.0;
      float vay = 0.0;
      if (worldCornerRel.y < 0.0) {
         float vLen = length(worldCornerRel);
         if (vLen > 0.0) {
            vay = -worldCornerRel.y / vLen;
         }
      }
      alpha *= 6.0 / (vay + 0.1);
      if (alpha > 255.0) alpha = 255.0;
   } else {
      alpha = 255.0;
   }
   float outAlpha = clamp(floor(clamp(alpha, 0.0, 255.0)) / 255.0, 0.0, 1.0);
   if (isUnderwater) {
      outAlpha = clamp(outAlpha + (1.0 - outAlpha) * uWaterUwParams.x, 0.0, 1.0);
   }
   return outAlpha;
}

void EmitDegenerate() {
   gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
   vTexCoord = vec2(0.0);
   vLayer = 0;
   vLight = 1.0;
   vFog = 0.0;
   vFogColor = vec3(0.0);
   vAlpha = 0.0;
   vViewZ = 0.0;
   vViewDistance = 0.0;
   vRadialDist = 0.0;
   vWaterAlphaFade = 0.0;
   vViewPos = vec3(0.0);
}

void main() {
   int tileX = int(aChunkOrigin.x + 0.5) + int(aTileLocal.x + 0.5);
   int tileY = int(aChunkOrigin.y + 0.5) + int(aTileLocal.y + 0.5);
   int cornerIdx = int(aTileLocal.z + 0.5);

   if (tileX < 0 || tileY < 0 || tileX >= 1023 || tileY >= 1023) {
      EmitDegenerate();
      return;
   }

   vec3 camPos = uTerrainCamPosHScale.xyz;
   float hScale = uTerrainCamPosHScale.w;
   float viewDistSq = uTerrainViewParams.y;
   float backR = uTerrainCullParams.x;
   float fovk = uTerrainCullParams.y;
   bool isUnderwater = uTerrainFlags.x > 0.5;
   bool fogOn = uTerrainFlags.z > 0.5;

   if (uGpuPassMode == 2) {
      // Water pass (4-vertex quad, corner order: (0,0), (1,0), (1,1), (0,1)).
      uint f00 = texelFetch(uFMap, ivec2(tileX,     tileY),     0).r;
      uint f10 = texelFetch(uFMap, ivec2(tileX + 1, tileY),     0).r;
      uint f01 = texelFetch(uFMap, ivec2(tileX,     tileY + 1), 0).r;
      uint f11 = texelFetch(uFMap, ivec2(tileX + 1, tileY + 1), 0).r;
      if ((f00 & 32896u) == 0u || (f10 & 32896u) == 0u ||
          (f01 & 32896u) == 0u || (f11 & 32896u) == 0u) {
         EmitDegenerate();
         return;
      }

      int wi00 = int(texelFetch(uWMap, ivec2(tileX, tileY), 0).r);
      int texLayer = int(uWaterList[wi00].y + 0.5);
      if (texLayer < 0 || texLayer >= 1024) {
         EmitDegenerate();
         return;
      }

      int wi10 = int(texelFetch(uWMap, ivec2(tileX + 1, tileY),     0).r);
      int wi01 = int(texelFetch(uWMap, ivec2(tileX,     tileY + 1), 0).r);
      int wi11 = int(texelFetch(uWMap, ivec2(tileX + 1, tileY + 1), 0).r);

      float h00 = float(texelFetch(uHMap, ivec2(tileX,     tileY),     0).r);
      float h10 = float(texelFetch(uHMap, ivec2(tileX + 1, tileY),     0).r);
      float h01 = float(texelFetch(uHMap, ivec2(tileX,     tileY + 1), 0).r);
      float h11 = float(texelFetch(uHMap, ivec2(tileX + 1, tileY + 1), 0).r);

      vec4 wv00 = texelFetch(uWaterWave, ivec2((tileX)     & 31, (tileY)     & 31), 0);
      vec4 wv10 = texelFetch(uWaterWave, ivec2((tileX + 1) & 31, (tileY)     & 31), 0);
      vec4 wv01 = texelFetch(uWaterWave, ivec2((tileX)     & 31, (tileY + 1) & 31), 0);
      vec4 wv11 = texelFetch(uWaterWave, ivec2((tileX + 1) & 31, (tileY + 1) & 31), 0);

      int ccx = int(uTerrainCullParams.z + 0.5);
      int ccy = int(uTerrainCullParams.w + 0.5);
      int ctViewRVal = int(uTerrainViewParams.x + 0.5);
      float waveCutoff = float(ctViewRVal - 4);
      float waveSpan = max(uTerrainFlags.w, 0.0) + 1.0;

      int r00 = max(abs(tileX - ccx), abs(tileY - ccy));
      int r10 = max(abs(tileX + 1 - ccx), abs(tileY - ccy));
      int r01 = max(abs(tileX - ccx), abs(tileY + 1 - ccy));
      int r11 = max(abs(tileX + 1 - ccx), abs(tileY + 1 - ccy));

      float wf00 = ((f00 & 128u) != 0u) ? clamp((waveCutoff - float(r00)) / waveSpan, 0.0, 1.0) : 0.0;
      float wf10 = ((f10 & 128u) != 0u) ? clamp((waveCutoff - float(r10)) / waveSpan, 0.0, 1.0) : 0.0;
      float wf01 = ((f01 & 128u) != 0u) ? clamp((waveCutoff - float(r01)) / waveSpan, 0.0, 1.0) : 0.0;
      float wf11 = ((f11 & 128u) != 0u) ? clamp((waveCutoff - float(r11)) / waveSpan, 0.0, 1.0) : 0.0;

      vec3 wRel00 = vec3(float(tileX * 256) - camPos.x, h00 * hScale - camPos.y, float(tileY * 256) - camPos.z);
      vec3 wRel10 = vec3(float((tileX + 1) * 256) - camPos.x, h10 * hScale - camPos.y, float(tileY * 256) - camPos.z);
      vec3 wRel01 = vec3(float(tileX * 256) - camPos.x, h01 * hScale - camPos.y, float((tileY + 1) * 256) - camPos.z);
      vec3 wRel11 = vec3(float((tileX + 1) * 256) - camPos.x, h11 * hScale - camPos.y, float((tileY + 1) * 256) - camPos.z);

      vec3 rv00 = RotatePointToView(vec3(wRel00.x, uWaterList[wi00].x * hScale - camPos.y, wRel00.z) + wv00.xyz * wf00);
      vec3 rv10 = RotatePointToView(vec3(wRel10.x, uWaterList[wi10].x * hScale - camPos.y, wRel10.z) + wv10.xyz * wf10);
      vec3 rv01 = RotatePointToView(vec3(wRel01.x, uWaterList[wi01].x * hScale - camPos.y, wRel01.z) + wv01.xyz * wf01);
      vec3 rv11 = RotatePointToView(vec3(wRel11.x, uWaterList[wi11].x * hScale - camPos.y, wRel11.z) + wv11.xyz * wf11);

      vec3 mid = 0.5 * (rv00 + rv11);
      float centerDistSq = dot(mid, mid);
      if (abs(mid.x * fovk) > -mid.z + backR || centerDistSq > viewDistSq) {
         EmitDegenerate();
         return;
      }
      if (rv00.z > backR && rv10.z > backR && rv01.z > backR && rv11.z > backR) {
         EmitDegenerate();
         return;
      }

      float a00 = ComputeWaterCornerAlpha(tileX, tileY, rv00, wRel00, h00, wi00, wv00.w, isUnderwater, r00);
      float a10 = ComputeWaterCornerAlpha(tileX + 1, tileY, rv10, wRel10, h10, wi10, wv10.w, isUnderwater, r10);
      float a01 = ComputeWaterCornerAlpha(tileX, tileY + 1, rv01, wRel01, h01, wi01, wv01.w, isUnderwater, r01);
      float a11 = ComputeWaterCornerAlpha(tileX + 1, tileY + 1, rv11, wRel11, h11, wi11, wv11.w, isUnderwater, r11);
      if (a00 <= 0.0 && a10 <= 0.0 && a01 <= 0.0 && a11 <= 0.0) {
         EmitDegenerate();
         return;
      }

      vec3 myPos = cornerIdx == 0 ? rv00
                 : cornerIdx == 1 ? rv10
                 : cornerIdx == 2 ? rv11
                                  : rv01;
      float myAlpha = cornerIdx == 0 ? a00
                    : cornerIdx == 1 ? a10
                    : cornerIdx == 2 ? a11
                                     : a01;
      float myWaveL = cornerIdx == 0 ? wv00.w
                    : cornerIdx == 1 ? wv10.w
                    : cornerIdx == 2 ? wv11.w
                                     : wv01.w;

      float waterFog = isUnderwater ? uWaterUwParams.z : 0.0;
      vec3 waterFogColor = uDistanceFogColor;
      if (fogOn && !isUnderwater) {
         int ox = (cornerIdx == 1 || cornerIdx == 2) ? 1 : 0;
         int oy = (cornerIdx >= 2) ? 1 : 0;
         int corner = ox + 2 * oy;
         int cx = tileX + ox;
         int cy = tileY + oy;
         int wi = ivec4(wi00, wi10, wi01, wi11)[corner];
         // Sample at the still-water plane so waves do not modulate the fog.
         vec3 waterRel = vec3(float(cx * 256) - camPos.x,
                              uWaterList[wi].x * hScale - camPos.y,
                              float(cy * 256) - camPos.z);
         ivec4 fogIndices = ReadTileFogIndices(tileX, tileY);
         waterFog = EvalTerrainFogAmount(cx, cy, waterRel, fogIndices[corner], false, true);
         waterFogColor = ResolveTileFogColor(fogIndices, corner, false, true);
      }
      gl_Position = uProjection * vec4(myPos, 1.0);
      vTexCoord = GetTerrainQuadUV(false, 0, cornerIdx);
      vLayer = texLayer;
      vLight = floor(clamp(168.0 - trunc(myWaveL * 24.0), 0.0, 255.0) + 0.5) / 255.0;
      vFog = waterFog;
      vFogColor = waterFogColor;
      vAlpha = myAlpha;
      vViewZ = max(-myPos.z, 0.0);
      vRadialDist = length(myPos);
      vViewDistance = dot(myPos, myPos);
      vWaterAlphaFade = (!isUnderwater && centerDistSq > uWaterFadeSqParams.y) ? 1.0 : 0.0;
      vViewPos = myPos;
      return;
   }

   // Terrain pass (uGpuPassMode == 1).
   uint texLayerU = texelFetch(uTMap1, ivec2(tileX, tileY), 0).r;
   if (texLayerU >= 1024u) {
      EmitDegenerate();
      return;
   }

   uint tileFlags = texelFetch(uFMap, ivec2(tileX, tileY), 0).r;
   bool reverse = (tileFlags & 16u) != 0u;
   int dir = int(tileFlags & 3u);

   vec3 rel00 = vec3(float(tileX * 256)       - camPos.x, float(texelFetch(uHMap, ivec2(tileX,     tileY),     0).r) * hScale - camPos.y, float(tileY * 256)       - camPos.z);
   vec3 rel10 = vec3(float((tileX + 1) * 256) - camPos.x, float(texelFetch(uHMap, ivec2(tileX + 1, tileY),     0).r) * hScale - camPos.y, float(tileY * 256)       - camPos.z);
   vec3 rel01 = vec3(float(tileX * 256)       - camPos.x, float(texelFetch(uHMap, ivec2(tileX,     tileY + 1), 0).r) * hScale - camPos.y, float((tileY + 1) * 256) - camPos.z);
   vec3 rel11 = vec3(float((tileX + 1) * 256) - camPos.x, float(texelFetch(uHMap, ivec2(tileX + 1, tileY + 1), 0).r) * hScale - camPos.y, float((tileY + 1) * 256) - camPos.z);

   vec3 p00 = RotatePointToView(rel00);
   vec3 p10 = RotatePointToView(rel10);
   vec3 p01 = RotatePointToView(rel01);
   vec3 p11 = RotatePointToView(rel11);

   if (p00.z > backR && p10.z > backR && p01.z > backR && p11.z > backR) {
      EmitDegenerate();
      return;
   }

   bool allOutR = (p00.x * fovk > -p00.z + backR) && (p10.x * fovk > -p10.z + backR) &&
                  (p01.x * fovk > -p01.z + backR) && (p11.x * fovk > -p11.z + backR);
   bool allOutL = (-p00.x * fovk > -p00.z + backR) && (-p10.x * fovk > -p10.z + backR) &&
                  (-p01.x * fovk > -p01.z + backR) && (-p11.x * fovk > -p11.z + backR);
   if (allOutR || allOutL) {
      EmitDegenerate();
      return;
   }

   vec3 mid = 0.5 * (p00 + p11);
   float midDistSq = dot(mid, mid);
   if (midDistSq > viewDistSq) {
      EmitDegenerate();
      return;
   }

   int ox;
   int oy;
   vec3 myPos;
   vec3 myRel;
   if (reverse) {
      if      (cornerIdx == 0) { ox = 0; oy = 1; myPos = p01; myRel = rel01; }
      else if (cornerIdx == 1) { ox = 0; oy = 0; myPos = p00; myRel = rel00; }
      else if (cornerIdx == 2) { ox = 1; oy = 0; myPos = p10; myRel = rel10; }
      else                     { ox = 1; oy = 1; myPos = p11; myRel = rel11; }
   } else {
      if      (cornerIdx == 0) { ox = 0; oy = 0; myPos = p00; myRel = rel00; }
      else if (cornerIdx == 1) { ox = 1; oy = 0; myPos = p10; myRel = rel10; }
      else if (cornerIdx == 2) { ox = 1; oy = 1; myPos = p11; myRel = rel11; }
      else                     { ox = 0; oy = 1; myPos = p01; myRel = rel01; }
   }
   int cx = tileX + ox;
   int cy = tileY + oy;

   ivec4 fogIndices = fogOn && !isUnderwater ? ReadTileFogIndices(tileX, tileY) : ivec4(0);
   int corner = ox + 2 * oy;
   vec3 fogRel = myRel;
   if (fogOn && !isUnderwater) {
      uint cornerFlags = corner == 0 ? tileFlags : texelFetch(uFMap, ivec2(cx, cy), 0).r;
      if ((cornerFlags & 128u) != 0u) {
         int wi = int(texelFetch(uWMap, ivec2(cx, cy), 0).r);
         // Match the water surface's air column without moving the bed.
         fogRel.y = max(fogRel.y, uWaterList[wi].x * hScale - camPos.y);
      }
   }
   float cornerFog = EvalTerrainFogAmount(cx, cy, fogRel, fogIndices[corner], isUnderwater, fogOn);
   float myAlpha = CalcTerrainAlphaGPU(dot(myPos, myPos), isUnderwater);
   if (!isUnderwater && cornerFog > 0.0) {
      float fogf = (cornerFog * 255.0) / 200.0;
      myAlpha = clamp(myAlpha * (1.0 - fogf * 0.7) + fogf * 0.7, 0.0, 1.0);
   }

   // Match kAlphaCullThreshold=0.02 tile rejection on clear-air far tiles.
   if (!isUnderwater && midDistSq > uTerrainViewParams.z) {
      float a00 = CalcTerrainAlphaGPU(dot(p00, p00), false);
      float a10 = CalcTerrainAlphaGPU(dot(p10, p10), false);
      float a01 = CalcTerrainAlphaGPU(dot(p01, p01), false);
      float a11 = CalcTerrainAlphaGPU(dot(p11, p11), false);
      if (a00 < 0.02 && a10 < 0.02 && a01 < 0.02 && a11 < 0.02) {
         bool anyCornerFogged = fogOn && (any(notEqual(fogIndices, ivec4(0))) || uGpuFogState.x > 0.5);
         if (!anyCornerFogged) {
            EmitDegenerate();
            return;
         }
      }
   }

   uint lmapVal = texelFetch(uLMap, ivec2(cx, cy), 0).r;
   uint dbVal = (uTerrainFlags.y > 0.5) ? texelFetch(uCloudDelta, ivec2(cx & 127, cy & 127), 0).r : 0u;
   float lightVal = max(64.0, float(lmapVal) - float(dbVal));

   gl_Position = uProjection * vec4(myPos, 1.0);
   vTexCoord = GetTerrainQuadUV(reverse, dir, cornerIdx);
   vLayer = int(texLayerU);
   vLight = clamp(lightVal, 0.0, 255.0) / 255.0;
   vFog = cornerFog;
   vFogColor = ResolveTileFogColor(fogIndices, corner, isUnderwater, fogOn);
   vAlpha = myAlpha;
   vViewZ = max(-myPos.z, 0.0);
   vRadialDist = length(myPos);
   vViewDistance = dot(myPos, myPos);
   vWaterAlphaFade = 0.0;
   vViewPos = myPos;
}
