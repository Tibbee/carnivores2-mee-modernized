// ==========================================================================
// GLTerrain.cpp: Terrain rendering pipeline
// ==========================================================================

#include "Hunt.h"
#include "GLRenderer.h"
#include "Core/NightLighting.h"
#include "Core/TerrainSweep.h"
#include "Core/TerrainTileCull.h"
#include "Core/TerrainFogSmoothing.h"
#include "Core/RendererPerfHelpers.h"
#include "Renderer/GLUtils.h"

#ifdef _gl

#include "glad/glad.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT 0x0040
#endif
#ifndef GL_MAP_COHERENT_BIT
#define GL_MAP_COHERENT_BIT 0x0080
#endif
#ifndef GL_DYNAMIC_STORAGE_BIT
#define GL_DYNAMIC_STORAGE_BIT 0x0100
#endif

// Phase 2: shared alpha-cull threshold for the terrain collect paths.
namespace {
constexpr float kAlphaCullThreshold = 0.02f;
using PFNGLBUFFERSTORAGEPROC_LOCAL = void (APIENTRYP)(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags);
PFNGLBUFFERSTORAGEPROC_LOCAL g_glBufferStorage = nullptr;

bool HasExtension(const char* name)
{
    if (!name || !glGetStringi) {
        return false;
    }

    GLint extensionCount = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensionCount);
    for (GLint i = 0; i < extensionCount; ++i) {
        const char* extension = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
        if (extension && std::strcmp(extension, name) == 0) {
            return true;
        }
    }
    return false;
}

bool SupportsBufferStorage()
{
    const bool core44 = (GLVersion.major > 4) || (GLVersion.major == 4 && GLVersion.minor >= 4);
    return (core44 || HasExtension("GL_ARB_buffer_storage")) && glad_get_proc("glBufferStorage") != nullptr;
}
}

bool GLRenderer::InitializeTerrainPipeline()
{
    glGenVertexArrays(1, &m_terrainVAO);
    glGenBuffers(1, &m_terrainVBO);
    glGenBuffers(1, &m_terrainIBO);

    glBindVertexArray(m_terrainVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
    ConfigureTerrainVertexAttributes();

    m_usePersistentTerrainVBO = SupportsBufferStorage();
    if (m_usePersistentTerrainVBO) {
        g_glBufferStorage = reinterpret_cast<PFNGLBUFFERSTORAGEPROC_LOCAL>(glad_get_proc("glBufferStorage"));
        if (!g_glBufferStorage) {
            m_usePersistentTerrainVBO = false;
        }
    }

    if (!m_usePersistentTerrainVBO) {
        glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void GLRenderer::ConfigureTerrainVertexAttributes()
{
    // Phase 1.5: packed TerrainVertex layout (32 bytes).
    //   attribute 0: vec3  aPos                (12 bytes, float)
    //   attribute 1: vec2  aTexCoord            ( 8 bytes, float)
    //   attribute 2: float aLayer               ( 4 bytes, float)
    //   attribute 3: vec4  light/fog/alpha/pad  ( 4 bytes, uint8 normalized)
    //   attribute 4: vec3  fogR/fogG/fogB       ( 3 bytes, uint8 normalized)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT,         GL_FALSE, sizeof(TerrainVertex), reinterpret_cast<void*>(offsetof(TerrainVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT,         GL_FALSE, sizeof(TerrainVertex), reinterpret_cast<void*>(offsetof(TerrainVertex, u)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT,         GL_FALSE, sizeof(TerrainVertex), reinterpret_cast<void*>(offsetof(TerrainVertex, layer)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE,  sizeof(TerrainVertex), reinterpret_cast<void*>(offsetof(TerrainVertex, light)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_UNSIGNED_BYTE, GL_TRUE,  sizeof(TerrainVertex), reinterpret_cast<void*>(offsetof(TerrainVertex, fogR)));
}

void GLRenderer::ShutdownTerrainPipeline()
{
    if (m_terrainTextureArray) {
        glDeleteTextures(1, &m_terrainTextureArray);
        m_terrainTextureArray = 0;
    }
    ShutdownTerrainPersistentMapping();
    if (m_terrainVBO) {
        glDeleteBuffers(1, &m_terrainVBO);
        m_terrainVBO = 0;
    }
    if (m_terrainIBO) {
        glDeleteBuffers(1, &m_terrainIBO);
        m_terrainIBO = 0;
    }
    m_terrainIBOCapacityTiles = 0;
    if (m_terrainVAO) {
        glDeleteVertexArrays(1, &m_terrainVAO);
        m_terrainVAO = 0;
    }

    m_terrainVertices.reset();
    m_terrainVertexCapacity = 0;
    m_terrainVertexCount = 0;
    m_waterVertices.reset();
    m_waterVertexCapacity = 0;
    m_waterVertexCount = 0;
    m_uploadedTerrainTextures.fill(nullptr);
}

void GLRenderer::EnsureTerrainVertexCapacity(size_t needed)
{
    if (needed <= m_terrainVertexCapacity) return;
    // Grow to the needed size (no shrinking: ctViewR rarely decreases).
    auto newBuf = std::make_unique<TerrainVertex[]>(needed);
    m_terrainVertices = std::move(newBuf);
    m_terrainVertexCapacity = needed;
}

void GLRenderer::EnsureWaterVertexCapacity(size_t needed)
{
    if (needed <= m_waterVertexCapacity) return;
    auto newBuf = std::make_unique<TerrainVertex[]>(needed);
    m_waterVertices = std::move(newBuf);
    m_waterVertexCapacity = needed;
}

void GLRenderer::ShutdownTerrainPersistentMapping()
{
    for (GLsync& fence : m_terrainStreamFences) {
        if (fence) {
            glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
            glDeleteSync(fence);
            fence = nullptr;
        }
    }

    if (m_terrainMappedPtr && m_terrainVBO) {
        glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    m_terrainMappedPtr = nullptr;
    m_terrainStreamSliceVertices = 0;
    m_terrainStreamSliceBytes = 0;
    m_terrainStreamNextSlice = 0;
    m_terrainWritePtr = nullptr;
    m_terrainWriteCapacity = 0;
    m_terrainActiveSlice = 0;
    m_terrainWritingDirect = false;
    m_terrainStageCount = 0;
}

bool GLRenderer::InitializeTerrainPersistentMapping(size_t sliceVertices)
{
    if (!m_usePersistentTerrainVBO || !g_glBufferStorage || sliceVertices == 0) {
        return false;
    }

    ShutdownTerrainPersistentMapping();
    if (m_terrainVBO) {
        glDeleteBuffers(1, &m_terrainVBO);
        m_terrainVBO = 0;
    }

    glGenBuffers(1, &m_terrainVBO);
    glBindVertexArray(m_terrainVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
    ConfigureTerrainVertexAttributes();

    m_terrainStreamSliceVertices = sliceVertices;
    m_terrainStreamSliceBytes = sliceVertices * sizeof(TerrainVertex);
    const GLsizeiptr totalBytes = static_cast<GLsizeiptr>(m_terrainStreamSliceBytes * kTerrainStreamSlices);
    const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;

    g_glBufferStorage(GL_ARRAY_BUFFER, totalBytes, nullptr, flags);
    m_terrainMappedPtr = glMapBufferRange(GL_ARRAY_BUFFER, 0, totalBytes, flags);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (!m_terrainMappedPtr) {
        LOG_WARN("Persistent terrain VBO map failed; falling back to stream upload");
        m_usePersistentTerrainVBO = false;
        m_terrainStreamSliceVertices = 0;
        m_terrainStreamSliceBytes = 0;
        glDeleteBuffers(1, &m_terrainVBO);
        glGenBuffers(1, &m_terrainVBO);
        glBindVertexArray(m_terrainVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
        ConfigureTerrainVertexAttributes();
        glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return false;
    }

    return true;
}

bool GLRenderer::EnsureTerrainStreamCapacity(size_t neededVertices)
{
    if (!m_usePersistentTerrainVBO) {
        return false;
    }
    if (neededVertices <= m_terrainStreamSliceVertices && m_terrainMappedPtr) {
        return true;
    }

    // Grow only. Use a small floor so the first tiny frame does not cause churn.
    const size_t floorVertices = 4096;
    const size_t doubledVertices = m_terrainStreamSliceVertices * 2;
    size_t newSliceVertices = neededVertices > floorVertices ? neededVertices : floorVertices;
    newSliceVertices = newSliceVertices > doubledVertices ? newSliceVertices : doubledVertices;
    return InitializeTerrainPersistentMapping(newSliceVertices);
}

void GLRenderer::EnsureTerrainIndexCapacity(size_t tileCount)
{
    if (tileCount <= m_terrainIBOCapacityTiles) {
        return;
    }

    // Grow only, with the same small floor logic as the vertex stream so the
    // first sparse frame does not force a second upload.
    const size_t floorTiles = 4096;
    const size_t doubledTiles = m_terrainIBOCapacityTiles * 2;
    size_t newCapacityTiles = tileCount > floorTiles ? tileCount : floorTiles;
    newCapacityTiles = newCapacityTiles > doubledTiles ? newCapacityTiles : doubledTiles;

    std::vector<uint32_t> indices(newCapacityTiles * 6);
    for (size_t q = 0; q < newCapacityTiles; ++q) {
        const uint32_t base = static_cast<uint32_t>(q * 4);
        uint32_t* out = indices.data() + q * 6;
        out[0] = base + 0;
        out[1] = base + 1;
        out[2] = base + 2;
        out[3] = base + 0;
        out[4] = base + 2;
        out[5] = base + 3;
    }

    // The element buffer binding is VAO state.  DrawVertexBatch and the water
    // surface still use glDrawArrays, which ignores it.
    glBindVertexArray(m_terrainVAO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_terrainIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)),
                 indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    m_terrainIBOCapacityTiles = newCapacityTiles;
}

void GLRenderer::BeginTerrainFrame()
{
    m_terrainVertexCount = 0;
    m_terrainStageCount = 0;
    m_terrainFogColorValid.fill(0);
    // Ensure worst-case capacity for the current view distance.
    // Worst case: every cell in the visible disk produces one indexed quad
    // of 4 vertices.  The 2x safety margin absorbs per-frame variance
    // without reallocation.
    const size_t maxTiles = static_cast<size_t>(2 * ctViewR + 1) * static_cast<size_t>(2 * ctViewR + 1);
    EnsureTerrainVertexCapacity(maxTiles * 4);

    if (m_usePersistentTerrainVBO && m_terrainMappedPtr && m_terrainStreamSliceVertices > 0) {
        const size_t slice = m_terrainStreamNextSlice;
        GLsync& fence = m_terrainStreamFences[slice];
        if (fence) {
            GLenum wait = glClientWaitSync(fence, 0, 0);
            if (wait == GL_TIMEOUT_EXPIRED) {
                wait = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
            }
            (void)wait;
            glDeleteSync(fence);
            fence = nullptr;
        }
        m_terrainActiveSlice = slice;
        m_terrainWritePtr = reinterpret_cast<TerrainVertex*>(
            static_cast<unsigned char*>(m_terrainMappedPtr) + slice * m_terrainStreamSliceBytes);
        m_terrainWriteCapacity = m_terrainStreamSliceVertices;
        m_terrainWritingDirect = true;
    } else {
        m_terrainWritePtr = m_terrainVertices.get();
        m_terrainWriteCapacity = m_terrainVertexCapacity;
        m_terrainWritingDirect = false;
    }
    // m_waterVertices is cleared in BeginWaterFrame (called by RenderWater).
    // Clearing here too was redundant: RenderGround never touches water.
}

void GLRenderer::EnsureTerrainTextureArray()
{
    if (m_terrainTextureArray) {
        return;
    }

    glGenTextures(1, &m_terrainTextureArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainTextureArray);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 0);
    // Highest level the sampler may select: 1 (default) is the stock D3D/3DFX
    // behaviour, which only ever sampled DataA (128x128) and DataB (64x64).
    // The original note blamed 2x2 geometry-LOD tiles reading "oddly blurry
    // / differently textured"; that system is gone (e4cdd32), so levels 2-3
    // are now reachable through config.cfg "terrain_mip_level 3" for the owner
    // to A/B. Levels are uploaded either way (kTerrainMipLevelCount), so this
    // costs nothing until it is raised.
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL,
                    ClampTerrainMaxMipLevel(OptTerrainMaxMipLevel));

    // Step 7: Enable anisotropic filtering for smoother texture LOD
    // transitions at oblique angles (one-time setup, zero per-frame cost)
    // GL_EXT_texture_filter_anisotropic constants (not in GLAD headers)
    constexpr GLint GL_TEXTURE_MAX_ANISOTROPY_EXT = 0x84FE;
    constexpr GLint GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT = 0x84FF;
    GLint maxAniso = 0;
    glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
    if (maxAniso >= 4) {
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4);
    }

    int size = 128;
    for (int level = 0; level < kTerrainMipLevelCount; ++level) {
        glTexImage3D(GL_TEXTURE_2D_ARRAY, level, GL_RGBA8, size, size, kMaxTerrainTextureLayers, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        const int nextSize = size / 2;
        size = nextSize < 1 ? 1 : nextSize;
    }
}

void GLRenderer::UploadTerrainLayer(int layer, const TEXTURE& texture)
{
    if (layer < 0 || layer >= kMaxTerrainTextureLayers) {
        return;
    }

    EnsureTerrainTextureArray();
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainTextureArray);

    const WORD* mipSources[kTerrainMipLevelCount] = {
        texture.DataA,
        texture.DataB,
        texture.DataC,
        texture.DataD
    };

    int mipSize = 128;
    for (int level = 0; level < kTerrainMipLevelCount; ++level) {
        std::vector<unsigned int> expanded(mipSize * mipSize);
        for (int i = 0; i < mipSize * mipSize; ++i) {
            expanded[i] = Expand1555to8888(mipSources[level][i]);
        }

        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, layer, mipSize, mipSize, 1, GL_RGBA, GL_UNSIGNED_BYTE, expanded.data());
        const int nextMipSize = mipSize / 2;
        mipSize = nextMipSize < 1 ? 1 : nextMipSize;
    }
}

void GLRenderer::FlushTerrainStage()
{
    if (m_terrainStageCount == 0) {
        return;
    }

    if (m_terrainWritingDirect && m_terrainVertexCount + m_terrainStageCount > m_terrainWriteCapacity) {
        std::memcpy(m_terrainVertices.get(), m_terrainWritePtr,
                    m_terrainVertexCount * sizeof(TerrainVertex));
        m_terrainWritePtr = m_terrainVertices.get();
        m_terrainWriteCapacity = m_terrainVertexCapacity;
        m_terrainWritingDirect = false;
    }

    std::memcpy(m_terrainWritePtr + m_terrainVertexCount, m_terrainStage,
                m_terrainStageCount * sizeof(TerrainVertex));
    m_terrainVertexCount += m_terrainStageCount;
    m_terrainStageCount = 0;
}

bool GLRenderer::InitializeGpuTerrainPipeline()
{
    glGenVertexArrays(1, &m_gpuTerrainVAO);
    glGenBuffers(1, &m_gpuTerrainTemplateVBO);
    glGenBuffers(1, &m_gpuTerrainTemplateIBO);
    glGenBuffers(1, &m_gpuTerrainChunkVBO);

    constexpr int kChunkTiles = kTerrainChunkSize * kTerrainChunkSize;
    std::vector<float> templateVerts(static_cast<size_t>(kChunkTiles) * 4 * 4);
    std::vector<uint32_t> templateIndices(static_cast<size_t>(kChunkTiles) * 6);
    size_t vOut = 0;
    size_t iOut = 0;
    uint32_t baseVert = 0;
    for (int ly = 0; ly < kTerrainChunkSize; ++ly) {
        for (int lx = 0; lx < kTerrainChunkSize; ++lx) {
            for (int c = 0; c < 4; ++c) {
                templateVerts[vOut++] = static_cast<float>(lx);
                templateVerts[vOut++] = static_cast<float>(ly);
                templateVerts[vOut++] = static_cast<float>(c);
                templateVerts[vOut++] = 0.0f;
            }
            templateIndices[iOut++] = baseVert + 0;
            templateIndices[iOut++] = baseVert + 1;
            templateIndices[iOut++] = baseVert + 2;
            templateIndices[iOut++] = baseVert + 0;
            templateIndices[iOut++] = baseVert + 2;
            templateIndices[iOut++] = baseVert + 3;
            baseVert += 4;
        }
    }

    glBindVertexArray(m_gpuTerrainVAO);

    glBindBuffer(GL_ARRAY_BUFFER, m_gpuTerrainTemplateVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(templateVerts.size() * sizeof(float)),
                 templateVerts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_gpuTerrainTemplateIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(templateIndices.size() * sizeof(uint32_t)),
                 templateIndices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, m_gpuTerrainChunkVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kTerrainChunkDim * kTerrainChunkDim * sizeof(ChunkInstance)),
                 nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ChunkInstance), nullptr);
    glVertexAttribDivisor(1, 1);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void GLRenderer::ShutdownGpuTerrainPipeline()
{
    if (m_gpuTerrainChunkVBO) {
        glDeleteBuffers(1, &m_gpuTerrainChunkVBO);
        m_gpuTerrainChunkVBO = 0;
    }
    if (m_gpuTerrainTemplateIBO) {
        glDeleteBuffers(1, &m_gpuTerrainTemplateIBO);
        m_gpuTerrainTemplateIBO = 0;
    }
    if (m_gpuTerrainTemplateVBO) {
        glDeleteBuffers(1, &m_gpuTerrainTemplateVBO);
        m_gpuTerrainTemplateVBO = 0;
    }
    if (m_gpuTerrainVAO) {
        glDeleteVertexArrays(1, &m_gpuTerrainVAO);
        m_gpuTerrainVAO = 0;
    }
    m_gpuTerrainShader = GLShader{};
    m_terrainChunksValid = false;
    m_visibleTerrainChunks.clear();
    m_visibleWaterChunks.clear();
    m_visibleObjectChunks.clear();
}

