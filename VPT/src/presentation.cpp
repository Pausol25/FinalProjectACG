// Presentation renders: ACG.exe --presentation [--out DIR] [--spp-scale X]
//
// Renders every image used in the slides and computes the numbers shown there, in one run:
//   1. forest stages 1, 2, 3, 4 (g x sigma_s grid + labelled montage) and 5, camera 3, 320x228
//   2. validation tests in a "slide" version: half-image Beer-Lambert slab (256x256), white
//      furnace homogeneous / heterogeneous and an absorbing control cube (128x128)
//   3. transmittance table: reference vs camera ray marching vs delta tracking vs
//      lightTransmittance (32 steps) on three documented rays through the stage-5 fog
// Output: <outDir>/<name>_<W>x<H>_<spp>spp.{png,exr}, transmittance_table.csv and RESULTS.md.
// Nothing here changes the integrator or the media: it only builds scenes and measures.
#include "presentation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "app.h"
#include "core/film.h"
#include "core/scene.h"
#include "media/functionmedium.h"
#include "media/rng.h"
#include "scenes/pngwriter.h"
#include "scenes/scenes.h"
#include "shaders/volpathintegrator.h"

namespace {

using Clock = std::chrono::high_resolution_clock;

// ---------------------------------------------------------------------------------------
// Settings of the run
// ---------------------------------------------------------------------------------------
const int CAMERA = 3;                                   // same view as the final render
const int FOREST_W = 320, FOREST_H = 228, FOREST_SPP = 64;
const int TRANS_W = 256, TRANS_H = 256, TRANS_SPP = 1024;
const int FURNACE_W = 128, FURNACE_H = 128, FURNACE_SPP = 1024;
// The default furnace camera (40 deg) is filled by the cube; at 70 deg the cube is seen
// against the white sky, so an energy loss shows up as a visible cube.
const double FURNACE_FOV_DEG = 70.0;
const long long DELTA_SAMPLES = 4000000;      // delta-tracking runs per ray
const long long MARCH_MC_SAMPLES = 1000000;   // cross-check of the camera ray marching

int numThreads()
{
#ifdef _OPENMP
    return omp_get_max_threads();
#else
    return 1;
#endif
}

template <class... A>
std::string fmt(const char* f, A... a)
{
    char buf[1024];
    std::snprintf(buf, sizeof(buf), f, a...);
    return buf;
}

// ---------------------------------------------------------------------------------------
// Results collected during the run (-> RESULTS.md)
// ---------------------------------------------------------------------------------------
struct ImageRecord
{
    std::string file;      // base name, without extension
    std::string scene;
    std::string params;
    int W, H, spp;
    double seconds;
};

struct TestRecord
{
    std::string test;
    std::string region;
    std::string expectedText;
    double expected;       // NaN: no analytic value
    double measured;       // R channel mean over the region
    std::string extra;     // RGB mean, per-pixel range, ...
    std::string slides;    // value quoted in the slides (VPT_NOTES.md)
};

struct Report
{
    PresentationOptions opts;
    int threads = 1;
    std::vector<ImageRecord> images;
    std::vector<TestRecord> tests;
    std::vector<std::string> transmittanceRows;   // markdown rows
    std::vector<std::string> notes;
    double totalSeconds = 0.0;
};

int scaled(int spp, const Report& rep)
{
    return std::max(1, int(std::lround(spp * rep.opts.sppScale)));
}

// Renders with the VPT integrator (same render loop and seeds as the normal program)
double render(Film& film, Scene& scene, const VPTScene& vs, int spp, const std::string& label)
{
    VolPathIntegrator shader(vs.medium, vs.sun, vs.settings);
    std::cout << "\nRender " << label << ": " << film.getWidth() << "x" << film.getHeight()
              << ", " << spp << " spp" << std::endl;
    const auto t0 = Clock::now();
    raytraceVPT(vs.cam, &shader, &film, scene, spp, 0);
    const auto t1 = Clock::now();
    const double s = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "\n  time " << s << " s" << std::endl;
    return s;
}

// Saves <dir>/<name>_<W>x<H>_<spp>spp.{exr,png} and returns the base name
std::string save(Film& film, const Report& rep, const std::string& name, int spp, double exposure)
{
    const std::string base = name + "_" + std::to_string(film.getWidth()) + "x" +
                             std::to_string(film.getHeight()) + "_" + std::to_string(spp) + "spp";
    const std::string path = rep.opts.outDir + "/" + base;
    film.saveEXR(path + ".exr");
    vpt::savePNG(film, path + ".png", exposure);
    std::cout << "  saved " << path << ".png / .exr" << std::endl;
    return base;
}

std::string forestParamText(const ForestFogParams& p, const std::string& extra = "")
{
    std::string s;
    if (!p.fog)
        s = "no fog";
    else if (!p.heterogeneous)
        s = fmt("homogeneous fog; mu_a = %g, mu_s = %g, g = %g, density = 1", p.sigmaA, p.sigmaS, p.g);
    else
        s = fmt("heterogeneous fog (lab function); mu_a = %g, mu_s = %g, g = %g, "
                "density = clamp(snoiseFractal(%g x, %d), 0, 1) * exp(-y / %g); "
                "step 0.25, lightSteps %d",
                p.sigmaA, p.sigmaS, p.g, p.noiseScale, p.noiseDetail, p.fogHeight, p.lightSteps);
    s += fmt("; maxDepth %d", p.maxDepth);
    if (p.fog)
        s += p.maxMediumScatters == 1 ? "; single scattering (1 medium event)" : "; multiple scattering";
    return s + extra;
}

// ---------------------------------------------------------------------------------------
// Montage of the parameter study, with a tiny 5x7 bitmap font for the labels
// ---------------------------------------------------------------------------------------
const char* glyph(char c)
{
    // 7 rows of 5 columns; '$' is the Greek sigma
    switch (c) {
    case '0': return ".###.#...##..###.#.###..##...#.###.";
    case '1': return "..#...##....#....#....#....#...###.";
    case '2': return ".###.#...#....#...#...#...#...#####";
    case '5': return "######....####.....#....##...#.###.";
    case '8': return ".###.#...##...#.###.#...##...#.###.";
    case '.': return ".........................##...##...";
    case '=': return "..........#####.....#####..........";
    case 'g': return "......#####...##...#.####....#.###.";
    case 's': return "...........#####.....###.....#####.";
    case '$': return "...........#####..#.#...##...#.###.";
    default:  return nullptr;
    }
}

void drawText(Film& img, int x0, int y0, const std::string& text, int scale, const Vector3D& color)
{
    Vector3D c = color;
    int x = x0;
    for (char ch : text) {
        if (const char* gl = glyph(ch))
            for (int r = 0; r < 7; ++r)
                for (int k = 0; k < 5; ++k)
                    if (gl[r * 5 + k] == '#')
                        for (int dy = 0; dy < scale; ++dy)
                            for (int dx = 0; dx < scale; ++dx) {
                                const int px = x + k * scale + dx, py = y0 + r * scale + dy;
                                if (px >= 0 && py >= 0 && px < int(img.getWidth()) && py < int(img.getHeight()))
                                    img.setPixelValue(px, py, c);
                            }
        x += 6 * scale;
    }
}

int textWidth(const std::string& text, int scale) { return int(text.size()) * 6 * scale - scale; }

// Rows: sigma_s, columns: g. Pixel values are copied in linear HDR, the PNG tonemaps them.
std::unique_ptr<Film> montage(const std::vector<std::unique_ptr<Film>>& cells, const double* sigmaSs,
                              const double* gs, int W, int H)
{
    const int left = 150, top = 34, gap = 6, scale = 2;
    const int MW = left + 3 * W + 3 * gap, MH = top + 3 * H + 3 * gap;
    auto img = std::make_unique<Film>(MW, MH);
    Vector3D bg(0.0);
    for (int y = 0; y < MH; ++y)
        for (int x = 0; x < MW; ++x)
            img->setPixelValue(x, y, bg);
    const Vector3D white(10.0);   // saturates to white after the ACES curve
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            const Film& cell = *cells[size_t(r * 3 + c)];
            const int ox = left + c * (W + gap), oy = top + r * (H + gap);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    Vector3D v = cell.getPixelValue(x, y);
                    img->setPixelValue(ox + x, oy + y, v);
                }
        }
    for (int c = 0; c < 3; ++c) {
        const std::string t = fmt("g = %.1f", gs[c]);
        drawText(*img, left + c * (W + gap) + (W - textWidth(t, scale)) / 2, 10, t, scale, white);
    }
    for (int r = 0; r < 3; ++r) {
        const std::string t = fmt("$s = %.2f", sigmaSs[r]);
        drawText(*img, 12, top + r * (H + gap) + H / 2 - 7, t, scale, white);
    }
    return img;
}

