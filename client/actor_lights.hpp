#pragma once
#include "light_volume.hpp"

namespace sa {
// Direct static lamps are separate from the indirect probes and the dominant
// sun. Static scenery already has their contribution in its lightmap.
struct ActorLights {
    using Irradiance = LightVolume::Irradiance;
    struct Source {
        Vec center, color;
        float radius, power;
        Vec forward;
        float inner, outer; // cone cosines, outer == -2 for a point light
        uint32_t shadow;
        bool valid() const {
            return center.len() < 1.e6f && color.len() <= 128 &&
                   std::min({color.x, color.y, color.z}) >= 0 &&
                   radius > 0 && radius < 1.e5f && power > 0 && power <= 64 && shadow <= 1 &&
                   ((outer == -2 && inner == 1 && forward.dot(forward) == 0) ||
                    (outer >= 0 && outer <= inner && inner <= 1 &&
                     std::abs(forward.dot(forward) - 1) < .001f));
        }
    };
    static_assert(sizeof(Source) == 56);
    std::vector<Source> sources;
    explicit ActorLights(const std::string &path) {
        std::ifstream file(path + "actor-lights.bin", std::ios::binary);
        if (file)
            load(file);
    }
    void load(std::istream &in) {
        uint32_t header[2];
        if (!in.read(reinterpret_cast<char *>(header), sizeof header) ||
            header[0] != 0x31304c41 || header[1] > 1024)
            throw std::runtime_error("Invalid actor lights header");
        sources.resize(header[1]);
        for (auto &s : sources)
            if (!in.read(reinterpret_cast<char *>(&s), sizeof s) || !s.valid())
                throw std::runtime_error("Invalid actor light");
        if (in.peek() != EOF)
            throw std::runtime_error("Unexpected trailing actor light data");
    }

    // SA2Pawn.MyLightEnvironment sets MinTimeBetweenFullUpdates to .2 s.
    // Preserve the last result between evaluations, interpolating changes
    // as actors cross a cone or move under cover.
    static constexpr float interval = .2f;
    static constexpr int maxRays = 4;
    struct State {
        Vec origin{};
        float updated = -1;
        Irradiance from{}, target{};
        Irradiance at(float now) const {
            float t = std::clamp((now - updated) / interval, 0.f, 1.f);
            auto result = target;
            for (size_t i = 0; i < result.c.size(); ++i)
                result.c[i] = from.c[i] * (1 - t) + target.c[i] * t;
            return result;
        }
    };
    std::map<std::pair<int, bool>, State> cache;
    float now = 0;
    int remaining[2]{};
    void begin(float clock) {
        if (clock < now || clock - now > 1)
            cache.clear();
        now = clock;
        remaining[0] = 8;
        remaining[1] = maxRays; // The local weapon draws after all remote players.
    }
    template<class Occluded>
    void apply(Irradiance &indirect, int id, bool local, Vec pos, Occluded occluded) {
        if (sources.empty())
            return;
        auto key = std::make_pair(id, local);
        if (cache.size() >= 2 * maxPlayers && !cache.count(key))
            cache.clear();
        auto &state = cache[key];
        Vec delta = pos - state.origin;
        float distance2 = delta.dot(delta);
        bool reset = state.updated < 0 || distance2 > 128 * 128;
        if (reset || (distance2 > 1 && now - state.updated >= interval)) {
            struct Candidate {
                LightVolume::Lobe light;
                float distance, priority;
            };
            std::array<Candidate, maxRays> candidates;
            int count = 0;
            Irradiance next{};
            for (auto &source : sources) {
                Vec ray = source.center - pos;
                float r2 = ray.dot(ray);
                if (r2 >= source.radius * source.radius || r2 < .0001f)
                    continue;
                float distance = std::sqrt(r2);
                Vec axis = ray * (1 / distance);
                float cone = source.outer == -2 ? 1 :
                    std::clamp((-axis.dot(source.forward) - source.outer) /
                               std::max(.0001f, source.inner - source.outer), 0.f, 1.f);
                float attenuation = cone * cone * std::pow(1 - r2 / (source.radius * source.radius), source.power);
                LightVolume::Lobe light{source.color * attenuation, axis};
                float strength = LightVolume::luminance(light.color);
                if (strength < .001f)
                    continue;
                if (!source.shadow) {
                    next.add(light, 1);
                    continue;
                }
                // Keep the strongest potential shadow casters. Never assume
                // untested lamps can shine through a wall.
                int slot = count;
                while (slot && candidates[slot - 1].priority < strength) {
                    if (slot < maxRays)
                        candidates[slot] = candidates[slot - 1];
                    --slot;
                }
                if (slot < maxRays) {
                    candidates[slot] = {light, distance, strength};
                    count = std::min(maxRays, count + 1);
                }
            }
            if (count <= remaining[local]) {
                remaining[local] -= count;
                for (int i = 0; i < count; ++i) {
                    const auto &c = candidates[i];
                    if (!occluded(pos, c.light.direction, c.distance))
                        next.add(c.light, 1);
                }
                state.from = reset ? next : state.at(now);
                state.target = next;
                state.updated = now;
                state.origin = pos;
            } else if (reset) {
                return;
            }
        }
        auto direct = state.at(now);
        for (size_t i = 0; i < indirect.c.size(); ++i)
            indirect.c[i] = indirect.c[i] + direct.c[i];
    }
};
} // namespace sa
