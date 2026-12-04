//UPF - ACG - 2026_27
// Final project: Volumetric Path Tracing (forest + fog + sun)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <cstdio>
#include <string>

#include "core/film.h"
#include "core/scene.h"
#include "core/utils.h"
#include "app.h"
#include "presentation.h"
#include "media/rng.h"
#include "scenes/pngwriter.h"
#include "scenes/scenes.h"
#include "shaders/volpathintegrator.h"

using namespace std::chrono;
typedef std::chrono::duration<double, std::milli> durationMs;

/* ************************************************************ */
/* Settings                                                     */
/* ************************************************************ */
enum class SceneId { ForestFog, TransmittanceTest, FurnaceTest, FurnaceTestHetero };

const SceneId SCENE = SceneId::ForestFog;
const bool FINAL_RENDER = false;               // false = fast preview
const int  PREVIEW_W = 320, PREVIEW_H = 228, PREVIEW_SPP = 64;
const int  FINAL_W = 720,   FINAL_H = 512,   FINAL_SPP = 512;
// Project stage (see VPT_NOTES.md): selects the parameters and the output name
//   1 = no fog, 2 = homogeneous fog + single scattering, 3 = multiple scattering,
//   4 = parameter study (g x sigma_s grid, multiple scattering)
//   5 = heterogeneous fog defined by a function (class snoise), multiple scattering
//   7 = convergence test (stage-5 scene, error vs spp)
const int STAGE = 5;
// Camera for the forest scene: 0 = front (default), 1 = side, 2 = under the tree, 3 = wide shot
const int CAMERA_VIEW = 3;

// Render loop: jittered samples inside the pixel, a deterministic seed per pixel
// (same image with any number of threads) and OpenMP over the rows.
void raytraceVPT(Camera* cam, Shader* shader, Film* film, Scene& scene, int spp,
                 uint32_t seedOffset)
{
    const size_t resX = film->getWidth();
    const size_t resY = film->getHeight();
    int rowsDone = 0;
#pragma omp parallel for schedule(dynamic, 1)
    for (int lin = 0; lin < int(resY); lin++) {
        for (size_t col = 0; col < resX; col++) {
            vpt::seedRng(uint32_t(lin * resX + col) * 9781u + 1u + seedOffset * 0x9E3779B9u);
            Vector3D pixelColor(0.0);
            for (int s = 0; s < spp; ++s) {
                const double x = (col + vpt::rand01()) / resX;
                const double y = (lin + vpt::rand01()) / resY;
                Ray cameraRay = cam->generateRay(x, y);
                pixelColor += shader->computeColor(cameraRay, *scene.objectsList, *scene.LightSourceList);
            }
            pixelColor = pixelColor / double(spp);
            film->setPixelValue(col, lin, pixelColor);
        }
#pragma omp critical
        Utils::printProgress(double(++rowsDone) / double(resY));
    }
}

// Validation scenes: mean / min / max over all pixels vs the analytic value
void reportTest(const Film& film, const Vector3D& expected)
{
    const int W = int(film.getWidth()), H = int(film.getHeight());
    Vector3D mean(0.0);
    double minV = INFINITY, maxV = -INFINITY;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const Vector3D c = film.getPixelValue(x, y);
            mean += c;
            minV = std::min(minV, double(c.x));
            maxV = std::max(maxV, double(c.x));
        }
    mean = mean / double(W * H);
    std::cout << "TEST expected = " << expected << "  measured mean = " << mean
              << "  (R channel per pixel: min " << minV << ", max " << maxV << ")" << std::endl;
    std::cout << "TEST relative error (R) = "
              << std::abs(mean.x - expected.x) / expected.x * 100.0 << " %" << std::endl;
}

// Renders one VPT scene and saves <dir>/<name>_<spp>spp.{exr,png}
void renderAndSave(Film* film, Scene& scene, const VPTScene& vs, int spp, const std::string& name,
                   const std::string& dir = "renders")
{
    Shader* shader = new VolPathIntegrator(vs.medium, vs.sun, vs.settings);

    std::cout << "VPT render " << name << ": " << film->getWidth() << "x" << film->getHeight()
              << ", " << spp << " spp" << std::endl;
    auto start = high_resolution_clock::now();
    raytraceVPT(vs.cam, shader, film, scene, spp);
    auto stop = high_resolution_clock::now();

    std::filesystem::create_directories(dir);
    const std::string base = dir + "/" + name + "_" + std::to_string(spp) + "spp";
    film->saveEXR(base + ".exr");
    vpt::savePNG(*film, base + ".png", vs.exposure);
    std::cout << std::endl << "Saved " << base << ".exr / .png" << std::endl;
    std::cout << "FINAL_TIME(s): " << (durationMs(stop - start) / 1000.0).count() << std::endl;
    delete shader;
}

