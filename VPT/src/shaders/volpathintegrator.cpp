#include "volpathintegrator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../core/utils.h"
#include "../materials/leaf.h"
#include "../materials/proceduralground.h"
#include "../media/rng.h"

namespace {

constexpr double kSurfaceOffset = 1e-3;
constexpr double kPi = std::numbers::pi;

// Cosine-weighted direction around n: pdf = cos(theta) / pi
Vector3D sampleCosineHemisphere(const Vector3D& n)
{
    const double u1 = vpt::rand01();
    const double u2 = vpt::rand01();
    const double r = std::sqrt(u1);
    const double phi = 2.0 * kPi * u2;
    const double z = std::sqrt(std::max(0.0, 1.0 - u1));

    const Vector3D helper = std::abs(n.x) > 0.9 ? Vector3D(0, 1, 0) : Vector3D(1, 0, 0);
    const Vector3D t = cross(helper, n).normalized();
    const Vector3D b = cross(n, t);
    return (t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * z).normalized();
}

bool isBlack(const Vector3D& v) { return v.x <= 0.0 && v.y <= 0.0 && v.z <= 0.0; }

} // namespace

// BSDF at a diffuse/glossy surface point.
//  - generic: the Lab materials (Phong...), reflection only, via Material::getReflectance
//  - lambert: albedo known at the point (ProceduralGround) and/or diffuse transmission (LeafMaterial)
// n is the shading normal flipped towards wo (two-sided shading).
class SurfaceBSDF
{
public:
    SurfaceBSDF(const Material& mat_, const Vector3D& x, const Vector3D& nGeom, const Vector3D& wo_)
        : mat(&mat_), wo(wo_)
    {
        n = dot(nGeom, wo) < 0.0 ? -nGeom : nGeom;
        if (const auto* leaf = dynamic_cast<const LeafMaterial*>(mat)) {
            generic = false;
            rhoR = leaf->rho_r;
            rhoT = leaf->rho_t;
        }
        else if (const auto* ground = dynamic_cast<const ProceduralGround*>(mat)) {
            generic = false;
            rhoR = ground->albedoAt(x);
        }
    }

    Vector3D eval(const Vector3D& wi) const
    {
        const double c = dot(n, wi);
        if (generic)
            return c > 0.0 ? mat->getReflectance(n, wo, wi) : Vector3D(0.0);
        return (c > 0.0 ? rhoR : rhoT) / kPi;
    }

    bool transmits() const { return !generic && !isBlack(rhoT); }

    Vector3D n;

private:
    const Material* mat;
    Vector3D wo;
    bool generic = true;
    Vector3D rhoR = Vector3D(0.0);
    Vector3D rhoT = Vector3D(0.0);
};

VolPathIntegrator::VolPathIntegrator(const vpt::Medium* medium_, const DirectionalLight* sun_,
                                     const VolPathSettings& settings_)
    : Shader(settings_.skyHorizon), settings(settings_), medium(medium_), sun(sun_)
{ }

Vector3D VolPathIntegrator::computeColor(const Ray& r, const std::vector<Shape*>& objList,
                                         const std::vector<LightSource*>& lsList) const
{
    return Li(r.o, r.d.normalized(), 0, 0, true, Vector3D(1.0), objList, lsList);
}

// Sky: gradient from horizon to zenith with the elevation of d, plus a halo around the sun.
// With equal colours and no halo it is a uniform environment (furnace test).
Vector3D VolPathIntegrator::sky(const Vector3D& d, bool countSunDisk) const
{
    const double t = std::pow(std::clamp(double(d.y), 0.0, 1.0), settings.skyGradientPower);
    Vector3D L = settings.skyHorizon * (1.0 - t) + settings.skyZenith * t;

    if (sun) {
        const double c = dot(d, sun->getDirection());
        if (c > 0.0 && !isBlack(settings.sunGlow))
            L += settings.sunGlow * std::pow(c, settings.sunGlowExponent);

        // Sun disk with the radiance that gives E_sun: L = E / solid angle
        if (countSunDisk && settings.sunDiskAngleDeg > 0.0) {
            const double a = settings.sunDiskAngleDeg * kPi / 180.0;
            if (c > std::cos(a))
                L += sun->getIrradiance() / (2.0 * kPi * (1.0 - std::cos(a)));
        }
    }
    return L;
}

// Depth limit + Russian roulette based on the path throughput.
// betaNext = throughput of the path if it continues (product of the MC weights from the
// camera). Survival probability q = clamp(max component of betaNext, rrMin, rrMax):
// paths that still carry a lot of energy almost always continue, weak ones are killed
// early. Survivors are divided by q, so the estimator stays unbiased.
bool VolPathIntegrator::continuePath(int depth, const Vector3D& betaNext, double& weight) const
{
    weight = 1.0;
    if (depth + 1 >= settings.maxDepth)
        return false;
    if (depth + 1 >= settings.rrStartDepth) {
        const double m = std::max({ double(betaNext.x), double(betaNext.y), double(betaNext.z) });
        const double q = std::clamp(m, settings.rrMinSurvival, settings.rrMaxSurvival);
        if (vpt::rand01() >= q)
            return false;
        weight = 1.0 / q;
    }
    return true;
}

