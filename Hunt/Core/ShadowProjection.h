#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace shadow_projection {

inline constexpr float kCellSize = 256.0f;

struct Point {
    float x, z;
};

using Triangle = std::array<Point, 3>;

struct Bounds {
    float minX, maxX, minZ, maxZ;
};

inline Bounds TriangleBounds(const Triangle& tri)
{
    return {
        (std::min)({tri[0].x, tri[1].x, tri[2].x}),
        (std::max)({tri[0].x, tri[1].x, tri[2].x}),
        (std::min)({tri[0].z, tri[1].z, tri[2].z}),
        (std::max)({tri[0].z, tri[1].z, tri[2].z})
    };
}

enum CellEdge : unsigned {
    kMinX = 1, kMaxX = 2, kMinZ = 4, kMaxZ = 8
};

inline unsigned CellEdgesToClip(const Bounds& bounds, Point origin)
{
    return (bounds.minX < origin.x ? kMinX : 0u) |
           (bounds.maxX > origin.x + kCellSize ? kMaxX : 0u) |
           (bounds.minZ < origin.z ? kMinZ : 0u) |
           (bounds.maxZ > origin.z + kCellSize ? kMaxZ : 0u);
}

struct Polygon {
    // A triangle clipped by the four cell edges and one diagonal.
    std::array<Point, 8> points{};
    int count = 0;
};

inline float TwiceArea(Point a, Point b, Point c)
{
    return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
}

// Clip to a half-plane a*x + b*z + c >= 0. Coordinates are cell-local.
inline Polygon Clip(const Polygon& in, float a, float b, float c)
{
    Polygon out;
    if (in.count == 0) return out;
    Point prev = in.points[in.count - 1];
    float dPrev = a * prev.x + b * prev.z + c;
    for (int i = 0; i < in.count; ++i) {
        const Point next = in.points[i];
        const float dNext = a * next.x + b * next.z + c;
        if ((dPrev < 0.0f && dNext > 0.0f) || (dPrev > 0.0f && dNext < 0.0f)) {
            const float t = dPrev / (dPrev - dNext);
            Point p = {prev.x + (next.x - prev.x) * t, prev.z + (next.z - prev.z) * t};
            if (b == 0.0f) p.x = -c / a;
            if (a == 0.0f) p.z = -c / b;
            out.points[out.count++] = p;
        }
        if (dNext >= 0.0f) out.points[out.count++] = next;
        prev = next;
        dPrev = dNext;
    }
    return out;
}

inline Polygon ClipToCell(const Triangle& tri, Point origin, unsigned edges)
{
    Polygon p;
    p.count = 3;
    for (int i = 0; i < 3; ++i) {
        p.points[i] = {(tri[i].x - origin.x) / kCellSize, (tri[i].z - origin.z) / kCellSize};
    }
    if (edges & kMinX) p = Clip(p, 1, 0, 0);
    if (edges & kMaxX) p = Clip(p, -1, 0, 1);
    if (edges & kMinZ) p = Clip(p, 0, 1, 0);
    if (edges & kMaxZ) p = Clip(p, 0, -1, 1);
    return p;
}

inline Polygon ClipToCell(const Triangle& tri, Point origin)
{
    return ClipToCell(tri, origin, CellEdgesToClip(TriangleBounds(tri), origin));
}

enum ReceiverHalf : unsigned {
    kFirstHalf = 1, kSecondHalf = 2, kBothHalves = kFirstHalf | kSecondHalf
};

inline unsigned ReceiverHalves(const Polygon& cell, bool reverse)
{
    unsigned halves = 0;
    for (int i = 0; i < cell.count && halves != kBothHalves; ++i) {
        const Point p = cell.points[i];
        const float side = reverse ? -p.x - p.z + 1.0f : p.x - p.z;
        if (side > 0.0f) halves |= kFirstHalf;
        if (side < 0.0f) halves |= kSecondHalf;
    }
    // Keep the original clip/area checks for a polygon on the diagonal.
    return halves == 0 ? kBothHalves : halves;
}

inline Polygon ClipToReceiver(const Polygon& cell, bool reverse, bool firstHalf)
{
    const float sign = firstHalf ? 1.0f : -1.0f;
    // Normal: x >= z. Reverse: x + z <= 1. The latter flips the tile diagonal.
    return Clip(cell, reverse ? -sign : sign, -sign, reverse ? sign : 0.0f);
}

struct Heights {
    float h00, h10, h01, h11;
};

inline float ReceiverHeight(Point p, const Heights& h, bool reverse, bool firstHalf)
{
    if (reverse) {
        if (firstHalf) return h.h00 + (h.h10 - h.h00) * p.x + (h.h01 - h.h00) * p.z;
        return h.h11 + (h.h01 - h.h11) * (1.0f - p.x) + (h.h10 - h.h11) * (1.0f - p.z);
    }
    if (firstHalf) return h.h00 + (h.h10 - h.h00) * p.x + (h.h11 - h.h10) * p.z;
    return h.h00 + (h.h11 - h.h01) * p.x + (h.h01 - h.h00) * p.z;
}

} // namespace shadow_projection
