#ifndef VPT_RNG_H
#define VPT_RNG_H

#include <cstdint>

// Random number generator for the volumetric path tracer.
// XorShift32 with one state per thread (thread_local), so it is safe with OpenMP.
// It is independent of HemisphericalSampler::myRandomDouble (whose static state is
// duplicated in every translation unit and is not thread-safe).
namespace vpt {

inline uint32_t& rngState()
{
    thread_local uint32_t state = 0x9E3779B9u;
    return state;
}

inline void seedRng(uint32_t seed)
{
    // Scramble the seed (Wang hash) so that consecutive seeds give unrelated streams.
    seed = (seed ^ 61u) ^ (seed >> 16);
    seed *= 9u;
    seed = seed ^ (seed >> 4);
    seed *= 0x27d4eb2du;
    seed = seed ^ (seed >> 15);
    rngState() = seed ? seed : 1u;
}

inline uint32_t randU32()
{
    uint32_t& x = rngState();
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

// Uniform double in [0, 1)
inline double rand01()
{
    return static_cast<double>(randU32()) * (1.0 / 4294967296.0);
}

} // namespace vpt

#endif // VPT_RNG_H
