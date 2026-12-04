#include "scenes.h"

#include <cmath>
#include <numbers>
#include <vector>

#include "../cameras/ortographic.h"
#include "../cameras/perspective.h"
#include "../core/utils.h"
#include "../materials/leaf.h"
#include "../materials/phong.h"
#include "../materials/proceduralground.h"
#include "../media/functionmedium.h"
#include "../media/homogeneous.h"
#include "../media/noise.h"
#include "../media/rng.h"
#include "../shapes/cylinder.h"
#include "../shapes/infiniteplan.h"
#include "../shapes/shapegroup.h"
#include "../shapes/sphere.h"

Matrix4x4 lookAt(const Vector3D& eye, const Vector3D& target, const Vector3D& worldUp)
{
    // Camera space: +x right, +y up, +z forward (see PerspectiveCamera::ndcToCameraSpace)
    const Vector3D f = (target - eye).normalized();
    const Vector3D r = cross(worldUp, f).normalized();
    const Vector3D u = cross(f, r);
    return Matrix4x4(r.x, u.x, f.x, eye.x,
                     r.y, u.y, f.y, eye.y,
                     r.z, u.z, f.z, eye.z,
                     0.0, 0.0, 0.0, 1.0);
}

namespace {

constexpr double kPi = std::numbers::pi;

double rnd(double a, double b) { return a + (b - a) * vpt::rand01(); }

Vector3D randomUnitVector()
{
    const double z = rnd(-1.0, 1.0);
    const double phi = rnd(0.0, 2.0 * kPi);
    const double s = std::sqrt(1.0 - z * z);
    return Vector3D(s * std::cos(phi), s * std::sin(phi), z);
}

vpt::AABB boundsAround(const Vector3D& c, double r)
{
    return vpt::AABB(c - Vector3D(r, r, r), c + Vector3D(r, r, r));
}

struct TreeStyle
{
    double trunkHeight = 1.7;
    double trunkRadius = 0.22;
    int    levels = 4;            // branching levels after the trunk
    double branchLength = 1.35;
    double clusterRadius = 0.8;
    int    leavesPerCluster = 110;
    double leafSize = 0.13;       // half-length of a leaf
};

// Builds one tree with a fixed seed: a recursively branching skeleton of cylinders
// (with spherical joints) and, at the tips, clusters of small flattened ellipsoids
// (the leaves) with random orientation. Everything is grouped in nested bounding
// boxes so the ray only tests the leaves of the clusters it actually crosses.
class TreeBuilder
{
public:
    TreeBuilder(Material* bark_, const std::vector<Material*>& leafMats_)
        : bark(bark_), leafMats(leafMats_) {}

    ShapeGroup* build(const Vector3D& base, double scale, uint32_t seed, const TreeStyle& st)
    {
        const uint32_t saved = vpt::rngState();
        vpt::seedRng(seed);

        style = st;
        s = scale;
        tree = new ShapeGroup();
        wood = new ShapeGroup();

        // Trunk with a slight lean
        const Vector3D lean = Vector3D(rnd(-0.08, 0.08), 1.0, rnd(-0.08, 0.08)).normalized();
        const Vector3D top = base + lean * (st.trunkHeight * s);
        addSegment(base - Vector3D(0, 0.2, 0), top, st.trunkRadius * s);
        branch(top, lean, st.branchLength * s, st.trunkRadius * s * 0.75, st.levels);

        tree->add(wood);
        vpt::rngState() = saved;
        return tree;
    }

    // A loose cluster of leaves (also used alone as a bush)
    ShapeGroup* cluster(const Vector3D& c, double R, int nLeaves, double leafSize)
    {
        ShapeGroup* g = new ShapeGroup();
        Material* mat = leafMats[size_t(vpt::randU32() % leafMats.size())];
        for (int i = 0; i < nLeaves; ++i) {
            // Denser towards the surface of the cluster (foliage is on the outside)
            const Vector3D p = c + randomUnitVector() * (R * std::pow(vpt::rand01(), 0.4));
            const double a = leafSize * rnd(0.75, 1.25);

            // Random orientation: leaf normal nl, tangents t, b
            const Vector3D nl = randomUnitVector();
            const Vector3D helper = std::abs(nl.x) > 0.9 ? Vector3D(0, 1, 0) : Vector3D(1, 0, 0);
            const Vector3D t = cross(helper, nl).normalized();
            const Vector3D b = cross(nl, t);
            const Vector3D ct = t * a, cn = nl * (a * 0.15), cb = b * (a * 0.6);
            const Matrix4x4 m(ct.x, cn.x, cb.x, p.x,
                              ct.y, cn.y, cb.y, p.y,
                              ct.z, cn.z, cb.z, p.z,
                              0.0, 0.0, 0.0, 1.0);
            g->add(new Sphere(1.0, m, mat), boundsAround(p, a));
        }
        return g;
    }

private:
    Material* bark;
    std::vector<Material*> leafMats;
    TreeStyle style;
    double s = 1.0;
    ShapeGroup* tree = nullptr;
    ShapeGroup* wood = nullptr;

