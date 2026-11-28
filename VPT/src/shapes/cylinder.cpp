#include "cylinder.h"

#include <algorithm>
#include <cmath>

Cylinder::Cylinder(const Vector3D& p0_, const Vector3D& p1_, double radius_, Material* material_)
    : Shape(Matrix4x4(), material_), p0(p0_), p1(p1_), radius(radius_)
{
    const Vector3D a = p1 - p0;
    height = a.length();
    axis = a / height;
}

bool Cylinder::hitT(const Ray& ray, double& tHit) const
{
    // Remove the axial component and solve |oPerp + t dPerp|^2 = r^2
    const Vector3D o = ray.o - p0;
    const double dA = dot(ray.d, axis);
    const double oA = dot(o, axis);
    const Vector3D dPerp = ray.d - axis * dA;
    const Vector3D oPerp = o - axis * oA;

    const double A = dot(dPerp, dPerp);
    if (A < 1e-14)
        return false;
    const double B = 2.0 * dot(oPerp, dPerp);
    const double C = dot(oPerp, oPerp) - radius * radius;
    const double disc = B * B - 4.0 * A * C;
    if (disc < 0.0)
        return false;
    const double sq = std::sqrt(disc);
    const double roots[2] = { (-B - sq) / (2.0 * A), (-B + sq) / (2.0 * A) };

    for (double t : roots) {
        if (t < ray.minT || t > ray.maxT)
            continue;
        const double h = oA + t * dA;   // position along the axis
        if (h >= 0.0 && h <= height) {
            tHit = t;
            return true;
        }
    }
    return false;
}

bool Cylinder::rayIntersect(const Ray& ray, Intersection& its) const
{
    double t;
    if (!hitT(ray, t))
        return false;
    ray.maxT = t;
    its.itsPoint = ray.o + ray.d * t;
    const Vector3D v = its.itsPoint - p0;
    its.normal = (v - axis * dot(v, axis)).normalized();
    its.shape = this;
    return true;
}

bool Cylinder::rayIntersectP(const Ray& ray) const
{
    double t;
    return hitT(ray, t);
}

vpt::AABB Cylinder::getBounds() const
{
    const Vector3D r(radius, radius, radius);
    const Vector3D lo(std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::min(p0.z, p1.z));
    const Vector3D hi(std::max(p0.x, p1.x), std::max(p0.y, p1.y), std::max(p0.z, p1.z));
    return vpt::AABB(lo - r, hi + r);
}
