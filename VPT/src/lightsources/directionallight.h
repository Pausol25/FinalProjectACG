#ifndef DIRECTIONALLIGHT_H
#define DIRECTIONALLIGHT_H

#include "../core/vector3d.h"
#include "lightsource.h"

// Directional light (the sun): a delta light at infinity.
// 'direction' points TOWARDS the sun; 'irradiance' is E_sun (W/m^2, RGB) measured
// on a plane perpendicular to the direction.
//
// It is NOT meant to be added to Scene::LightSourceList: AreaDirectShader would divide
// by an area of zero. VolPathIntegrator receives it separately.
class DirectionalLight : public LightSource
{
public:
    DirectionalLight() = delete;
    DirectionalLight(const Vector3D& towardsSun, const Vector3D& irradiance_)
        : direction(towardsSun.normalized()), irradiance(irradiance_)
    { }

    const Vector3D& getDirection() const { return direction; }
    const Vector3D& getIrradiance() const { return irradiance; }

    // LightSource interface (kept for consistency; a delta light has no area)
    Vector3D getIntensity() const { return irradiance; }
    Vector3D sampleLightPosition() const { return direction * 1e6; }
    double getArea() const { return 0.0; }
    Vector3D getNormal() const { return -direction; }

private:
    Vector3D direction;
    Vector3D irradiance;
};

#endif // DIRECTIONALLIGHT_H
