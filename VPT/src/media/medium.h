#ifndef VPT_MEDIUM_H
#define VPT_MEDIUM_H

#include "../core/vector3d.h"
#include "aabb.h"
#include "phase.h"

namespace vpt {

// Participating medium confined to an axis-aligned box (the "volume box" of the labs).
// The box boundary is index-matched: rays cross it without refraction.
//
// Same model as the Lab 3/4 shaders:
//   absorption = absorptionCoefficient * density(x)        (u_absorption_coefficient)
//   scattering = scatteringCoefficient * density(x)        (u_scattering_coefficient)
//   extinction = absorption + scattering
//   transmittance T = exp(-opticalThickness),  opticalThickness = integral of extinction
//
// All distance queries work on the parametric segment o + t*d, t in [tMin, tMax],
// with d NORMALIZED and the segment already clipped to the box (intersectAABB).
class Medium
{
public:
    Medium(const AABB& bounds_, double absorptionCoefficient_, double scatteringCoefficient_, double g)
        : bounds(bounds_), absorptionCoefficient(absorptionCoefficient_),
          scatteringCoefficient(scatteringCoefficient_)
    {
        phase.g = g;
    }
    virtual ~Medium() = default;

    // density(x) in [0, 1] (1 everywhere for a homogeneous medium)
    virtual double getDensity(const Vector3D& x) const = 0;

    double absorption(const Vector3D& x) const { return absorptionCoefficient * getDensity(x); }
    double scattering(const Vector3D& x) const { return scatteringCoefficient * getDensity(x); }
    double extinction(const Vector3D& x) const { return absorption(x) + scattering(x); }

    // Single-scattering albedo = scattering / extinction (constant: density cancels)
    double albedo() const
    {
        const double e = absorptionCoefficient + scatteringCoefficient;
        return e > 0.0 ? scatteringCoefficient / e : 0.0;
    }

    // Path tracing: samples where the ray collides with the medium in [tMin, tMax].
    // True + its t if the collision happens before tMax; false if the ray flies through.
    // (homogeneous: free-flight sampling; heterogeneous: delta tracking)
    virtual bool sampleDistance(const Vector3D& o, const Vector3D& d,
                                double tMin, double tMax, double& t) const = 0;

    // Transmittance along the segment (Beer-Lambert, as lightTransmittance() in the lab)
    virtual double transmittance(const Vector3D& o, const Vector3D& d,
                                 double tMin, double tMax) const = 0;

    AABB bounds;
    double absorptionCoefficient;   // mu_a
    double scatteringCoefficient;   // mu_s
    PhaseHG phase;
};

} // namespace vpt

#endif // VPT_MEDIUM_H