    void addSegment(const Vector3D& a, const Vector3D& b, double r)
    {
        Cylinder* cyl = new Cylinder(a, b, r, bark);
        wood->add(cyl, cyl->getBounds());
        wood->add(new Sphere(r, Matrix4x4::translate(b), bark), boundsAround(b, r));
    }

    void branch(const Vector3D& p, const Vector3D& dir, double len, double r, int level)
    {
        const Vector3D end = p + dir * len;
        addSegment(p, end, r);

        if (level == 0) {
            tree->add(cluster(end, style.clusterRadius * s, style.leavesPerCluster, style.leafSize * s));
            return;
        }
        if (level <= 2)
            tree->add(cluster(end, style.clusterRadius * s * 0.85, style.leavesPerCluster * 2 / 3, style.leafSize * s));

        // Local frame around the parent direction
        const Vector3D helper = std::abs(dir.y) > 0.9 ? Vector3D(1, 0, 0) : Vector3D(0, 1, 0);
        const Vector3D u = cross(helper, dir).normalized();
        const Vector3D v = cross(dir, u);

        const int n = vpt::rand01() < 0.45 ? 3 : 2;
        const double az0 = rnd(0.0, 2.0 * kPi);
        for (int i = 0; i < n; ++i) {
            const double az = az0 + i * 2.0 * kPi / n + rnd(-0.4, 0.4);
            const double spread = rnd(32.0, 55.0) * kPi / 180.0;
            Vector3D nd = dir * std::cos(spread) +
                          (u * std::cos(az) + v * std::sin(az)) * std::sin(spread);
            nd = (nd + Vector3D(0, 0.10, 0)).normalized();   // grow towards the light
            branch(end, nd, len * rnd(0.68, 0.82), r * 0.68, level - 1);
        }
    }
};

} // namespace

