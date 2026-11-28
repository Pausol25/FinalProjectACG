#include "shapegroup.h"

#include <algorithm>

#include "../materials/phong.h"

namespace {
// Groups are never shaded (its.shape is always a child), but Shape needs a material
// and Scene::AddObject asks whether it is emissive.
Material* groupDummyMaterial()
{
    static Phong dummy(Vector3D(0.0), Vector3D(0.0), 1);
    return &dummy;
}
}

ShapeGroup::ShapeGroup()
    : Shape(Matrix4x4(), groupDummyMaterial()),
      bounds(Vector3D(INFINITY, INFINITY, INFINITY), Vector3D(-INFINITY, -INFINITY, -INFINITY))
{ }

void ShapeGroup::add(Shape* child, const vpt::AABB& b)
{
    children.push_back(child);
    bounds.pMin = Vector3D(std::min(bounds.pMin.x, b.pMin.x), std::min(bounds.pMin.y, b.pMin.y),
                           std::min(bounds.pMin.z, b.pMin.z));
    bounds.pMax = Vector3D(std::max(bounds.pMax.x, b.pMax.x), std::max(bounds.pMax.y, b.pMax.y),
                           std::max(bounds.pMax.z, b.pMax.z));
}

bool ShapeGroup::hitsBounds(const Ray& ray) const
{
    double t0, t1;
    if (!bounds.intersect(ray.o, ray.d, t0, t1))
        return false;
    return t1 >= ray.minT && t0 <= ray.maxT;
}

bool ShapeGroup::rayIntersect(const Ray& ray, Intersection& its) const
{
    if (children.empty() || !hitsBounds(ray))
        return false;
    bool hit = false;
    for (const Shape* s : children)
        if (s->rayIntersect(ray, its))   // each hit shrinks ray.maxT
            hit = true;
    return hit;
}

bool ShapeGroup::rayIntersectP(const Ray& ray) const
{
    if (children.empty() || !hitsBounds(ray))
        return false;
    for (const Shape* s : children)
        if (s->rayIntersectP(ray))
            return true;
    return false;
}
