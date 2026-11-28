#include "functionmedium.h"

#include <algorithm>
#include <cmath>

#include "noise.h"

namespace vpt {

FunctionMedium::FunctionMedium(const AABB& bounds_, double absorptionCoefficient_,
                               double scatteringCoefficient_, double g_,
                               double noiseScale_, int noiseDetail_,
                               bool useHeightFalloff_, double fogHeight_, int lightSteps_,
                               double stepLength_, bool useDeltaTracking_)
    : Medium(bounds_, absorptionCoefficient_, scatteringCoefficient_, g_),
      noiseScale(noiseScale_), noiseDetail(noiseDetail_),
      useHeightFalloff(useHeightFalloff_), fogHeight(fogHeight_), lightSteps(lightSteps_),
      stepLength(stepLength_), useDeltaTracking(useDeltaTracking_)
{ }

// Lab getDensity()/sampleDensity(), optionally times the height falloff
double FunctionMedium::getDensity(const Vector3D& x) const
{
    double density = sampleDensity(x, noiseScale, noiseDetail);
    if (useHeightFalloff)
        density *= std::exp(-std::max(0.0, double(x.y)) / fogHeight);
    return density;
}

bool FunctionMedium::sampleDistance(const Vector3D& o, const Vector3D& d,
                                    double ta, double tb, double& t) const
{
    return useDeltaTracking ? sampleDistanceDeltaTracking(o, d, ta, tb, t)
                            : sampleDistanceRayMarching(o, d, ta, tb, t);
}

// Collision sampling with the ray marching loop of the lab shader (main() of
// volume_absorption_scattering.fs). In the lab, a sample at distance t contributes with
// viewTransmittance = exp(-opticalThickness(t)). Here we pick ONE distance with exactly
// that probability: draw a target optical thickness -ln(1 - xi) (Beer-Lambert inverted)
// and march until the accumulated optical thickness reaches it.
bool FunctionMedium::sampleDistanceRayMarching(const Vector3D& ray_origin, const Vector3D& ray_dir,
                                               double ta, double tb, double& t) const
{
    const double targetThickness = -std::log(1.0 - rand01());

    double opticalThickness = 0.0;
    double t_current = ta;

    // Walk through the volume in small steps (as in the lab).
    while (t_current < tb)
    {
        const double segmentLength = std::min(stepLength, tb - t_current);
        const double sampleDistance = t_current + 0.5 * segmentLength;
        const Vector3D sample_pos = ray_origin + ray_dir * sampleDistance;

        // Read the volume density and work out how much this sample absorbs and scatters.
        const double density = getDensity(sample_pos);
        const double absorption = absorptionCoefficient * density;
        const double scattering = scatteringCoefficient * density;
        const double extinction = absorption + scattering;

        // Does the collision happen inside this segment? (extinction is constant in it,
        // so the remaining optical thickness is reached at a linear distance)
        const double segmentThickness = extinction * segmentLength;
        if (extinction > 0.0 && opticalThickness + segmentThickness >= targetThickness) {
            t = t_current + (targetThickness - opticalThickness) / extinction;
            return true;
        }

        // Absorption and scattering both dim light along the ray.
        opticalThickness += segmentThickness;

        // Move to the next sample.
        t_current += segmentLength;
    }
    return false;   // the ray leaves the volume without colliding
}

// Alternative (no lab equivalent): delta tracking (Woodcock). Tentative collisions are
// sampled with the constant majorant extinctionMax >= extinction(x); each one is real with
// probability extinction(x) / extinctionMax. Unbiased because density <= 1.
bool FunctionMedium::sampleDistanceDeltaTracking(const Vector3D& o, const Vector3D& d,
                                                 double ta, double tb, double& t) const
{
    const double extinctionMax = absorptionCoefficient + scatteringCoefficient;   // density 1
    if (extinctionMax <= 0.0)
        return false;
    t = ta;
    while (true) {
        t += -std::log(1.0 - rand01()) / extinctionMax;
        if (t >= tb)
            return false;
        if (rand01() < extinction(o + d * t) / extinctionMax)
            return true;
    }
}

// lightTransmittance() of the lab shaders: midpoint ray marching with lightSteps samples
double FunctionMedium::transmittance(const Vector3D& samplePosition, const Vector3D& directionToLight,
                                     double tMin, double tMax) const
{
    const double distanceInsideVolume = tMax - tMin;
    if (distanceInsideVolume <= 0.0)
        return 1.0;

    const double lightStepLength = distanceInsideVolume / double(lightSteps);
    double thickness = 0.0;

    for (int i = 0; i < lightSteps; i++) {
        const double distanceAlongRay = tMin + (double(i) + 0.5) * lightStepLength;
        const Vector3D point = samplePosition + directionToLight * distanceAlongRay;

        const double density = getDensity(point);
        const double absorption = absorptionCoefficient * density;
        const double scattering = scatteringCoefficient * density;

        thickness += (absorption + scattering) * lightStepLength;
    }

    return std::exp(-thickness);
}

} // namespace vpt
