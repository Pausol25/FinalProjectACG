#ifndef LEAFMATERIAL_H
#define LEAFMATERIAL_H

#include <numbers>

#include "material.h"

// Thin translucent leaf: diffuse reflection (rho_r) on the side of the light and
// diffuse transmission (rho_t) to the other side. This is what makes backlit foliage glow.
// getReflectance() only returns the reflection lobe, so the Lab integrators still work;
// VolPathIntegrator detects this class and also uses the transmission lobe.
class LeafMaterial : public Material
{
public:
    LeafMaterial(const Vector3D& rhoR, const Vector3D& rhoT) : rho_r(rhoR), rho_t(rhoT) {}

    Vector3D getReflectance(const Vector3D&, const Vector3D&, const Vector3D&) const
    {
        return rho_r / std::numbers::pi;
    }
    Vector3D getDiffuseReflectance() const { return rho_r; }

    bool hasSpecular() const { return false; }
    bool hasTransmission() const { return false; }
    bool hasDiffuseOrGlossy() const { return true; }
    bool isEmissive() const { return false; }

    Vector3D rho_r;
    Vector3D rho_t;
};

#endif // LEAFMATERIAL_H
