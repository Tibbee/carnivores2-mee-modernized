// ==========================================================================
// GLWater.cpp: Water surface rendering
// ==========================================================================

#include "Hunt.h"
#include "Core/TerrainFogSmoothing.h"
#include "Core/TerrainSweep.h"
#include "Core/WaterWaveCache.h"
#include "GLRenderer.h"
#include "Renderer/GLUtils.h"

#ifdef _gl

#include "glad/glad.h"
#include <cmath>

void GLRenderer::SetWaterAlphaFade(float enabled, float fadeStart, float fadeEnd, float fadeStep)
{
    if (!m_perFrameUBO) {
        return;
    }

    const float data[4] = {
        fadeStart,
        fadeEnd,
        enabled,
        fadeStep
    };

    // This partial write changes the buffer independently of the last full
    // packet. Force its next full update even if the CPU packet is unchanged.
    m_perFrameUpload.invalidate();
    glBindBuffer(GL_UNIFORM_BUFFER, m_perFrameUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 176, sizeof(data), data);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void GLRenderer::BeginWaterFrame()
{
    m_waterVertexCount = 0;
    // Ensure worst-case capacity for the current view distance.
    const size_t maxTiles = static_cast<size_t>(2 * ctViewR + 1) * static_cast<size_t>(2 * ctViewR + 1);
    EnsureWaterVertexCapacity(maxTiles * 6);
    m_waterUsedLayers.fill(false);
}

void GLRenderer::UpdateWaterWaveTexture()
{
    if (!m_waterWaveTexture || !m_waterWaveCachePtr) {
        return;
    }

    const bool waveChanged = m_waterWaveLastTime != RealTime ||
                             m_waterWaveLastAmp1 != WWave1Amp ||
                             m_waterWaveLastAmp2 != WWave2Amp ||
                             m_waterWaveLastAmp3 != WWave3Amp ||
                             m_waterWaveLastSpeed != WWaveSpeed;
    if (!waveChanged) {
        return;
    }

    const auto* waves = static_cast<const water_wave::Cache*>(m_waterWaveCachePtr);
    float texels[32 * 32 * 4];
    for (int wy = 0; wy < 32; ++wy) {
        for (int wx = 0; wx < 32; ++wx) {
            const water_wave::Surface& s = waves->surface[wy][wx];
            const size_t idx = (static_cast<size_t>(wy) * 32 + static_cast<size_t>(wx)) * 4;
            texels[idx + 0] = s.wx[0] + s.wx[1] + s.wx[2];
            texels[idx + 1] = s.wy[0] + s.wy[1] + s.wy[2];
            texels[idx + 2] = s.wz[0] + s.wz[1] + s.wz[2];
            texels[idx + 3] = waves->lighting[wy][wx];
        }
    }

    glBindTexture(GL_TEXTURE_2D, m_waterWaveTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 32, 32, GL_RGBA, GL_FLOAT, texels);
    glBindTexture(GL_TEXTURE_2D, 0);

    m_waterWaveLastTime = RealTime;
    m_waterWaveLastAmp1 = WWave1Amp;
    m_waterWaveLastAmp2 = WWave2Amp;
    m_waterWaveLastAmp3 = WWave3Amp;
    m_waterWaveLastSpeed = WWaveSpeed;
}

void GLRenderer::RenderWaterGpu()
{
    if (m_visibleWaterChunks.empty()) {
        return;
    }

    EnsureTerrainTextureArray();
    for (int wi = 0; wi < 256; ++wi) {
        const int layer = WaterList[wi].tindex;
        if (layer >= 0 && layer < kMaxTerrainTextureLayers && Textures[layer] &&
            m_uploadedTerrainTextures[layer] != Textures[layer].get()) {
            UploadTerrainLayer(layer, *Textures[layer]);
            m_uploadedTerrainTextures[layer] = Textures[layer].get();
        }
    }

    EnsureLevelMapTexturesUploaded();
    UpdateWaterWaveTexture();
    UpdateGpuPocketFogUBO();
    UpdateGpuTerrainUBO();

    const auto projection = BuildLegacyProjection();
    UpdatePerFrameUBO(projection, 1.0f,
                      static_cast<float>((ctViewR - 8) << 8),
                      256.0f * static_cast<float>(ctViewR - 4),
                      3.0f);
    m_gpuTerrainShader.Use();

    ApplyNightLightingUniforms(m_gpuTerrainShader.GetProgramID());
    ApplyFlashlightUniforms(m_gpuTerrainShader.GetProgramID(), true);

    if (m_locGpuTerrainFogScatter >= 0) {
        glUniform1f(m_locGpuTerrainFogScatter, 0.0f);
    }
    if (m_locGpuTerrainCamFogColor >= 0 && m_locGpuTerrainCamFogAmount >= 0) {
        glUniform3f(m_locGpuTerrainCamFogColor, m_camEnvelopeColor.x, m_camEnvelopeColor.y, m_camEnvelopeColor.z);
        glUniform1f(m_locGpuTerrainCamFogAmount, m_camEnvelopeAmount);
    }
    if (m_locGpuTerrainPassMode >= 0) {
        glUniform1i(m_locGpuTerrainPassMode, 2);
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainTextureArray);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_terrainTextureArray);
#endif
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, m_hmapTexture);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, m_lmapTexture);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, m_tmapTexture);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, m_fmapTexture);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, m_fogsMapTexture);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, m_cloudDeltaTexture);
    glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, m_wmapTexture);
    glActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_2D, m_waterWaveTexture);
    glActiveTexture(GL_TEXTURE0);

    const GLsizeiptr chunkBytes = static_cast<GLsizeiptr>(m_visibleWaterChunks.size() * sizeof(ChunkInstance));
    glBindBuffer(GL_ARRAY_BUFFER, m_gpuTerrainChunkVBO);
    glBufferData(GL_ARRAY_BUFFER, chunkBytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, chunkBytes, m_visibleWaterChunks.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindVertexArray(m_gpuTerrainVAO);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    {
        GL_PERF_SCOPE("Water_Draw");
        glDrawElementsInstanced(GL_TRIANGLES, kTerrainChunkSize * kTerrainChunkSize * 6,
                                GL_UNSIGNED_INT, nullptr,
                                static_cast<GLsizei>(m_visibleWaterChunks.size()));
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(static_cast<uint32_t>(m_visibleWaterChunks.size() * kTerrainChunkSize * kTerrainChunkSize * 2));
#endif
    SetWaterAlphaFade(0.0f, static_cast<float>((ctViewR - 8) << 8), 256.0f * static_cast<float>(ctViewR - 4), 3.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void GLRenderer::RenderWaterSurface()
{
    if (IsGpuTerrainActive()) {
        RenderWaterGpu();
        return;
    }
    if (m_waterVertexCount == 0) {
        return;
    }

    EnsureTerrainTextureArray();

    // m_waterUsedLayers is maintained incrementally by AppendWaterTriangle
    // (called from CollectWaterTileFast),
    // so we no longer need to scan m_waterVertices to discover which layers
    // are in use. The Textures[layer] check mirrors the previous behavior:
    // a vertex referencing a null texture pointer should be skipped.
    for (int layer = 0; layer < kMaxTerrainTextureLayers; ++layer) {
        if (!m_waterUsedLayers[layer] || !Textures[layer]) {
            continue;
        }
        if (m_uploadedTerrainTextures[layer] != Textures[layer].get()) {
            UploadTerrainLayer(layer, *Textures[layer]);
            m_uploadedTerrainTextures[layer] = Textures[layer].get();
        }
    }

    const auto projection = BuildLegacyProjection();
    // Bake water alpha fade into the UBO update, saves a separate
    // glBufferSubData call vs. UpdatePerFrameUBO() + SetWaterAlphaFade().
    // Step 3: fadeStep = 3.0 to match terrain fade range (765 units total)
    UpdatePerFrameUBO(projection, 1.0f,
                      static_cast<float>((ctViewR - 8) << 8),
                      256.0f * static_cast<float>(ctViewR - 4),
                      3.0f);
    m_terrainShader.Use();

    if (m_locTerrainCamFogColor >= 0 && m_locTerrainCamFogAmount >= 0) {
        glUniform3f(m_locTerrainCamFogColor, m_camEnvelopeColor.x, m_camEnvelopeColor.y, m_camEnvelopeColor.z);
        glUniform1f(m_locTerrainCamFogAmount, m_camEnvelopeAmount);
    }

    // Water uses the terrain shader, so apply the same world-only night
    // lighting explicitly rather than relying on the previous terrain pass.
    ApplyNightLightingUniforms(m_terrainShader.GetProgramID());
    // Same story for the flashlight: this is another draw through the same
    // program, with another UpdatePerFrameUBO() in between, so the beam has
    // to be pushed here too rather than inherited from RenderTerrain().
    ApplyFlashlightUniforms(m_terrainShader.GetProgramID(), true);

    // the terrain program's sun forward-scatter uniforms are
    // set for terrain in RenderTerrain(); the water surface reuses the
    // same program, so zero the scatter here to stop water fog from
    // inheriting the terrain glow.
    {
        static const GLint uScatter = glGetUniformLocation(m_terrainShader.GetProgramID(), "uFogScatter");
        if (uScatter >= 0) {
            glUniform1f(uScatter, 0.0f);
        }
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_STATE_CHANGE();
#endif
    // Per-pixel distance fog: uFogRange is the (fadeStart, distance) pair,
    // now sourced from the PerFrame UBO. The shader interpolates between
    // the per-vertex volumetric fog color and the global horizon color
    // (uDistanceFogColor, also in the UBO), keeping local volumes from
    // tinting the far horizon.

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainTextureArray);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_terrainTextureArray);
#endif
    glBindVertexArray(m_terrainVAO);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    DrawVertexBatch(m_waterVertices.get(), m_waterVertexCount, "Water_Draw");
    SetWaterAlphaFade(0.0f, static_cast<float>((ctViewR - 8) << 8), 256.0f * static_cast<float>(ctViewR - 4), 3.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    glBindVertexArray(0);
}

bool GLRenderer::IsWaterTriangleValid(const EPoint& v0, const EPoint& v1, const EPoint& v2, float backR)
{
    // Only cull if ALL vertices are beyond the far plane.
    // OpenGL's hardware clipper handles near-plane and screen-edge
    // clipping, so we must not CPU-cull based on DFlags (near plane
    // or screen bounds) or individual-vertex far-plane checks.
    if (v0.v.z > backR && v1.v.z > backR && v2.v.z > backR) {
        return false;
    }

    return true;
}

float GLRenderer::CalcWaterAlpha(const EPoint& vertex, float centerDistanceSq, float fadeStart, float fadeStartSq, float fadeEnd)
{
    float alpha = Clamp01(vertex.ALPHA / 255.0f);

    if (!IsUnderwater() && centerDistanceSq > fadeStartSq) {
        const float distanceSq = VertexDistanceSq(vertex.v);
        if (distanceSq > fadeStartSq) {
            const float zz = std::sqrt(distanceSq) - fadeEnd;
            if (zz > 0.0f) {
                alpha = Clamp01((255.0f - zz / 3.0f) / 255.0f);
            }
        }
    }

    return alpha;
}

void GLRenderer::AppendWaterTriangle(const EPoint& v0,
                                     const EPoint& v1,
                                     const EPoint& v2,
                                     const Vector3d& fogColor0,
                                     const Vector3d& fogColor1,
                                     const Vector3d& fogColor2,
                                     int textureLayer,
                                     bool reverse,
                                     bool second,
                                     int direction,
                                     float alpha0,
                                     float alpha1,
                                     float alpha2,
                                     float fadeEnabled)
{
    const auto& uv = TerrainUV::Get(reverse, second, direction);
    const float layer = static_cast<float>(textureLayer);

    // Mark the water texture layer as used this frame so RenderWaterSurface
    // can skip its O(m_waterVertices) layer scan. All three Collect paths
    // (Fast, Tile, Tile2) go through this function, so the mark is
    // centralized here. The bounds check is defensive, callers already
    // validate, but a stray out-of-range layer would corrupt the array.
    if (textureLayer >= 0 && textureLayer < kMaxTerrainTextureLayers) {
        m_waterUsedLayers[textureLayer] = true;
    }

    // Phase 1.5: same uint8 packing as the terrain quad emission. v0.Fog
    // is in 0..200 from CalcFogLevel (clamped to FLimit, typically
    // 200) and the old shader divided it by 255, so the uint8 packing
    // matches byte-for-byte.
    // write directly to the flat array instead of push_back.
    TerrainVertex* dst = m_waterVertices.get() + m_waterVertexCount;
    dst[0] = {v0.v.x, v0.v.y, v0.v.z, uv[0].x, uv[0].y, layer,
              Light255ToByte(static_cast<float>(v0.Light)),
              Light255ToByte(v0.Fog),
              Float01ToByte(alpha0),
              Float01ToByte(fadeEnabled),
              Float01ToByte(fogColor0.x),
              Float01ToByte(fogColor0.y),
              Float01ToByte(fogColor0.z),
              0};
    dst[1] = {v1.v.x, v1.v.y, v1.v.z, uv[1].x, uv[1].y, layer,
              Light255ToByte(static_cast<float>(v1.Light)),
              Light255ToByte(v1.Fog),
              Float01ToByte(alpha1),
              Float01ToByte(fadeEnabled),
              Float01ToByte(fogColor1.x),
              Float01ToByte(fogColor1.y),
              Float01ToByte(fogColor1.z),
              0};
    dst[2] = {v2.v.x, v2.v.y, v2.v.z, uv[2].x, uv[2].y, layer,
              Light255ToByte(static_cast<float>(v2.Light)),
              Light255ToByte(v2.Fog),
              Float01ToByte(alpha2),
              Float01ToByte(fadeEnabled),
              Float01ToByte(fogColor2.x),
              Float01ToByte(fogColor2.y),
              Float01ToByte(fogColor2.z),
              0};
    m_waterVertexCount += 3;
}

void GLRenderer::CollectWaterTileFast(int x, int y, int r,
                                      float viewDistanceSq,
                                      float fadeStart, float fadeStartSq,
                                      float fadeEnd, float fadeEndSq)
{
    (void)r;
    (void)fadeStart;
    (void)fadeEnd;
    (void)fadeEndSq;

    if (x >= ctMapSize - 1 || y >= ctMapSize - 1 || x < 0 || y < 0) {
        return;
    }

    const unsigned short* fmapRow0 = FMap[y];
    const unsigned short* fmapRow1 = FMap[y + 1];
    if (!((fmapRow0[x] & fmWaterA) && (fmapRow0[x + 1] & fmWaterA) &&
          (fmapRow1[x] & fmWaterA) && (fmapRow1[x + 1] & fmWaterA))) {
        return;
    }

    const int textureLayer = WaterList[WMap[y][x]].tindex;
    if (textureLayer < 0 || textureLayer >= kMaxTerrainTextureLayers || !Textures[textureLayer]) {
        return;
    }

    const int localX = x - CCX + kViewGridCenter;
    const int localY = y - CCY + kViewGridCenter;
    if (localX < 0 || localY < 0 || localX + 1 >= kViewGridSize || localY + 1 >= kViewGridSize) {
        return;
    }

#ifdef GL_PERF_HOOKS
    if (CamSpin && !terrain_sweep::footprintRefreshed(localX, localY, 1)) {
        DoHalt("Stale water precache footprint");
    }
#endif
    const EPoint* vRow0 = &VMap2[localY][localX];
    const EPoint* vRow1 = &VMap2[localY + 1][localX];
    const EPoint& v00 = vRow0[0];
    const EPoint& v10 = vRow0[1];
    const EPoint& v01 = vRow1[0];
    const EPoint& v11 = vRow1[1];

    const float xx = (v00.v.x + v11.v.x) * 0.5f;
    const float yy = (v00.v.y + v11.v.y) * 0.5f;
    const float zz = (v00.v.z + v11.v.z) * 0.5f;

    if (std::fabs(xx * FOVK) > -zz + BackViewR) {
        return;
    }

    const float centerDistanceSq = xx * xx + yy * yy + zz * zz;
    if (centerDistanceSq > viewDistanceSq) {
        return;
    }

    const uint8_t fadeByte = (!m_isUnderwater && centerDistanceSq > fadeStartSq) ? 255 : 0;

    float a00 = Clamp01(v00.ALPHA / 255.0f);
    float a10 = Clamp01(v10.ALPHA / 255.0f);
    float a01 = Clamp01(v01.ALPHA / 255.0f);
    float a11 = Clamp01(v11.ALPHA / 255.0f);

    // Early-out if all water vertex alphas are zero, skip the
    // fog lookup and triangle validation for fully transparent water.
    if (a00 <= 0.0f && a10 <= 0.0f && a01 <= 0.0f && a11 <= 0.0f) {
        return;
    }

    // Fresnel water-surface alpha from below: when underwater, the water
    // surface is more transparent directly overhead (where you can see
    // the sky) and more opaque near the horizon (where light is
    // internally reflected).  Uses Schlick's Fresnel approximation.
    // For a flat water surface, the Fresnel effect depends on the camera's
    // pitch angle (how much you're looking up/down), not per-tile position.
    if (m_isUnderwater) {
        const float fresnel = m_underwaterFresnel;

        // Blend base alpha toward 1.0 based on Fresnel
        a00 = Clamp01(a00 + (1.0f - a00) * fresnel);
        a10 = Clamp01(a10 + (1.0f - a10) * fresnel);
        a01 = Clamp01(a01 + (1.0f - a01) * fresnel);
        a11 = Clamp01(a11 + (1.0f - a11) * fresnel);
    }

    const PackedFogRGB clearFog = GetCachedTerrainFogColorBytes(0);
    std::array<PackedFogRGB, 4> fogRgb{clearFog, clearFog, clearFog, clearFog};
    if (FOGON && !m_isUnderwater) {
        const auto* fogRow0 = FogsMap[y >> 1];
        const auto* fogRow1 = FogsMap[(y + 1) >> 1];
        const int fx0 = x >> 1;
        const int fx1 = (x + 1) >> 1;
        const auto colors = SmoothedTileFogColors(
            GetCachedTerrainFogColor(fogRow0[fx0]), GetCachedTerrainFogColor(fogRow0[fx1]),
            GetCachedTerrainFogColor(fogRow1[fx0]), GetCachedTerrainFogColor(fogRow1[fx1]));
        for (size_t corner = 0; corner < fogRgb.size(); ++corner) {
            const Vector3d& color = colors[corner];
            fogRgb[corner] = {Float01ToByte(color.x), Float01ToByte(color.y), Float01ToByte(color.z)};
        }
    }

    const EPoint* points[] = {&v00, &v10, &v01, &v11};
    const float alphas[] = {a00, a10, a01, a11};
    const bool fogActive = m_isUnderwater || FOGON;
    const float layer = static_cast<float>(textureLayer);
    TerrainVertex corners[4];
    for (size_t corner = 0; corner < 4; ++corner) {
        const EPoint& point = *points[corner];
        const PackedFogRGB color = fogRgb[corner];
        const uint8_t fog = fogActive ? Light255ToByte(static_cast<int>(point.Fog)) : uint8_t{0};
        corners[corner] = {point.v.x, point.v.y, point.v.z, 0.0f, 0.0f, layer,
                           Light255ToByte(point.Light), fog, Float01ToByte(alphas[corner]),
                           fadeByte, color.r, color.g, color.b, 0};
    }

    auto emitTri = [&](const std::array<int, 3>& indices, bool second) {
        const auto& uv = TerrainUV::Get(false, second, 0);
        TerrainVertex* dst = m_waterVertices.get() + m_waterVertexCount;
        for (size_t i = 0; i < indices.size(); ++i) {
            dst[i] = corners[indices[i]];
            dst[i].u = uv[i].x;
            dst[i].v = uv[i].y;
        }
        m_waterVertexCount += 3;
        m_waterUsedLayers[textureLayer] = true;
    };

    if (a00 > 0.0f || a10 > 0.0f || a11 > 0.0f) {
        if (IsWaterTriangleValid(v00, v10, v11, BackViewR)) {
            emitTri({0, 1, 3}, false);
        }
    }

    if (a00 > 0.0f || a11 > 0.0f || a01 > 0.0f) {
        if (IsWaterTriangleValid(v00, v11, v01, BackViewR)) {
            emitTri({0, 3, 2}, true);
        }
    }
}

void GLRenderer::RenderWater()
{
    if (!NeedWater) {
        return;
    }

    // Water vertices were already collected during the unified ring walk
    // in RenderGround().  Only the GL draw call remains here, it must
    // stay after the model/shadow passes for correct alpha blending order.
    RenderWaterSurface();
}

void GLRenderer::RenderWCircles()
{
    // Water circles are wave ripples spawned by wading dinosaurs, the player,
    // and projectile impacts. They are full 3D morphed models (WCircleModel),
    // not 2D circles, so we use the model pipeline with CreateMorphedModel.
    // The D3D/3DFX legacy renderers call RenderWCircles() from inside their
    // own RenderWater() and use additive blending. We follow the same pattern
    // by routing through the IRenderer hook and drawing with additive=true.
    // See the removed D3D/3DFX renderers for the reference implementations
    // (recoverable from git history).

    if (WCCount <= 0) {
        return;
    }

    Vector3d rpos;
    for (int c = 0; c < WCCount; c++) {
        TWCircle* wptr = &WCircles[c];
        rpos.x = wptr->pos.x - CameraX;
        rpos.y = wptr->pos.y - CameraY;
        rpos.z = wptr->pos.z - CameraZ;

        // Distance cull against ctViewR (matches D3D/3DFX ring-based cull).
        const float r = static_cast<float>(MAX(fabs(rpos.x), fabs(rpos.z)));
        int ri = -1 + static_cast<int>(r / 256.0f + 0.4f);
        if (ri < 0) ri = 0;
        if (ri > ctViewR) continue;

        rpos = RotateVector(rpos);

        // Frustum cull against BackViewR (matches D3D/3DFX cone test).
        if (rpos.z > BackViewR) continue;
        if (fabs(rpos.x) > -rpos.z + BackViewR) continue;
        if (fabs(rpos.y) > -rpos.z + BackViewR) continue;

        // Alpha fades from ~52 down to 0 as FTime advances from 0 to 2000.
        // D3D: GlassL = 255 - (2000 - FTime) / 38   => baseAlpha = (255 - GlassL) / 255
        // i.e. the alpha is exactly the same expression the shader reads from GlassL.
        GlassL = 255 - (2000 - wptr->FTime) / 38;

        // Fix: the GL model path derives the per-item alpha from
        // m_modelDistanceAlpha, NOT GlassL, so feed the ripple's intended
        // fade (baseAlpha = (255 - GlassL) / 255, i.e. ~0.21 -> 0) into it.
        // Without this the ripple rendered at the stale distance alpha (~1.0),
        // producing a harsh solid white disc instead of a soft fading ring.
        m_modelDistanceAlpha = std::max(0.0f, (255.0f - static_cast<float>(GlassL)) / 255.0f);

        CreateMorphedModel(WCircleModel.mptr.get(), &WCircleModel.Animation[0],
                           static_cast<int>(wptr->FTime), wptr->scale);

        // Build the draw item directly with additive=true. We can't go through
        // RenderModelClip / RenderModelClipWater because the public IRenderer
        // overrides don't expose the additive flag (other renderers don't need it).
        ModelDrawItem& item = PrepareWorldModelItemSlot();
        const bool closeEnough = fabs(rpos.z) + fabs(rpos.x) < 1000.0f;
        if (!BuildModelDrawItem(item, WCircleModel.mptr.get(),
                                rpos.x, rpos.y, rpos.z, 250, 0, 0, CameraBeta,
                                false, false, closeEnough, /*additive=*/true)) {
            continue;
        }
        item.texture = UploadModelTexture(WCircleModel.mptr.get());
        if (!item.texture) {
            continue;
        }
        CommitWorldModelItem();
    }

    GlassL = 0;  // reset for subsequent pass

    // Drain the water-circle items we just queued with additive blending.
    // m_worldModelItems should only contain water circles at this point:
    // RenderGround() clears it at the start of the frame, and RenderModelsList()
    // (which calls RenderWorldModels()) already drained it before we got here.
    RenderWorldModels();
}
#endif // _gl
