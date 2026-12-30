#pragma once
#include "shared.hpp"
#include <cstdint>
#include <map>

namespace sa {
// Keep the two baked directions separate from the shadowed dominant sun.
struct LightVolume {
    struct Lobe {
        Vec color, direction;
    };
    // Three bands of clamped cosine, expanded as a quadratic on unit normals.
    // Project before interpolation so opposite probe directions do not cancel.
    struct Irradiance {
        std::array<Vec, 9> c{};
        void add(const Lobe &l, float weight) {
            auto [x, y, z] = l.direction;
            Vec flux = l.color * weight;
            Vec q = flux * .46875f;
            c[0] = c[0] + flux * .09375f + q * (z * z);
            c[1] = c[1] + flux * (.5f * x);
            c[2] = c[2] + flux * (.5f * y);
            c[3] = c[3] + flux * (.5f * z);
            c[4] = c[4] + q * (x * x - z * z);
            c[5] = c[5] + q * (y * y - z * z);
            c[6] = c[6] + q * (2 * x * y);
            c[7] = c[7] + q * (2 * y * z);
            c[8] = c[8] + q * (2 * z * x);
        }
    };
    struct Lighting {
        Irradiance indirect;
        Vec sunlight;
        Vec ambient;
        std::array<Lobe, 3> lights;
        float visibility = 1;
        bool sampled = false;
    };
    struct Sample {
        Vec p, ambient;
        Lobe bounce, sky;
        float inverseRadius2, visibility;
    };
    struct Band {
        std::vector<Sample> points;
        float reach = 0;
    };
    std::array<Band, 2> bands;
    Vec sunColor;
    struct CharacterFactors {
        float lit, litContrast, shadow, shadowContrast;
    };
    // Persistent WorldInfo overrides, checked against each SA2 map by test_light_volume.py.
    static CharacterFactors factors(const std::string &path) {
        static const std::map<std::string, CharacterFactors> levels = {
            {"3Supply", {0.5f, 1.0f, 1.0f, 1.0f}},
            {"ASupply", {0.2f, 1.0f, 0.8f, 1.0f}},
            {"CastleTown", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"CrossCounter", {1.0f, 1.0f, 1.5f, 1.5f}},
            {"Duo", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"First_5min", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"Lobby", {1.7f, 1.0f, 1.0f, 1.0f}},
            {"MGarden", {0.2f, 1.0f, 0.2f, 1.0f}},
            {"Mansion", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"NigerDelta", {0.7f, 1.0f, 1.4f, 1.3f}},
            {"RadarSite", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"Salvatore", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"StormVill", {1.0f, 1.0f, 2.0f, 1.0f}},
            {"WareHouse", {1.7f, 1.0f, 3.0f, 1.0f}},
            {"Waterfall", {0.5f, 1.0f, 2.0f, 1.0f}},
            {"WaveDefence", {0.5f, 1.0f, 2.0f, 1.0f}},
        };
        if (path == "assets/")
            return levels.at("WareHouse");
        for (auto &[code, factors] : levels)
            if (path == "assets/maps/" + code + "/")
                return factors;
        return {1, 1, 1, 1};
    }
    CharacterFactors character;

    static Vec radiance(const unsigned char *p) {
        float scale = p[3] == 0 ? 0 : std::ldexp(1.f, int(p[3]) - 128) / 255.f;
        return {scale * p[2], scale * p[1], scale * p[0]};
    }
    static Vec direction(const unsigned char *p) {
        return look((p[1] * (2.f / 255) - 1) * pi, (.5f - p[0] / 255.f) * pi);
    }
    static float luminance(Vec c) { return c.dot({.2126f, .7152f, .0722f}); }

