// ==========================================================================
// GLRenderer.h: OpenGL 3.3 Core Profile renderer for Carnivores 2 ME
// ==========================================================================

#ifndef GLRENDERER_H
#define GLRENDERER_H

#pragma once

#include "Renderer/IRenderer.h"
#include "Core/TerrainMip.h"
#include "Core/ShadowProjection.h"
#include "Core/NightPresentation.h"
#include "Core/UniformValueCache.h"
#include "glad/glad.h"
#include "Renderer/GLShader.h"
#include "Renderer/GLPerf.h"
#include "Renderer/GLUtils.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

class GLRenderer : public IRenderer {
public:
    GLRenderer();
    ~GLRenderer() override;

    bool Initialize() override;
    void Shutdown() override;

    bool CreateContext();
    void DestroyContext();

    void DrawFrame(const RenderFrameContext& ctx) override;
    void DrawScene() override;
    void DrawPostObjects() override;

    void RegisterTexture(TEXTURE* tptr) override;
    void RegisterPicture(TPicture* pptr) override;
    void ReleaseModelTextures(const TModel* mptr) override;
    void ResetTerrainTextureCache() override;
    void ClearLevelTextureCache() override;

    void ClearVideoBuf() override;
    void WaitRetrace() override;
    void PostProcess() override;

    void DrawTPlane(bool clip) override;
    void DrawTPlaneClip(bool clip) override;
    void DrawHMap() override;

    void RenderModel(TModel* mptr, float x0, float y0, float z0,
                     int light, int vt, float al, float bt) override;
    void RenderModelClip(TModel* mptr, float x0, float y0, float z0,
                         int light, int vt, float al, float bt) override;
    void RenderModelClipWater(TModel* mptr, float x0, float y0, float z0,
                              int light, int vt, float al, float bt) override;
    void RenderModelClipPhongMap(TModel* mptr, float x0, float y0, float z0,
                                 float al, float bt);
    void RenderModelClipEnvMap(TModel* mptr, float x0, float y0, float z0,
                               float al, float bt);
    void RenderNearModel(TModel* mptr, float x0, float y0, float z0,
                         int light, int vt, float al, float bt) override;

    void RenderCharacter(TCharacter* cptr) override;
    void RenderExplosion(int index) override;
    void RenderShip() override;
    void RenderPlayer(int index) override;
    void RenderSkyPlane() override;
    void RenderWCircles() override;

    void DrawPicture(int x, int y, TPicture& pic) override;
    void DrawScaledPicture(int x, int y, int w, int h, TPicture& pic) override;
    void DrawTrophyText(int x, int y) override;
    void RenderHealthBar() override;
    void Render_Cross(int x, int y) override;
    void Render_LifeInfo(int index) override;

    void SetVideoMode(int w, int h) override;
    void SetFullScreen() override;
    bool IsSoftwareStyle() const override;

    void RenderGround();
    void RenderProjectedShadows();
    void RenderWater();
    void RenderObject(int x, int y);
    void RenderMappedObject(int x, int y);
    void RenderModelsList();
    void RenderBMPModel(TBMPModel* mptr, float x0, float y0, float z0, int light);
    void Render3DHardwarePosts();
    void RenderCircle(float cx, float cy, float z, float R, uint32_t RGBA, uint32_t RGBA2);
    void RenderElements();

    bool IsGpuTerrainActive() const;
    bool PrepareGpuTerrainFrame(const void* waterWaveCache);

private:
    float CharacterCullRadius(const TCharacter& character) const;
    bool SphereOutsideView(const Vector3d& viewPosition, float radius) const;

    // Packed terrain vertex (Phase 1.5). 32 bytes total (was 48).
    //   offset  0: vec3  aPos                    (12 bytes): attribute 0, float
    //   offset 12: vec2  aTexCoord                ( 8 bytes), attribute 1, float
    //   offset 20: float aLayer                   ( 4 bytes), attribute 2, float
    //   offset 24: vec4  aLightFogAlpha           ( 4 bytes), attribute 3, uint8 normalized
    //                 .x = light, .y = fog, .z = alpha, .w = water fade enable for water verts
    //   offset 28: vec3  aFogColor                ( 3 bytes), attribute 4, uint8 normalized
    //   offset 31: 1 byte explicit padding to round the vertex up to 32 bytes
    struct TerrainVertex {
        float    x, y, z;          // 12
        float    u, v;             //  8
        float    layer;            //  4
        uint8_t  light;            //  1 (vec4.x)
        uint8_t  fog;              //  1 (vec4.y)
        uint8_t  alpha;            //  1 (vec4.z)
        uint8_t  _pad1;            //  1 (vec4.w)
        uint8_t  fogR;             //  1 (vec3.x)
        uint8_t  fogG;             //  1 (vec3.y)
        uint8_t  fogB;             //  1 (vec3.z)
        uint8_t  _pad2;            //  1  (pad to 32)
    };
    static_assert(sizeof(TerrainVertex) == 32, "TerrainVertex must stay 32 bytes (Phase 1.5)");

    // Packed model vertex (Phase 1.4). 32 bytes total (was 48).
    //   offset  0: vec3  aPos                    (12 bytes): attribute 0, float
    //   offset 12: vec2  aTexCoord                ( 8 bytes), attribute 1, float
    //   offset 20: vec4  aLightFogAlphaCutout     ( 4 bytes), attribute 2, uint8 normalized
    //                 .x = light, .y = fog, .z = alpha, .w = cutout
    //   offset 24: vec3  aFogColor                ( 3 bytes), attribute 3, uint8 normalized
    //   offset 27: 5 bytes explicit padding to round the vertex up to 32 bytes
    struct ModelVertex {
        float    x, y, z;          // 12
        float    u, v;             //  8
        uint8_t  light;            //  1 (vec4.x)
        uint8_t  fog;              //  1 (vec4.y)
        uint8_t  alpha;            //  1 (vec4.z)
        uint8_t  cutout;           //  1 (vec4.w)
        uint8_t  fogR;             //  1 (vec3.x)
        uint8_t  fogG;             //  1 (vec3.y)
        uint8_t  fogB;             //  1 (vec3.z)
        uint8_t  _pad[5];          //  5  (pad to 32)
    };
    static_assert(sizeof(ModelVertex) == 32, "ModelVertex must stay 32 bytes (Phase 1.4)");

    // 2.17: draws a batched set of element octagons in one call (see GLRenderer.cpp).
    void DrawElementBatch(const std::vector<ModelVertex>& batch);
    // 2.17: appends one element octagon to `out` using the same geometry/colour/depth
    // math as RenderCircle(); shared by DrawElementBatch and the per-element fallback.
    static void BuildElementOctagon(std::vector<ModelVertex>& out, float cx, float cy, float z,
                                    float R, uint32_t RGBA, uint32_t RGBA2);

