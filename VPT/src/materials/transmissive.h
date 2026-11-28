#ifndef TRANSMISSIVEMATERIAL
#define TRANSMISSIVEMATERIAL

#include "material.h"
#include "../core/utils.h"

class Transmissive : public Material
{
public:

    Transmissive(double refractiveRatio_): refractiveRatio(refractiveRatio_) {};

    Transmissive(): refractiveRatio(0.7) {};

    Vector3D getReflectance(const Vector3D& n, const Vector3D& wo, const Vector3D& wi) const {
        return Utils::computeReflectionDirection(wo, n);
    }
    double getIndexOfRefraction() const {
        return refractiveRatio;
    }

    bool hasSpecular() const { return false; }
    bool hasTransmission() const { return true; }
    bool hasDiffuseOrGlossy() const { return false; }
    bool isEmissive() const { return false; }

private:

    double refractiveRatio;

};

#endif // TRANSMISSIVEMATERIAL
