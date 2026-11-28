#ifndef SHAPEGROUP_H
#define SHAPEGROUP_H

#include <vector>

#include "shape.h"
#include "../media/aabb.h"

// A group of shapes with a bounding box: the children are only tested if the ray
// hits the box. Nesting groups gives a simple hand-made BVH (tree -> cluster -> leaves),
// which is what makes thousands of leaves affordable without an acceleration structure.
class ShapeGroup : public Shape
{
public:
    ShapeGroup();

    // Adds a child together with its world-space bounds (the group's box grows)
    void add(Shape* child, const vpt::AABB& childBounds);
    void add(ShapeGroup* child) { add(child, child->bounds); }

    bool rayIntersect(const Ray& ray, Intersection& its) const;
    bool rayIntersectP(const Ray& ray) const;

    bool empty() const { return children.empty(); }

    vpt::AABB bounds;

private:
    std::vector<Shape*> children;
    bool hitsBounds(const Ray& ray) const;
};

#endif // SHAPEGROUP_H