void GLRenderer::EnsureTerrainChunkGridBuilt()
{
    if (m_terrainChunksValid) {
        return;
    }

    const float hScale = static_cast<float>(ctHScale);
    for (int cy = 0; cy < kTerrainChunkDim; ++cy) {
        const int y0 = cy * kTerrainChunkSize;
        const int yEndCorner = (std::min)(y0 + kTerrainChunkSize, ctMapSize - 1);
        const int yEndTile = (std::min)(y0 + kTerrainChunkSize - 1, ctMapSize - 2);
        for (int cx = 0; cx < kTerrainChunkDim; ++cx) {
            const int x0 = cx * kTerrainChunkSize;
            const int xEndCorner = (std::min)(x0 + kTerrainChunkSize, ctMapSize - 1);
            const int xEndTile = (std::min)(x0 + kTerrainChunkSize - 1, ctMapSize - 2);
            TerrainChunkMeta& meta = m_terrainChunks[static_cast<size_t>(cy) * kTerrainChunkDim + static_cast<size_t>(cx)];
            meta.objects.clear();
            meta.minY = 1.0e9f;
            meta.maxY = -1.0e9f;
            meta.minWaterY = 1.0e9f;
            meta.maxWaterY = -1.0e9f;
            meta.maxObjectBoundR = 0.0f;
            meta.hasWater = false;
            meta.hasFog = false;

            for (int py = y0; py <= yEndCorner; ++py) {
                const unsigned char* hRow = HMap[py];
                const unsigned short* fRow = FMap[py];
                const unsigned char* wRow = WMap[py];
                const unsigned char* fogRow = FogsMap[py >> 1];
                for (int px = x0; px <= xEndCorner; ++px) {
                    const float hy = static_cast<float>(hRow[px]) * hScale;
                    if (hy < meta.minY) meta.minY = hy;
                    if (hy > meta.maxY) meta.maxY = hy;
                    if (fRow[px] & fmWaterA) {
                        meta.hasWater = true;
                        const float wy = static_cast<float>(WaterList[wRow[px]].wlevel) * hScale;
                        if (wy < meta.minWaterY) meta.minWaterY = wy;
                        if (wy > meta.maxWaterY) meta.maxWaterY = wy;
                    }
                    if (fogRow[px >> 1] != 0) {
                        meta.hasFog = true;
                    }
                }
            }
            if (meta.minY > meta.maxY) {
                meta.minY = meta.maxY = 0.0f;
            }
            if (!meta.hasWater) {
                meta.minWaterY = meta.maxWaterY = 0.0f;
            }

            for (int ty = y0; ty <= yEndTile; ++ty) {
                const unsigned char* oRow = OMap[ty];
                for (int tx = x0; tx <= xEndTile; ++tx) {
                    const uint8_t ob = oRow[tx];
                    if (ob != 255) {
                        meta.objects.push_back({tx, ty});
                        meta.maxObjectBoundR = (std::max)(meta.maxObjectBoundR, MObjects[ob].info.BoundR);
                    }
                }
            }
        }
    }

    m_terrainChunksValid = true;
}

bool GLRenderer::IsGpuTerrainActive() const
{
    return GpuFeatureEnabled(GPUF_TERRAIN_GPU) &&
           m_gpuTerrainShader.IsValid() && m_gpuTerrainVAO != 0 && m_gpuTerrainUBO != 0 &&
           m_gpuFogUBO != 0 && m_hmapTexture != 0 && m_fogsMapTexture != 0 &&
           m_lmapTexture != 0 && m_tmapTexture != 0 && m_fmapTexture != 0 &&
           m_wmapTexture != 0 && m_cloudDeltaTexture != 0 && m_waterWaveTexture != 0;
}

