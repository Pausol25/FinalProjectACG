#ifndef MIRRORMATERIAL
#define MIRRORMATERIAL

#include "material.h"

class Mirror : public Material
{
public:
    Mirror() {}

    Vector3D getReflectance(const Vector3D& n, const Vector3D& wo, const Vector3D& wi) const {
        double n_dot_wo = dot(n, wo);
        Vector3D wr = 2.0 * n_dot_wo * n - wo;
        return wr.normalized();
    }

    bool hasSpecular() const { return true; }
    bool hasTransmission() const { return false; }
    bool hasDiffuseOrGlossy() const { return false; }
    bool isEmissive() const { return false; }
};

#endif // MIRRORMATERIAL
