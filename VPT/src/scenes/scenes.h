#ifndef VPT_SCENES_H
#define VPT_SCENES_H

#include "../cameras/camera.h"
#include "../core/film.h"
#include "../core/scene.h"
#include "../lightsources/directionallight.h"
#include "../media/medium.h"
#include "../shaders/volpathintegrator.h"

// Parameters that are easy to tweak from main()
struct ForestFogParams
{
    bool   fog = true;
    double sigmaA = 0.01;
    double sigmaS = 0.08;
    double g = 0.75;

    // Heterogeneous fog (stage 5), lab model:
    //   density(x) = clamp(snoiseFractal(x * noiseScale, noiseDetail), 0, 1) [* exp(-y / fogHeight)]
    //   absorption = sigmaA * density, scattering = sigmaS * density
    bool   heterogeneous = false;
    double noiseScale = 0.3;        // u_noise_scale (for our ~30 m box)
    int    noiseDetail = 4;         // u_noise_detail (octaves)
    bool   useHeightFalloff = true; // not in the lab: low fog that fades with the height
    double fogHeight = 2.5;         // H
    int    lightSteps = 32;         // u_light_steps (shadow-ray ray marching)
    double stepLength = 0.25;       // u_step_length (camera-side ray marching, scene units)
    bool   useDeltaTracking = false;// alternative to ray marching for the collisions

    double sunElevationDeg = 20.0;
    double sunAzimuthDeg = 20.0;   // 0 = straight ahead (+z), > 0 = to the right
    Vector3D sunIrradiance = Vector3D(8.0, 6.8, 5.2);

    // Camera
    Vector3D camEye = Vector3D(0.0, 1.6, 1.0);
    Vector3D camTarget = Vector3D(0.0, 3.2, 12.0);
    double camFovDeg = 60.0;

    int maxDepth = 12;
    int maxMediumScatters = 1000;  // 1 = single scattering
};

// Everything the VPT render loop needs besides the Scene's object/light lists
struct VPTScene
{
    Camera* cam = nullptr;
    vpt::Medium* medium = nullptr;
    DirectionalLight* sun = nullptr;
    VolPathSettings settings;
    double exposure = 1.0;
    // Validation scenes: analytic value every pixel should converge to (x < 0: none)
    Vector3D expected = Vector3D(-1.0);
};

// Camera-to-world matrix for a camera at 'eye' looking at 'target'
Matrix4x4 lookAt(const Vector3D& eye, const Vector3D& target, const Vector3D& worldUp = Vector3D(0, 1, 0));

VPTScene buildSceneForestFog(const Film& film, Scene& scene, const ForestFogParams& p);

// Test 1 (section 5): purely absorbing slab (sigma_s = 0) of the given thickness in front
// of a constant background B, seen with an orthographic camera (all rays cross the same
// thickness). Every pixel must converge to B * exp(-sigma_a * thickness).
// slabMaxX < 3: the slab only covers x in [-3, slabMaxX] (e.g. 0 = left half of the image),
// so the rest of the image shows the bare background B.
VPTScene buildSceneTransmittanceTest(const Film& film, Scene& scene,
                                     double sigmaA, double thickness, const Vector3D& background,
                                     double slabMaxX = 3.0);

// Test 2 (section 5): white furnace. Medium with albedo 1 inside a uniform environment
// of radiance 1, no surfaces and no sun. Every pixel must converge to 1 for any density.
// heterogeneous = true: same test with the noise density (delta tracking must also give 1)
// sigmaA > 0: control case (albedo < 1, energy is lost and the cube becomes visible).
// fovDeg: the default 40 deg fills the frame with the cube; wider shows it against the sky.
VPTScene buildSceneFurnaceTest(const Film& film, Scene& scene, double sigmaS, double g,
                               bool heterogeneous = false, double sigmaA = 0.0,
                               double fovDeg = 40.0);

#endif // VPT_SCENES_H
