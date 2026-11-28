#ifndef VPT_PNGWRITER_H
#define VPT_PNGWRITER_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "../core/film.h"

// Minimal PNG writer (uncompressed "stored" deflate blocks, no dependencies).
// Applies exposure and the sRGB transfer curve, so the PNG is a viewable preview;
// the EXR keeps the linear HDR values.
namespace vpt {

namespace png_detail {

inline uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0xFFFFFFFFu)
{
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

inline void put32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));  v.push_back(uint8_t(x));
}

inline void writeChunk(std::ofstream& f, const char* type, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> buf;
    put32(buf, uint32_t(data.size()));
    buf.insert(buf.end(), type, type + 4);
    buf.insert(buf.end(), data.begin(), data.end());
    const uint32_t crc = crc32(buf.data() + 4, buf.size() - 4) ^ 0xFFFFFFFFu;
    put32(buf, crc);
    f.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(buf.size()));
}

// ACES filmic curve (Narkowicz fit): soft highlights instead of a hard clip
inline double acesFilm(double x)
{
    x = std::max(x, 0.0);
    return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
}

inline uint8_t toSRGB8(double v)
{
    v = std::clamp(acesFilm(v), 0.0, 1.0);
    const double s = v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
    return uint8_t(std::lround(std::clamp(s, 0.0, 1.0) * 255.0));
}

} // namespace png_detail

inline bool savePNG(const Film& film, const std::string& path, double exposure = 1.0)
{
    using namespace png_detail;
    const uint32_t w = uint32_t(film.getWidth());
    const uint32_t h = uint32_t(film.getHeight());

    // Raw scanlines: filter byte 0 + RGB
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (1 + 3 * size_t(w)));
    for (uint32_t y = 0; y < h; ++y) {
        raw.push_back(0);
        for (uint32_t x = 0; x < w; ++x) {
            const Vector3D c = film.getPixelValue(x, y) * exposure;
            raw.push_back(toSRGB8(c.x));
            raw.push_back(toSRGB8(c.y));
            raw.push_back(toSRGB8(c.z));
        }
    }

    // zlib stream with stored blocks
    std::vector<uint8_t> z = { 0x78, 0x01 };
    size_t pos = 0;
    do {
        const size_t len = std::min<size_t>(65535, raw.size() - pos);
        const bool last = pos + len == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(len)); z.push_back(uint8_t(len >> 8));
        z.push_back(uint8_t(~len)); z.push_back(uint8_t((~len) >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + len);
        pos += len;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521u; b = (b + a) % 65521u; }
    put32(z, (b << 16) | a);

    std::ofstream f(path, std::ios::binary);
    if (!f)
        return false;
    const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    f.write(reinterpret_cast<const char*>(sig), 8);

    std::vector<uint8_t> ihdr;
    put32(ihdr, w); put32(ihdr, h);
    ihdr.insert(ihdr.end(), { 8, 2, 0, 0, 0 });   // 8-bit, RGB
    writeChunk(f, "IHDR", ihdr);
    writeChunk(f, "IDAT", z);
    writeChunk(f, "IEND", {});
    return bool(f);
}

} // namespace vpt

#endif // VPT_PNGWRITER_H
