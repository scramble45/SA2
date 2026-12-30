#pragma once
#include "shared.hpp"
#include <cstdint>

namespace sa {
// Decoded in linear space. Reduce the two baked directional lobes and the dominant
// light to the directional light plus ambient supported by the mesh shaders.
struct LightVolume {
    struct Lighting {
        Vec ambient, diffuse, direction;
        float visibility = 1;
        bool sampled = false;
    };
    struct Sample {
        Vec p, ambient, incident, direction;
        float inverseRadius2, visibility;
    };
    struct Band {
        std::vector<Sample> points;
        float reach = 0;
    };
    std::array<Band, 2> bands;
    Vec sunColor;

    static Vec radiance(const unsigned char *p) {
        float scale = p[3] == 0 ? 0 : std::ldexp(1.f, int(p[3]) - 128) / 255.f;
        return {scale * p[2], scale * p[1], scale * p[0]};
    }
    static Vec direction(const unsigned char *p) {
        return look((p[1] * (2.f / 255) - 1) * pi, (.5f - p[0] / 255.f) * pi);
    }
    static float luminance(Vec c) { return c.dot({.2126f, .7152f, .0722f}); }

    explicit LightVolume(const std::string &path) {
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
            Vec incoming = direction(bytes) * luminance(bounce) + direction(bytes + 2) * luminance(sky);
            auto &band = bands[r > 512];
            band.reach = std::max(r, band.reach);
            band.points.push_back({p, radiance(bytes + 12), bounce + sky, incoming, 1 / (r * r),
                                   1.f - bytes[16]});
        }
        if (f.peek() != EOF)
            throw std::runtime_error("Unexpected light volume data");
        for (auto &b : bands)
            std::sort(b.points.begin(), b.points.end(),
                      [](const Sample &a, const Sample &b) { return a.p.x < b.p.x; });
    }

    Lighting at(Vec pos, Vec sun) const {
        Vec ambient{}, incident{}, incoming{};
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
                ambient = ambient + it->ambient * w;
                incident = incident + it->incident * w;
                incoming = incoming + it->direction * w;
            }
        }
        if (weight == 0)
            return {};
        float visibility = std::clamp(visible / weight, 0.f, 1.f);
        Vec direct = sunColor * visibility;
        incoming = incoming * (1 / weight) + sun * luminance(direct);
        Vec key = incoming.len() > .0001f ? incoming.unit() : sun;
        // The compatibility renderer multiplies diffuse textures in display space.
        // A cosine lobe contributes a quarter of peak illumination on a sphere.
        auto display = [](Vec c) {
            auto channel = [](float x) { return std::pow(std::max(x, 0.f), 1 / 2.2f); };
            return Vec{channel(c.x), channel(c.y), channel(c.z)};
        };
        Vec fill = display((ambient + incident * .25f) * (1 / weight));
        Vec peak = display((ambient + incident) * (1 / weight) + direct);
        return {fill, peak - fill, key, visibility, true};
    }
};
} // namespace sa