// ---------------------------------------------------------------------------------------
// 1. Forest stages
// ---------------------------------------------------------------------------------------
void forestStage(Report& rep, int stage)
{
    const int spp = scaled(FOREST_SPP, rep);
    std::string name;
    const ForestFogParams p = forestParams(stage, name, CAMERA);
    Film film(FOREST_W, FOREST_H);
    Scene scene;
    const VPTScene vs = buildSceneForestFog(film, scene, p);
    const double secs = render(film, scene, vs, spp, name);
    const std::string base = save(film, rep, name, spp, vs.exposure);
    rep.images.push_back({ base, fmt("Forest, stage %d, camera %d", stage, CAMERA),
                           forestParamText(p), FOREST_W, FOREST_H, spp, secs });
}

void parameterStudy(Report& rep)
{
    const int spp = scaled(FOREST_SPP, rep);
    const double gs[] = { 0.0, 0.5, 0.8 };
    const double sigmaSs[] = { 0.02, 0.05, 0.10 };
    std::vector<std::unique_ptr<Film>> cells;
    double total = 0.0;
    for (double sigmaS : sigmaSs)
        for (double g : gs) {
            auto film = std::make_unique<Film>(FOREST_W, FOREST_H);
            Scene scene;
            const ForestFogParams p = studyParams(sigmaS, g, CAMERA);
            const VPTScene vs = buildSceneForestFog(*film, scene, p);
            const std::string name = fmt("04_parameter_study_s%.2f_g%.1f", sigmaS, g);
            const double secs = render(*film, scene, vs, spp, name);
            total += secs;
            const std::string base = save(*film, rep, name, spp, vs.exposure);
            rep.images.push_back({ base, fmt("Forest, stage 4 (parameter study), camera %d", CAMERA),
                                   forestParamText(p), FOREST_W, FOREST_H, spp, secs });
            cells.push_back(std::move(film));
        }
    auto grid = montage(cells, sigmaSs, gs, FOREST_W, FOREST_H);
    const std::string base = save(*grid, rep, "04_parameter_study_grid", spp, 1.0);
    rep.images.push_back({ base, "Montage of the 9 cells above (rows: sigma_s, columns: g)",
                           "labels drawn in the image; linear values copied cell by cell",
                           int(grid->getWidth()), int(grid->getHeight()), spp, total });
}