void applyCameraView(ForestFogParams& p, int view)
{
    if (view == 1) {        // side: shafts cross the frame
        p.camEye = Vector3D(-9.0, 1.7, 4.0);
        p.camTarget = Vector3D(4.0, 3.0, 15.0);
    }
    else if (view == 2) {   // under the tree, looking up towards the sun
        p.camEye = Vector3D(1.2, 1.1, 7.0);
        p.camTarget = Vector3D(4.0, 5.5, 15.0);
        p.camFovDeg = 70.0;
    }
    else if (view == 3) {   // wide shot from higher up
        p.camEye = Vector3D(-3.0, 3.5, 0.5);
        p.camTarget = Vector3D(2.0, 2.0, 16.0);
        p.camFovDeg = 72.0;
    }
}

// Parameters of the forest scene for each stage (and the output name)
ForestFogParams forestParams(int stage, std::string& renderName, int view)
{
    ForestFogParams p;        // defaults in scenes/scenes.h
    p.sigmaS = 0.05;
    p.sigmaA = 0.008;
    p.g = 0.75;
    applyCameraView(p, view);
    if (stage == 1) {
        p.fog = false;
        renderName = "01_forest_nofog";
    }
    else if (stage == 2) {
        p.maxMediumScatters = 1;  // single scattering in the medium
        renderName = "02_fog_single";
    }
    else if (stage == 3) {
        p.maxDepth = 64;          // multiple scattering: paths end by Russian roulette
        renderName = "03_fog_multiple";
    }
    else {                        // STAGE 5: low heterogeneous fog
        p.heterogeneous = true;
        // lab model: absorption = mu_a * density, scattering = mu_s * density,
        // density = clamp(snoiseFractal(x * noiseScale, 4), 0, 1) * exp(-y / H)
        p.sigmaS = 0.6;           // mu_s (the noise density is sparse: mean ~0.1)
        p.sigmaA = 0.06;          // mu_a
        p.g = 0.8;
        p.noiseScale = 0.3;
        p.noiseDetail = 4;
        p.useHeightFalloff = true;
        p.fogHeight = 2.5;
        p.lightSteps = 32;
        p.stepLength = 0.25;      // lab u_step_length scaled to our ~30 m box
        p.maxDepth = 64;
        renderName = "05_fog_heterogeneous";
    }
    return p;
}

// Section 5: convergence test. Two independent renders (different seeds) with N spp;
// their RMS difference is sqrt(2) times the RMS error of one render, so no reference
// image is needed. Expected: error ~ 1/sqrt(N) (slope -0.5 in log-log).
void runConvergenceTest()
{
    const int W = 160, H = 114;
    const int spps[] = { 16, 64, 256, 1024 };
    std::string name;
    std::filesystem::create_directories("test_renders");
    std::cout << "Convergence test (stage-5 scene, " << W << "x" << H << ")" << std::endl;

    double prevErr = -1.0;
    for (int spp : spps) {
        Film a(W, H), b(W, H);
        Scene scene;
        ForestFogParams p = forestParams(5, name, CAMERA_VIEW);
        const VPTScene vs = buildSceneForestFog(a, scene, p);
        VolPathIntegrator shader(vs.medium, vs.sun, vs.settings);
        Shader* sh = &shader;

        auto start = high_resolution_clock::now();
        raytraceVPT(vs.cam, sh, &a, scene, spp, 1);
        raytraceVPT(vs.cam, sh, &b, scene, spp, 2);
        auto stop = high_resolution_clock::now();

        double sumSq = 0.0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const Vector3D diff = a.getPixelValue(x, y) - b.getPixelValue(x, y);
                sumSq += (diff.x * diff.x + diff.y * diff.y + diff.z * diff.z) / 3.0;
            }
        const double err = std::sqrt(sumSq / double(W * H)) / std::sqrt(2.0);

        const std::string base = "test_renders/convergence_" + std::to_string(spp) + "spp";
        a.saveEXR(base + ".exr");
        vpt::savePNG(a, base + ".png", vs.exposure);

        std::cout << std::endl << "CONV spp " << spp << "  RMSE " << err;
        if (prevErr > 0.0)
            std::cout << "  ratio vs previous " << prevErr / err << " (expected 2)"
                      << "  slope " << std::log(err / prevErr) / std::log(4.0) << " (expected -0.5)";
        std::cout << "  time " << (durationMs(stop - start) / 1000.0).count() << " s" << std::endl;
        prevErr = err;
    }
}

