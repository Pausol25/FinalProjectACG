#ifndef VOLPATHINTEGRATOR_H
#define VOLPATHINTEGRATOR_H

#include "shader.h"
#include "../lightsources/directionallight.h"
#include "../media/medium.h"

struct VolPathSettings
{
    int    maxDepth = 12;           // max number of scattering vertices (surface + medium)
    int    rrStartDepth = 3;        // Russian roulette from this depth on
    double rrMinSurvival = 0.05;    // RR survival q = clamp(max(throughput), min, max)
    double rrMaxSurvival = 0.95;
    int    maxMediumScatters = 1000;// 1 = single scattering in the medium

    // Sky (environment light, not sampled by NEE -> always counted)
    Vector3D skyZenith  = Vector3D(0.0);
    Vector3D skyHorizon = Vector3D(0.0);
    double   skyGradientPower = 1.0;          // shape of the horizon->zenith blend
    Vector3D sunGlow = Vector3D(0.0);         // halo around the sun in the sky
    double   sunGlowExponent = 32.0;
    double   sunDiskAngleDeg = 0.0;           // > 0: visible sun disk (camera/specular rays only)
};

class SurfaceBSDF;

// Volumetric path tracer with next event estimation.
//  - Surfaces: NEE to area lights (lsList) and to the sun + cosine-weighted indirect bounce.
//    Two-sided shading; translucent leaves and procedural ground are supported.
//  - Medium (optional, bounded by an AABB): free-flight / delta-tracking collisions,
//    HG phase function, NEE with transmittance on every shadow ray.
//  - Escaping rays return the sky radiance (always counted: NEE does not sample it).
class VolPathIntegrator : public Shader
{
public:
    VolPathIntegrator(const vpt::Medium* medium_, const DirectionalLight* sun_,
                      const VolPathSettings& settings_);

    Vector3D computeColor(const Ray& r,
                          const std::vector<Shape*>& objList,
                          const std::vector<LightSource*>& lsList) const override;

    // countSunDisk: the sun disk is the delta light seen directly; only camera and
    // specular rays may see it (diffuse/medium paths already got it through NEE).
    Vector3D sky(const Vector3D& d, bool countSunDisk = false) const;

    VolPathSettings settings;

private:
    const vpt::Medium* medium;
    const DirectionalLight* sun;

    Vector3D Li(const Vector3D& o, const Vector3D& d, int depth, int mediumScatters,
                bool countEmission, const Vector3D& beta,
                const std::vector<Shape*>& objList, const std::vector<LightSource*>& lsList) const;

    // NEE at a surface point (BSDF * |cos|) and at a medium point (phase function)
    Vector3D directSurface(const Vector3D& x, const SurfaceBSDF& bsdf,
                           const std::vector<Shape*>& objList, const std::vector<LightSource*>& lsList) const;
    Vector3D directMedium(const Vector3D& x, const Vector3D& d,
                          const std::vector<Shape*>& objList, const std::vector<LightSource*>& lsList) const;

    // Transmittance of the medium along o + t*d, t in [0, tMax] (1 if no medium)
    double transmittance(const Vector3D& o, const Vector3D& d, double tMax) const;

    // Depth limit + throughput-based Russian roulette for the continuation from 'depth'.
    bool continuePath(int depth, const Vector3D& betaNext, double& weight) const;
};

#endif // VOLPATHINTEGRATOR_H