double VolPathIntegrator::transmittance(const Vector3D& o, const Vector3D& d, double tMax) const
{
    if (!medium)
        return 1.0;
    double t0, t1;
    if (!medium->bounds.intersect(o, d, t0, t1))
        return 1.0;
    t0 = std::max(t0, 0.0);
    t1 = std::min(t1, tMax);
    if (t1 <= t0)
        return 1.0;
    return medium->transmittance(o, d, t0, t1);
}

Vector3D VolPathIntegrator::Li(const Vector3D& o, const Vector3D& d, int depth, int mediumScatters,
                               bool countEmission, const Vector3D& beta,
                               const std::vector<Shape*>& objList, const std::vector<LightSource*>& lsList) const
{
    // 1. Closest surface along the ray (d is normalized, so t == distance)
    Ray ray(o, d, depth);
    Intersection its;
    const bool hit = Utils::getClosestIntersection(ray, objList, its);
    const double tSurface = hit ? ray.maxT : INFINITY;

    // 2-4. Medium. As in the lab: find where the ray enters and leaves the volume box
    //      (intersectAABB), ta = max(tNear, 0); here the exit is also cut by the surface hit.
    if (medium) {
        double tNear, tFar;
        if (medium->bounds.intersect(o, d, tNear, tFar)) {
            const double ta = std::max(tNear, 0.0);
            const double tb = std::min(tFar, tSurface);
            double t;
            if (tb > ta && medium->sampleDistance(o, d, ta, tb, t)) {
                // Medium event. Monte Carlo version of the lab's in-scattering term
                //   radiance += scattering * incomingLight * phase * viewTransmittance * ds
                // The collision is sampled with pdf extinction * viewTransmittance, so
                // viewTransmittance cancels and scattering / extinction = albedo remains.
                const Vector3D x = o + d * t;
                const double alpha = medium->albedo();

                Vector3D L = directMedium(x, d, objList, lsList);

                double w;
                const Vector3D betaNext = beta * alpha;
                if (mediumScatters + 1 < settings.maxMediumScatters && continuePath(depth, betaNext, w)) {
                    const Vector3D wi = medium->phase.sample(d);   // weight f_p / pdf = 1
                    L += Li(x, wi, depth + 1, mediumScatters + 1, false, betaNext * w, objList, lsList) * w;
                }
                return L * alpha;
            }
        }
    }

    // 5. Escape: sky radiance (always counted; the sun disk only for camera/specular rays)
    if (!hit)
        return sky(d, countEmission);

    // 6. Surface event: shade as in Lab 2 (transmittance to here cancelled with
    //    the probability of flying through the medium)
    const Material& mat = its.shape->getMaterial();
    if (mat.isEmissive())
        return countEmission ? mat.getEmissiveRadiance() : Vector3D(0.0);

    Vector3D n = its.normal.normalized();
    const Vector3D wo = -d;
    const Vector3D x = its.itsPoint;
    double w;

    if (mat.hasSpecular()) {
        if (!continuePath(depth, beta, w))
            return Vector3D(0.0);
        const Vector3D wr = mat.getReflectance(n, wo, wo);
        return Li(x + n * kSurfaceOffset, wr, depth + 1, mediumScatters, true, beta * w, objList, lsList) * w;
    }

    if (mat.hasTransmission()) {
        if (!continuePath(depth, beta, w))
            return Vector3D(0.0);
        double mu = mat.getIndexOfRefraction();
        if (dot(n, wo) <= 0.0) {   // exiting the object
            n = -n;
            mu = 1.0 / mu;
        }
        const double cosO = dot(n, wo);
        const double radicand = 1.0 - mu * mu * (1.0 - cosO * cosO);
        if (radicand < 0.0) {      // total internal reflection
            const Vector3D wr = Utils::computeReflectionDirection(wo, n);
            return Li(x + n * kSurfaceOffset, wr, depth + 1, mediumScatters, true, beta * w, objList, lsList) * w;
        }
        const Vector3D wt = (-mu * wo + n * (mu * cosO - std::sqrt(radicand))).normalized();
        return Li(x - n * kSurfaceOffset, wt, depth + 1, mediumScatters, true, beta * w, objList, lsList) * w;
    }

    if (!mat.hasDiffuseOrGlossy())
        return Vector3D(0.0);

    // Diffuse / glossy / translucent: direct (NEE) + indirect (cosine-weighted bounce)
    const SurfaceBSDF bsdf(mat, x, n, wo);
    Vector3D L = directSurface(x, bsdf, objList, lsList);

    // Indirect bounce. Translucent: pick reflection or transmission side with probability 1/2
    Vector3D side = bsdf.n;
    double sidePdf = 1.0;
    if (bsdf.transmits()) {
        sidePdf = 0.5;
        if (vpt::rand01() < 0.5)
            side = -bsdf.n;
    }
    const Vector3D wi = sampleCosineHemisphere(side);
    const Vector3D f = bsdf.eval(wi);
    if (!isBlack(f)) {
        // f * cos / pdf with pdf = sidePdf * cos / pi  ->  f * pi / sidePdf
        const Vector3D local = f * (kPi / sidePdf);
        const Vector3D betaNext = beta * local;
        if (continuePath(depth, betaNext, w)) {
            const Vector3D Lin = Li(x + side * kSurfaceOffset, wi, depth + 1, mediumScatters, false,
                                    betaNext * w, objList, lsList);
            L += Lin * local * w;
        }
    }
    return L;
}

