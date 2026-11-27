// ==========================================================================
// GLShadow.cpp: Projected shadow rendering
// ==========================================================================

#include "Hunt.h"
#include "GLRenderer.h"
#include "Renderer/GLUtils.h"

#ifdef _gl

#include "glad/glad.h"
#include <cmath>
#include <iterator>

namespace {

float CharacterShadowAlpha(const TCharacter& character)
{
    constexpr float opacity = 0x60 / 255.0f;
    if (character.Health != 0) return opacity;
    if (character.CType == 11) return 0.0f;

    if (Tranq) {
        // The tranquilizer path sets Health to zero, even though the animal
        // is only asleep. Keep the shadow through the configured sleep loop.
        const auto& deaths = DinoInfo[character.CType].deathType;
        if (character.deathType < 0 ||
            static_cast<size_t>(character.deathType) >= std::size(deaths)) return 0.0f;
        const auto& death = deaths[character.deathType];
        return !death.nosleep && character.Phase == death.sleep ? opacity : 0.0f;
    }

    const int aniTime = character.pinfo->Animation[character.Phase].AniTime;
    if (aniTime <= 0 || character.FTime >= aniTime - 1) return 0.0f;
    return opacity * static_cast<float>(aniTime - character.FTime) / static_cast<float>(aniTime);
}

int ReceiverCell(float coord)
{
    using shadow_projection::kCellSize;
    return static_cast<int>(std::clamp(coord / kCellSize, 0.0f, static_cast<float>(ctMapSize - 2)));
}

} // namespace