VPTScene buildSceneForestFog(const Film& film, Scene& scene, const ForestFogParams& p)
{
    VPTScene out;

    // Camera: person height, looking towards the tree and the sun
    out.cam = new PerspectiveCamera(lookAt(p.camEye, p.camTarget), Utils::degreesToRadians(p.camFovDeg), film);

    // Materials
    Material* ground = new ProceduralGround();
    Material* bark = new Phong(Vector3D(0.16, 0.11, 0.07), Vector3D(0.0), 1);
    const std::vector<Material*> leaves = {
        new LeafMaterial(Vector3D(0.07, 0.14, 0.03), Vector3D(0.10, 0.20, 0.03)),
        new LeafMaterial(Vector3D(0.09, 0.16, 0.04), Vector3D(0.14, 0.24, 0.04)),
        new LeafMaterial(Vector3D(0.10, 0.15, 0.04), Vector3D(0.18, 0.24, 0.05)),
    };

    scene.AddObject(new InfinitePlan(Vector3D(0, 0, 0), Vector3D(0, 1, 0), ground));

    TreeBuilder builder(bark, leaves);

    // Main tree (right third of the image)
    TreeStyle mainStyle;
    scene.AddObject(builder.build(Vector3D(3.2, 0.0, 12.5), 1.3, 1234u, mainStyle));

    // Mid-ground tree on the left
    scene.AddObject(builder.build(Vector3D(-6.5, 0.0, 17.0), 0.8, 99u, mainStyle));

    // Tree line at the back (fewer, larger leaves)
    TreeStyle farStyle;
    farStyle.levels = 3;
    farStyle.trunkHeight = 2.2;
    farStyle.leavesPerCluster = 60;
    farStyle.leafSize = 0.22;
    farStyle.clusterRadius = 1.1;
    {
        const uint32_t saved = vpt::rngState();
        vpt::seedRng(2024u);
        uint32_t seed = 500u;
        for (double x = -24.0; x <= 26.0; x += rnd(1.8, 3.0)) {
            const double z = rnd(21.0, 29.0);
            const double sc = rnd(0.7, 1.15);
            const uint32_t savedInner = vpt::rngState();
            scene.AddObject(builder.build(Vector3D(x, 0.0, z), sc, seed++, farStyle));
            vpt::rngState() = savedInner;
        }
        vpt::rngState() = saved;
    }

    // A few bushes
    {
        const uint32_t saved = vpt::rngState();
        vpt::seedRng(31337u);
        const Vector3D bushes[] = { Vector3D(-3.0, 0.3, 9.0), Vector3D(6.5, 0.35, 15.0),
                                    Vector3D(-9.0, 0.3, 13.0), Vector3D(1.0, 0.25, 19.0) };
        for (const Vector3D& b : bushes)
            scene.AddObject(builder.cluster(b, rnd(0.5, 0.8), 70, 0.12));
        vpt::rngState() = saved;
    }

    // Sun: low, behind the tree and slightly to the right (backlight)
    const double el = Utils::degreesToRadians(p.sunElevationDeg);
    const double az = Utils::degreesToRadians(p.sunAzimuthDeg);
    const Vector3D towardsSun(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
    out.sun = new DirectionalLight(towardsSun, p.sunIrradiance);

    // Fog bounded to a big box around the landscape
    if (p.fog) {
        const vpt::AABB box(Vector3D(-15.0, 0.0, 0.0), Vector3D(15.0, 8.0, 30.0));
        if (p.heterogeneous) {
            out.medium = new vpt::FunctionMedium(box, p.sigmaA, p.sigmaS, p.g,
                                                 p.noiseScale, p.noiseDetail,
                                                 p.useHeightFalloff, p.fogHeight, p.lightSteps,
                                                 p.stepLength, p.useDeltaTracking);
        }
        else {
            out.medium = new vpt::HomogeneousMedium(box, p.sigmaA, p.sigmaS, p.g);
        }
    }

    // Integrator settings + sky
    out.settings.maxDepth = p.maxDepth;
    out.settings.maxMediumScatters = p.maxMediumScatters;
    out.settings.skyZenith = Vector3D(0.16, 0.30, 0.62);
    out.settings.skyHorizon = Vector3D(0.65, 0.68, 0.72);
    out.settings.skyGradientPower = 0.5;
    out.settings.sunGlow = Vector3D(1.4, 1.0, 0.6);
    out.settings.sunGlowExponent = 24.0;
    out.settings.sunDiskAngleDeg = 0.8;   // a bit larger than the real sun (0.27 deg) to be visible
    out.exposure = 1.0;
    return out;
}

VPTScene buildSceneTransmittanceTest(const Film& film, Scene&, double sigmaA,
                                     double thickness, const Vector3D& background, double slabMaxX)
{
    VPTScene out;
    // Orthographic camera at z = 0 looking along +z (rays cover x in [-aspect, aspect], y in [-1, 1])
    out.cam = new OrtographicCamera(Matrix4x4(), film);
    const vpt::AABB slab(Vector3D(-3.0, -3.0, 2.0), Vector3D(slabMaxX, 3.0, 2.0 + thickness));
    out.medium = new vpt::HomogeneousMedium(slab, sigmaA, 0.0, 0.0);
    out.settings.skyZenith = background;
    out.settings.skyHorizon = background;
    out.settings.skyGradientPower = 1.0;
    out.expected = background * std::exp(-sigmaA * thickness);
    return out;
}

VPTScene buildSceneFurnaceTest(const Film& film, Scene&, double sigmaS, double g, bool heterogeneous,
                               double sigmaA, double fovDeg)
{
    VPTScene out;
    out.cam = new PerspectiveCamera(lookAt(Vector3D(0.0, 0.0, -6.0), Vector3D(0.0, 0.0, 0.0)),
                                    Utils::degreesToRadians(fovDeg), film);
    const vpt::AABB cube(Vector3D(-2.0, -2.0, -2.0), Vector3D(2.0, 2.0, 2.0));
    if (heterogeneous) {
        // lab noise density (scale 1, 4 octaves), no height falloff; albedo = 1 if sigmaA = 0
        out.medium = new vpt::FunctionMedium(cube, sigmaA, sigmaS, g, 1.0, 4, false, 1.0, 32, 0.02);
    }
    else {
        out.medium = new vpt::HomogeneousMedium(cube, sigmaA, sigmaS, g);   // albedo = 1 if sigmaA = 0
    }
    out.settings.skyZenith = Vector3D(1.0);
    out.settings.skyHorizon = Vector3D(1.0);
    out.settings.maxDepth = 100000;      // only Russian roulette ends the paths
    out.settings.rrStartDepth = 3;
    out.expected = Vector3D(1.0);
    return out;
}