    // Phase 1.4 conversion helpers: float [0,1] / float [0,255] -> uint8.
    // Drivers normalize the uint8 attribute back to [0,1] in the vertex
    // shader, so the shader sees the same values as the old float layout.
    static inline uint8_t Float01ToByte(float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    static inline uint8_t Light255ToByte(float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f);
    }
    static inline uint8_t Light255ToByte(int value) {
        return static_cast<uint8_t>(std::clamp(value, 0, 255));
    }
    struct PackedFogByte {
        uint8_t amount;
        uint8_t r;
        uint8_t g;
        uint8_t b;
    };
    static inline uint8_t CutoutToByte(bool on) {
        return on ? 255 : 0;  // normalized to 1.0 or 0.0; shader alpha-tests when vCutout > 0.5
    }

    struct ModelDrawItem {
        GLuint texture;
        float distance;
        bool additive;  // true => draw with GL_BLEND_FUNC(SRC_ALPHA, ONE), no depth write
        std::vector<ModelVertex> opaqueVertices;
        std::vector<ModelVertex> cutoutVertices;
        std::vector<ModelVertex> transparentVertices;
    };

    // Phase 2.1+2.3: per-instance data layout for geometry instancing.
    // GLSL mat4(col0,col1,col2,col3) takes COLUMN vectors, so the four
    // vec4 attributes must be the columns of the view-from-model matrix.
    //   attribute 4: vec4 aWorldCol0    (offset  0): matrix column 0
    //   attribute 5: vec4 aWorldCol1    (offset 16), matrix column 1
    //   attribute 6: vec4 aWorldCol2    (offset 32), matrix column 2
    //   attribute 7: vec4 aWorldCol3    (offset 48), matrix column 3
    //   attribute 8: vec4 aInstanceLight (offset 64): .x = base light; .yzw = pocket fog colour
    //   attribute 9: vec4 aInstanceFlags (offset 80): .x = orientation; .y = fogGrad; .z = fogBase; .w = alpha
    //   attributes 10-13: four vec4 ground-light rows (offset 96), 4x4 VMap samples
    //   attribute 14: vec4 aGroundParams (offset 160): .x = enabled; .yz = centre from sample-grid origin
    // Total: 176 bytes per instance, 16-byte aligned.
    //
    // Vertex shader usage:
    //   mat4 iWorld = mat4(aWorldCol0, aWorldCol1, aWorldCol2, aWorldCol3);
    //   gl_Position = uProjection * iWorld * vec4(aPos, 1.0);
    struct ModelInstance {
        float worldCol0[4];     // 16
        float worldCol1[4];     // 16
        float worldCol2[4];     // 16
        float worldCol3[4];     // 16
        float instanceLight[4]; // 16: .x = base light; .yzw = pocket fog colour
        float instanceFlags[4]; // 16: .x = orientation; .yzw = fog gradient/base + alpha
        float groundLight[16];  // 64: normalized 4x4 VMap samples, row-major
        float groundParams[4];  // 16: .x = enabled; .yz = object centre from sample-grid origin
    };
    static_assert(sizeof(ModelInstance) == 176, "ModelInstance must stay 176 bytes");

    // Phase 2.2: static mesh vertex (data that's truly static per-model:
    // positions in model space, pre-baked UVs, a face-baked normal, and the
    // four legacy model-orientation light variants generated by CalcLights).
    //   attribute 0: vec3 aPos             (12 bytes): model space
    //   attribute 1: vec3 aNormal          (12 bytes), face normal, baked at upload
    //   attribute 2: vec2 aTexCoord        ( 8 bytes), pre-baked UV
    //   attribute 3: vec4 aVertexLight     (16 bytes), signed 0..3 VLight offsets in legacy 0..255 units
    //   attribute 15: float aFaceFlags      ( 4 bytes), per-face cutout and culling bits
    // Total: 52 bytes per vertex. The normal is the face
    // normal (flat-shaded); per-vertex smooth shading requires sharing
    // vertices between faces, which is a later optimization.
    struct StaticMeshVertex {
        float x, y, z;      // 12
        float nx, ny, nz;   // 12
        float u, v;         //  8
        float light[4];     // 16
        float faceFlags;    //  4: bit 0 = alpha test, bit 1 = cull by facing
    };
    static_assert(sizeof(StaticMeshVertex) == 52, "StaticMeshVertex must stay 52 bytes");

    // Phase 2.2: per-model location in the global static VBO/IBO.
    // The static VBO and IBO hold ALL uploaded models concatenated.
    // The model's vertices occupy VBO[baseVertex .. baseVertex+vertexCount).
    // The model's indices occupy IBO[baseIndex .. baseIndex+indexCount)
    // and the index values reference the VBO from the global origin
    // (i.e. index k references VBO[k], so model B's first index is
    //  (A's vertex count), not 0).
    struct StaticMeshEntry {
        uint32_t baseVertex = 0;  // VBO offset of first vertex (in vertices)
        uint32_t baseIndex = 0;   // IBO offset of first index (in indices)
        uint32_t vertexCount = 0; // number of vertices in the VBO
        uint32_t indexCount = 0;  // number of indices in the IBO
        bool needsFaceCull = false; // sfDarkBack or sfNeedVC
        bool hasTransparent = false; // Phase 2.3: model has sfTransparent blended faces
        float minX = 0.0f, maxX = 0.0f; // model-space footprint used by bounded ground-light instancing
        float minY = 0.0f;
        float minZ = 0.0f, maxZ = 0.0f;
        unsigned int lastVertexUploadTime = 0; // animated scenery updates its shared mesh once per frame
    };