// ---------------------------------------------------------------------------------------
// 2. Validation tests
// ---------------------------------------------------------------------------------------
struct RegionStats
{
    Vector3D mean = Vector3D(0.0);
    double minR = INFINITY, maxR = -INFINITY;
    int n = 0;
};

RegionStats regionStats(const Film& film, const std::function<bool(int, int)>& inside)
{
    RegionStats st;
    double sx = 0, sy = 0, sz = 0;
    for (int y = 0; y < int(film.getHeight()); ++y)
        for (int x = 0; x < int(film.getWidth()); ++x) {
            if (!inside(x, y))
                continue;
            const Vector3D c = film.getPixelValue(x, y);
            sx += c.x; sy += c.y; sz += c.z;
            st.minR = std::min(st.minR, double(c.x));
            st.maxR = std::max(st.maxR, double(c.x));
            ++st.n;
        }
    if (st.n > 0)
        st.mean = Vector3D(sx / st.n, sy / st.n, sz / st.n);
    return st;
}

std::string statsText(const RegionStats& st)
{
    return fmt("RGB mean (%.4f, %.4f, %.4f); R per pixel %.3f to %.3f; %d px",
               st.mean.x, st.mean.y, st.mean.z, st.minR, st.maxR, st.n);
}

void transmittanceTest(Report& rep)
{
    const int spp = scaled(TRANS_SPP, rep);
    const double sigmaA = 0.5, thickness = 2.0;
    const Vector3D B(0.9, 0.6, 0.3);
    Film film(TRANS_W, TRANS_H);
    Scene scene;
    // slab x in [-3, 0]: image columns < W/2 (camera x = (2u - 1) * aspect, so the pixel
    // border at u = 0.5 is exactly x = 0)
    const VPTScene vs = buildSceneTransmittanceTest(film, scene, sigmaA, thickness, B, 0.0);
    const double secs = render(film, scene, vs, spp, "test_transmittance");
    const std::string base = save(film, rep, "test_transmittance", spp, vs.exposure);
    rep.images.push_back({ base, "Beer-Lambert test: absorbing slab on the left half, orthographic camera",
                           fmt("mu_a = %g, mu_s = 0, thickness %g m (optical thickness %g), "
                               "background B = (0.9, 0.6, 0.3); slab x in [-3, 0]",
                               sigmaA, thickness, sigmaA * thickness),
                           TRANS_W, TRANS_H, spp, secs });

    const int half = TRANS_W / 2;
    const RegionStats slab = regionStats(film, [&](int x, int) { return x < half; });
    const RegionStats bare = regionStats(film, [&](int x, int) { return x >= half; });
    rep.tests.push_back({ "Transmittance (Beer-Lambert)", "left half (slab)",
                          fmt("B.R * e^-1 = %.4f", vs.expected.x), vs.expected.x, slab.mean.x,
                          statsText(slab), "0.3312 (64x64, whole image)" });
    rep.tests.push_back({ "Transmittance (Beer-Lambert)", "right half (no slab)",
                          fmt("B.R = %.4f", B.x), B.x, bare.mean.x, statsText(bare), "-" });
}

