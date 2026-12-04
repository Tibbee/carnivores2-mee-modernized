#version 330 core
// Per-vertex from static mesh VBO (binding 0)
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec4 aVertexLight; // legacy VLight[0..3], in 0..255 light units
layout (location = 15) in float aFaceFlags; // bit 0 = alpha test, bit 1 = cull by facing
// Per-instance from instance VBO (binding 1, divisor=1)
layout (location = 4) in vec4 aWorldCol0;
layout (location = 5) in vec4 aWorldCol1;
layout (location = 6) in vec4 aWorldCol2;
layout (location = 7) in vec4 aWorldCol3;
layout (location = 8) in vec4 aInstanceLight;
layout (location = 9) in vec4 aInstanceFlags;
layout (location = 10) in vec4 aGroundLightRow0; // normalized 4x4 VMap sample grid
layout (location = 11) in vec4 aGroundLightRow1;
layout (location = 12) in vec4 aGroundLightRow2;
layout (location = 13) in vec4 aGroundLightRow3;
layout (location = 14) in vec4 aGroundParams; // .x enabled, .yz object-centre offset from grid origin
uniform PerFrame {
   mat4 uProjection;
   vec2 uFogRange;
   vec3 uDistanceFogColor;
   float uForceFog;
   vec3 uFogColor;
   mat4 uView;              // Phase 2.4: view matrix (identity for now)
};
layout(std140) uniform GpuPocketFog {
   vec4 uGpuFogCamera;      // xyz = CameraXYZ, w = ctHScale
   vec4 uGpuFogState;       // x = cameraInFog, y = cameraFogIdx, z = fogOn, w = unused
   vec4 uGpuFogTable[512];  // 256 entries x 2 vec4: [2*i]=(yBeginScaled, effTransp, fLimit, 0), [2*i+1]=(model RGB, packed terrain RGB)
};
uniform samplerBuffer uExactShade;
uniform int uExactBaseVertex;
uniform usampler2D uHMap;
uniform usampler2D uFogsMap;
uniform usampler2D uLMap;
uniform usampler2D uCloudDelta;
uniform int uUseGpuGroundLight;
uniform float uCloudsOn;
flat out float vFaceVisible;
out vec2 vTexCoord;
out float vLight;
out float vViewZ;           // Phase 2.5: view-space Z for per-pixel fog
out float vRadialDist;      // radial camera distance; drives distance fog (see terrain.vert)
out vec3 vViewPos;         // view-space position (camera at origin) -- see model.vert
out vec3 vWorldNormal;      // Phase 2.5: face normal for directional light
out float vAlpha;
out float vCutout;
out float vTintByFog;
out vec3 vVolumetricFogColor; // Phase 2.6: per-instance pocket fog colour
out float vVolumetricFog;     // Phase 2.6: per-vertex pocket fog amount

float FetchVMapLight(int col, int row) {
   int flatIdx = row * 256 + col;
   vec4 pack = texelFetch(uExactShade, flatIdx >> 2);
   int lane = flatIdx & 3;
   return lane == 0 ? pack.r
        : lane == 1 ? pack.g
        : lane == 2 ? pack.b
                    : pack.a;
}

float FetchGpuGroundLight(int mx, int my) {
   ivec2 mapCoord = ivec2(mx & 1023, my & 1023);
   int lval = int(texelFetch(uLMap, mapCoord, 0).r);
   int cval = (uCloudsOn > 0.5)
      ? int(texelFetch(uCloudDelta, ivec2(mapCoord.x & 127, mapCoord.y & 127), 0).r)
      : 0;
   return float(max(64, lval - cval)) / 255.0;
}