    bool InitGLState();
    void LoadGLExtensions();
    bool InitializeTerrainPipeline();
    void ShutdownTerrainPipeline();
    bool InitializeModelPipeline();
    void ShutdownModelPipeline();
    bool InitializeInstancingPipeline();
    void ShutdownInstancingPipeline();
    bool InitializeStaticMeshPipeline();
    void ShutdownStaticMeshPipeline();
    // Phase 2.2: safe to call every frame, the first call for a model uploads
    // it, later calls are a cache hit.
    StaticMeshEntry UploadStaticMesh(TModel* mptr);
    const StaticMeshEntry* GetStaticMeshEntry(const TModel* mptr) const;
    void BuildStaticMeshVertices(std::vector<StaticMeshVertex>& vertices, const TModel* mptr) const;
    void UpdateAnimatedStaticMesh(TModel* mptr);
    // Two RGBA8 texels per expanded vertex: light/fog/r/g, b/visible/0/0.
    // Slots 0..kGlobalGroundLightSlots-1 (64 KiB) are reserved for the 256x256
    // even-stride VMap.Light grid consumed by oversized ofGRNDLIGHT instances.
    struct ExactShade { uint8_t light, fog, r, g, b, visible, pad0, pad1; };
    static_assert(sizeof(ExactShade) == 8, "Exact shading must occupy two RGBA8 texels");
    static constexpr size_t kGlobalGroundLightSlots = 8192;
    std::vector<ExactShade> m_exactShades;
    bool m_needGlobalGroundLight = false;
    int m_groundLightMinRow = 256;
    int m_groundLightMaxRow = -1;
    int m_groundLightMinCol = 256;
    int m_groundLightMaxCol = -1;
    // Single-threaded placement scratch; contents never escape preparation.
    std::vector<Vector3d> m_exactPositionScratch;
    std::vector<ExactShade> m_exactVertexScratch;
#ifdef GL_PERF_HOOKS
    std::map<const TModel*, unsigned> m_exactValidated;
#endif
    GLuint m_exactShadeBuffer = 0, m_exactShadeTexture = 0;
    GLint m_exactShadeLimit = 0;
    // Shared GPU level-map textures and pocket-fog / terrain UBOs (bindings 1 & 2).
    GLuint m_hmapTexture = 0;
    GLuint m_fogsMapTexture = 0;
    GLuint m_lmapTexture = 0;
    GLuint m_tmapTexture = 0;
    GLuint m_fmapTexture = 0;
    GLuint m_wmapTexture = 0;
    GLuint m_cloudDeltaTexture = 0;
    GLuint m_waterWaveTexture = 0;
    GLuint m_gpuFogUBO = 0;
    GLuint m_gpuTerrainUBO = 0;
    bool m_levelMapTexturesValid = false;
    bool m_needGpuPocketFog = false;
    int m_gpuFogLastTime = -1;
    float m_gpuFogLastSunLight = -1.0f;
    bool m_gpuFogTableDirty = true;
    bool m_waterListUBODirty = true;
    int m_cloudDeltaLastTime = -1;
    bool m_cloudDeltaLastEnabled = false;
    int m_waterWaveLastTime = -1;
    float m_waterWaveLastAmp1 = -1.0f;
    float m_waterWaveLastAmp2 = -1.0f;
    float m_waterWaveLastAmp3 = -1.0f;
    float m_waterWaveLastSpeed = -1.0f;
    const void* m_waterWaveCachePtr = nullptr;
    static constexpr int kGpuFogEntries = 256;
    std::array<float, 8 + kGpuFogEntries * 8> m_gpuFogStaging{};
    std::array<float, 1064> m_gpuTerrainStaging{};
    void InitializeLevelMapResources();
    void ShutdownLevelMapResources();
    void InvalidateLevelMapResources();
    void EnsureLevelMapTexturesUploaded();
    void UpdateGpuPocketFogUBO();
    void UpdateCloudDeltaTexture();
    void UpdateWaterWaveTexture();
    void UpdateGpuTerrainUBO();
    bool PopulateExactShadeInstance(ModelInstance& instance, const StaticMeshEntry& mesh,
                                    TModel* model, const Vector3d& pos, float fi);
    bool PopulateGroundLightInstance(ModelInstance& instance,
                                     const StaticMeshEntry& mesh,
                                     int worldCenterX,
                                     int worldCenterZ,
                                     int orientation) const;
    bool PopulateGlobalGroundLightInstance(ModelInstance& instance,
                                           const StaticMeshEntry& mesh,
                                           int worldCenterX,
                                           int worldCenterZ,
                                           float worldBaseY,
                                           int orientation);
    void EnsureStaticMeshCapacity(size_t vertexBytes, size_t indexBytes);
    void UpdatePerFrameUBO();
    void UpdatePerFrameUBO(const std::array<float, 16>& projection,
                           float waterAlphaEnabled = 0.0f,
                           float waterAlphaFadeStart = 0.0f,
                           float waterAlphaFadeEnd = 0.0f,
                           float waterAlphaFadeStep = 765.0f);
    void EnsurePerFrameUBO();
    void SetWaterAlphaFade(float enabled, float fadeStart, float fadeEnd, float fadeStep);
    void BeginTerrainFrame();
    void BeginWaterFrame();
    void RenderTerrain();
    void RenderWaterSurface();
    void RenderWorldModels();
    // Step 2: Apply model distance fade using CalcTerrainAlpha (smoothstep).
    // Sets m_modelDistanceAlpha and clears GlassL for legacy compatibility.
    void ApplyModelDistanceFade(const Vector3d& rpos);
    // Appends a character's projected shadow mesh to the current batch.
    void BuildCharacterShadowMesh(const TCharacter& character, float alpha);
    void DrawProjectedShadowBatch();
    void DrawVertexBatch(const TerrainVertex* vertices, size_t count, const char* drawScopeName);
    GLuint UploadModelTexture(TModel* mptr);
    GLuint UploadBMPModelTexture(TBMPModel* mptr);
    GLuint UploadPictureTexture(const TPicture& pic);
    bool BuildModelEffectVertices(std::vector<ModelVertex>& outVertices,
                                  TModel* mptr,
                                  float x0,
                                  float y0,
                                  float z0,
                                  float al,
                                  float bt,
                                  int flagMask,
                                  const Vector3d& fogColor) const;
    // One viewmodel effect overlay (env map / specular): same mesh, near
    // depth slice and night kind; texture, vertex colour and flag mask differ.
    void DrawModelEffectOverlay(TModel* mptr, float x0, float y0, float z0,
                                float al, float bt, unsigned int& textureCache,
                                const TPicture& picture, int effect,
                                const Vector3d& color);
    bool BuildModelDrawItem(ModelDrawItem& outItem,
                            TModel* mptr,
                            float x0,
                            float y0,
                            float z0,
                            int light,
                            int vt,
                            float al,
                            float bt,
                            bool waterClipped,
                            bool disableFog,
                            bool clippedVariant,
                            bool additive) const;
    // tintByFogColor marks an additive weapon effect overlay (phong/env-map).
    // The shader uses it to attenuate the overlay with the camera-in-fog
    // envelope instead of mixing the fog colour into it a second time, the
    // body pass underneath already carries that blend (see shaders/model.frag).
    // `worldLit` selects whether this draw participates in world-only effects
    // (the flashlight beam in particular). It defaults to true because almost
    // every caller draws world geometry; pass false for draw paths that borrow
    // the model program for something that is not part of the world, shadows,
    // the near-model viewmodel and its Phong/env overlays. Those all sit a few
    // hundred units from the eye, so leaving the beam enabled would light them
    // at point-blank range and wash them out.
    void DrawModelVertices(GLuint texture,
                           const std::vector<ModelVertex>& vertices,
                           const std::array<float, 16>& projection,
                           bool depthTest,
                           bool enableBlend,
                           bool additive,
                           bool tintByFogColor = false,
                           bool worldLit = true,
                           NightDrawKind nightKind = NightDrawKind::World,
                            bool projectedShadows = false);
    void EnsureTerrainTextureArray();
    void UploadTerrainLayer(int layer, const TEXTURE& texture);
    void CollectTerrainTile(int x, int y, int r,
                            float fadeStart, float fadeStartSq, float fadeEnd);
    // Phase 2: 2x2 chunked collection.  Reads a shared 3x3 grid of VMap
    // corners (9 reads for 4 tiles vs 16) and shared per-corner fog/alpha,
    // then emits the visible child tiles. Falls back to individual calls
    // when the block crosses a map/view-grid edge.
    void CollectTerrainChunk2x2(int x, int y,
                                float fadeStart, float fadeStartSq, float fadeEnd);
    void RebuildOversizedObjectPlacements();
    void CollectOversizedMapObjects();
    // The 1x1 and 2x2 paths share geometric culling before fog/alpha work,
    // then share alpha culling and emission once those attributes are ready.
    bool PassesTerrainTileGeometricCull(float backR, float viewDistanceSq,
                                        const EPoint& v00, const EPoint& v10,
                                        const EPoint& v01, const EPoint& v11);
    void EmitVisibleTerrainTile(int x, int y,
                                const EPoint& v00, const EPoint& v10,
                                const EPoint& v01, const EPoint& v11,
                                const Vector3d& fog00, const Vector3d& fog10,
                                const Vector3d& fog01, const Vector3d& fog11,
                                float alpha00, float alpha10,
                                float alpha01, float alpha11);
    // Fast water tile collection: precomputed constants + squared-distance
    // alpha ramp + single FogsMap lookup per tile (~1ms saved at max dist).
    void CollectWaterTileFast(int x, int y, int r,
                              float viewDistanceSq,
                              float fadeStart, float fadeStartSq,
                              float fadeEnd, float fadeEndSq);
    void AppendWaterTriangle(const EPoint& v0,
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
                             float fadeEnabled = 0.0f);
    static std::array<float, 16> BuildLegacyProjection();
    static Vector3d GetCurrentFogColor();
    static Vector3d GetFogColorForMapPoint(int mapX, int mapY);
    static Vector3d GetFogColorForMapPoint(int fogIndex);  // Phase 2.x: fogIndex overload avoids duplicate FogsMap lookup
    // Terrain and water collection repeatedly request the same small set of
    // fog-volume colours during one frame. Cache the resolved colour by fog
    // index after the first lookup; the cache is reset in BeginTerrainFrame.
    struct PackedFogRGB {
        uint8_t r;
        uint8_t g;
        uint8_t b;
    };
    void ResolveTerrainFogColor(int fogIndex);
    Vector3d GetCachedTerrainFogColor(int fogIndex)
    {
        if (fogIndex < 0 || fogIndex >= static_cast<int>(m_terrainFogColorCache.size())) {
            fogIndex = 0;
        }
        const size_t index = static_cast<size_t>(fogIndex);
        if (!m_terrainFogColorValid[index]) {
            ResolveTerrainFogColor(fogIndex);
        }
        return m_terrainFogColorCache[index];
    }
    PackedFogRGB GetCachedTerrainFogColorBytes(int fogIndex)
    {
        if (fogIndex < 0 || fogIndex >= static_cast<int>(m_terrainFogColorBytes.size())) {
            fogIndex = 0;
        }
        const size_t index = static_cast<size_t>(fogIndex);
        if (!m_terrainFogColorValid[index]) {
            ResolveTerrainFogColor(fogIndex);
        }
        return m_terrainFogColorBytes[index];
    }
    static Vector3d DecodeFogColor(int rgb);
    static bool IsWaterTriangleValid(const EPoint& v0, const EPoint& v1, const EPoint& v2, float backR);
    static float CalcWaterAlpha(const EPoint& vertex, float centerDistanceSq, float fadeStart, float fadeStartSq, float fadeEnd);
    static float Clamp01(float value);
    static unsigned int Expand1555to8888(unsigned short c);

