#ifndef VPT_NOISE_H
#define VPT_NOISE_H

#include <cmath>

#include "../core/vector3d.h"

// Class noise (C++ port of the GLSL snoise used in VolumeRendering):
// 	<www.shadertoy.com/view/XsX3zB>
//	by Nikita Miropolskiy
// Computations are done in double; GLSL helpers (fract, step, floor) are written out.
namespace vpt {

namespace noise_detail {

struct V3
{
    double x, y, z;
    V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator*(const V3& o) const { return { x * o.x, y * o.y, z * o.z }; }
    V3 operator+(double s) const { return { x + s, y + s, z + s }; }
    V3 operator-(double s) const { return { x - s, y - s, z - s }; }
};
inline V3 operator-(double s, const V3& v) { return { s - v.x, s - v.y, s - v.z }; }
inline double dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double fract(double v) { return v - std::floor(v); }
inline double step(double edge, double v) { return v < edge ? 0.0 : 1.0; }
inline V3 yzx(const V3& v) { return { v.y, v.z, v.x }; }
inline V3 zxy(const V3& v) { return { v.z, v.x, v.y }; }

/* discontinuous pseudorandom uniformly distributed in [-0.5, +0.5]^3 */
inline V3 random3(const V3& c)
{
    double j = 4096.0 * std::sin(dot(c, V3{ 17.0, 59.4, 15.0 }));
    V3 r;
    r.z = fract(512.0 * j);
    j *= 0.125;
    r.x = fract(512.0 * j);
    j *= 0.125;
    r.y = fract(512.0 * j);
    return r - 0.5;
}

} // namespace noise_detail

constexpr double F3 = 0.3333333;
constexpr double G3 = 0.1666667;

// 3D simplex noise, roughly in [-1, 1]
inline double snoise(const Vector3D& pIn)
{
    using namespace noise_detail;
    const V3 p{ pIn.x, pIn.y, pIn.z };

    const double sp = dot(p, V3{ F3, F3, F3 });
    const V3 s{ std::floor(p.x + sp), std::floor(p.y + sp), std::floor(p.z + sp) };
    const V3 x = p - s + dot(s, V3{ G3, G3, G3 });

    const V3 xd = x - yzx(x);
    const V3 e{ step(0.0, xd.x), step(0.0, xd.y), step(0.0, xd.z) };
    const V3 i1 = e * (1.0 - zxy(e));
    const V3 i2 = 1.0 - zxy(e) * (1.0 - e);

    const V3 x1 = x - i1 + G3;
    const V3 x2 = x - i2 + 2.0 * G3;
    const V3 x3 = x - 1.0 + 3.0 * G3;

    double w[4] = { dot(x, x), dot(x1, x1), dot(x2, x2), dot(x3, x3) };
    for (double& wi : w)
        wi = std::fmax(0.6 - wi, 0.0);

    double d[4] = {
        dot(random3(s), x),
        dot(random3(s + i1), x1),
        dot(random3(s + i2), x2),
        dot(random3(s + 1.0), x3),
    };

    double sum = 0.0;
    for (int k = 0; k < 4; ++k) {
        double wk = w[k] * w[k];
        wk *= wk;
        sum += d[k] * wk * 52.0;
    }
    return sum;
}

// Fractal snoise as in the Lab 3/4 shaders (volume_absorption_scattering.fs):
// 'octaves' layers, each with half the amplitude and twice the frequency, normalized by
// the total amplitude. With octaves = 4 it is exactly the 0.533/0.267/0.133/0.067 version.
inline double snoiseFractal(const Vector3D& m, int octaves = 4)
{
    double sum = 0.0;
    double amplitude = 1.0;
    double total = 0.0;
    double frequency = 1.0;
    for (int i = 0; i < octaves; i++) {
        sum += amplitude * snoise(m * frequency);
        total += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    return sum / total;
}

// Density in [0,1] at a sample position, as in the lab:
//   sampleDensity(p) = clamp(snoiseFractal(p * u_noise_scale, u_noise_detail), 0, 1)
// (negative noise -> density 0: empty gaps between the wisps)
inline double sampleDensity(const Vector3D& p, double noiseScale, int noiseDetail)
{
    const double v = snoiseFractal(p * noiseScale, noiseDetail);
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

// Helper for surface textures (procedural ground): snoiseFractal remapped to [0, 1]
inline double snoiseFractal01(const Vector3D& m)
{
    const double v = 0.5 + 0.5 * snoiseFractal(m);
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

} // namespace vpt

#endif // VPT_NOISE_H