void main() {
   mat4 iWorld = mat4(aWorldCol0, aWorldCol1, aWorldCol2, aWorldCol3);
   vec4 viewPos = uView * iWorld * vec4(aPos, 1.0);
   gl_Position = uProjection * viewPos;
   vTexCoord = aTexCoord;

   int orientation = clamp(int(aInstanceFlags.x), 0, 3);
   int faceFlags = int(aFaceFlags);
   vCutout = float(faceFlags & 1);

   if (aGroundParams.x > 0.5 && (aGroundParams.x < 1.5 || aGroundParams.x > 2.5)) {
      // Exact GPU equivalent of CalcModelGroundLight/GetLandLt2:
      // mode 1 uses the per-instance 4x4 VMap grid; mode 3 reads the
      // per-frame 256x256 even-stride VMap.Light grid packed in uExactShade.
      vec2 rotatedXZ;
      if (orientation == 0) {
         rotatedXZ = vec2(aPos.x, aPos.z);
      } else if (orientation == 1) {
         rotatedXZ = vec2(aPos.z, -aPos.x);
      } else if (orientation == 2) {
         rotatedXZ = vec2(-aPos.x, -aPos.z);
      } else {
         rotatedXZ = vec2(-aPos.z, aPos.x);
      }
      vec2 gridUnits = floor(aGroundParams.yz + rotatedXZ);
      if (aGroundParams.x < 1.5) {
         ivec2 cell = clamp(ivec2(floor(gridUnits / 512.0)), ivec2(0), ivec2(2));
         vec2 cellUV = (gridUnits - vec2(cell) * 512.0) / 512.0;
         vec4 upper = cell.y == 0 ? aGroundLightRow0
                    : cell.y == 1 ? aGroundLightRow1
                                  : aGroundLightRow2;
         vec4 lower = cell.y == 0 ? aGroundLightRow1
                    : cell.y == 1 ? aGroundLightRow2
                                  : aGroundLightRow3;
         float top = mix(upper[cell.x], upper[cell.x + 1], cellUV.x);
         float bottom = mix(lower[cell.x], lower[cell.x + 1], cellUV.x);
         vLight = clamp(mix(top, bottom, cellUV.y), 0.0, 1.0);
      } else {
         float l00, l10, l01, l11;
         vec2 cellUV;
         if (uUseGpuGroundLight != 0) {
            ivec2 cell = ivec2(floor(gridUnits / 512.0));
            cellUV = (gridUnits - vec2(cell) * 512.0) / 512.0;
            int mx0 = cell.x * 2;
            int my0 = cell.y * 2;
            l00 = FetchGpuGroundLight(mx0,     my0);
            l10 = FetchGpuGroundLight(mx0 + 2, my0);
            l01 = FetchGpuGroundLight(mx0,     my0 + 2);
            l11 = FetchGpuGroundLight(mx0 + 2, my0 + 2);
         } else {
            ivec2 cell = clamp(ivec2(floor(gridUnits / 512.0)), ivec2(0), ivec2(254));
            cellUV = (gridUnits - vec2(cell) * 512.0) / 512.0;
            l00 = FetchVMapLight(cell.x,     cell.y);
            l10 = FetchVMapLight(cell.x + 1, cell.y);
            l01 = FetchVMapLight(cell.x,     cell.y + 1);
            l11 = FetchVMapLight(cell.x + 1, cell.y + 1);
         }
         float top = mix(l00, l10, cellUV.x);
         float bottom = mix(l01, l11, cellUV.x);
         vLight = clamp(mix(top, bottom, cellUV.y), 0.0, 1.0);
      }
   } else {
      float vertexLight = orientation == 0 ? aVertexLight.x
                        : orientation == 1 ? aVertexLight.y
                        : orientation == 2 ? aVertexLight.z
                                           : aVertexLight.w;
      vLight = clamp(aInstanceLight.x + vertexLight / 255.0, 0.0, 1.0);
   }
   // Phase 2.x: tintByFog not used for instanced; slot .y is now fogGrad.
   vTintByFog = 0.0;
   vAlpha = aInstanceFlags.w;
   // Phase 2.5: vViewZ = view-space depth (positive in front of camera).
   // Matches the terrain shader's vViewZ = max(-aPos.z, 0.0).
   vViewZ = max(-viewPos.z, 0.0);
   vRadialDist = length(viewPos.xyz);
   vViewPos = viewPos.xyz;
   // Phase 2.5: transform face normal for directional light
   vWorldNormal = mat3(iWorld) * aNormal;
   // Phase 2.x: 3DFX-style height-graded pocket fog.
   // fogGrad is the Y-gradient (dFog/dY), aInstanceFlags.z is fogBase.
   // Per-vertex fog = fogBase + modelSpaceY * fogGrad, clamped.
   float fogGrad = aInstanceFlags.y;
   float perVertexFog = aInstanceFlags.z + aPos.y * fogGrad;
   vVolumetricFog = clamp(perVertexFog, 0.0, 1.0);
   vVolumetricFogColor = aInstanceLight.yzw;
   vFaceVisible = 1.0;
   bool exactShade = aGroundParams.x > 1.5 && aGroundParams.x < 2.5;
   // Match ShouldCullModelFace for the GPU-shaded instances. Exact shade
   // receives its visibility from the CPU with the rest of the face data.
   if ((faceFlags & 2) != 0 && !exactShade) {
      vec3 viewNormal = mat3(uView) * vWorldNormal;
      vFaceVisible = dot(viewNormal, viewPos.xyz) < 0.0 ? 0.0 : 1.0;
   }
   if (aGroundParams.x > 3.5) {
      vec2 rotXZ;
      if (orientation == 0) {
         rotXZ = vec2(aPos.x, aPos.z);
      } else if (orientation == 1) {
         rotXZ = vec2(aPos.z, -aPos.x);
      } else if (orientation == 2) {
         rotXZ = vec2(-aPos.x, -aPos.z);
      } else {
         rotXZ = vec2(-aPos.z, aPos.x);
      }
      vec3 worldPos = vec3(aGroundLightRow0.x + rotXZ.x, aGroundLightRow0.y + aPos.y, aGroundLightRow0.z + rotXZ.y);
      ivec2 fogCoord = ivec2(int(floor(worldPos.x)) >> 9, int(floor(worldPos.z)) >> 9) & ivec2(511);
      int cf = int(texelFetch(uFogsMap, fogCoord, 0).r);
      bool vinfog = true;
      bool camInFog = uGpuFogState.x > 0.5;
      int camFogI = int(uGpuFogState.y + 0.5);
      if (cf == 0 && camInFog) {
         cf = camFogI;
         vinfog = false;
      }
      if (uGpuFogState.z > 0.5 && cf > 0 && cf != 127 && cf < 256) {
         bool modulated = cf < 127;
         vec4 fogA = uGpuFogTable[cf * 2];
         vec4 fogB = uGpuFogTable[cf * 2 + 1];
         float hScale = uGpuFogCamera.w;
         float fogFloorY = fogA.x;
         if (modulated) {
            ivec2 mapCoord = ivec2(int(floor(worldPos.x)) >> 8, int(floor(worldPos.z)) >> 8) & ivec2(1023);
            float terrainH = float(texelFetch(uHMap, mapCoord, 0).r) * hScale;
            fogFloorY += clamp(((terrainH - fogA.x) / hScale) * 0.15, -2.0, 2.0) * hScale;
         }
         float fla = -(worldPos.y - fogFloorY) / hScale;
         if (!vinfog && fla > 0.0) fla = 0.0;
         float flb = -(uGpuFogCamera.y - fogFloorY) / hScale;
         if (!camInFog || cf != camFogI) flb = min(flb, 0.0);
         float fogAmt = 0.0;
         if (!(fla < 0.0 && flb < 0.0)) {
            float d = length(worldPos - uGpuFogCamera.xyz);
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
            float fl = (fla + flb) * (d + fogA.y * 0.5) / fogA.y;
            if (modulated && flb > 0.0 && fla > 0.0) {
               float opacity = clamp(fl / max(fogA.z, 1e-4), 0.0, 1.0);
               fl *= 1.0 + 0.6 * (1.0 - opacity);
            }
            fogAmt = clamp(min(fl, fogA.z) / 255.0, 0.0, 1.0);
         }
         if (fogAmt > 0.0) {
            vVolumetricFog = fogAmt;
            vVolumetricFogColor = fogB.rgb;
         } else {
            vVolumetricFog = 0.0;
            vVolumetricFogColor = uDistanceFogColor;
         }
      } else {
         vVolumetricFog = 0.0;
         vVolumetricFogColor = uDistanceFogColor;
      }
   } else if (exactShade) {
      int index = 2 * (int(aGroundParams.y) + gl_VertexID - uExactBaseVertex);
      vec4 first = texelFetch(uExactShade, index);
      vec4 second = texelFetch(uExactShade, index + 1);
      vLight = first.x;
      vVolumetricFog = first.y;
      vVolumetricFogColor = vec3(first.zw, second.x);
      vFaceVisible = second.y;
      if (vFaceVisible < 0.5) {
         gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      }
   }
}