void furnace(Report& rep, const std::string& name, bool hetero, double sigmaA)
{
    const int spp = scaled(FURNACE_SPP, rep);
    const double sigmaS = 2.0, g = 0.75;
    Film film(FURNACE_W, FURNACE_H);
    Scene scene;
    const VPTScene vs = buildSceneFurnaceTest(film, scene, sigmaS, g, hetero, sigmaA, FURNACE_FOV_DEG);
    const double secs = render(film, scene, vs, spp, name);
    const std::string base = save(film, rep, name, spp, vs.exposure);

    std::string params = fmt("4 m cube, mu_a = %g, mu_s = %g, g = %g, albedo = %.3f, white sky = 1, "
                             "no sun; camera fov %g deg; maxDepth 100000 (Russian roulette only)",
                             sigmaA, sigmaS, g, sigmaS / (sigmaA + sigmaS), FURNACE_FOV_DEG);
    params += hetero ? "; density = clamp(snoiseFractal(x, 4), 0, 1), camera ray marching step 0.02"
                     : "; density = 1 (optical thickness 8 across)";
    rep.images.push_back({ base, hetero ? "White furnace, heterogeneous" :
                                 (sigmaA > 0.0 ? "White furnace control (absorbing)" : "White furnace, homogeneous"),
                           params, FURNACE_W, FURNACE_H, spp, secs });

    // Pixels entirely inside / outside the cube silhouette (the 4 corner rays agree)
    const vpt::AABB cube(Vector3D(-2.0), Vector3D(2.0));
    std::vector<int> hits((FURNACE_W + 1) * (FURNACE_H + 1));
    for (int y = 0; y <= FURNACE_H; ++y)
        for (int x = 0; x <= FURNACE_W; ++x) {
            const Ray r = vs.cam->generateRay(double(x) / FURNACE_W, double(y) / FURNACE_H);
            double t0, t1;
            hits[size_t(y * (FURNACE_W + 1) + x)] = cube.intersect(r.o, r.d, t0, t1) && t1 > 0.0;
        }
    auto corners = [&](int x, int y) {
        return hits[size_t(y * (FURNACE_W + 1) + x)] + hits[size_t(y * (FURNACE_W + 1) + x + 1)] +
               hits[size_t((y + 1) * (FURNACE_W + 1) + x)] + hits[size_t((y + 1) * (FURNACE_W + 1) + x + 1)];
    };
    const RegionStats in = regionStats(film, [&](int x, int y) { return corners(x, y) == 4; });
    const RegionStats out = regionStats(film, [&](int x, int y) { return corners(x, y) == 0; });
    const RegionStats all = regionStats(film, [](int, int) { return true; });

    const std::string test = hetero ? "White furnace, heterogeneous" :
                             (sigmaA > 0.0 ? "Furnace control, mu_a = 0.2" : "White furnace, homogeneous");
    if (sigmaA > 0.0) {
        rep.tests.push_back({ test, "cube pixels", "< 1 (energy lost: cube visible)", NAN, in.mean.x,
                              statsText(in), "-" });
    }
    else {
        rep.tests.push_back({ test, "cube pixels", "1", 1.0, in.mean.x, statsText(in),
                              hetero ? "1.00001" : "0.9994" });
        rep.tests.push_back({ test, "whole image", "1", 1.0, all.mean.x, statsText(all), "-" });
    }
    rep.tests.push_back({ test, "sky pixels", "1", 1.0, out.mean.x, statsText(out), "-" });
}