// Stage 4: one cell of the g x sigma_s grid (multiple scattering)
ForestFogParams studyParams(double sigmaS, double g, int view)
{
    ForestFogParams p;
    p.sigmaS = sigmaS;
    p.sigmaA = 0.008;
    p.g = g;
    p.maxDepth = 64;
    applyCameraView(p, view);
    return p;
}

// Stage 4: parameter study, g x sigma_s grid with multiple scattering
void runParameterStudy(int W, int H, int spp)
{
    const double gs[] = { 0.0, 0.5, 0.8 };
    const double sigmaSs[] = { 0.02, 0.05, 0.10 };
    for (double sigmaS : sigmaSs)
        for (double g : gs) {
            Film film(W, H);
            Scene scene;
            ForestFogParams p = studyParams(sigmaS, g, CAMERA_VIEW);
            const VPTScene vs = buildSceneForestFog(film, scene, p);
            char name[64];
            std::snprintf(name, sizeof(name), "04_study_s%.2f_g%.1f", sigmaS, g);
            renderAndSave(&film, scene, vs, spp, name);
        }
}

int main(int argc, char** argv)
{
    std::cout << "\n----------------------------------------------\n"
              << "RT-ACG - Volumetric Path Tracer"
              << "\n----------------------------------------------\n" << std::endl;

    // ACG.exe --presentation [--out DIR] [--spp-scale X]: all the presentation renders and
    // numbers in one run (see presentation.cpp). Without arguments: the constants above.
    PresentationOptions presOpts;
    bool presentation = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--presentation") presentation = true;
        else if (a == "--out" && i + 1 < argc) presOpts.outDir = argv[++i];
        else if (a == "--spp-scale" && i + 1 < argc) presOpts.sppScale = std::stod(argv[++i]);
        else { std::cerr << "Unknown argument: " << a << std::endl; return 1; }
    }
    if (presentation)
        return runPresentation(presOpts);

    const bool isTest = SCENE == SceneId::TransmittanceTest || SCENE == SceneId::FurnaceTest ||
                        SCENE == SceneId::FurnaceTestHetero;
    const int W = isTest ? 64 : (FINAL_RENDER ? FINAL_W : PREVIEW_W);
    const int H = isTest ? 64 : (FINAL_RENDER ? FINAL_H : PREVIEW_H);
    const int SPP = isTest ? 1024 : (FINAL_RENDER ? FINAL_SPP : PREVIEW_SPP);
    Film* film = new Film(W, H);
    Scene myScene;
    VPTScene vs;
    std::string renderName = "vpt";   // -> renders/<name>_<spp>spp.{exr,png}

    if (SCENE == SceneId::ForestFog && STAGE == 4) {
        runParameterStudy(W, H, SPP);
        return 0;
    }
    if (SCENE == SceneId::ForestFog && STAGE == 7) {
        runConvergenceTest();
        return 0;
    }

    switch (SCENE) {
    case SceneId::ForestFog: {
        ForestFogParams p = forestParams(STAGE, renderName, CAMERA_VIEW);
        if (CAMERA_VIEW != 0)
            renderName += "_cam" + std::to_string(CAMERA_VIEW);
        vs = buildSceneForestFog(*film, myScene, p);
        break;
    }
    case SceneId::TransmittanceTest: {
        const double sigmaA = 0.5, thickness = 2.0;
        vs = buildSceneTransmittanceTest(*film, myScene, sigmaA, thickness, Vector3D(0.9, 0.6, 0.3));
        renderName = "test_transmittance";
        break;
    }
    case SceneId::FurnaceTest: {
        const double sigmaS = 2.0, g = 0.75;   // optical thickness 8 across the cube
        vs = buildSceneFurnaceTest(*film, myScene, sigmaS, g);
        renderName = "test_furnace";
        break;
    }
    case SceneId::FurnaceTestHetero: {
        const double sigmaS = 2.0, g = 0.75;   // noise density in [0.2, 1] * sigma_s
        vs = buildSceneFurnaceTest(*film, myScene, sigmaS, g, true);
        renderName = "test_furnace_hetero";
        break;
    }
    }

    renderAndSave(film, myScene, vs, SPP, renderName, isTest ? "test_renders" : "renders");

    if (vs.expected.x >= 0.0)
        reportTest(*film, vs.expected);
    return 0;
}
