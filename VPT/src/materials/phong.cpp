#include "phong.h"
#include <numbers>
#include <iostream>
#include <cmath>


Phong::Phong()
{ }

Phong::Phong(Vector3D Kd_, Vector3D Ks_, float alpha_):
rho_d(Kd_), Ks(Ks_), alpha(alpha_){}


Vector3D Phong::getReflectance(const Vector3D& n, const Vector3D& wo, const Vector3D& wi) const {
    
    Vector3D wr = Utils::computeReflectionDirection(wi, n);
    
    double specularFactor = std::max(0.0, dot(wr, wo));
    Vector3D fr = rho_d / std::numbers::pi + ((alpha + 2.0) / (2.0 * std::numbers::pi)) * Ks * std::pow(specularFactor, alpha);
    return fr;
}

double Phong::getIndexOfRefraction() const
{
    std::cout << "Warning! Calling \"Material::getIndexOfRefraction()\" for a non-transmissive material"
              << std::endl;

    return -1;
}


Vector3D Phong::getEmissiveRadiance() const
{
    return Vector3D(0.0);
}


Vector3D Phong::getDiffuseReflectance() const
{
    return rho_d;
}