// ---------------------------------------------------------------------------------------
// 3. Transmittance table (stage-5 fog)
// ---------------------------------------------------------------------------------------
// Fraction of sampleDistance() calls that fly through the segment = Monte Carlo estimate
// of the transmittance (probability of no collision)
double escapeProbability(const vpt::Medium& m, const Vector3D& o, const Vector3D& d,
                         double ta, double tb, long long samples, uint32_t seed)
{
    const int chunks = 512;
    const long long perChunk = samples / chunks;
    long long escaped = 0;
#pragma omp parallel for schedule(dynamic, 1) reduction(+ : escaped)
    for (int c = 0; c < chunks; ++c) {
        vpt::seedRng(seed + uint32_t(c) * 7919u);
        long long e = 0;
        for (long long i = 0; i < perChunk; ++i) {
            double t;
            if (!m.sampleDistance(o, d, ta, tb, t))
                ++e;
        }
        escaped += e;
    }
    return double(escaped) / double(perChunk * chunks);
}

// The escape probability of the camera ray marching (FunctionMedium::sampleDistanceRayMarching)
// is exactly exp(-sum of extinction(midpoint) * segment): same loop, evaluated deterministically
double rayMarchingTransmittance(const vpt::Medium& m, const Vector3D& o, const Vector3D& d,
                                double ta, double tb, double step)
{
    double tau = 0.0, t = ta;
    while (t < tb) {
        const double seg = std::min(step, tb - t);
        tau += m.extinction(o + d * (t + 0.5 * seg)) * seg;
        t += seg;
    }
    return std::exp(-tau);
}