Vector3D VolPathIntegrator::directSurface(const Vector3D& x, const SurfaceBSDF& bsdf,
                                          const std::vector<Shape*>& objList,
                                          const std::vector<LightSource*>& lsList) const
{
    Vector3D L(0.0);

    // Area lights (same estimator as AreaDirectShader) * transmittance
    for (const LightSource* ls : lsList) {
        const double area = ls->getArea();
        if (area <= 0.0)
            continue;
        const Vector3D y = ls->sampleLightPosition();
        const Vector3D toLight = y - x;
        const double distSq = toLight.lengthSq();
        const double dist = std::sqrt(distSq);
        const Vector3D wi = toLight / dist;
        const double cosX = dot(bsdf.n, wi);
        const double cosY = dot(ls->getNormal(), -wi);
        const Vector3D f = bsdf.eval(wi);
        if (cosY <= 0.0 || isBlack(f))
            continue;

        const Vector3D origin = x + bsdf.n * (cosX > 0.0 ? kSurfaceOffset : -kSurfaceOffset);
        Ray shadow(origin, wi);
        shadow.maxT = dist - 0.002;
        if (Utils::hasIntersection(shadow, objList))
            continue;

        const double T = transmittance(origin, wi, dist);
        L += ls->getIntensity() * f * (std::abs(cosX) * cosY / distSq * area * T);
    }

    // Sun: f * E_sun * |cos| * T * V
    if (sun) {
        const Vector3D wi = sun->getDirection();
        const double cosX = dot(bsdf.n, wi);
        const Vector3D f = bsdf.eval(wi);
        if (!isBlack(f)) {
            const Vector3D origin = x + bsdf.n * (cosX > 0.0 ? kSurfaceOffset : -kSurfaceOffset);
            Ray shadow(origin, wi);
            if (!Utils::hasIntersection(shadow, objList)) {
                const double T = transmittance(origin, wi, INFINITY);
                L += sun->getIrradiance() * f * (std::abs(cosX) * T);
            }
        }
    }
    return L;
}

Vector3D VolPathIntegrator::directMedium(const Vector3D& x, const Vector3D& d,
                                         const std::vector<Shape*>& objList,
                                         const std::vector<LightSource*>& lsList) const
{
    Vector3D L(0.0);

    // Area lights: f_p * Le * T * V * |cos_y| / (dist^2 * pA)
    for (const LightSource* ls : lsList) {
        const double area = ls->getArea();
        if (area <= 0.0)
            continue;
        const Vector3D y = ls->sampleLightPosition();
        const Vector3D toLight = y - x;
        const double distSq = toLight.lengthSq();
        const double dist = std::sqrt(distSq);
        const Vector3D wi = toLight / dist;
        const double cosY = dot(ls->getNormal(), -wi);
        if (cosY <= 0.0)
            continue;

        Ray shadow(x, wi);
        shadow.maxT = dist - 0.002;
        if (Utils::hasIntersection(shadow, objList))
            continue;

        const double T = transmittance(x, wi, dist);
        const double fp = medium->phase.henyeyGreenstein(dot(d, wi));
        L += ls->getIntensity() * (fp * cosY / distSq * area * T);
    }

    // Sun: f_p * E_sun * T * V
    if (sun) {
        const Vector3D wi = sun->getDirection();
        Ray shadow(x, wi);
        if (!Utils::hasIntersection(shadow, objList)) {
            const double T = transmittance(x, wi, INFINITY);
            // lab: incomingLight = u_light_color * u_light_intensity * lightTransmittance
            //      phase = henyeyGreenstein(cosTheta), cosTheta = dot(rayDir, directionToLight)
            L += sun->getIrradiance() * (medium->phase.henyeyGreenstein(dot(d, wi)) * T);
        }
    }
    return L;
}
