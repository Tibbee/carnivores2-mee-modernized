#pragma once

#include "MathTypes.h"

namespace terrain_tile {
enum class Cull { Visible, Behind, Side, Distance };

// Use the true view-space terrain corners, not the object placement height.
inline Cull Classify(const Vector3d& v00, const Vector3d& v10,
                     const Vector3d& v01, const Vector3d& v11,
                     float fovk, float backR, float viewDistanceSq)
{
    if (v00.z > backR && v10.z > backR && v01.z > backR && v11.z > backR) {
        return Cull::Behind;
    }

    const auto outsideSide = [=](float side) {
        const float k = side * fovk;
        return v00.x * k > -v00.z + backR && v10.x * k > -v10.z + backR &&
               v01.x * k > -v01.z + backR && v11.x * k > -v11.z + backR;
    };
    if (outsideSide(1.0f) || outsideSide(-1.0f)) {
        return Cull::Side;
    }

    const float x = (v00.x + v11.x) * 0.5f;
    const float y = (v00.y + v11.y) * 0.5f;
    const float z = (v00.z + v11.z) * 0.5f;
    if (x * x + y * y + z * z > viewDistanceSq) {
        return Cull::Distance;
    }
    return Cull::Visible;
}
} // namespace terrain_tile