void GLRenderer::BuildCharacterShadowVertices(const TCharacter& character, float alpha,
                                              std::vector<ModelVertex>& outVerts)
{
    using namespace shadow_projection;

    const TModel* model = character.pinfo->mptr.get();
    if (!model || !model->gFace || model->VCount <= 0 || model->FCount <= 0) return;

    // ChInfo's mesh vertices are shared by every dinosaur of a species.
    // Evaluate into scratch instead of reading whichever one drew last.
    m_shadowPoseScratch.resize(model->VCount);
    if (!BuildCharacterPose(character, m_shadowPoseScratch.data())) return;

    const float yaw = pi / 2.0f - character.alpha;
    const float cosine = std::cos(yaw);
    const float sine = std::sin(yaw);
    auto& projected = m_shadowProjectedScratch;
    projected.resize(model->VCount);

    float minX = character.pos.x, maxX = minX;
    float minZ = character.pos.z, maxZ = minZ;
    for (int i = 0; i < model->VCount; ++i) {
        const TPoint3d& pose = m_shadowPoseScratch[i];
        const float offset = pose.y * SunShadowK;
        const Point p = {
            character.pos.x + (pose.x * cosine + pose.z * sine) + offset,
            character.pos.z + (pose.z * cosine - pose.x * sine) + offset
        };
        if (!std::isfinite(p.x) || !std::isfinite(p.z)) return;
        projected[i] = p;
        minX = (std::min)(minX, p.x);
        maxX = (std::max)(maxX, p.x);
        minZ = (std::min)(minZ, p.z);
        maxZ = (std::max)(maxZ, p.z);
    }

    // Cull the receiver footprint, not the dinosaur: the shadow can still
    // be on screen when the body is outside it.
    int low = 255, high = 0;
    const int firstX = ReceiverCell(minX);
    const int lastX = ReceiverCell(maxX);
    const int firstZ = ReceiverCell(minZ);
    const int lastZ = ReceiverCell(maxZ);
    for (int z = firstZ; z <= lastZ + 1; ++z) {
        for (int x = firstX; x <= lastX + 1; ++x) {
            const int height = HMap[z][x];
            low = (std::min)(low, height);
            high = (std::max)(high, height);
        }
    }
    const float minY = static_cast<float>(low) * ctHScale;
    const float maxY = static_cast<float>(high) * ctHScale;
    Vector3d center = {
        (minX + maxX) * 0.5f - CameraX,
        (minY + maxY) * 0.5f - CameraY,
        (minZ + maxZ) * 0.5f - CameraZ
    };
    const float radius = VectorLength({(maxX - minX) * 0.5f, (maxY - minY) * 0.5f, (maxZ - minZ) * 0.5f});
    if (SphereOutsideView(RotateVector(center), radius)) return;

    const bool needFog = FOGON != 0;
    const Vector3d distFog = GetDistanceFogColor();
    const PackedFogByte clearFog = {
        0, Float01ToByte(distFog.x), Float01ToByte(distFog.y), Float01ToByte(distFog.z)
    };
    const uint8_t alphaByte = Float01ToByte(alpha);

    const auto makeVertex = [&](Point p, Point origin, const Heights& heights, bool reverse, bool firstHalf) {
        Vector3d ground = {
            (origin.x - CameraX) + p.x * kCellSize,
            ReceiverHeight(p, heights, reverse, firstHalf) - CameraY,
            (origin.z - CameraZ) + p.z * kCellSize
        };
        PackedFogByte fog = clearFog;
        if (needFog) {
            const FogSample sample = SampleFogAtPointInline<false>(ground, false);
            fog = {Float01ToByte(sample.amount), Float01ToByte(sample.color.x),
                   Float01ToByte(sample.color.y), Float01ToByte(sample.color.z)};
        }
        const Vector3d view = RotateVector(ground);
        return ModelVertex{view.x, view.y, view.z, 0.0f, 0.0f,
            0, fog.amount, alphaByte, 0, fog.r, fog.g, fog.b, {0,0,0,0,0}};
    };

    // Project both sides of the caster. The stencil pass unions overlapping
    // faces, so camera-facing culling would only punch holes in the silhouette.
    for (int f = 0; f < model->FCount; ++f) {
        const TFace& face = model->gFace[f];
        const Triangle tri = {projected[face.v1], projected[face.v2], projected[face.v3]};
        if (TwiceArea(tri[0], tri[1], tri[2]) == 0.0f) continue;

        const int x0 = ReceiverCell((std::min)({tri[0].x, tri[1].x, tri[2].x}));
        const int x1 = ReceiverCell((std::max)({tri[0].x, tri[1].x, tri[2].x}));
        const int z0 = ReceiverCell((std::min)({tri[0].z, tri[1].z, tri[2].z}));
        const int z1 = ReceiverCell((std::max)({tri[0].z, tri[1].z, tri[2].z}));
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const Point origin = {x * kCellSize, z * kCellSize};
                const auto cell = ClipToCell(tri, origin);
                if (cell.count < 3) continue;

                const bool reverse = (FMap[z][x] & fmReverse) != 0;
                const Heights heights = {
                    static_cast<float>(HMap[z][x]) * ctHScale,
                    static_cast<float>(HMap[z][x + 1]) * ctHScale,
                    static_cast<float>(HMap[z + 1][x]) * ctHScale,
                    static_cast<float>(HMap[z + 1][x + 1]) * ctHScale
                };
                for (bool firstHalf : {true, false}) {
                    const auto polygon = ClipToReceiver(cell, reverse, firstHalf);
                    if (polygon.count < 3) continue;
                    std::array<ModelVertex, 8> vertices;
                    for (int i = 0; i < polygon.count; ++i) {
                        vertices[i] = makeVertex(polygon.points[i], origin, heights, reverse, firstHalf);
                    }
                    for (int i = 1; i + 1 < polygon.count; ++i) {
                        if (TwiceArea(polygon.points[0], polygon.points[i], polygon.points[i + 1]) == 0.0f)
                            continue;
                        outVerts.push_back(vertices[0]);
                        outVerts.push_back(vertices[i]);
                        outVerts.push_back(vertices[i + 1]);
                    }
                }
            }
        }
    }
}