    HWND m_hwnd = nullptr;
    HDC m_hdc = nullptr;
    HGLRC m_hrc = nullptr;
    GLuint m_shadowStencilMask = 0;
    bool m_Initialized = false;

    GLShader m_terrainShader;
    GLint m_locTerrainCamFogColor = -1;
    GLint m_locTerrainCamFogAmount = -1;
    GLShader m_gpuTerrainShader;
    GLuint m_gpuTerrainVAO = 0;
    GLuint m_gpuTerrainTemplateVBO = 0;
    GLuint m_gpuTerrainTemplateIBO = 0;
    GLuint m_gpuTerrainChunkVBO = 0;
    GLint m_locGpuTerrainPassMode = -1;
    GLint m_locGpuTerrainSunDir = -1;
    GLint m_locGpuTerrainSunVis = -1;
    GLint m_locGpuTerrainFogScatter = -1;
    GLint m_locGpuTerrainCamFogColor = -1;
    GLint m_locGpuTerrainCamFogAmount = -1;
    struct TerrainChunkMeta {
        float minY = 0.0f;
        float maxY = 0.0f;
        float minWaterY = 0.0f;
        float maxWaterY = 0.0f;
        float maxObjectBoundR = 0.0f;
        bool hasWater = false;
        bool hasFog = false;
        std::vector<Vector2di> objects;
    };
    struct ChunkInstance {
        float originX = 0.0f;
        float originY = 0.0f;
    };
    static constexpr int kTerrainChunkSize = 16;
    static constexpr int kTerrainChunkDim = ctMapSize / kTerrainChunkSize; // 64
    std::array<TerrainChunkMeta, kTerrainChunkDim * kTerrainChunkDim> m_terrainChunks{};
    bool m_terrainChunksValid = false;
    std::vector<ChunkInstance> m_visibleTerrainChunks;
    std::vector<ChunkInstance> m_visibleWaterChunks;
    std::vector<uint16_t> m_visibleObjectChunks;
    bool InitializeGpuTerrainPipeline();
    void ShutdownGpuTerrainPipeline();
    void EnsureTerrainChunkGridBuilt();
    void RenderGroundGpu();
    void RenderTerrainGpu();
    void RenderWaterGpu();
    unsigned int m_terrainVAO = 0;
    unsigned int m_terrainVBO = 0;
    unsigned int m_terrainIBO = 0;
    unsigned int m_terrainTextureArray = 0;
    // Number of 4-vertex quads the shared terrain index buffer can address.
    // Index data is {0,1,2,0,2,3} offset by 4 per tile, so one static upload
    // serves every view distance until the tile count grows past it.
    size_t m_terrainIBOCapacityTiles = 0;

    // P-G1.4: optional persistent-mapped stream buffer for terrain/water.
    // Falls back to orphan + subdata when GL 4.4/ARB_buffer_storage is absent.
    bool m_usePersistentTerrainVBO = false;
    void* m_terrainMappedPtr = nullptr;
    size_t m_terrainStreamSliceVertices = 0;
    size_t m_terrainStreamSliceBytes = 0;
    static constexpr size_t kTerrainStreamSlices = 6; // terrain+water over a 3-frame ring
    std::array<GLsync, kTerrainStreamSlices> m_terrainStreamFences{};
    size_t m_terrainStreamNextSlice = 0;
    TerrainVertex* m_terrainWritePtr = nullptr;
    size_t m_terrainWriteCapacity = 0;
    size_t m_terrainActiveSlice = 0;
    bool m_terrainWritingDirect = false;
    static constexpr size_t kTerrainStageVertices = 256; // 8 KiB L1-resident burst buffer
    TerrainVertex m_terrainStage[kTerrainStageVertices]{};
    size_t m_terrainStageCount = 0;
    void FlushTerrainStage();
    bool InitializeTerrainPersistentMapping(size_t sliceVertices);
    void ShutdownTerrainPersistentMapping();
    bool EnsureTerrainStreamCapacity(size_t neededVertices);
    void EnsureTerrainIndexCapacity(size_t tileCount);
    void ConfigureTerrainVertexAttributes();