bool GLRenderer::PrepareGpuTerrainFrame(const void* waterWaveCache)
{
    m_waterWaveCachePtr = waterWaveCache;
    EnsureTerrainChunkGridBuilt();

    m_visibleTerrainChunks.clear();
    m_visibleWaterChunks.clear();
    m_visibleObjectChunks.clear();

    const bool underwater = IsUnderwater();
    const float viewDist = static_cast<float>(ctViewR * 256);
    const float camCa = ca, camSa = sa, camCb = cb, camSb = sb;
    const float camX = CameraX, camY = CameraY, camZ = CameraZ;
    bool fogFound = false;
    bool anyWater = false;

    for (int cy = 0; cy < kTerrainChunkDim; ++cy) {
        const float worldCenterZ = static_cast<float>(cy * kTerrainChunkSize * 256 + 2048) - camZ;
        for (int cx = 0; cx < kTerrainChunkDim; ++cx) {
            const uint16_t chunkIdx = static_cast<uint16_t>(cy * kTerrainChunkDim + cx);
            const TerrainChunkMeta& meta = m_terrainChunks[chunkIdx];
            const float worldCenterX = static_cast<float>(cx * kTerrainChunkSize * 256 + 2048) - camX;
            const float horizDistSq = worldCenterX * worldCenterX + worldCenterZ * worldCenterZ;

            const float worldCenterY = 0.5f * (meta.minY + meta.maxY) - camY;
            const float halfH = 0.5f * (meta.maxY - meta.minY);
            const float terrainRadius = std::sqrt(8388608.0f + halfH * halfH);
            const float maxTerrainDist = viewDist + terrainRadius;
            const bool inDist = (horizDistSq + worldCenterY * worldCenterY) <= (maxTerrainDist * maxTerrainDist);

            const float vx = worldCenterX * camCa + worldCenterZ * camSa;
            const float vz1 = worldCenterZ * camCa - worldCenterX * camSa;
            const float vy = worldCenterY * camCb - vz1 * camSb;
            const float vz = vz1 * camCb + worldCenterY * camSb;
            const Vector3d viewCenter = {vx, vy, vz};

            if (inDist && !SphereOutsideView(viewCenter, terrainRadius)) {
                m_visibleTerrainChunks.push_back({
                    static_cast<float>(cx * kTerrainChunkSize),
                    static_cast<float>(cy * kTerrainChunkSize)
                });
                if (!fogFound && meta.hasFog && FOGENABLE && vz - terrainRadius < 1024.0f) {
                    fogFound = true;
                }
            }

            if (!meta.objects.empty()) {
                const float maxObjDist = viewDist + terrainRadius + 256.0f;
                if ((horizDistSq + worldCenterY * worldCenterY) <= (maxObjDist * maxObjDist) &&
                    !SphereOutsideView(viewCenter, terrainRadius + meta.maxObjectBoundR + 256.0f)) {
                    m_visibleObjectChunks.push_back(chunkIdx);
                }
            }

            if (meta.hasWater) {
                const float wCenterY = 0.5f * (meta.minWaterY + meta.maxWaterY) - camY;
                const float wHalfH = 0.5f * (meta.maxWaterY - meta.minWaterY);
                const float wRadius = std::sqrt(8388608.0f + wHalfH * wHalfH);
                const float maxWaterDist = viewDist + wRadius;
                if ((horizDistSq + wCenterY * wCenterY) <= (maxWaterDist * maxWaterDist)) {
                    const float wvy = wCenterY * camCb - vz1 * camSb;
                    const float wvz = vz1 * camCb + wCenterY * camSb;
                    if (!SphereOutsideView({vx, wvy, wvz}, wRadius)) {
                        m_visibleWaterChunks.push_back({
                            static_cast<float>(cx * kTerrainChunkSize),
                            static_cast<float>(cy * kTerrainChunkSize)
                        });
                        anyWater = true;
                    }
                }
            }
        }
    }

    FOGON = fogFound || underwater;
    NeedWater = anyWater;
#ifdef GL_PERF_HOOKS
    PrecacheFogOn = FOGON ? 1 : 0;
#endif
    return true;
}