void transmittanceTable(Report& rep)
{
    std::string unused;
    const ForestFogParams p = forestParams(5, unused, CAMERA);
    const vpt::AABB box(Vector3D(-15.0, 0.0, 0.0), Vector3D(15.0, 8.0, 30.0));   // as in buildSceneForestFog
    auto make = [&](int lightSteps, bool delta) {
        return vpt::FunctionMedium(box, p.sigmaA, p.sigmaS, p.g, p.noiseScale, p.noiseDetail,
                                   p.useHeightFalloff, p.fogHeight, lightSteps, p.stepLength, delta);
    };
    const vpt::FunctionMedium reference = make(20000, false);   // lightTransmittance, 20 000 steps
    const vpt::FunctionMedium marching = make(p.lightSteps, false);
    const vpt::FunctionMedium delta = make(p.lightSteps, true);

    struct RayDef { const char* name; Vector3D o, d; };
    const RayDef rays[] = {
        { "Ray 1 (y = 0.5 m)", Vector3D(0.0, 0.5, 0.0), Vector3D(0.0, 0.0, 1.0) },
        { "Ray 2 (y = 1.5 m)", Vector3D(0.0, 1.5, 0.0), Vector3D(0.0, 0.0, 1.0) },
        { "Ray 3 (y = 5.0 m)", Vector3D(0.0, 5.0, 0.0), Vector3D(0.0, 0.0, 1.0) },
    };

    std::ofstream csv(rep.opts.outDir + "/transmittance_table.csv");
    csv << "ray,origin_x,origin_y,origin_z,dir_x,dir_y,dir_z,length_m,"
           "T_reference_20000,T_raymarch_step0.25,T_raymarch_step0.25_mc,T_delta_tracking,"
           "delta_stderr,delta_samples,T_light_32,relerr_raymarch_pct,relerr_delta_pct,relerr_light32_pct\n";
    std::cout << "\nTransmittance table (stage-5 fog)" << std::endl;

    uint32_t seed = 1000u;
    for (const RayDef& r : rays) {
        double ta, tb;
        box.intersect(r.o, r.d, ta, tb);
        ta = std::max(ta, 0.0);
        const double L = tb - ta;
        const double tRef = reference.transmittance(r.o, r.d, ta, tb);
        const double tMarch = rayMarchingTransmittance(marching, r.o, r.d, ta, tb, p.stepLength);
        const double tMarchMC = escapeProbability(marching, r.o, r.d, ta, tb, MARCH_MC_SAMPLES, seed += 17u);
        const double tDelta = escapeProbability(delta, r.o, r.d, ta, tb, DELTA_SAMPLES, seed += 17u);
        const double seDelta = std::sqrt(tDelta * (1.0 - tDelta) / double(DELTA_SAMPLES));
        const double tLight = marching.transmittance(r.o, r.d, ta, tb);
        auto rel = [&](double v) { return (v - tRef) / tRef * 100.0; };

        csv << '"' << r.name << '"' << ',' << r.o.x << ',' << r.o.y << ',' << r.o.z << ','
            << r.d.x << ',' << r.d.y << ',' << r.d.z << ',' << fmt("%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%lld,%.6f,%.4f,%.4f,%.4f",
               L, tRef, tMarch, tMarchMC, tDelta, seDelta, DELTA_SAMPLES, tLight, rel(tMarch), rel(tDelta), rel(tLight))
            << "\n";
        rep.transmittanceRows.push_back(fmt(
            "| %s | (%g, %g, %g) + t (0, 0, 1), %.0f m | %.4f | %.4f (%+.2f %%) | %.4f ± %.4f (%+.2f %%) | %.4f (%+.2f %%) | %.4f |",
            r.name, r.o.x, r.o.y, r.o.z, L, tRef, tMarch, rel(tMarch), tDelta, seDelta, rel(tDelta),
            tLight, rel(tLight), tMarchMC));
        std::cout << "  " << r.name << ": ref " << tRef << ", marching " << tMarch << " (MC " << tMarchMC
                  << "), delta " << tDelta << " +- " << seDelta << ", light32 " << tLight << std::endl;
    }
}

// ---------------------------------------------------------------------------------------
// RESULTS.md
// ---------------------------------------------------------------------------------------
std::string mdEscape(std::string s)
{
    std::string out;
    for (char c : s) {
        if (c == '|') out += "\\|";
        else out += c;
    }
    return out;
}

