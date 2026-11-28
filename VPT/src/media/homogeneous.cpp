#include "homogeneous.h"

#include <cmath>

namespace vpt {

HomogeneousMedium::HomogeneousMedium(const AABB& bounds_, double absorptionCoefficient_,
                                     double scatteringCoefficient_, double g_)
    : Medium(bounds_, absorptionCoefficient_, scatteringCoefficient_, g_)
{ }

// Free-flight sampling: the distance to the next collision follows the Beer-Lambert
// attenuation, p(s) = extinction * exp(-extinction * s)  ->  s = -ln(1 - xi) / extinction.
bool HomogeneousMedium::sampleDistance(const Vector3D&, const Vector3D&,
                                       double tMin, double tMax, double& t) const
{
    const double extinction = absorptionCoefficient + scatteringCoefficient;
    if (extinction <= 0.0)
        return false;
    const double s = -std::log(1.0 - rand01()) / extinction;
    t = tMin + s;
    return t < tMax;
}

// As in volume_uniform_absorption.fs (Lab 3, Task 1):
//   optical_thickness = mu_t * (t_b - t_a);  transmittance = exp(-optical_thickness)
double HomogeneousMedium::transmittance(const Vector3D&, const Vector3D&,
                                        double tMin, double tMax) const
{
    const double extinction = absorptionCoefficient + scatteringCoefficient;
    const double opticalThickness = extinction * (tMax - tMin);
    return std::exp(-opticalThickness);
}

} // namespace vpt
