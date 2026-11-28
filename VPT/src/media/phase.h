#ifndef VPT_PHASE_H
#define VPT_PHASE_H

#include <algorithm>
#include <cmath>

#include "../core/vector3d.h"
#include "rng.h"

namespace vpt {

// Henyey-Greenstein phase function (u_phase_g in the lab shaders).
struct PhaseHG
{
    double g = 0.0;   // (-1, 1): > 0 forward scattering

    // Same formula as henyeyGreenstein() in volume_absorption_scattering.fs:
    //   (1 - g^2) / (4 pi (1 + g^2 - 2 g cosTheta)^1.5)
    //
    // CONVENTION (correction w.r.t. the lab shader): theta is the angle between the
    // propagation directions of the light before and after the scattering event, so
    //   cosTheta = dot(rayDir, directionToLight)
    // where rayDir is the camera-side ray direction. (The lab used dot(-ray_dir, ...),
    // which turns g > 0 into BACKWARD scattering: backlit fog would get darker.)
    double henyeyGreenstein(double cosTheta) const
    {
        const double denominator = std::pow(1.0 + g * g - 2.0 * g * cosTheta, 1.5);
        return (1.0 - g * g) / (4.0 * 3.14159265 * denominator);
    }

    // Path tracing only (no lab equivalent: the lab only does single scattering).
    // Samples a new direction whose angle with 'rayDir' follows HG exactly (inverting
    // its CDF), so the Monte Carlo weight henyeyGreenstein / pdf is 1.
    Vector3D sample(const Vector3D& rayDir) const
    {
        const double u1 = rand01();
        const double u2 = rand01();

        double cosTheta;
        if (std::abs(g) < 1e-3) {
            cosTheta = 1.0 - 2.0 * u1;
        }
        else {
            const double sq = (1.0 - g * g) / (1.0 - g + 2.0 * g * u1);
            cosTheta = (1.0 + g * g - sq * sq) / (2.0 * g);
        }
        cosTheta = std::clamp(cosTheta, -1.0, 1.0);
        const double sinTheta = std::sqrt(std::max(0.0, 1.0 - cosTheta * cosTheta));
        const double phi = 2.0 * 3.14159265 * u2;

        const Vector3D w = rayDir.normalized();
        const Vector3D helper = std::abs(w.x) > 0.9 ? Vector3D(0, 1, 0) : Vector3D(1, 0, 0);
        const Vector3D t = cross(helper, w).normalized();
        const Vector3D b = cross(w, t);
        return (t * (sinTheta * std::cos(phi)) + b * (sinTheta * std::sin(phi)) + w * cosTheta).normalized();
    }
};

} // namespace vpt

#endif // VPT_PHASE_H