    GLShader m_modelShader;
    unsigned int m_modelVAO = 0;
    unsigned int m_modelVBO = 0;
    GLuint m_shadowEBO = 0;

    // Phase 2.3: instanced model shader for geometry instancing.
    // The instanced shader takes per-vertex position/UV from the static
    // mesh VBO and per-instance world matrix + light + flags from the
    // instance VBO. Synchronized animated scenery updates each shared mesh
    // once per frame, then all of its placements remain instanced. One
    // glDrawElementsInstanced per (mesh, texture, pass)
    // replaces hundreds of per-object draw calls.
    // The VAO used for instanced draws is m_instanceVAO (created in
    // InitializeInstancingPipeline, which pairs the static VBO attributes
    // with the per-instance VBO).
    GLShader m_instancedModelShader;

    // Phase 2.3: per-instance tracking for instanced draws.
    // Each entry corresponds to one ModelInstance in m_instanceData.
    struct InstanceInfo {
        const TModel* model;   // key for static mesh lookup
        GLuint texture;        // GL texture handle
    };
    std::vector<InstanceInfo> m_instanceInfo;

    // Scratch records used to reorder opaque/cutout instances without ever
    // separating the per-instance data from its (model, texture) key.
    struct InstanceGroup {
        const TModel* model;
        GLuint texture;
        uint32_t instanceStart;
        uint32_t instanceCount;
    };
    std::vector<uint32_t> m_instanceOrderScratch;
    std::vector<ModelInstance> m_instanceSortedData;
    std::vector<InstanceInfo> m_instanceSortedInfo;
    std::vector<InstanceGroup> m_instanceGroupsScratch;

    // Phase 2.3: instanced model rendering function.
    void RenderInstancedModels();

    // Phase 2.1: per-instance data plumbing for geometry instancing.
    // Phase 2.3: now actively used. The instance VBO holds per-instance
    // world matrix + light + flags. The instance VAO binds the static
    // mesh VBO (per-vertex) and instance VBO (per-instance, divisor=1).
    unsigned int m_instanceVBO = 0;
    unsigned int m_instanceVAO = 0;

    // Per-frame instance array. Filled in 2.3; declared here so the
    // vector's backing storage lives for the whole program (avoid
    // per-frame heap churn once 2.3 starts using it).
    std::vector<ModelInstance> m_instanceData;

    // Phase 2.2: static mesh infrastructure. The static VBO and IBO
    // hold every unique TModel*'s data concatenated. Uploaded lazily
    // by the per-call hook in the RenderModel* family; cached in
    // m_staticMeshCache by TModel* pointer. The m_staticMeshNext*Offset
    // cursors track the next free slot in each buffer; they reset to
    // 0 when EnsureStaticMeshCapacity grows the buffer (which also
    // clears the cache, forcing all models to re-upload).
    unsigned int m_staticMeshVBO = 0;
    unsigned int m_staticMeshIBO = 0;
    size_t m_staticMeshVBOCapacity = 0;
    size_t m_staticMeshIBOCapacity = 0;
    uint32_t m_staticMeshNextVertexOffset = 0;
    uint32_t m_staticMeshNextIndexOffset = 0;
    std::map<const TModel*, StaticMeshEntry> m_staticMeshCache;
    // Direct per-slot cache for terrain map objects.  MObjects[ob] is stable
    // for a level, so a surviving placement can skip the std::map lookups in
    // UploadStaticMesh/UploadModelTexture.  Invalidated whenever either
    // backing cache (or the GPU buffers behind them) is cleared.
    std::array<const TModel*, 256> m_mapObjCachedModel{};
    std::array<StaticMeshEntry, 256> m_mapObjCachedMesh{};
    std::array<GLuint, 256> m_mapObjCachedTex{};
    void InvalidateMapObjectCache();
    std::vector<StaticMeshVertex> m_animatedMeshScratch; // reused by once-per-model animation uploads
    // Phase 1.11: last-bound model texture, used to skip redundant
    // glBindTexture calls when consecutive buckets share a texture
    // (which is the common case after Phase 1.7's bucket sort).
    GLuint m_lastBoundModelTexture = 0;
    unsigned int m_whiteTexture = 0;  // 1x1 white texture for flat-color rendering
    unsigned int m_phongTexture = 0;
    unsigned int m_envTexture = 0;

    // Cached uniform locations (Phase 1.6, 1.9): set once at Initialize();
    // eliminates per-draw glGetUniformLocation lookups.
    int m_locModelTexture = -1;        // model shader: uModelTexture sampler
    int m_locModelTint = -1;           // model shader: uTintByFogColor
    int m_locModelCamFogColor = -1;    // model shader: uCamFogColor
    int m_locModelCamFogAmount = -1;   // model shader: uCamFogAmount
    int m_locInstancedExactShade = -1;      // instanced shader: uExactShade
    int m_locInstancedExactBaseVertex = -1; // instanced shader: uExactBaseVertex
    int m_locInstancedCamFogColor = -1;     // instanced shader: uCamFogColor
    int m_locInstancedCamFogAmount = -1;    // instanced shader: uCamFogAmount
    int m_locInstancedUseGpuGroundLight = -1; // instanced shader: uUseGpuGroundLight
    int m_locInstancedCloudsOn = -1;        // instanced shader: uCloudsOn
    int m_locSkyTexture = -1;          // sky shader: uSkyTexture
    int m_locSkyViewport = -1;         // sky shader: uViewport
    int m_locSkyVideoCenter = -1;      // sky shader: uVideoCenter
    int m_locSkyQ = -1;                // sky shader: uQ
    int m_locSkyP = -1;                // sky shader: uP
    int m_locSkyR = -1;                // sky shader: uR
    int m_locSkyFogReferenceQ = -1;    // sky shader: uFogReferenceQ
    int m_locSkyFogReferenceP = -1;    // sky shader: uFogReferenceP
    int m_locSkyFogReferenceR = -1;    // sky shader: uFogReferenceR
    int m_locSkyFogReferenceZoom = -1; // sky shader: uFogReferenceZoom
    int m_locSkyTime = -1;             // sky shader: uSkyTime
    int m_locSkyVBias = -1;            // sky shader: uSkyVBias (cloud phase)
    int m_locSkyMode = -1;             // sky shader: uSkyMode (0 legacy / 1 level / 2 dome)
    int m_locSkyDomeScale = -1;        // sky shader: uSkyDomeScale (dome texels per radian)
    int m_locSkyPlaneScale = -1;       // sky shader: uSkyPlaneScale (plane texel scale)
    int m_locSkyPlaneDrop = -1;        // sky shader: uSkyPlaneDrop (horizon drop, sin)
    int m_locSkyPlaneAnchor = -1;      // sky shader: uSkyPlaneAnchor (world phase, texels)
    int m_locSkyFogBase = -1;          // sky shader: uFogBase
    int m_locSkyUnderwaterDepth = -1;  // sky shader: uUnderwaterDepth
    int m_locSkyWaterLineY = -1;       // sky shader: uWaterLineY (screen Y from top)
    int m_locSkySunScreenPos = -1;     // sky shader: uSunScreenPos
    int m_locSkySunVisibility = -1;    // sky shader: uSunVisibility
    int m_locSkySunGlow = -1;          // sky shader: uSunGlow
    int m_locSkyBodyIsMoon = -1;     // sky shader: uBodyIsMoon
    int m_locSkyPocketFog = -1;        // sky shader: uPocketFog
    int m_locSkyPocketFogColor = -1;   // sky shader: uPocketFogColor
    int m_locSkyCamRight = -1;        // sky shader: uCamRight (world-space gradient)
    int m_locSkyCamUp = -1;           // sky shader: uCamUp (world-space gradient)
    int m_locSkyCamForward = -1;      // sky shader: uCamForward (world-space gradient)

