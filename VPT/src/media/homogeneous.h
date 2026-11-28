#ifndef VPT_HOMOGENEOUS_H
#define VPT_HOMOGENEOUS_H

#include "medium.h"

namespace vpt {

// Homogeneous medium: density = 1 everywhere inside the box
// (the u_heterogeneous = false case of the lab shaders).
class HomogeneousMedium : public Medium
{
public:
    HomogeneousMedium(const AABB& bounds, double absorptionCoefficient,
                      double scatteringCoefficient, double g);

    double getDensity(const Vector3D&) const override { return 1.0; }

    bool sampleDistance(const Vector3D& o, const Vector3D& d,
                        double tMin, double tMax, double& t) const override;
    double transmittance(const Vector3D& o, const Vector3D& d,
                         double tMin, double tMax) const override;
};

} // namespace vpt

#endif // VPT_HOMOGENEOUS_H