    explicit LightVolume(const std::string &path) : character(factors(path)) {
        std::ifstream f(path + "light-volume.bin", std::ios::binary);
        if (!f)
            return; // Original asset packs only had the static mesh atlas.
        uint32_t header[2];
        auto read = [&](void *data, size_t bytes) {
            if (!f.read(static_cast<char *>(data), bytes))
                throw std::runtime_error("Truncated character lighting");
        };
        read(header, sizeof header);
        read(&sunColor, sizeof sunColor);
        if (header[0] != 0x3130564c || !header[1] || header[1] > 200000 ||
            !(sunColor.len() <= 100) || std::min({sunColor.x, sunColor.y, sunColor.z}) < 0)
            throw std::runtime_error("Invalid light volume");
        for (uint32_t i = 0; i < header[1]; ++i) {
            Vec p;
            float r;
            unsigned char bytes[17];
            read(&p, sizeof p);
            read(&r, sizeof r);
            read(bytes, sizeof bytes);
            if (!(p.len() < 1.e6f && r > 1 && r < 100000) || bytes[16] > 1 ||
                std::max({bytes[7], bytes[11], bytes[15]}) >= 160)
                throw std::runtime_error("Invalid character light sample");
            Vec bounce = radiance(bytes + 4), sky = radiance(bytes + 8);
            auto &band = bands[r > 512];
            band.reach = std::max(r, band.reach);
            band.points.push_back({p, radiance(bytes + 12), {bounce, direction(bytes)},
                                   {sky, direction(bytes + 2)}, 1 / (r * r),
                                   1.f - bytes[16]});
        }
        if (f.peek() != EOF)
            throw std::runtime_error("Unexpected light volume data");
        for (auto &b : bands)
            std::sort(b.points.begin(), b.points.end(),
                      [](const Sample &a, const Sample &b) { return a.p.x < b.p.x; });
    }

    Lighting at(Vec pos, Vec sun, bool pawn = true) const {
        Lighting result{};
        Vec ambient{};
        float weight = 0, visible = 0;
        // Separate the coarse volume grid from the fine samples above walkable
        // surfaces so a large grid radius doesn't turn every query into a full scan.
        for (const auto &band : bands) {
            auto begin = std::lower_bound(band.points.begin(), band.points.end(), pos.x - band.reach,
                                          [](const Sample &s, float x) { return s.p.x < x; });
            for (auto it = begin; it != band.points.end() && it->p.x <= pos.x + band.reach; ++it) {
                Vec d = it->p - pos;
                float w = (1 - d.dot(d) * it->inverseRadius2) * it->inverseRadius2;
                if (w <= 0)
                    continue;
                weight += w;
                visible += w * it->visibility;
                // UE3 FVolumeLightingSample::ToSHVector applies the shadow flag
                // before interpolation. Contrast redistributes ambient vs directional energy.
                float brightness = !pawn ? 1.f : it->visibility ? character.lit : character.shadow;
                float contrast = !pawn ? 1.f : it->visibility ? character.litContrast : character.shadowContrast;
                float directional = w * brightness * contrast;
                // The constant SH basis times the diffuse transfer integral is 1/4.
                ambient = ambient + it->ambient * (.25f * w * brightness / contrast);
                result.indirect.add(it->bounce, directional);
                result.indirect.add(it->sky, directional);
                auto accumulate = [directional](Lobe &dst, const Lobe &src) {
                    dst.color = dst.color + src.color * directional;
                    dst.direction = dst.direction + src.direction * (directional * luminance(src.color));
                };
                accumulate(result.lights[1], it->bounce);
                accumulate(result.lights[2], it->sky);
            }
        }
        if (weight == 0)
            return {};
        result.sampled = true;
        result.visibility = std::clamp(visible / weight, 0.f, 1.f);
        result.lights[0] = {sunColor * result.visibility, sun};
        for (int i : {1, 2}) {
            auto &l = result.lights[i];
            l.color = l.color * (1 / weight);
            float length = l.direction.len();
            l.direction = length > 0 ? l.direction * (1 / length) : sun;
        }
        ambient = ambient * (1 / weight);
        result.sunlight = result.lights[0].color;
        for (auto &coeff : result.indirect.c)
            coeff = coeff * (1 / weight);
        result.indirect.c[0] = result.indirect.c[0] + ambient;
        Vec indirect = result.lights[1].color + result.lights[2].color;
        // The compatibility renderer multiplies diffuse textures in display space.
        // A cosine lobe contributes a quarter of peak illumination on a sphere.
        auto display = [](Vec c) {
            auto channel = [](float x) { return std::pow(std::max(x, 0.f), 1 / 2.2f); };
            return Vec{channel(c.x), channel(c.y), channel(c.z)};
        };
        result.ambient = display(ambient + indirect * .25f);
        Vec total = indirect + result.lights[0].color;
        Vec range = display(ambient + total) - result.ambient;
        // Divide the available display range per channel. Applying gamma to
        // each source separately would overexpose overlapping lights.
        for (auto &l : result.lights) {
            l.color = {range.x * l.color.x / std::max(total.x, 1.e-12f),
                       range.y * l.color.y / std::max(total.y, 1.e-12f),
                       range.z * l.color.z / std::max(total.z, 1.e-12f)};
        }
        return result;
    }
};
} // namespace sa