    // PerFrame UBO (Phase 1.1): binding 0, shared by terrain and model shaders.
    // std140 layout: mat4 uProjection + vec2 uFogRange + vec3 uDistanceFogColor
    // + float uForceFog + vec3 uFogColor + mat4 uView + vec4 uWaterAlphaFade.
    // The cached fields are repacked into the UBO on every UpdatePerFrameUBO()
    // call. The projection is recomputed each call because near-model draws
    // (wind indicator, compass, weapon viewmodels) change VideoCX/VideoCY/
    // CameraW/CameraH between the main scene and the HUD overlay, so a
    // per-frame cache would feed a stale matrix to the near-model path.
    // Repack fresh data every call; skip only byte-identical full uploads.
    // The partial water writer must invalidate this buffer-owned cache.
    unsigned int m_perFrameUBO = 0;
    bool m_perFrameUBOInitialized = false;
    UniformValueCache<60> m_perFrameUpload;
    std::array<float, 16> m_cachedProjection{};
    float m_cachedFogStart = 0.0f;
    float m_cachedFogDistance = 0.0f;
    float m_cachedForceFog = 0.0f;
    float m_cachedDistanceFogColor[3] = {0.0f, 0.0f, 0.0f};
    float m_cachedFogColor[3] = {0.0f, 0.0f, 0.0f};
    bool m_hasLastNearModelProjection = false;
    std::array<float, 16> m_lastNearModelProjection{};
    std::map<const TModel*, GLuint> m_modelTextureCache;
    std::map<const TBMPModel*, GLuint> m_bmpTextureCache;
    std::vector<ModelDrawItem> m_worldModelItems;
    size_t m_worldModelItemCount = 0;
    ModelDrawItem& PrepareWorldModelItemSlot();
    void CommitWorldModelItem();
    mutable std::vector<Vector3d> m_legacyTransformedScratch;
    mutable std::vector<Vector3d> m_legacyUnrotatedScratch;
    mutable std::vector<PackedFogByte> m_legacyFogByteScratch;
    mutable std::vector<ModelClipVertex> m_legacyPolygonScratch;
    struct LegacyBucketKey {
        int pass = 0;
        GLuint texture = 0;
        bool additive = false;
        bool operator<(const LegacyBucketKey& o) const {
            if (pass != o.pass) return pass < o.pass;
            if (texture != o.texture) return texture < o.texture;
            if (pass == 2) return !additive && o.additive;
            return false;
        }
        bool operator==(const LegacyBucketKey& o) const {
            return pass == o.pass && texture == o.texture &&
                   (pass != 2 || additive == o.additive);
        }
    };
    struct LegacyBucket {
        LegacyBucketKey key;
        std::vector<ModelVertex> vertices;
        size_t plannedSize = 0;
    };
    std::vector<LegacyBucket> m_legacyBuckets;
    std::vector<ModelVertex> m_elementBatch;
    std::vector<shadow_projection::Point> m_shadowProjectedScratch;
    std::vector<TPoint3d> m_shadowPoseScratch;
    struct ShadowVertexCacheEntry {
        int receiver = -1;
        GLuint index = 0;
    };
    std::vector<ShadowVertexCacheEntry> m_shadowVertexCache;
    std::vector<ModelVertex> m_shadowBatchScratch;
    std::vector<GLuint> m_shadowIndices;
    std::vector<GLsizei> m_shadowIndexCounts;
    struct ShadowCaster {
        float distanceSq, alpha;
        const TCharacter* character;
    };
    std::vector<ShadowCaster> m_shadowSortScratch;
    std::vector<const ModelDrawItem*> m_transparentModelItems;
    std::vector<Vector2di> m_objectList;
    std::vector<uint8_t> m_objectQueueMarks;
    // Terrain collection visits only a frustum-bounded set of origin cells.
    // Keep unusually large/tall placements in coarse spatial blocks so
    // geometry extending into the view cannot disappear merely because its
    // origin cell was not part of that terrain sweep.
    static constexpr int kOversizedObjectBlockShift = 5; // 32x32 map cells
    static constexpr int kOversizedObjectBlockSize = 1 << kOversizedObjectBlockShift;
    static constexpr int kOversizedObjectBlockDim =
        (ctMapSize + kOversizedObjectBlockSize - 1) / kOversizedObjectBlockSize;
    std::array<std::vector<Vector2di>,
               kOversizedObjectBlockDim * kOversizedObjectBlockDim> m_oversizedObjectBlocks;
    struct MapObjectCullExtent {
        float horizontal = 0.0f;
        float vertical = 0.0f;
    };
    // One renderer-only extent per MObjects slot. Some shipped RSC metadata
    // understates YLo/YHi, and animated scenery can exceed its base mesh, so
    // supplementary culling must use geometry and animation coordinates too.
    std::array<MapObjectCullExtent, 256> m_mapObjectCullExtents{};
    bool m_oversizedObjectPlacementsValid = false;

    static const int kMaxTerrainTextureLayers = 1024;
    // Phase 2.x: global pocket-fog density multiplier. 1.0 matches the
    // D3D/3DFX look.  Increase to make fog pockets denser / more opaque
    // (e.g. 1.5 = 50% thicker fog, 2.0 = double).  Values above 1.0 are
    // per-vertex clamped so fog saturates at 1.0.
    static inline constexpr float kFogDensity = 1.0f;
    // Phase 2.1: initial capacity for the per-frame instance array.
    // The dense custom map Phase 0 baseline measured ~2,400 visible model
    // objects per frame; reserve 4,096 to absorb the high end with
    // headroom. The vector grows automatically if a frame exceeds this.
    static const size_t kInitialInstanceCapacity = 4096;
    // Phase 2.2: initial capacities for the static VBO/IBO. The VBO
    // holds 52 B/vertex after adding four legacy VLight variants and the
    // per-face cutout marker; 8 MB holds about 161K expanded vertices. The IBO holds 4 B/index
    // (uint32_t); 4 MB = 1M indices = 333K faces. Both grow by
    // doubling when a model doesn't fit (clearing the cache). For a
    // typical custom map these are enough; large maps will trigger
    // one growth, which is fine; the cache rebuilds on next access.
    static const size_t kInitialStaticMeshVBOCapacity = 8 * 1024 * 1024;
    static const size_t kInitialStaticMeshIBOCapacity = 4 * 1024 * 1024;

