#ifndef PROCEDURALGROUND_H
#define PROCEDURALGROUND_H

#include <algorithm>
#include <numbers>

#include "material.h"
#include "../media/noise.h"

// Lambertian ground whose albedo varies with the position (grass / dry grass / soil),
// built from the class snoise (snoiseFractal). Material::getReflectance has no position, so
// VolPathIntegrator detects this class and calls albedoAt(x).
class ProceduralGround : public Material
{
public:
    ProceduralGround() = default;

    Vector3D albedoAt(const Vector3D& x) const
    {
        const Vector3D grass(0.16, 0.26, 0.07);
        const Vector3D dry(0.30, 0.29, 0.13);
        const Vector3D soil(0.20, 0.15, 0.09);

        // Class snoise (fractal, remapped to [0, 1]; mean 0.5, std ~0.075). The three layers
        // are decorrelated by sampling different y-slices of the 3D noise.
        const double large = vpt::snoiseFractal01(Vector3D(x.x * 0.18, 11.3, x.z * 0.18));
        const double small = vpt::snoiseFractal01(Vector3D(x.x * 2.5, 23.7, x.z * 2.5));
        const double patch = vpt::snoiseFractal01(Vector3D(x.x * 0.6, 37.1, x.z * 0.6));

        const double tDry = std::clamp((large - 0.46) * 6.0, 0.0, 1.0);
        Vector3D c = grass * (1.0 - tDry) + dry * tDry;
        const double tSoil = std::clamp((patch - 0.58) * 10.0, 0.0, 1.0);
        c = c * (1.0 - tSoil) + soil * tSoil;
        return c * (0.75 + 0.5 * std::clamp((small - 0.5) * 3.0 + 0.5, 0.0, 1.0));   // fine grain
    }

    Vector3D getReflectance(const Vector3D&, const Vector3D&, const Vector3D&) const
    {
        return Vector3D(0.2, 0.25, 0.1) / std::numbers::pi;
    }
    Vector3D getDiffuseReflectance() const { return Vector3D(0.2, 0.25, 0.1); }

    bool hasSpecular() const { return false; }
    bool hasTransmission() const { return false; }
    bool hasDiffuseOrGlossy() const { return true; }
    bool isEmissive() const { return false; }
};

#endif // PROCEDURALGROUND_H
