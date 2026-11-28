#ifndef CYLINDER_H
#define CYLINDER_H

#include "shape.h"
#include "../media/aabb.h"

// Finite open cylinder between p0 and p1 (any orientation), radius r.
// No caps: in the trees the ends are covered by spherical joints.
class Cylinder : public Shape
{
public:
    Cylinder() = delete;
    Cylinder(const Vector3D& p0_, const Vector3D& p1_, double radius_, Material* material_);

    bool rayIntersect(const Ray& ray, Intersection& its) const;
    bool rayIntersectP(const Ray& ray) const;

    vpt::AABB getBounds() const;

    Vector3D p0;
    Vector3D p1;
    double radius;

private:
    Vector3D axis;   // normalized
    double height;
    bool hitT(const Ray& ray, double& tHit) const;
};

#endif // CYLINDER_H