    // Flat vertex arrays to eliminate per-frame std::vector
    // reallocations.  The capacity is sized to the worst-case vertex
    // count for the current ctViewR and only grows (never shrinks
    // within a session).  The count resets to 0 each frame.
    std::array<Vector3d, 256> m_terrainFogColorCache{};
    std::array<PackedFogRGB, 256> m_terrainFogColorBytes{};
    std::array<uint8_t, 256> m_terrainFogColorValid{};
    std::unique_ptr<TerrainVertex[]> m_terrainVertices;
    size_t m_terrainVertexCapacity = 0;
    size_t m_terrainVertexCount    = 0;
#ifdef GL_PERF_HOOKS
    struct TerrainPerfCounters {
        uint32_t chunkCandidates = 0;
        uint32_t tileCandidates = 0;
        uint32_t backCulled = 0;
        uint32_t frustumCulled = 0;
        uint32_t distanceCulled = 0;
        uint32_t alphaCulled = 0;
        uint32_t emittedTiles = 0;
    } m_terrainPerf;
#endif
    std::unique_ptr<TerrainVertex[]> m_waterVertices;
    size_t m_waterVertexCapacity = 0;
    size_t m_waterVertexCount    = 0;
    void EnsureTerrainVertexCapacity(size_t needed);
    void EnsureWaterVertexCapacity(size_t needed);

    // Non-owning cache: tracks which terrain textures are currently
    // uploaded to the GPU. Raw pointer (not unique_obj_ptr) because
    // ownership stays with the global Textures[] array. A previous
    // attempt to use unique_obj_ptr here caused release() to steal
    // ownership from Textures[layer], leaving it null on the next
    // frame and crashing the terrain renderer.
    std::array<TEXTURE*, kMaxTerrainTextureLayers> m_uploadedTerrainTextures{};

    // Per-frame mask of water texture layers actually referenced by
    // collected water vertices. Maintained incrementally by
    // AppendWaterTriangle so RenderWaterSurface can skip its
    // O(m_waterVertices) layer scan.
    std::array<bool, kMaxTerrainTextureLayers> m_waterUsedLayers{};

    // Phase 5: Cache IsUnderwater() once per frame to avoid ~500K
    // redundant global loads during the terrain walk.
    bool m_isUnderwater = false;
    float m_underwaterFresnel = 0.0f;

    // Step 2: Model distance fade alpha (smoothstep curve).
    // Set before each model render call; used by BuildModelDrawItem
    // instead of the legacy GlassL global.
    float m_modelDistanceAlpha = 1.0f;

    // Phase 3: Coarse water bitmask. Built once at level load.
    // Each bit represents an 8x8 cell block; set if any cell in the
    // block has the fmWaterA flag. Allows skipping CollectWaterTileFast
    // for dry blocks without reading FMap[4] per position.
    static constexpr int kWaterBlockShift = 3;  // 8x8 cell blocks
    static constexpr int kWaterBlockDim   = ctMapSize >> kWaterBlockShift;  // 128
    // 128*128 = 16384 bits = 2048 bytes = 256 uint64_t
    static constexpr int kWaterBlockWords = (kWaterBlockDim * kWaterBlockDim + 63) / 64;
    std::array<uint64_t, kWaterBlockWords> m_waterBlockBits{};
    bool m_waterBlockBitsValid = false;
    void RebuildWaterBlockBits();
    bool BlockHasWater(int x, int y) const;

    // Sky pipeline
    GLShader m_skyShader;
    unsigned int m_skyVAO = 0;
    unsigned int m_skyTexture = 0;
    bool m_skyTextureDirty = true;

    // Smoothed sky fog color (temporal filter to absorb day/night sky
    // color changes without frame-to-frame popping). The target color is
    // the global distance-fog color, not the current fixed fog volume.
    Vector3d m_smoothedSkyFogColor = {0.0f, 0.0f, 0.0f};
    bool m_smoothedSkyFogColorInit = false;

    // camera-in-fog global envelope parameters.  When the camera is
    // submerged in a tall pocket-fog volume, the fog it is embedded in
    // attenuates the whole scene (terrain, models, sky) by view distance,
    // not just geometry that sits inside the volume.  Computed once per frame
    // in UpdateCameraFogEnvelope() and consumed by the terrain/model shaders.
    float    m_camEnvelopeAmount = 0.0f;
    float    m_camViewmodelFogAmount = 0.0f;
    Vector3d m_camEnvelopeColor  = {0.0f, 0.0f, 0.0f};
    float    m_camEnvFlbSmooth   = 0.0f;   // low-passed flb (kills head-bob flicker)

    void InitializeSkyPipeline();
    void ShutdownSkyPipeline();
    void UploadSkyTexture();

    float m_skyPocketFogAmount = 0.0f;
    Vector3d m_skyPocketFogPremultiplied = {0.0f, 0.0f, 0.0f};
    float m_skyHorizonFogBase = 0.0f;

    // Sun rendering
    float m_sunLight = 0.0f;
    float m_skyTraceK = 1.0f;
    float m_traceK = 1.0f;
    // Previous-frame depth-occlusion factor applied to m_sunLight by
    // ApplySunDepthOcclusion(); sampled at frame start by UpdateSunTraceK().
    float m_traceKApplied = 0.0f;
    // Prepared before the sky shader; invalid positions never emit a halo.
    int m_sunScrX = -1;
    int m_sunScrY = -1;
    bool m_celestialProjectionValid = false;
    int m_celestialTimeOfDay = -1;
    int m_lastSunVisibilityScrX = 0;
    int m_lastSunVisibilityScrY = 0;
    unsigned int m_lastSunVisibilityUpdate = 0;
    // Hysteresis latch for uniform-overcast detection (interim workaround).
    // When a large cloud covers both detection and reference rings, the
    // ring-vs-ring detector reports "clear" (dev ≈ 0).  The latch prevents
    // the glow from re-brightening inside such a cloud: once k drops below
    // the threshold, it stays clamped until the sky is confirmed clear for
    // several consecutive frames.
    bool m_cloudLatched = false;
    int m_cloudLatchFrames = 0;
    // Double-buffered PBO for the cloud-occlusion readback (GetSkyK): the GPU
    // copies the sky block into a PBO in the background and we process the
    // previous frame's PBO, eliminating the synchronous GPU->CPU stall.
    GLuint m_skyReadPBO[2] = { 0, 0 };
    int m_skyReadPBOIdx = 0;
    bool m_skyReadPBOReady = false;
    int m_skyReadPBOX[2] = { 0, 0 };   // sun X captured into each PBO
    int m_skyReadPBOY[2] = { 0, 0 };   // sun Y captured into each PBO
    static constexpr int kSunOccQueryCount = 3;
    GLuint m_sunOccQueries[kSunOccQueryCount] = { 0, 0, 0 };
    bool   m_sunOccPending[kSunOccQueryCount] = { false, false, false };
    bool   m_sunOccDiscard[kSunOccQueryCount] = { false, false, false };
    int    m_sunOccWriteIdx = 0;
    float  m_sunOccSampleK = 1.0f;
    int    m_sunOccMsaaSamples = 1;
    std::vector<ModelVertex> m_sunModelVertices;