void GLRenderer::UpdateCloudDeltaTexture()
{
    if (!m_cloudDeltaTexture) {
        return;
    }
    const bool cloudsOn = (Clouds != 0);
    if (!cloudsOn) {
        m_cloudDeltaLastEnabled = false;
        return;
    }
    const int skyTime = RealTime >> 1;
    if (m_cloudDeltaLastEnabled && m_cloudDeltaLastTime == skyTime) {
        return;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glBindTexture(GL_TEXTURE_2D, m_cloudDeltaTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 128, 128,
                    GL_RED_INTEGER, GL_UNSIGNED_BYTE, CloudDeltaLUT);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_cloudDeltaLastTime = skyTime;
    m_cloudDeltaLastEnabled = true;
}

void GLRenderer::UpdateGpuTerrainUBO()
{
    if (!m_gpuTerrainUBO) {
        return;
    }

    const float viewDist = static_cast<float>(ctViewR * 256);
    const float fadeStart = static_cast<float>((ctViewR - 8) << 8);
    const float fadeEnd = 256.0f * static_cast<float>(ctViewR - 4);
    const float invUwWaterScale = 160.0f / (220.0f * static_cast<float>(ctViewR));
    const float uwExt35 = m_isUnderwater ? (1.0f - std::exp(-CameraWaterDepthFactor * 3.5f)) : 0.0f;
    const float uwExt20 = m_isUnderwater ? (1.0f - std::exp(-CameraWaterDepthFactor * 2.0f)) : 0.0f;
    const float uwWaterFog = m_isUnderwater
        ? static_cast<float>(static_cast<int>(uwExt35 * 200.0f))
        : 0.0f;

    m_gpuTerrainStaging[0]  = CameraX;
    m_gpuTerrainStaging[1]  = CameraY;
    m_gpuTerrainStaging[2]  = CameraZ;
    m_gpuTerrainStaging[3]  = static_cast<float>(ctHScale);
    m_gpuTerrainStaging[4]  = ca;
    m_gpuTerrainStaging[5]  = sa;
    m_gpuTerrainStaging[6]  = cb;
    m_gpuTerrainStaging[7]  = sb;
    m_gpuTerrainStaging[8]  = static_cast<float>(ctViewR);
    m_gpuTerrainStaging[9]  = viewDist * viewDist;
    m_gpuTerrainStaging[10] = fadeStart * fadeStart;
    m_gpuTerrainStaging[11] = fadeEnd;
    m_gpuTerrainStaging[12] = BackViewR;
    m_gpuTerrainStaging[13] = FOVK;
    m_gpuTerrainStaging[14] = static_cast<float>(CCX);
    m_gpuTerrainStaging[15] = static_cast<float>(CCY);
    m_gpuTerrainStaging[16] = m_isUnderwater ? 1.0f : 0.0f;
    m_gpuTerrainStaging[17] = Clouds ? 1.0f : 0.0f;
    m_gpuTerrainStaging[18] = FOGON ? 1.0f : 0.0f;
    m_gpuTerrainStaging[19] = static_cast<float>(OptWaterWaveFadeRings);
    m_gpuTerrainStaging[20] = m_underwaterFresnel;
    m_gpuTerrainStaging[21] = invUwWaterScale;
    m_gpuTerrainStaging[22] = static_cast<float>(Light255ToByte(uwWaterFog)) / 255.0f;
    m_gpuTerrainStaging[23] = UWFog_BaseDensityMult;
    m_gpuTerrainStaging[24] = UWFog_CameraDepthMult;
    m_gpuTerrainStaging[25] = UWFog_VertRange;
    m_gpuTerrainStaging[26] = UWFog_CurveExp;
    m_gpuTerrainStaging[27] = UWFog_VertStrength;
    m_gpuTerrainStaging[28] = UWFog_CapBase;
    m_gpuTerrainStaging[29] = UWFog_CapCameraBoost;
    m_gpuTerrainStaging[30] = uwExt35;
    m_gpuTerrainStaging[31] = uwExt20;
    m_gpuTerrainStaging[32] = FogsList[127].YBegin * static_cast<float>(ctHScale);
    m_gpuTerrainStaging[33] = FogsList[127].Transp;
    m_gpuTerrainStaging[34] = FogsList[127].FLimit;
    m_gpuTerrainStaging[35] = 0.0f;
    m_gpuTerrainStaging[36] = fadeStart;
    m_gpuTerrainStaging[37] = fadeStart * fadeStart;
    m_gpuTerrainStaging[38] = 0.0f;
    m_gpuTerrainStaging[39] = 0.0f;

    const bool uploadTable = m_waterListUBODirty;
    if (uploadTable) {
        for (int wi = 0; wi < 256; ++wi) {
            float* out = &m_gpuTerrainStaging[40 + wi * 4];
            out[0] = static_cast<float>(WaterList[wi].wlevel);
            out[1] = static_cast<float>(WaterList[wi].tindex);
            out[2] = WaterList[wi].transp;
            out[3] = 0.0f;
        }
        m_waterListUBODirty = false;
    }

    glBindBuffer(GL_UNIFORM_BUFFER, m_gpuTerrainUBO);
    const GLsizeiptr bytes = uploadTable
        ? static_cast<GLsizeiptr>(sizeof(m_gpuTerrainStaging))
        : static_cast<GLsizeiptr>(40 * sizeof(float));
    glBufferSubData(GL_UNIFORM_BUFFER, 0, bytes, m_gpuTerrainStaging.data());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void GLRenderer::RenderTerrainGpu()
{
    if (m_visibleTerrainChunks.empty()) {
        return;
    }

    EnsureTerrainTextureArray();
    for (int layer = 0; layer < kMaxTerrainTextureLayers; ++layer) {
        if (!Textures[layer]) {
            continue;
        }
        if (m_uploadedTerrainTextures[layer] != Textures[layer].get()) {
            UploadTerrainLayer(layer, *Textures[layer]);
            m_uploadedTerrainTextures[layer] = Textures[layer].get();
        }
    }

    EnsureLevelMapTexturesUploaded();
    UpdateCloudDeltaTexture();
    UpdateGpuPocketFogUBO();
    UpdateGpuTerrainUBO();

    UpdatePerFrameUBO();
    SetWaterAlphaFade(0.0f, 0.0f, 0.0f, 765.0f);
    m_gpuTerrainShader.Use();

    ApplyNightLightingUniforms(m_gpuTerrainShader.GetProgramID());
    ApplyFlashlightUniforms(m_gpuTerrainShader.GetProgramID(), true);

    if (m_locGpuTerrainFogScatter >= 0) {
        if (m_isUnderwater || GetSunLight() < 0.1f ||
            UseMoonlitNight(OptDayNight, NightVisionOn != 0)) {
            glUniform1f(m_locGpuTerrainFogScatter, 0.0f);
        } else {
            Vector3d sunDir = RotateVector(Sun3dPos);
            const float len = std::sqrt(sunDir.x * sunDir.x + sunDir.y * sunDir.y + sunDir.z * sunDir.z);
            if (len > 1e-3f && m_locGpuTerrainSunDir >= 0 && m_locGpuTerrainSunVis >= 0) {
                glUniform3f(m_locGpuTerrainSunDir, sunDir.x / len, sunDir.y / len, sunDir.z / len);
                const float vis = std::clamp(GetSunLight() / kMaxSunLight, 0.0f, 1.0f);
                glUniform1f(m_locGpuTerrainSunVis, vis);
                glUniform1f(m_locGpuTerrainFogScatter, 0.25f);
            } else {
                glUniform1f(m_locGpuTerrainFogScatter, 0.0f);
            }
        }
    }
    if (m_locGpuTerrainCamFogColor >= 0 && m_locGpuTerrainCamFogAmount >= 0) {
        glUniform3f(m_locGpuTerrainCamFogColor, m_camEnvelopeColor.x, m_camEnvelopeColor.y, m_camEnvelopeColor.z);
        glUniform1f(m_locGpuTerrainCamFogAmount, m_camEnvelopeAmount);
    }
    if (m_locGpuTerrainPassMode >= 0) {
        glUniform1i(m_locGpuTerrainPassMode, 1);
    }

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

    const GLsizeiptr chunkBytes = static_cast<GLsizeiptr>(m_visibleTerrainChunks.size() * sizeof(ChunkInstance));
    glBindBuffer(GL_ARRAY_BUFFER, m_gpuTerrainChunkVBO);
    glBufferData(GL_ARRAY_BUFFER, chunkBytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, chunkBytes, m_visibleTerrainChunks.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindVertexArray(m_gpuTerrainVAO);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    {
        GL_PERF_SCOPE("Terrain_Draw");
        glDrawElementsInstanced(GL_TRIANGLES, kTerrainChunkSize * kTerrainChunkSize * 6,
                                GL_UNSIGNED_INT, nullptr,
                                static_cast<GLsizei>(m_visibleTerrainChunks.size()));
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_DRAW(static_cast<uint32_t>(m_visibleTerrainChunks.size() * kTerrainChunkSize * kTerrainChunkSize * 2));
#endif
    glBindVertexArray(0);
}

void GLRenderer::RenderTerrain()
{
    FlushTerrainStage();
    const size_t tileCount = m_terrainVertexCount / 4;
    if (tileCount == 0) {
        m_terrainWritingDirect = false;
        return;
    }

    EnsureTerrainIndexCapacity(tileCount);

    EnsureTerrainTextureArray();

    for (int layer = 0; layer < kMaxTerrainTextureLayers; ++layer) {
        if (!Textures[layer]) {
            continue;
        }
        if (m_uploadedTerrainTextures[layer] != Textures[layer].get()) {
            UploadTerrainLayer(layer, *Textures[layer]);
            m_uploadedTerrainTextures[layer] = Textures[layer].get();
        }
    }

    UpdatePerFrameUBO();
    SetWaterAlphaFade(0.0f, 0.0f, 0.0f, 765.0f);
    m_terrainShader.Use();

    // Night lighting belongs on world geometry, not in a fullscreen pass;
    // this keeps its treatment separate from the sky grade and moon.
    ApplyNightLightingUniforms(m_terrainShader.GetProgramID());
    // Flashlight beam (world-only, same contract as night lighting). The
    // water surface reuses this program, so it inherits the beam from here.
    ApplyFlashlightUniforms(m_terrainShader.GetProgramID(), true);

    // per-pixel sun-fog forward-scatter.  Replaces the old per-tile
    // CPU glow (one value per tile, interpolated across its 4 vertices, which
    // looked blocky).  We only pass the sun direction in view space plus the
    // sun visibility here; terrain.frag evaluates dot(viewDir, sunDir)^8 per
    // fragment and scales by vFog, so the warm glow appears only inside fog
    // and only when looking toward the sun.
    {
        static const GLint uSunDir  = glGetUniformLocation(m_terrainShader.GetProgramID(), "uSunDirection");
        static const GLint uSunVis  = glGetUniformLocation(m_terrainShader.GetProgramID(), "uSunVisibility");
        static const GLint uScatter = glGetUniformLocation(m_terrainShader.GetProgramID(), "uFogScatter");
        if (uScatter >= 0) {
            if (m_isUnderwater || GetSunLight() < 0.1f ||
                UseMoonlitNight(OptDayNight, NightVisionOn != 0)) {
                glUniform1f(uScatter, 0.0f);
            } else {
                // Keep fog forward-scatter aligned with the rendered celestial body.
                Vector3d sunDir = Sun3dPos;
                sunDir = RotateVector(sunDir);
                const float len = std::sqrt(sunDir.x * sunDir.x + sunDir.y * sunDir.y + sunDir.z * sunDir.z);
                if (len > 1e-3f && uSunDir >= 0 && uSunVis >= 0) {
                    glUniform3f(uSunDir, sunDir.x / len, sunDir.y / len, sunDir.z / len);
                    const float vis = std::clamp(GetSunLight() / kMaxSunLight, 0.0f, 1.0f);
                    glUniform1f(uSunVis, vis);
                    glUniform1f(uScatter, 0.25f);  // master scatter strength
                } else {
                    glUniform1f(uScatter, 0.0f);
                }
            }
        }
    }

    // camera-in-fog global envelope.  When the camera is submerged in
    // a tall pocket-fog volume, fog the whole scene by distance (not just
    // in-volume geometry).  Colour/amount are computed once per frame in
    // GLRenderer::UpdateCameraFogEnvelope() and consumed here + in the model
    // shaders.  (The sky horizon is handled separately.)
    {
        static const GLint uCamFogCol = glGetUniformLocation(m_terrainShader.GetProgramID(), "uCamFogColor");
        static const GLint uCamFogAmt = glGetUniformLocation(m_terrainShader.GetProgramID(), "uCamFogAmount");
        if (uCamFogCol >= 0 && uCamFogAmt >= 0) {
            glUniform3f(uCamFogCol, m_camEnvelopeColor.x, m_camEnvelopeColor.y, m_camEnvelopeColor.z);
            glUniform1f(uCamFogAmt, m_camEnvelopeAmount);
        }
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainTextureArray);
#ifdef GL_PERF_HOOKS
    GL_PERF_TEXTURE_BIND(m_terrainTextureArray);
#endif
    glBindVertexArray(m_terrainVAO);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    const GLsizei quadIndexCount = static_cast<GLsizei>(tileCount * 6);
    if (m_terrainWritingDirect) {
        const size_t slice = m_terrainActiveSlice;
        m_terrainStreamNextSlice = (slice + 1) % kTerrainStreamSlices;
        {
            GL_PERF_SCOPE("Terrain_Draw");
            glDrawElementsBaseVertex(GL_TRIANGLES, quadIndexCount, GL_UNSIGNED_INT, nullptr,
                                     static_cast<GLint>(slice * m_terrainStreamSliceVertices));
        }
        m_terrainStreamFences[slice] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#ifdef GL_PERF_HOOKS
        GL_PERF_DRAW(static_cast<uint32_t>(tileCount * 2));
#endif
        m_terrainWritingDirect = false;
    } else {
        const bool persistentReady =
            m_usePersistentTerrainVBO && EnsureTerrainStreamCapacity(m_terrainVertexCount) && m_terrainMappedPtr;
        // Capacity growth reconfigures the VBO and unbinds the VAO, so restore
        // the terrain VAO before either fallback draw.
        glBindVertexArray(m_terrainVAO);
        if (persistentReady) {
            const size_t slice = m_terrainStreamNextSlice;
            m_terrainStreamNextSlice = (slice + 1) % kTerrainStreamSlices;

            GLsync& fence = m_terrainStreamFences[slice];
            if (fence) {
                GLenum wait = glClientWaitSync(fence, 0, 0);
                if (wait == GL_TIMEOUT_EXPIRED) {
                    wait = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
                }
                (void)wait;
                glDeleteSync(fence);
                fence = nullptr;
            }

            std::memcpy(static_cast<unsigned char*>(m_terrainMappedPtr) + slice * m_terrainStreamSliceBytes,
                        m_terrainVertices.get(), m_terrainVertexCount * sizeof(TerrainVertex));
            {
                GL_PERF_SCOPE("Terrain_Draw");
                glDrawElementsBaseVertex(GL_TRIANGLES, quadIndexCount, GL_UNSIGNED_INT, nullptr,
                                         static_cast<GLint>(slice * m_terrainStreamSliceVertices));
            }
            fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        } else {
            const GLsizeiptr vertexBytes =
                static_cast<GLsizeiptr>(m_terrainVertexCount * sizeof(TerrainVertex));
            glBindBuffer(GL_ARRAY_BUFFER, m_terrainVBO);
            glBufferData(GL_ARRAY_BUFFER, vertexBytes, nullptr, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, vertexBytes, m_terrainVertices.get());
            {
                GL_PERF_SCOPE("Terrain_Draw");
                glDrawElements(GL_TRIANGLES, quadIndexCount, GL_UNSIGNED_INT, nullptr);
            }
        }
#ifdef GL_PERF_HOOKS
        GL_PERF_DRAW(static_cast<uint32_t>(tileCount * 2));
#endif
    }

    glBindVertexArray(0);
}

void GLRenderer::ResetTerrainTextureCache()
{
    m_uploadedTerrainTextures.fill(nullptr);
    InvalidateLevelMapResources();
    // Phase 3: invalidate the water bitmask on level transition.
    // It will be rebuilt on the first frame that needs it, AFTER the
    // new level's FMap has been loaded (the old code rebuilt here, but
    // that ran before LoadResources() populated the new FMap).
    m_waterBlockBitsValid = false;
}

void GLRenderer::ClearLevelTextureCache()
{
    InvalidateLevelMapResources();
    // Clear per-level model texture and mesh caches between levels.
    // Per-level TModels are heap-allocated (unique addresses across
    // levels), so address recycling is not a concern, but the cache
    // entries and GPU resources from the previous level are dead
    // weight. Clearing them here prevents unbounded VRAM growth.
    // Global models (ChInfo, SunModel, etc.) survive this clear;
    // their textures and meshes are re-uploaded on first use next
    // level (a one-time cost per level transition).

    for (const auto& item : m_modelTextureCache) {
        if (item.second && m_hrc) {
            glDeleteTextures(1, &item.second);
        }
    }
    m_modelTextureCache.clear();

    for (const auto& item : m_bmpTextureCache) {
        if (item.second && m_hrc) {
            glDeleteTextures(1, &item.second);
        }
    }
    m_bmpTextureCache.clear();

    // Static mesh cache entries hold VBO/IBO offsets that are no longer
    // valid for the new level's models. Clear the map and rewind the bump
    // cursors so UploadStaticMesh reuses the existing VBO/IBO from offset 0
    // instead of growing the buffers across level transitions.
    m_staticMeshCache.clear();
    m_staticMeshNextVertexOffset = 0;
    m_staticMeshNextIndexOffset = 0;
    InvalidateMapObjectCache();

    // OMap and MObjects are per-level. Rebuild the supplementary placement
    // list lazily after the next level has finished loading them.
    for (auto& block : m_oversizedObjectBlocks) {
        block.clear();
    }
    m_mapObjectCullExtents.fill({});
    m_oversizedObjectPlacementsValid = false;

    m_skyTextureDirty = true;
}

// ---------------------------------------------------------------------------
// Phase 3: Water bitmask: coarse "has water" bitmap for 8x8 cell blocks.
// Built once at level load; skips CollectWaterTileFast for dry blocks.
// ---------------------------------------------------------------------------

bool GLRenderer::BlockHasWater(int x, int y) const
{
    if (!m_waterBlockBitsValid) return true;  // safe fallback: assume water
    const int bx = x >> kWaterBlockShift;
    const int by = y >> kWaterBlockShift;
    if (bx < 0 || by < 0 || bx >= kWaterBlockDim || by >= kWaterBlockDim) return false;
    const size_t idx = static_cast<size_t>(by) * kWaterBlockDim + static_cast<size_t>(bx);
    return (m_waterBlockBits[idx >> 6] >> (idx & 63)) & 1ULL;
}

void GLRenderer::RebuildWaterBlockBits()
{
    std::fill(m_waterBlockBits.begin(), m_waterBlockBits.end(), 0ULL);
    for (int by = 0; by < kWaterBlockDim; ++by) {
        for (int bx = 0; bx < kWaterBlockDim; ++bx) {
            bool any = false;
            for (int dy = 0; dy < 8 && !any; ++dy) {
                for (int dx = 0; dx < 8 && !any; ++dx) {
                    const int cx = (bx << kWaterBlockShift) + dx;
                    const int cy = (by << kWaterBlockShift) + dy;
                    if (cx < ctMapSize && cy < ctMapSize && (FMap[cy][cx] & fmWaterA)) {
                        any = true;
                    }
                }
            }
            if (any) {
                const size_t idx = static_cast<size_t>(by) * kWaterBlockDim + static_cast<size_t>(bx);
                m_waterBlockBits[idx >> 6] |= (1ULL << (idx & 63));
            }
        }
    }
    m_waterBlockBitsValid = true;
}

// ---------------------------------------------------------------------------
// Phase 5: Overloaded CollectTerrainTile with hoisted fade constants.
// These are called from the frustum-bounded sweep in RenderGround.
// The original 3-arg version delegates to these for backward compat.
// ---------------------------------------------------------------------------

void GLRenderer::CollectTerrainTile(int x, int y, int r,
                                    float fadeStart, float fadeStartSq, float fadeEnd)
{
    (void)r;

    if (x >= ctMapSize - 1 || y >= ctMapSize - 1 || x < 0 || y < 0) {
        return;
    }

    const int localX = x - CCX + kViewGridCenter;
    const int localY = y - CCY + kViewGridCenter;
    if (localX < 0 || localY < 0 || localX + 1 >= kViewGridSize || localY + 1 >= kViewGridSize) {
        return;
    }
#ifdef GL_PERF_HOOKS
    ++m_terrainPerf.tileCandidates;
#endif

#ifdef GL_PERF_HOOKS
    if (CamSpin && !terrain_sweep::footprintRefreshed(localX, localY, 1)) {
        DoHalt("Stale terrain precache footprint (1x1)");
    }
#endif
    // Fetch vertices
    EPoint v00 = VMap[localY][localX];
    EPoint v10 = VMap[localY][localX + 1];
    EPoint v01 = VMap[localY + 1][localX];
    EPoint v11 = VMap[localY + 1][localX + 1];

    // Use the same geometry test as the 2x2 path. Object placement heights
    // are not terrain heights and can hide visible slopes at upward pitches.
    const uint8_t obj = OMap[y][x];
    const float backR = BackViewR + (obj != 255 ? MObjects[obj].info.BoundR : 0.0f);
    const float viewDistance = static_cast<float>(ctViewR * 256);
    if (!PassesTerrainTileGeometricCull(backR, viewDistance * viewDistance, v00, v10, v01, v11)) {
        return;
    }

    // Adjacent corners can share a fog cell; cache its index.
    const int fogCellX[2] = { ((x) & (ctMapSize - 1)) >> 1, ((x + 1) & (ctMapSize - 1)) >> 1 };
    const int fogCellY[2] = { ((y) & (ctMapSize - 1)) >> 1, ((y + 1) & (ctMapSize - 1)) >> 1 };
    int fogIdxGrid[2][2];
    fogIdxGrid[0][0] = FogsMap[fogCellY[0]][fogCellX[0]];
    fogIdxGrid[0][1] = (fogCellX[1] == fogCellX[0]) ? fogIdxGrid[0][0] : FogsMap[fogCellY[0]][fogCellX[1]];
    fogIdxGrid[1][0] = (fogCellY[1] == fogCellY[0]) ? fogIdxGrid[0][0] : FogsMap[fogCellY[1]][fogCellX[0]];
    fogIdxGrid[1][1] = (fogCellY[1] == fogCellY[0]) ? fogIdxGrid[0][1]
                      : (fogCellX[1] == fogCellX[0]) ? fogIdxGrid[1][0]
                      : FogsMap[fogCellY[1]][fogCellX[1]];
    const int fogIdx00 = fogIdxGrid[0][0];
    const int fogIdx10 = fogIdxGrid[0][1];
    const int fogIdx01 = fogIdxGrid[1][0];
    const int fogIdx11 = fogIdxGrid[1][1];

    v00.Fog = static_cast<int>(GetTerrainFogAmountForMapPoint(fogIdx00, v00.Fog, m_isUnderwater));
    v10.Fog = static_cast<int>(GetTerrainFogAmountForMapPoint(fogIdx10, v10.Fog, m_isUnderwater));
    v01.Fog = static_cast<int>(GetTerrainFogAmountForMapPoint(fogIdx01, v01.Fog, m_isUnderwater));
    v11.Fog = static_cast<int>(GetTerrainFogAmountForMapPoint(fogIdx11, v11.Fog, m_isUnderwater));

    Vector3d fog00 = GetCachedTerrainFogColor(fogIdx00);
    Vector3d fog10 = GetCachedTerrainFogColor(fogIdx10);
    Vector3d fog01 = GetCachedTerrainFogColor(fogIdx01);
    Vector3d fog11 = GetCachedTerrainFogColor(fogIdx11);

    // Smooth fog-volume transitions: blend corners toward tile average
    SmoothFogColors(fog00, fog10, fog01, fog11);

    // Phase 5: use cached m_isUnderwater to skip the global load
    float alpha00 = CalcTerrainAlpha(VertexDistanceSq(v00.v), fadeStart, fadeStartSq, fadeEnd, m_isUnderwater);
    float alpha10 = CalcTerrainAlpha(VertexDistanceSq(v10.v), fadeStart, fadeStartSq, fadeEnd, m_isUnderwater);
    float alpha01 = CalcTerrainAlpha(VertexDistanceSq(v01.v), fadeStart, fadeStartSq, fadeEnd, m_isUnderwater);
    float alpha11 = CalcTerrainAlpha(VertexDistanceSq(v11.v), fadeStart, fadeStartSq, fadeEnd, m_isUnderwater);

    // Step 5: Fog-aware distance fade
    // When fog is dense, distance fade has less effect, fog already obscures the view
    if (!m_isUnderwater) {
        const float fog00f = static_cast<float>(v00.Fog) / 200.0f;
        const float fog10f = static_cast<float>(v10.Fog) / 200.0f;
        const float fog01f = static_cast<float>(v01.Fog) / 200.0f;
        const float fog11f = static_cast<float>(v11.Fog) / 200.0f;

        const float fogAdjust00 = 1.0f - fog00f * 0.7f;
        const float fogAdjust10 = 1.0f - fog10f * 0.7f;
        const float fogAdjust01 = 1.0f - fog01f * 0.7f;
        const float fogAdjust11 = 1.0f - fog11f * 0.7f;

        alpha00 = std::clamp(alpha00 * fogAdjust00 + fog00f * 0.7f, 0.0f, 1.0f);
        alpha10 = std::clamp(alpha10 * fogAdjust10 + fog10f * 0.7f, 0.0f, 1.0f);
        alpha01 = std::clamp(alpha01 * fogAdjust01 + fog01f * 0.7f, 0.0f, 1.0f);
        alpha11 = std::clamp(alpha11 * fogAdjust11 + fog11f * 0.7f, 0.0f, 1.0f);
    }

    EmitVisibleTerrainTile(x, y, v00, v10, v01, v11,
                           fog00, fog10, fog01, fog11,
                           alpha00, alpha10, alpha01, alpha11);
}

bool GLRenderer::PassesTerrainTileGeometricCull(float backR, float viewDistanceSq,
                                                const EPoint& v00, const EPoint& v10,
                                                const EPoint& v01, const EPoint& v11)
{
    const auto cull = terrain_tile::Classify(v00.v, v10.v, v01.v, v11.v, FOVK, backR, viewDistanceSq);
#ifdef GL_PERF_HOOKS
    switch (cull) {
    case terrain_tile::Cull::Behind:   ++m_terrainPerf.backCulled; break;
    case terrain_tile::Cull::Side:     ++m_terrainPerf.frustumCulled; break;
    case terrain_tile::Cull::Distance: ++m_terrainPerf.distanceCulled; break;
    case terrain_tile::Cull::Visible: break;
    }
#endif
    return cull == terrain_tile::Cull::Visible;
}

void GLRenderer::EmitVisibleTerrainTile(int x, int y,
                                        const EPoint& v00, const EPoint& v10,
                                        const EPoint& v01, const EPoint& v11,
                                        const Vector3d& fog00, const Vector3d& fog10,
                                        const Vector3d& fog01, const Vector3d& fog11,
                                        float alpha00, float alpha10,
                                        float alpha01, float alpha11)
{
    // Alpha cull: skip tiles whose 4 vertex alphas are all below threshold
    const bool hasObject = (OMap[y][x] != 255 && MODELS);
    if (alpha00 < kAlphaCullThreshold && alpha10 < kAlphaCullThreshold &&
        alpha01 < kAlphaCullThreshold && alpha11 < kAlphaCullThreshold) {
#ifdef GL_PERF_HOOKS
        ++m_terrainPerf.alphaCulled;
#endif
        if (hasObject) {
            RenderObject(x, y);
        }
        return;
    }
#ifdef GL_PERF_HOOKS
    ++m_terrainPerf.emittedTiles;
#endif

    const bool reverse = (FMap[y][x] & fmReverse) != 0;
    const int direction = FMap[y][x] & 3;

    const int textureLayer = TMap1[y][x];
    if (textureLayer >= 0 && textureLayer < kMaxTerrainTextureLayers && Textures[textureLayer]) {
        const auto& uv = TerrainUV::GetQuad(reverse, direction);
        const float layer = static_cast<float>(textureLayer);

        TerrainVertex* dest = nullptr;
        if (m_terrainWritingDirect) {
            if (m_terrainStageCount + 4 > kTerrainStageVertices) {
                FlushTerrainStage();
            }
            if (m_terrainWritingDirect) {
                dest = m_terrainStage + m_terrainStageCount;
                m_terrainStageCount += 4;
            }
        }
        if (!dest) {
            dest = m_terrainWritePtr + m_terrainVertexCount;
            m_terrainVertexCount += 4;
        }

        if (reverse) {
            dest[0] = {v01.v.x, v01.v.y, v01.v.z, uv[0].x, uv[0].y, layer,
                       Light255ToByte(static_cast<float>(v01.Light)),
                       Light255ToByte(v01.Fog), Float01ToByte(alpha01), 0,
                       Float01ToByte(fog01.x), Float01ToByte(fog01.y),
                       Float01ToByte(fog01.z), 0};
            dest[1] = {v00.v.x, v00.v.y, v00.v.z, uv[1].x, uv[1].y, layer,
                       Light255ToByte(static_cast<float>(v00.Light)),
                       Light255ToByte(v00.Fog), Float01ToByte(alpha00), 0,
                       Float01ToByte(fog00.x), Float01ToByte(fog00.y),
                       Float01ToByte(fog00.z), 0};
            dest[2] = {v10.v.x, v10.v.y, v10.v.z, uv[2].x, uv[2].y, layer,
                       Light255ToByte(static_cast<float>(v10.Light)),
                       Light255ToByte(v10.Fog), Float01ToByte(alpha10), 0,
                       Float01ToByte(fog10.x), Float01ToByte(fog10.y),
                       Float01ToByte(fog10.z), 0};
            dest[3] = {v11.v.x, v11.v.y, v11.v.z, uv[3].x, uv[3].y, layer,
                       Light255ToByte(static_cast<float>(v11.Light)),
                       Light255ToByte(v11.Fog), Float01ToByte(alpha11), 0,
                       Float01ToByte(fog11.x), Float01ToByte(fog11.y),
                       Float01ToByte(fog11.z), 0};
        } else {
            dest[0] = {v00.v.x, v00.v.y, v00.v.z, uv[0].x, uv[0].y, layer,
                       Light255ToByte(static_cast<float>(v00.Light)),
                       Light255ToByte(v00.Fog), Float01ToByte(alpha00), 0,
                       Float01ToByte(fog00.x), Float01ToByte(fog00.y),
                       Float01ToByte(fog00.z), 0};
            dest[1] = {v10.v.x, v10.v.y, v10.v.z, uv[1].x, uv[1].y, layer,
                       Light255ToByte(static_cast<float>(v10.Light)),
                       Light255ToByte(v10.Fog), Float01ToByte(alpha10), 0,
                       Float01ToByte(fog10.x), Float01ToByte(fog10.y),
                       Float01ToByte(fog10.z), 0};
            dest[2] = {v11.v.x, v11.v.y, v11.v.z, uv[2].x, uv[2].y, layer,
                       Light255ToByte(static_cast<float>(v11.Light)),
                       Light255ToByte(v11.Fog), Float01ToByte(alpha11), 0,
                       Float01ToByte(fog11.x), Float01ToByte(fog11.y),
                       Float01ToByte(fog11.z), 0};
            dest[3] = {v01.v.x, v01.v.y, v01.v.z, uv[3].x, uv[3].y, layer,
                       Light255ToByte(static_cast<float>(v01.Light)),
                       Light255ToByte(v01.Fog), Float01ToByte(alpha01), 0,
                       Float01ToByte(fog01.x), Float01ToByte(fog01.y),
                       Float01ToByte(fog01.z), 0};
        }
    }

    if (hasObject) {
        RenderObject(x, y);
    }
}

// Phase 2: 2x2 chunked collection.  See GLRenderer.h for the contract.
void GLRenderer::CollectTerrainChunk2x2(int x, int y,
                                         float fadeStart, float fadeStartSq, float fadeEnd)
{
    // The block covers tiles (x,y),(x+1,y),(x,y+1),(x+1,y+1).  Each tile
    // needs 0 <= c <= ctMapSize-2 (CollectTerrainTile's [A] bound) and a
    // 2x2 VMap footprint inside the view grid ([C] bound).  The 3x3 shared
    // corner grid needs localX+2 <= kViewGridSize-1, i.e. localX <=
    // kViewGridSize-3, the same as the rightmost tile's [C] bound.  So the
    // block is valid iff all four tiles are valid.  Fall back otherwise.
    const bool mapOk = (x >= 0 && y >= 0 &&
                       x <= ctMapSize - 3 && y <= ctMapSize - 3);
    const int localX = x - CCX + kViewGridCenter;
    const int localY = y - CCY + kViewGridCenter;
    const bool gridOk = (localX >= 0 && localY >= 0 &&
                        localX <= kViewGridSize - 3 && localY <= kViewGridSize - 3);
    if (!mapOk || !gridOk) {
        CollectTerrainTile(x,     y,     0, fadeStart, fadeStartSq, fadeEnd);
        CollectTerrainTile(x + 1, y,     0, fadeStart, fadeStartSq, fadeEnd);
        CollectTerrainTile(x,     y + 1, 0, fadeStart, fadeStartSq, fadeEnd);
        CollectTerrainTile(x + 1, y + 1, 0, fadeStart, fadeStartSq, fadeEnd);
        return;
    }
#ifdef GL_PERF_HOOKS
    ++m_terrainPerf.chunkCandidates;
    m_terrainPerf.tileCandidates += 4;
#endif

    // Bounds already pre-clipped the coarse view sweep; compute per-tile
    // object-expanded back-plane margin directly for the tight corner cull.
    const unsigned char* omapRow[2] = { OMap[y], OMap[y + 1] };
    const unsigned short* tmapRow[2] = { TMap1[y], TMap1[y + 1] };
    const unsigned short* fmapRow[2] = { FMap[y], FMap[y + 1] };
    uint8_t om[2][2];
    float backR[2][2];
    for (int dj = 0; dj < 2; ++dj) {
        for (int di = 0; di < 2; ++di) {
            const uint8_t obj = omapRow[dj][x + di];
            om[dj][di] = obj;
            backR[dj][di] = BackViewR + (obj != 255 ? MObjects[obj].info.BoundR : 0.0f);
        }
    }

#ifdef GL_PERF_HOOKS
    if (CamSpin && !terrain_sweep::footprintRefreshed(localX, localY, 2)) {
        DoHalt("Stale terrain precache footprint (2x2)");
    }
#endif
    // Read the shared 3x3 grid of VMap corners as row pointers (9 reads for
    // 4 tiles vs 16) so the shared VMap rows stay read-only and no EPoint is
    // copied.
    const EPoint* vRow[3] = {
        &VMap[localY][localX],
        &VMap[localY + 1][localX],
        &VMap[localY + 2][localX]
    };

    // Geometric cull (back-plane, 4-corner frustum, 3D distance) BEFORE fog/alpha
    // math so culled tiles and corners skip FogsMap, CalcTerrainAlpha, and color smoothing.
    const float viewDistance = static_cast<float>(ctViewR * 256);
    const float viewDistanceSq = viewDistance * viewDistance;
    bool tilePass[2][2] = {};
    bool anyPass = false;
    unsigned int cornerMask = 0;
    for (int dj = 0; dj < 2; ++dj) {
        for (int di = 0; di < 2; ++di) {
            const bool pass = PassesTerrainTileGeometricCull(
                backR[dj][di], viewDistanceSq,
                vRow[dj][di], vRow[dj][di + 1],
                vRow[dj + 1][di], vRow[dj + 1][di + 1]);
            tilePass[dj][di] = pass;
            if (pass) {
                anyPass = true;
                cornerMask |= (1u << (dj * 3 + di))
                           |  (1u << (dj * 3 + di + 1))
                           |  (1u << ((dj + 1) * 3 + di))
                           |  (1u << ((dj + 1) * 3 + di + 1));
            }
        }
    }
    if (!anyPass) {
        return;
    }

    int          fogIdx[3][3];
    PackedFogRGB fogRgb[3][3];
    float        alpha[3][3];
    uint8_t      lightByte[3][3];
    uint8_t      fogByte[3][3];
    uint8_t      alphaByte[3][3];

    // Per-corner fog index / fog amount / fog colour / alpha, each corner
    // is shared by up to 4 tiles, so compute once and pre-pack uint8 bytes
    // for corners belonging to surviving tiles. Clear air skips FogsMap and
    // fog-adjusted alpha work altogether.
    const bool terrainFogActive = m_isUnderwater || (FOGON != 0);
    if (!terrainFogActive) {
        const PackedFogRGB clearFogRgb = GetCachedTerrainFogColorBytes(0);
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < 3; ++i) {
                fogIdx[j][i] = 0;
                if ((cornerMask & (1u << (j * 3 + i))) == 0) {
                    continue;
                }
                fogRgb[j][i] = clearFogRgb;
                const float cornerAlpha = CalcTerrainAlpha(
                    VertexDistanceSq(vRow[j][i].v), fadeStart, fadeStartSq, fadeEnd, false);
                alpha[j][i] = cornerAlpha;
                lightByte[j][i] = Light255ToByte(vRow[j][i].Light);
                fogByte[j][i] = 0;
                alphaByte[j][i] = (cornerAlpha >= 1.0f) ? 255 : Float01ToByte(cornerAlpha);
            }
        }
    } else {
        const int fogCellX[3] = { ((x) & (ctMapSize - 1)) >> 1,
                                  ((x + 1) & (ctMapSize - 1)) >> 1,
                                  ((x + 2) & (ctMapSize - 1)) >> 1 };
        const int fogCellY[3] = { ((y) & (ctMapSize - 1)) >> 1,
                                  ((y + 1) & (ctMapSize - 1)) >> 1,
                                  ((y + 2) & (ctMapSize - 1)) >> 1 };
        for (int j = 0; j < 3; ++j) {
            const bool sameFogRow = (j > 0 && fogCellY[j] == fogCellY[j - 1]);
            for (int i = 0; i < 3; ++i) {
                if (sameFogRow) {
                    fogIdx[j][i] = fogIdx[j - 1][i];
                } else if (i > 0 && fogCellX[i] == fogCellX[i - 1]) {
                    fogIdx[j][i] = fogIdx[j][i - 1];
                } else {
                    fogIdx[j][i] = FogsMap[fogCellY[j]][fogCellX[i]];
                }
                if ((cornerMask & (1u << (j * 3 + i))) == 0) {
                    continue;
                }
                const int cf = static_cast<int>(GetTerrainFogAmountForMapPoint(
                    fogIdx[j][i], vRow[j][i].Fog, m_isUnderwater));
                fogRgb[j][i] = GetCachedTerrainFogColorBytes(fogIdx[j][i]);
                float cornerAlpha = CalcTerrainAlpha(VertexDistanceSq(vRow[j][i].v), fadeStart, fadeStartSq, fadeEnd, m_isUnderwater);

                // Step 5: Fog-aware distance fade
                if (!m_isUnderwater && cf != 0) {
                    const float fogf = static_cast<float>(cf) / 200.0f;
                    const float fogAdjust = 1.0f - fogf * 0.7f;
                    cornerAlpha = std::clamp(cornerAlpha * fogAdjust + fogf * 0.7f, 0.0f, 1.0f);
                }
                alpha[j][i] = cornerAlpha;
                lightByte[j][i] = Light255ToByte(vRow[j][i].Light);
                fogByte[j][i] = Light255ToByte(cf);
                alphaByte[j][i] = (cornerAlpha >= 1.0f) ? 255 : Float01ToByte(cornerAlpha);
            }
        }
    }

    // Emit each geometric survivor into the L1 staging burst buffer without
    // per-tile SmoothedTileFogColors when all 4 corners share one fog volume.
    for (int dj = 0; dj < 2; ++dj) {
        for (int di = 0; di < 2; ++di) {
            if (!tilePass[dj][di]) continue;
            const int tx = x + di;
            const int ty = y + dj;
            const bool hasObject = (om[dj][di] != 255 && MODELS);

            if (alpha[dj][di] < kAlphaCullThreshold && alpha[dj][di + 1] < kAlphaCullThreshold &&
                alpha[dj + 1][di] < kAlphaCullThreshold && alpha[dj + 1][di + 1] < kAlphaCullThreshold) {
#ifdef GL_PERF_HOOKS
                ++m_terrainPerf.alphaCulled;
#endif
                if (hasObject) {
                    RenderObject(tx, ty);
                }
                continue;
            }
#ifdef GL_PERF_HOOKS
            ++m_terrainPerf.emittedTiles;
#endif

            const int textureLayer = tmapRow[dj][tx];
            if (textureLayer >= 0 && textureLayer < kMaxTerrainTextureLayers && Textures[textureLayer]) {
                const int f00 = fogIdx[dj][di];
                const int f10 = fogIdx[dj][di + 1];
                const int f01 = fogIdx[dj + 1][di];
                const int f11 = fogIdx[dj + 1][di + 1];
                PackedFogRGB tf[4];
                if (!terrainFogActive || (f00 == f10 && f00 == f01 && f00 == f11)) {
                    tf[0] = tf[1] = tf[2] = tf[3] = fogRgb[dj][di];
                } else {
                    const auto fog = SmoothedTileFogColors(
                        GetCachedTerrainFogColor(f00), GetCachedTerrainFogColor(f10),
                        GetCachedTerrainFogColor(f01), GetCachedTerrainFogColor(f11));
                    for (int k = 0; k < 4; ++k) {
                        tf[k] = {
                            Float01ToByte(fog[k].x),
                            Float01ToByte(fog[k].y),
                            Float01ToByte(fog[k].z)
                        };
                    }
                }

                const unsigned short tileFlags = fmapRow[dj][tx];
                const bool reverse = (tileFlags & fmReverse) != 0;
                const int direction = tileFlags & 3;
                const auto& uv = TerrainUV::GetQuad(reverse, direction);
                const float layer = static_cast<float>(textureLayer);

                TerrainVertex* dest = nullptr;
                if (m_terrainWritingDirect) {
                    if (m_terrainStageCount + 4 > kTerrainStageVertices) {
                        FlushTerrainStage();
                    }
                    if (m_terrainWritingDirect) {
                        dest = m_terrainStage + m_terrainStageCount;
                        m_terrainStageCount += 4;
                    }
                }
                if (!dest) {
                    dest = m_terrainWritePtr + m_terrainVertexCount;
                    m_terrainVertexCount += 4;
                }

                const auto& p00 = vRow[dj][di].v;
                const auto& p10 = vRow[dj][di + 1].v;
                const auto& p01 = vRow[dj + 1][di].v;
                const auto& p11 = vRow[dj + 1][di + 1].v;
                const uint8_t l00 = lightByte[dj][di],     fg00 = fogByte[dj][di],     a00 = alphaByte[dj][di];
                const uint8_t l10 = lightByte[dj][di + 1], fg10 = fogByte[dj][di + 1], a10 = alphaByte[dj][di + 1];
                const uint8_t l01 = lightByte[dj + 1][di], fg01 = fogByte[dj + 1][di], a01 = alphaByte[dj + 1][di];
                const uint8_t l11 = lightByte[dj + 1][di + 1], fg11 = fogByte[dj + 1][di + 1], a11 = alphaByte[dj + 1][di + 1];

                if (reverse) {
                    dest[0] = {p01.x, p01.y, p01.z, uv[0].x, uv[0].y, layer, l01, fg01, a01, 0, tf[2].r, tf[2].g, tf[2].b, 0};
                    dest[1] = {p00.x, p00.y, p00.z, uv[1].x, uv[1].y, layer, l00, fg00, a00, 0, tf[0].r, tf[0].g, tf[0].b, 0};
                    dest[2] = {p10.x, p10.y, p10.z, uv[2].x, uv[2].y, layer, l10, fg10, a10, 0, tf[1].r, tf[1].g, tf[1].b, 0};
                    dest[3] = {p11.x, p11.y, p11.z, uv[3].x, uv[3].y, layer, l11, fg11, a11, 0, tf[3].r, tf[3].g, tf[3].b, 0};
                } else {
                    dest[0] = {p00.x, p00.y, p00.z, uv[0].x, uv[0].y, layer, l00, fg00, a00, 0, tf[0].r, tf[0].g, tf[0].b, 0};
                    dest[1] = {p10.x, p10.y, p10.z, uv[1].x, uv[1].y, layer, l10, fg10, a10, 0, tf[1].r, tf[1].g, tf[1].b, 0};
                    dest[2] = {p11.x, p11.y, p11.z, uv[2].x, uv[2].y, layer, l11, fg11, a11, 0, tf[3].r, tf[3].g, tf[3].b, 0};
                    dest[3] = {p01.x, p01.y, p01.z, uv[3].x, uv[3].y, layer, l01, fg01, a01, 0, tf[2].r, tf[2].g, tf[2].b, 0};
                }
            }

            if (hasObject) {
                RenderObject(tx, ty);
            }
        }
    }
}

void GLRenderer::RebuildOversizedObjectPlacements()
{
    for (auto& block : m_oversizedObjectBlocks) {
        block.clear();
    }
    m_mapObjectCullExtents.fill({});
    std::array<uint8_t, 256> extentReady{};

    // RenderGround's row-range margin is three map cells. Placements whose
    // horizontal or vertical extent exceeds it can reach into the viewport
    // while their origin terrain cell remains outside the optimized sweep.
    constexpr float kTerrainSweepMargin = 3.0f * 256.0f;
    size_t placementCount = 0;
    for (int y = 0; y < ctMapSize; ++y) {
        for (int x = 0; x < ctMapSize; ++x) {
            const int objectIndex = OMap[y][x];
            if (objectIndex == 255 || !MObjects[objectIndex].model) {
                continue;
            }

            const TObject& object = MObjects[objectIndex];
            if (!extentReady[objectIndex]) {
                MapObjectCullExtent& extent = m_mapObjectCullExtents[objectIndex];
                extent.horizontal = object.info.BoundR;
                extent.vertical = (std::max)(
                    std::fabs(static_cast<float>(object.info.YLo)),
                    std::fabs(static_cast<float>(object.info.YHi)));

                // YLo/YHi is inaccurate for some shipped AREA7 models. Read
                // each object definition once per level instead of trusting
                // metadata that can clip several thousand units of geometry.
                for (int vertex = 0; vertex < object.model->VCount; ++vertex) {
                    const TPoint3d& point = object.model->gVertex[vertex];
                    extent.horizontal = (std::max)(
                        extent.horizontal, std::sqrt(point.x * point.x + point.z * point.z));
                    extent.vertical = (std::max)(extent.vertical, std::fabs(point.y));
                }

                // Animated map objects replace their base vertices with VTL
                // coordinates divided by eight. Include every stored frame so
                // no per-frame animation scan is needed by the collector.
                if ((object.info.flags & ofANIMATED) && object.vtl.aniData &&
                    object.vtl.FramesCount > 0) {
                    const size_t pointCount = static_cast<size_t>(object.model->VCount) *
                                              object.vtl.FramesCount;
                    const short int* coordinates = object.vtl.aniData.get();
                    for (size_t point = 0; point < pointCount; ++point) {
                        const float px = coordinates[point * 3 + 0] / 8.0f;
                        const float py = coordinates[point * 3 + 1] / 8.0f;
                        const float pz = coordinates[point * 3 + 2] / 8.0f;
                        extent.horizontal = (std::max)(
                            extent.horizontal, std::sqrt(px * px + pz * pz));
                        extent.vertical = (std::max)(extent.vertical, std::fabs(py));
                    }
                }
                extentReady[objectIndex] = 1;
            }

            const MapObjectCullExtent& extent = m_mapObjectCullExtents[objectIndex];
            if ((std::max)(extent.horizontal, extent.vertical) > kTerrainSweepMargin) {
                const int bx = x >> kOversizedObjectBlockShift;
                const int by = y >> kOversizedObjectBlockShift;
                m_oversizedObjectBlocks[by * kOversizedObjectBlockDim + bx].push_back({x, y});
                ++placementCount;
            }
        }
    }

    m_oversizedObjectPlacementsValid = true;
    LOG_INFO("Oversized map-object placements: %zu", placementCount);
}

void GLRenderer::CollectOversizedMapObjects()
{
    if (!MODELS) {
        return;
    }
    if (!m_oversizedObjectPlacementsValid) {
        RebuildOversizedObjectPlacements();
    }

    const float viewDistance = static_cast<float>(ctViewR * 256);
    const float viewDistanceSq = viewDistance * viewDistance;
    const int minX = (std::max)(0, CCX - ctViewR);
    const int maxX = (std::min)(ctMapSize - 1, CCX + ctViewR);
    const int minY = (std::max)(0, CCY - ctViewR);
    const int maxY = (std::min)(ctMapSize - 1, CCY + ctViewR);
    const int minBlockX = minX >> kOversizedObjectBlockShift;
    const int maxBlockX = maxX >> kOversizedObjectBlockShift;
    const int minBlockY = minY >> kOversizedObjectBlockShift;
    const int maxBlockY = maxY >> kOversizedObjectBlockShift;

    for (int by = minBlockY; by <= maxBlockY; ++by) {
        for (int bx = minBlockX; bx <= maxBlockX; ++bx) {
            const auto& placements =
                m_oversizedObjectBlocks[by * kOversizedObjectBlockDim + bx];
            for (const Vector2di& placement : placements) {
                // Blocks overlap the square around the view disk; reject their
                // slack and preserve the existing centre-distance fade limit.
                if (placement.x < minX || placement.x > maxX ||
                    placement.y < minY || placement.y > maxY) {
                    continue;
                }
                const size_t mapIndex = static_cast<size_t>(placement.y) * ctMapSize + placement.x;
                if (m_objectQueueMarks.size() == static_cast<size_t>(ctMapSize * ctMapSize) &&
                    m_objectQueueMarks[mapIndex]) {
                    continue;
                }

                Vector3d viewPosition;
                viewPosition.x = placement.x * 256.0f + 128.0f - CameraX;
                viewPosition.y = static_cast<float>(HMapO[placement.y][placement.x]) * ctHScale - CameraY;
                viewPosition.z = placement.y * 256.0f + 128.0f - CameraZ;
                if (VectorLengthSq(viewPosition) > viewDistanceSq) {
                    continue;
                }

                const int objectIndex = OMap[placement.y][placement.x];
                if (objectIndex == 255 || !MObjects[objectIndex].model) {
                    continue;
                }
                const MapObjectCullExtent& extent = m_mapObjectCullExtents[objectIndex];
                const float cullRadius = std::sqrt(
                    extent.horizontal * extent.horizontal +
                    extent.vertical * extent.vertical);
                if (SphereOutsideView(RotateVector(viewPosition), cullRadius)) {
                    continue;
                }

                // RenderObject's map-cell marker remains the authoritative
                // duplicate guard if collection paths change in the future.
                RenderObject(placement.x, placement.y);
            }
        }
    }
}

void GLRenderer::RenderGroundGpu()
{
    {
        GL_PERF_CPU_SCOPE("Terrain_FrameSetup");
#ifdef GL_PERF_HOOKS
        m_terrainPerf = {};
#endif
        m_worldModelItemCount = 0;
        m_transparentModelItems.clear();
        for (const Vector2di& object : m_objectList) {
            if (m_objectQueueMarks.size() == static_cast<size_t>(ctMapSize * ctMapSize)) {
                m_objectQueueMarks[static_cast<size_t>(object.y) * ctMapSize + object.x] = 0;
            }
        }
        m_objectList.clear();
    }

    m_isUnderwater = IsUnderwater();
    if (m_isUnderwater) {
        const float ndotv = (std::max)(0.0f, -std::sin(CameraBeta));
        const float inv = 1.0f - ndotv;
        const float inv2 = inv * inv;
        m_underwaterFresnel = 0.03f + 0.97f * (inv2 * inv2);
    } else {
        m_underwaterFresnel = 0.0f;
    }

    {
#ifdef GL_PERF_HOOKS
        GLPerfScope scope_walk("RenderGround_Walk", false);
#endif
        if (MODELS) {
            const float viewDist = static_cast<float>(ctViewR * 256);
            const float maxObjDistSq = (viewDist + 256.0f) * (viewDist + 256.0f);
            const float camCa = ca, camSa = sa, camCb = cb, camSb = sb;
            const float camX = CameraX, camY = CameraY, camZ = CameraZ;
            const float hScale = static_cast<float>(ctHScale);
            const float horizontalK = FOVK;
            const float verticalK = VideoCY > 0 ? CameraH / static_cast<float>(VideoCY) : 1.0f;
            const float sqrtH = std::sqrt(horizontalK * horizontalK + 1.0f);
            const float sqrtV = std::sqrt(verticalK * verticalK + 1.0f);
            for (const uint16_t chunkIdx : m_visibleObjectChunks) {
                const auto& objects = m_terrainChunks[chunkIdx].objects;
                for (const Vector2di& cell : objects) {
                    const float relX = static_cast<float>(cell.x * 256 + 128) - camX;
                    const float relZ = static_cast<float>(cell.y * 256 + 128) - camZ;
                    const float relY = static_cast<float>(HMapO[cell.y][cell.x]) * hScale - camY;
                    const float distSq = relX * relX + relY * relY + relZ * relZ;
                    if (distSq > maxObjDistSq) {
                        continue;
                    }
                    const float vx = relX * camCa + relZ * camSa;
                    const float vz1 = relZ * camCa - relX * camSa;
                    const float vy = relY * camCb - vz1 * camSb;
                    const float vz = vz1 * camCb + relY * camSb;
                    const int ob = OMap[cell.y][cell.x];
                    const float radius = MObjects[ob].info.BoundR + 256.0f;
                    if (vz > BackViewR + radius) {
                        continue;
                    }
                    if (std::fabs(vx) * horizontalK > -vz + BackViewR + radius * sqrtH ||
                        std::fabs(vy) * verticalK > -vz + BackViewR + radius * sqrtV) {
                        continue;
                    }
                    RenderObject(cell.x, cell.y);
                }
            }
            CollectOversizedMapObjects();
        }
    }

    {
        GL_PERF_SCOPE("Terrain_Batch");
        RenderTerrainGpu();
    }
#ifdef GL_PERF_HOOKS
    const uint32_t submittedTileCount =
        static_cast<uint32_t>(m_visibleTerrainChunks.size() * kTerrainChunkSize * kTerrainChunkSize);
    GL_PERF_TERRAIN_WORKLOAD(static_cast<uint32_t>(m_visibleTerrainChunks.size()),
                             submittedTileCount,
                             0, 0, 0, 0, 0,
                             -1, -1, // Shader-side emissions are not measured.
                             PrecachePointsSwept,
                             PrecacheWaterCells,
                             PrecacheFogOn);
#endif
}

void GLRenderer::RenderGround()
{
#ifdef GL_PERF_HOOKS
    GL_PERF_SCOPE("RenderGround");
#endif
    if (IsGpuTerrainActive()) {
        RenderGroundGpu();
        return;
    }

    {
    GL_PERF_CPU_SCOPE("Terrain_FrameSetup");
    BeginTerrainFrame();
#ifdef GL_PERF_HOOKS
    m_terrainPerf = {};
#endif
    m_worldModelItemCount = 0;
    m_transparentModelItems.clear();
    for (const Vector2di& object : m_objectList) {
        if (m_objectQueueMarks.size() == static_cast<size_t>(ctMapSize * ctMapSize)) {
            m_objectQueueMarks[static_cast<size_t>(object.y) * ctMapSize + object.x] = 0;
        }
    }
    m_objectList.clear();
    }

    // Cache IsUnderwater() and underwater Fresnel once per frame (Phase 5).
    m_isUnderwater = IsUnderwater();
    if (m_isUnderwater) {
        const float ndotv = (std::max)(0.0f, -std::sin(CameraBeta));
        const float inv = 1.0f - ndotv;
        const float inv2 = inv * inv;
        m_underwaterFresnel = 0.03f + 0.97f * (inv2 * inv2);
    } else {
        m_underwaterFresnel = 0.0f;
    }

    // Phase 3: lazily rebuild the water bitmask if it was invalidated
    // by a level transition (the bitmap must be built AFTER the new
    // level's FMap has been populated by LoadResources).
    if (NeedWater && !m_waterBlockBitsValid) {
        RebuildWaterBlockBits();
    }

    // If water is needed this frame, begin water collection here so the
    // water constants are ready for the ring walk.
    if (NeedWater) {
        BeginWaterFrame();
    }

    // Precompute water distance/fade constants once for the ring walk.
    float wViewDistSq = 0.0f, wFadeStart = 0.0f, wFadeStartSq = 0.0f;
    float wFadeEnd = 0.0f, wFadeEndSq = 0.0f;
    if (NeedWater) {
        const float vd = static_cast<float>(ctViewR * 256);
        wViewDistSq = vd * vd;
        wFadeStart = static_cast<float>((ctViewR - 8) << 8);
        wFadeStartSq = wFadeStart * wFadeStart;
        wFadeEnd = 256.0f * static_cast<float>(ctViewR - 4);
        wFadeEndSq = wFadeEnd * wFadeEnd;
    }

    // Hoist terrain fade constants once per frame (Phase 5) so that
    // CollectTerrainTile doesn't recompute them
    // per call.
    const float tFadeStart = static_cast<float>((ctViewR - 8) << 8);
    const float tFadeStartSq = tFadeStart * tFadeStart;
    const float tFadeEnd = 256.0f * static_cast<float>(ctViewR - 4);

    // Phase 1: Frustum-bounded row sweep (replaces the full-disk ring walk).
    //
    // Camera space (per RotateVector in Vector.cpp; this engine's sign
    // convention is FORWARD = cz < 0, BEHIND = cz > 0, confirmed by the
    // coarse test `cz<0 && |cx|>-cz+...` and the projection `v.x/v.z`):
    //   cx  = wx*ca + wz*sa           (lateral)
    //   cz1 = wz*ca - wx*sa           (forward, pre-pitch)
    //   cz  = cz1*cb + wy*sb          (forward, post-pitch)
    // For a cell center at the true camera-relative offset (dx,dy), in
    // 256-unit cells:
    //   cx  = 256*(dx*ca + dy*sa)
    //   cz1 = 256*(dy*ca - dx*sa)
    // The precise per-corner frustum test in CollectTerrainTile keeps a
    // corner when |cx|*FOVK <= -cz + backR.  Substituting cz = cz1*cb + wy*sb
    // and using the most permissive terrain height wyEff (a safe superset
    // over the global height range, so the bound never misses a visible
    // tile regardless of pitch) yields two half-planes in (dx,dy):
    //   right:  Ar*dx + Br*dy <= Cr
    //   left:   Al*dx + Bl*dy >= Cl
    //   Ar = ca*FOVK - sa*cb,  Br = sa*FOVK + ca*cb
    //   Al = ca*FOVK + sa*cb,  Bl = sa*FOVK - ca*cb
    //   Cr = (backR - wyEff*sb)/256,  Cl = -Cr
    // For each row dy the sign of Ar/Al decides whether the edge gives a
    // lower or upper dx bound; a zero coefficient means the edge is
    // parallel to the row and the whole row is either in that half-plane
    // or outside it (skip).  The dx range is intersected with the
    // view-distance disk dx^2+dy^2 <= ctViewR^2 (a superset of the per-tile
    // 3D distance cull, since 3D distance >= 2D distance). The frustum
    // half-planes are expanded in both axes for tile-corner and rounding
    // slack before a row can be rejected. The per-tile four-corner and
    // distance culls remove the extra candidates before emission.
    {
#ifdef GL_PERF_HOOKS
        GLPerfScope scope_walk("RenderGround_Walk", false);
#endif
        // The precache uses this same walk (including pairing/rounding),
        // then projects each visited chunk onto its three vertex rows.
        const terrain_sweep::Bounds bounds(CCX, CCY, ctMapSize, ctViewR,
            CameraX, CameraZ, CameraY, ctHScale, ca, sa, cb, sb, FOVK, BackViewR);

        // Phase 2: process rows two at a time so the 2x2 chunk can share
        // VMap corners vertically as well as horizontally (9 reads for 4
        // tiles vs 16).  The block spans the UNION of the two rows' dx-ranges
        // (each row's range is a superset of its visible tiles, and the union
        // is a superset of both, so no row's visible tile is missed; the
        // per-tile culls in CollectTerrainChunk2x2 remove the slack).
        bounds.visitSpans([&](int y, int xLeft, int xRight, int rows) {
            for (int x = xLeft; x <= xRight; x += rows) {
                if (rows == 2) {
                    CollectTerrainChunk2x2(x, y, tFadeStart, tFadeStartSq, tFadeEnd);
                } else {
                    CollectTerrainTile(x, y, 0, tFadeStart, tFadeStartSq, tFadeEnd);
                }
                if (NeedWater) {
                    if (rows == 2 && (x & 7) != 7 && (y & 7) != 7) {
                        // All four cells sit in one 8x8 water block, so a single
                        // lookup covers the whole 2x2 chunk.
                        if (BlockHasWater(x, y)) {
                            for (int dj = 0; dj < 2; ++dj) {
                                for (int di = 0; di < 2; ++di) {
                                    CollectWaterTileFast(x + di, y + dj, 0, wViewDistSq, wFadeStart, wFadeStartSq, wFadeEnd, wFadeEndSq);
                                }
                            }
                        }
                    } else {
                        for (int dj = 0; dj < rows; ++dj) {
                            for (int di = 0; di < rows; ++di) {
                                const int wx = x + di;
                                const int wy = y + dj;
                                if (BlockHasWater(wx, wy)) {
                                    CollectWaterTileFast(wx, wy, 0, wViewDistSq, wFadeStart, wFadeStartSq, wFadeEnd, wFadeEndSq);
                                }
                            }
                        }
                    }
                }
            }
        });

        // Terrain rows are bounded using ordinary tile dimensions. A large
        // cave roof, cliff, or tall custom model can remain visible after its
        // origin cell falls outside that range. Queue those sparse placements
        // independently so OpenGL's clipper receives the complete model.
        CollectOversizedMapObjects();
    }

    {
        GL_PERF_SCOPE("Terrain_Batch");
        RenderTerrain();
    }
#ifdef GL_PERF_HOOKS
    GL_PERF_TERRAIN_WORKLOAD(m_terrainPerf.chunkCandidates,
                             m_terrainPerf.tileCandidates,
                             0, // Retain the coarse-cull column in existing perf logs.
                             m_terrainPerf.backCulled,
                             m_terrainPerf.frustumCulled,
                             m_terrainPerf.distanceCulled,
                             m_terrainPerf.alphaCulled,
                             m_terrainPerf.emittedTiles,
                             m_terrainVertexCount,
                             PrecachePointsSwept,
                             PrecacheWaterCells,
                             PrecacheFogOn);
#endif
}
#endif // _gl