void writeResults(const Report& rep)
{
    std::ofstream f(rep.opts.outDir + "/RESULTS.md");
    const std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", std::localtime(&now));

    f << "# Presentation renders: results\n\n"
      << "Generated by `ACG.exe --presentation` on " << date << ", Release build, OpenMP with "
      << rep.threads << " threads. Total time " << fmt("%.1f", rep.totalSeconds) << " s ("
      << fmt("%.1f", rep.totalSeconds / 60.0) << " min).\n\n"
      << "Images: `<name>_<W>x<H>_<spp>spp.png` (ACES + sRGB preview) and `.exr` (linear HDR). "
      << "The integrator and the media are the ones of the final render; this run only builds "
         "the scenes and measures.\n\n";

    if (!rep.notes.empty()) {
        f << "## Notes\n\n";
        for (const auto& n : rep.notes) f << "- " << n << "\n";
        f << "\n";
    }

    f << "## Images\n\n"
      << "Times are render times only (no scene build), with " << rep.threads << " threads.\n\n"
      << "| File | Scene | Parameters | Resolution | spp | Time (s) |\n|---|---|---|---|---|---|\n";
    for (const auto& im : rep.images)
        f << "| `" << im.file << ".png` | " << mdEscape(im.scene) << " | " << mdEscape(im.params) << " | "
          << im.W << "×" << im.H << " | " << im.spp << " | " << fmt("%.1f", im.seconds) << " |\n";

    f << "\n## Validation tests\n\n"
      << "Measured = mean of the R channel over the region (as in `reportTest`). "
      << "Relative error = |measured − expected| / expected. \"Slides\" is the value quoted in "
         "VPT_NOTES.md / the presentation (64×64 renders).\n\n"
      << "| Test | Region | Expected | Measured | Rel. error | Slides | Details |\n|---|---|---|---|---|---|---|\n";
    for (const auto& t : rep.tests) {
        const std::string err = std::isnan(t.expected) ? std::string("-") :
            fmt("%.3f %%", std::abs(t.measured - t.expected) / t.expected * 100.0);
        f << "| " << t.test << " | " << t.region << " | " << t.expectedText << " | "
          << fmt("%.5f", t.measured) << " | " << err << " | " << t.slides << " | " << t.extra << " |\n";
    }

    f << "\n## Transmittance table (stage-5 fog, slide 7)\n\n"
      << "The rays used for the table in VPT_NOTES.md were not recorded (only \"three rays of about "
         "30 m\"), so these are three new rays, documented here: horizontal rays along +z, at x = 0, "
         "crossing the whole fog box (z from 0 to 30) at three heights. The numbers are therefore "
         "not the same as in VPT_NOTES.md; what must hold is the comparison between methods.\n\n"
      << "- Reference: `lightTransmittance` (midpoint rule) with 20 000 steps (1.5 mm).\n"
      << "- Camera ray marching, step 0.25: the escape probability of the camera collision "
         "sampling (`sampleDistanceRayMarching`) is exactly exp(−Σ extinction(midpoint)·0.25); "
         "it is evaluated deterministically. Last column: Monte Carlo check with the real "
         "function (" << MARCH_MC_SAMPLES << " runs).\n"
      << "- Delta tracking: fraction of " << DELTA_SAMPLES << " calls to the delta-tracking "
         "`sampleDistance` that leave the box without a collision (± 1 standard error).\n"
      << "- `lightTransmittance` with 32 steps (the shadow rays of the renders).\n\n"
      << "Fog: mu_a = 0.06, mu_s = 0.6, density = clamp(snoiseFractal(0.3 x, 4), 0, 1) · exp(−y / 2.5). "
         "Percentages are relative to the reference. Also in `transmittance_table.csv`.\n\n"
      << "| Ray | Segment | Reference (20 000 steps) | Camera ray marching (0.25) | Delta tracking | "
         "lightTransmittance (32 steps) | Ray marching, MC check |\n|---|---|---|---|---|---|---|\n";
    for (const auto& row : rep.transmittanceRows) f << row << "\n";
}

} // namespace

int runPresentation(const PresentationOptions& opts)
{
    Report rep;
    rep.opts = opts;
    rep.threads = numThreads();
    std::filesystem::create_directories(opts.outDir);
    std::cout << "Presentation renders -> " << opts.outDir << " (" << rep.threads << " threads, spp x "
              << opts.sppScale << ")" << std::endl;
    if (opts.sppScale != 1.0)
        rep.notes.push_back(fmt("Dry run: every spp multiplied by %g (`--spp-scale`).", opts.sppScale));
    rep.notes.push_back(fmt("White furnace renders use a %g deg camera instead of the 40 deg of "
                            "`test_renders/` (same position), so the cube is seen against the white "
                            "sky: correct = invisible cube, absorbing = visible cube. Stats are "
                            "given for the pixels fully inside the cube silhouette.", FURNACE_FOV_DEG));

    const auto t0 = Clock::now();
    forestStage(rep, 1);
    forestStage(rep, 2);
    forestStage(rep, 3);
    parameterStudy(rep);
    forestStage(rep, 5);
    transmittanceTest(rep);
    furnace(rep, "test_furnace", false, 0.0);
    furnace(rep, "test_furnace_hetero", true, 0.0);
    furnace(rep, "test_furnace_control_absorbing", false, 0.2);
    transmittanceTable(rep);
    rep.totalSeconds = std::chrono::duration<double>(Clock::now() - t0).count();

    writeResults(rep);
    std::cout << "\nWrote " << opts.outDir << "/RESULTS.md (total " << rep.totalSeconds << " s)" << std::endl;
    return 0;
}