    void ResetCelestialState(int timeOfDay);
    void RenderSun(float x, float y, float z);
    void RenderModelSun(TModel* mptr, float x0, float y0, float z0, int alpha);
    float GetSkyK(int x, int y);

    // HUD/UI overlay pipeline: uploads lpVideoBuf as a fullscreen quad on top of the 3D scene
    GLShader m_uiShader;
    GLuint m_uiVAO = 0;
    GLuint m_uiVBO = 0;
    GLuint m_uiTexture = 0;
    int m_uiTextureWidth = 0;
    int m_uiTextureHeight = 0;
    void InitializeHudPipeline();
    void ShutdownHudPipeline();
    void EnsureUITexture();
    void UpdateUIPixels();

    // Dirty-rectangle HUD upload tracking: avoids uploading the entire
    // lpVideoBuf every frame when only small regions changed.
    static constexpr int kMaxDirtyRects = 64;
    struct DirtyRect { int x, y, w, h; };
    DirtyRect m_dirtyRects[kMaxDirtyRects];       // rects drawn this frame
    DirtyRect m_prevDirtyRects[kMaxDirtyRects];   // rects from previous frame
    int  m_dirtyRectCount = 0;
    int  m_prevDirtyRectCount = 0;
    bool m_hudNeedsFullUpload = true;  // set after texture (re)creation
    bool m_hudNeedsFullClear  = false; // set after any full-DIB overwrite
    NightReadableRegions m_nightReadableRegions;
    GLint m_locUIReadableRects = -1;
    GLint m_locUIReadableCount = -1;

public:
    float GetSunLight() const { return m_sunLight; }

    // camera-in-fog global envelope accessors (see members above).
    float    GetCamEnvelopeAmount() const { return m_camEnvelopeAmount; }
    float    GetCamViewmodelFogAmount() const { return m_camViewmodelFogAmount; }
    float    GetCamEnvelopeAmountForKind(NightDrawKind kind) const
    {
        return (kind == NightDrawKind::Viewmodel)
            ? (m_camViewmodelFogAmount / 0.25f)
            : m_camEnvelopeAmount;
    }
    Vector3d GetCamEnvelopeColor()  const { return m_camEnvelopeColor; }
    void     UpdateCameraFogEnvelope();
    void RenderFSRect(uint32_t color, bool additive = true);
    void UpdateSunTraceK();
    void ApplySunDepthOcclusion();
    void DrawHUDOverlay();

    // Called by functions that write to lpVideoBuf to mark the affected
    // screen region (in lpVideoBuf pixel coordinates, clamped).
    void MarkDirtyRect(int x, int y, int w, int h);
    void ProtectHUDRect(int x, int y, int w, int h);

    // Called at frame start instead of full-buffer memset.
    // Clears only the regions that were uploaded last frame, so the
    // lpVideoBuf is zeroed precisely where stale content may remain.
    void ClearStaleHUDRegions();

    // Called after a full-DIB write (e.g., CopyHARDToDIB screenshot)
    // to force the next frame to do a full clear + full upload.
    void InvalidateHUDOverlay();

    // Active world/sky night grading (plain uniforms; no UBO layout change).
    void ApplyNightLightingUniforms(unsigned int program,
                                   NightDrawKind kind = NightDrawKind::World, bool moonBody = false);

    // Night vision presentation: one fullscreen pass over the composed frame.
    // InitializeNightVision() fails soft, and RenderNightVision() returns false
    // when the shader is unavailable, so ShowVideo() can keep the legacy
    // additive wash as a fallback instead of losing the accessory.
    bool InitializeNightVision();
    void ShutdownNightVision();
    bool RenderNightVision();

    // Underwater full-screen colour overlay (dynamic per water body)
    void DrawUnderwaterOverlay();

    // Flashlight accessory (purchased equipment, toggled with the configured
    // key). The beam is forward lighting inside the world shaders rather than
    // a post-process, so it needs no framebuffer copy and cannot bleed onto
    // the sky or the HUD.
    //
    // FlashlightEnabled(): purchased AND toggled AND a non-zero intensity.
    // ApplyFlashlightUniforms(): pushes the beam onto ONE program. Every draw
    // path that renders world geometry must call it, the world programs are
    // separate objects with their own uniform state, so a skipped path keeps
    // whatever a previous frame left behind. Pass worldLit=false for elements
    // drawn with a world program that are not part of the world (the sun).
    bool FlashlightEnabled() const;
    void ApplyFlashlightUniforms(unsigned int program, bool worldLit);

private:
    struct NightUniformLocations {
        GLint strength = -1;
        GLint settings = -1;
        GLint presentation = -1;
        GLint moonBrightness = -1;
        MoonBrightnessUniformCache moonBrightnessValue;
        UniformValueCache<1> strengthValue;
        UniformValueCache<4> settingsValue;
        UniformValueCache<3> presentationValue;
    };
    std::map<unsigned int, NightUniformLocations> m_nightLocations;

    struct FlashlightUniformLocations {
        GLint beam = -1;
        GLint color = -1;
        UniformValueCache<4> beamValue;
        UniformValueCache<3> colorValue;
    };
    // Keyed by program id so the shared helper caches once per program rather
    // than querying GL on every draw.
    std::map<unsigned int, FlashlightUniformLocations> m_flashlightLocations;

    // Night vision presentation resources. The scene-copy texture is only
    // allocated while the accessory is used, and resized with the window.
    struct NightVisionUniformLocations {
        GLint texture = -1;
        GLint texelSize = -1;
        GLint rasterScale = -1;
        GLint gain = -1;
        GLint lift = -1;
        GLint bloom = -1;
        GLint grain = -1;
        GLint vignette = -1;
        GLint scanlines = -1;
        GLint seed = -1;
        GLint shadowTint = -1;
        GLint phosphorTint = -1;
    };
    NightVisionUniformLocations m_nightVisionLocations;
    GLShader m_nightVisionProgram;
    GLuint m_nightSceneTex = 0;
    int    m_nightTexWidth = 0;
    int    m_nightTexHeight = 0;
};

extern GLRenderer* g_GLRenderer;

#endif // GLRENDERER_H
