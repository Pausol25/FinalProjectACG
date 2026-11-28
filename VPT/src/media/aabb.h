#ifndef VPT_AABB_H
#define VPT_AABB_H

#include <cmath>

#include "../core/vector3d.h"

namespace vpt {

// Near and far parametric distances of a ray against a box (the vec2 of the GLSL version)
struct Interval
{
    double tNear;
    double tFar;
};

// Class function (C++ port of the GLSL intersectAABB):
// adapted from intersectCube in https://github.com/evanw/webgl-path-tracing/blob/master/webgl-path-tracing.js
// Computes the near and far intersections of the box using the slab method.
// No intersection means tNear > tFar.
// Directions with a 0 component give +-inf (IEEE), as in GLSL. Only a ray parallel to a face
// AND lying exactly on its plane gives 0/0 = NaN; it is then reported as a miss (grazing
// boundary case, irrelevant for rendering).
inline Interval intersectAABB(const Vector3D& rayOrigin, const Vector3D& rayDir,
                              const Vector3D& boxMin, const Vector3D& boxMax)
{
    const double tMinX = (double(boxMin.x) - rayOrigin.x) / rayDir.x;
    const double tMinY = (double(boxMin.y) - rayOrigin.y) / rayDir.y;
    const double tMinZ = (double(boxMin.z) - rayOrigin.z) / rayDir.z;
    const double tMaxX = (double(boxMax.x) - rayOrigin.x) / rayDir.x;
    const double tMaxY = (double(boxMax.y) - rayOrigin.y) / rayDir.y;
    const double tMaxZ = (double(boxMax.z) - rayOrigin.z) / rayDir.z;

    const double t1x = std::fmin(tMinX, tMaxX), t2x = std::fmax(tMinX, tMaxX);
    const double t1y = std::fmin(tMinY, tMaxY), t2y = std::fmax(tMinY, tMaxY);
    const double t1z = std::fmin(tMinZ, tMaxZ), t2z = std::fmax(tMinZ, tMaxZ);

    const double tNear = std::fmax(std::fmax(t1x, t1y), t1z);
    const double tFar  = std::fmin(std::fmin(t2x, t2y), t2z);
    return { tNear, tFar };
}

// Axis-aligned bounding box. Used as the region where a participating medium lives
// and as the bounds of the ShapeGroup hierarchy.
struct AABB
{
    Vector3D pMin;
    Vector3D pMax;

    AABB() = default;
    AABB(const Vector3D& pMin_, const Vector3D& pMax_) : pMin(pMin_), pMax(pMax_) {}

    bool contains(const Vector3D& p) const
    {
        return p.x >= pMin.x && p.x <= pMax.x &&
               p.y >= pMin.y && p.y <= pMax.y &&
               p.z >= pMin.z && p.z <= pMax.z;
    }

    // Parametric interval [t0, t1] of the ray o + t*d inside the box (t0 may be negative
    // if o is inside the box). False if the ray misses the box.
    bool intersect(const Vector3D& o, const Vector3D& d, double& t0, double& t1) const
    {
        const Interval it = intersectAABB(o, d, pMin, pMax);
        t0 = it.tNear;
        t1 = it.tFar;
        return t0 <= t1;
    }
};

} // namespace vpt

#endif // VPT_AABB_H
