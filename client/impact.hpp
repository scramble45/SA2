#pragma once
#include <cstring>
#include "blood.hpp"

namespace sa {
// WH02 offsets identify sections even when batches share a diffuse texture.
struct ImpactSurfaces {
    struct Mask {
        unsigned w, h;
        std::vector<unsigned char> pixels;
    };
    struct Section {
        unsigned count;
        int material;
        std::vector<float> uv;
    };
    std::vector<Mask> masks;
    std::map<unsigned, Section> sections;
    Receiver structural;

    void load(const std::string &path, std::istream &mesh) {
        std::ifstream file(path + "impacts.bin", std::ios::binary);
        if (!file)
            return;
        auto pos = mesh.tellg();
        mesh.seekg(0, std::ios::end);
        auto bytes = mesh.tellg();
        mesh.seekg(pos);
        uint32_t header[4];
        readBytes(file, header, sizeof header);
        if (std::memcmp(header, "IM01", 4) || bytes != std::streampos(header[1]) ||
            header[2] > 2048 || header[3] > 100000)
            throw std::runtime_error("Impact data does not match map");
        size_t budget = 128 * 1024 * 1024;
        for (unsigned i = 0; i < header[2]; ++i) {
            uint32_t size[2];
            readBytes(file, size, sizeof size);
            size_t n = size_t(size[0]) * size[1];
            if (!n || n > budget)
                throw std::runtime_error("Invalid impact mask");
            budget -= n;
            masks.push_back({size[0], size[1], std::vector<unsigned char>(n)});
            readBytes(file, masks.back().pixels.data(), n);
        }
        uint64_t end = 0;
        for (unsigned i = 0; i < header[3]; ++i) {
            uint32_t start, count;
            int32_t material;
            readBytes(file, &start, 4);
            readBytes(file, &count, 4);
            readBytes(file, &material, 4);
            if (start < end || !count || count % 3 || material < -int(masks.size()) ||
                material > 14 || start + 40ull * count > header[1])
                throw std::runtime_error("Invalid impact section");
            end = start + 40ull * count;
            auto &section = sections[start];
            section = {count, material, {}};
            if (material < 0) {
                if (count * 8ull > budget)
                    throw std::runtime_error("Oversized impact UV data");
                budget -= count * 8;
                section.uv.resize(count * 2);
                readBytes(file, section.uv.data(), count * 8);
            }
        }
    }
    const char *sample(const Receiver::Contact &hit) const {
        auto it = sections.upper_bound(hit.offset);
        if (it == sections.begin())
            return nullptr;
        --it;
        const auto &s = it->second;
        unsigned vertex = (hit.offset - it->first) / 40;
        if (vertex + 3 > s.count)
            return nullptr;
        int id = s.material;
        if (id < 0) {
            const Mask &mask = masks[-id - 1];
            auto pixel = [&](int axis, unsigned size) {
                auto a = &s.uv[2 * vertex + axis];
                float uv = a[0] + (a[2] - a[0]) * hit.u + (a[4] - a[0]) * hit.v;
                if (!std::isfinite(uv))
                    return 0u;
                return std::min(size - 1, unsigned((uv - std::floor(uv)) * size));
            };
            id = mask.pixels[pixel(1, mask.h) * mask.w + pixel(0, mask.w)];
        }
        static constexpr const char *names[] = {nullptr, "Clay", "Fabric", "Glass", "Metal",
            "Plastic", "Rubber", "Snow", "StagnantWater", "Stone", "Wood", "Water", "StagnantWater",
            "Ice", "Through"};
        return id > 0 && id <= 14 ? names[id] : nullptr;
    }
    struct Face {
        const Receiver *receiver = nullptr;
        const char *material = nullptr;
        Vec point, normal;
    };
    const char *lookup(const Receiver &opaque, Vec point, Vec direction, Face *face = nullptr) const {
        if (face)
            *face = {};
        if (sections.empty())
            return nullptr;
        // Collision boxes can sit just inside or outside the visible wall.
        // Probe both ways and prefer the face nearest the server contact.
        float best = 32;
        const char *result = nullptr;
        for (auto receiver : {&opaque, &structural}) {
            for (float sign : {1.f, -1.f}) {
                Receiver::Contact hit;
                Vec p, normal, ray = direction * sign;
                if (receiver->trace(point - ray * .1f, ray, best + .1f, p, normal, &hit)) {
                    best = (p - point).len();
                    result = sample(hit);
                    if (face)
                        *face = {receiver, result, p, normal * sign};
                    if (best < .001f)
                        return result;
                }
            }
        }
        return result;
    }
};
} // namespace sa