void GLRenderer::DrawProjectedShadowRanges(const std::vector<GLsizei>& vertexCounts)
{
    // Only the first depth-passing fragment from this caster blends. A new
    // reference lets a different creature's shadow blend at the same pixel.
    glEnable(GL_STENCIL_TEST);
    glStencilMask(m_shadowStencilMask);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);

    GLint first = 0;
    GLuint reference = 1;
    for (const GLsizei count : vertexCounts) {
        // Never reuse a reference while the stencil buffer can still contain it.
        if (reference > m_shadowStencilMask) {
            glClear(GL_STENCIL_BUFFER_BIT);
            reference = 1;
        }
        glStencilFunc(GL_NOTEQUAL, static_cast<GLint>(reference++), m_shadowStencilMask);
        glDrawArrays(GL_TRIANGLES, first, count);
        GL_PERF_DRAW(count / 3);
        first += count;
    }

    // Stencil is reserved for projected shadows; leave it disabled and reset
    // its state for the subsequent water, effect and UI passes.
    glStencilFunc(GL_ALWAYS, 0, ~0u);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glStencilMask(~0u);
    glDisable(GL_STENCIL_TEST);
}

void GLRenderer::RenderProjectedShadows()
{
#ifdef GL_PERF_HOOKS
    GL_PERF_SCOPE("RenderProjectedShadows");
#endif
    if (!SHADOWS3D || IsUnderwater()) {
        return;
    }

    m_shadowSortScratch.clear();
    if (m_shadowSortScratch.capacity() < static_cast<size_t>(ChCount)) {
        m_shadowSortScratch.reserve(ChCount);
    }

    const float radius = static_cast<float>(256 * (ctViewR - 8));
    const float radiusSq = radius * radius;
    for (int i = 0; i < ChCount; ++i) {
        const TCharacter& character = Characters[i];
        if (!character.pinfo) continue;
        const float distanceSq = VectorLengthSq({character.pos.x - CameraX,
            character.pos.y - CameraY, character.pos.z - CameraZ});
        if (distanceSq > radiusSq) continue;

        const float alpha = CharacterShadowAlpha(character);
        if (alpha > 0.005f) m_shadowSortScratch.push_back({distanceSq, alpha, &character});
    }
    std::sort(m_shadowSortScratch.begin(), m_shadowSortScratch.end(),
              [](const auto& a, const auto& b) { return a.distanceSq > b.distanceSq; });

    const bool batchShadows = GpuFeatureEnabled(GPUF_SHADOWS_INSTANCING);
    m_shadowBatchScratch.clear();
    m_shadowVertexCounts.clear();
    if (batchShadows) {
        m_shadowBatchScratch.reserve(m_shadowSortScratch.size() * static_cast<size_t>(384));
        m_shadowVertexCounts.reserve(m_shadowSortScratch.size());
    }

    const auto projection = BuildLegacyProjection();
    const auto drawShadows = [&] {
        if (m_shadowVertexCounts.empty()) return;

        // A projected shadow must not be illuminated by the flashlight.
        DrawModelVertices(m_whiteTexture, m_shadowBatchScratch, projection, true, true, false,
                          /*tintByFogColor=*/false, /*worldLit=*/false, NightDrawKind::World,
                          &m_shadowVertexCounts);
        m_shadowBatchScratch.clear();
        m_shadowVertexCounts.clear();
    };

    for (const auto& entry : m_shadowSortScratch) {
        const size_t first = m_shadowBatchScratch.size();
        BuildCharacterShadowVertices(*entry.character, entry.alpha, m_shadowBatchScratch);
        const size_t count = m_shadowBatchScratch.size() - first;
        if (count == 0) continue;
        m_shadowVertexCounts.push_back(static_cast<GLsizei>(count));

        if (!batchShadows) drawShadows();
    }
    drawShadows();
}

#endif // _gl
