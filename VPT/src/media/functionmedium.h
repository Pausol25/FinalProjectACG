#ifndef VPT_FUNCTIONMEDIUM_H
#define VPT_FUNCTIONMEDIUM_H

#include "medium.h"

namespace vpt {

// Heterogeneous medium whose density is an analytic function of the position, as the
// u_heterogeneous = true case of the lab shaders:
//
//   density(x) = sampleDensity(x)                       (lab: clamp(snoiseFractal(x * u_noise_scale,
//                                                               u_noise_detail), 0, 1))
//              * exp(-y / fogHeight)   [optional]       (low fog that fades with the height)
//
// - Collisions of the path: the ray marching loop of the lab's main() (u_step_length,
//   midpoint samples, opticalThickness += extinction * segmentLength) run until the
//   accumulated optical thickness reaches a random target -ln(1 - xi).
//   Optional alternative: delta tracking (unbiased, no lab equivalent).
// - Shadow rays: lightTransmittance() of the lab, ray marching with 'lightSteps' midpoint
//   samples and T = exp(-opticalThickness).
class FunctionMedium : public Medium
{
public:
    FunctionMedium(const AABB& bounds, double absorptionCoefficient, double scatteringCoefficient,
                   double g, double noiseScale, int noiseDetail,
                   bool useHeightFalloff, double fogHeight, int lightSteps,
                   double stepLength, bool useDeltaTracking = false);

    double getDensity(const Vector3D& x) const override;

    bool sampleDistance(const Vector3D& o, const Vector3D& d,
                        double tMin, double tMax, double& t) const override;
    double transmittance(const Vector3D& o, const Vector3D& d,
                         double tMin, double tMax) const override;

    double noiseScale;      // u_noise_scale
    int    noiseDetail;     // u_noise_detail (octaves)
    bool   useHeightFalloff;
    double fogHeight;       // H
    int    lightSteps;      // u_light_steps
    double stepLength;      // u_step_length (camera-side ray marching)
    bool   useDeltaTracking;

private:
    bool sampleDistanceRayMarching(const Vector3D& o, const Vector3D& d,
                                   double ta, double tb, double& t) const;
    bool sampleDistanceDeltaTracking(const Vector3D& o, const Vector3D& d,
                                     double ta, double tb, double& t) const;
};

} // namespace vpt

#endif // VPT_FUNCTIONMEDIUM_H
