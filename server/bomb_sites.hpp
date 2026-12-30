#pragma once
#include "shared.hpp"
#include <optional>

namespace sa {
struct BombSites {
    enum Site { A, B, None };
    std::array<std::vector<Box>, 2> zones;

    BombSites() = default;
    bool readBrush(std::istream &row) {
        int site;
        Box b;
        if (!(row >> site >> b.lo >> b.hi) || !(row >> std::ws).eof() ||
            site < A || site > B || !std::isfinite(b.lo.len() + b.hi.len()) ||
            b.lo.x >= b.hi.x || b.lo.y >= b.hi.y || b.lo.z >= b.hi.z || zones[site].size() >= 64)
            return false;
        zones[site].push_back(b);
        return true;
    }
    // One marker per site, centered on its largest brush rather than a narrow extension.
    Vec marker(Site site) const {
        auto area = [](const Box &b) { return (b.hi.x - b.lo.x) * (b.hi.y - b.lo.y); };
        const auto &boxes = zones.at(site);
        if (boxes.empty())
            throw std::logic_error("Missing site");
        const Box &b = *std::max_element(boxes.begin(), boxes.end(),
                                         [&](const Box &a, const Box &b) { return area(a) < area(b); });
        Vec mid = (b.lo + b.hi) * .5f;
        mid.z = std::min(mid.z, b.lo.z + 128);
        return mid;
    }
    explicit BombSites(const std::string &path) {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error("Missing site table " + path);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream row(line);
            if (!readBrush(row))
                throw std::runtime_error("Invalid site brush " + path);
        }
    }

    Site locate(const Pawn &p) const {
        // Engine.Volume.Encompasses uses actor center, not cylinder overlap.
        Vec c = p.pos + Vec{0, 0, p.height() * .5f};
        for (Site s : {A, B})
            for (auto &b : zones[s])
                if (c.x >= b.lo.x && c.x <= b.hi.x && c.y >= b.lo.y && c.y <= b.hi.y &&
                    c.z >= b.lo.z && c.z <= b.hi.z)
                    return s;
        return None;
    }

    struct Placement {
        Site site;
        Vec point, normal, axis, side;
    };
    // SA2WeapC4.ProjectileFireCheck. Static geometry only, on placement attempt.
    std::optional<Placement> placement(const World &world, const Pawn &p) const {
        Site s = locate(p);
        if (s == None)
            return {};
        constexpr float reach = 100; // SA2Game.u #36203
        Vec origin = p.eye(), dir = look(p.yaw, p.pitch);
        Vec right = look(p.yaw + pi * .5f), up = look(p.yaw, p.pitch + pi * .5f);
        // Cull geometry outside the swept grid once for all 475 traces.
        std::vector<const Box *> nearBoxes;
        for (const auto &b : world.boxes) {
            Box expanded{b.lo - Vec{15, 15, 15}, b.hi + Vec{15, 15, 15}};
            if (expanded.ray(origin, dir, reach + 1) <= reach)
                nearBoxes.push_back(&b);
        }
        float rank[3] = {reach + 1, reach + 1, reach + 1};
        Vec hits[3], normals[3];
        for (int h = -12; h <= 12; ++h)
            for (int v = -9; v <= 9; ++v) {
                Vec start = origin + right * h + up * v;
                float distance = reach + 1;
                const Box *surface = nullptr;
                for (auto b : nearBoxes) {
                    float t = b->ray(start, dir, distance);
                    if (t < distance) {
                        surface = b;
                        distance = t;
                    }
                }
                if (!surface)
                    continue;
                Vec hit = start + dir * distance;
                float r = (hit - origin).len();
                if (distance > reach || r > reach || r >= rank[2])
                    continue;
                int i = 2;
                while (i && r < rank[i - 1]) {
                    rank[i] = rank[i - 1];
                    hits[i] = hits[i - 1];
                    normals[i] = normals[i - 1];
                    --i;
                }
                rank[i] = r;
                hits[i] = hit;
                float nearest = 1e9f;
                auto face = [&](float d, Vec normal) {
                    if (std::abs(d) < nearest) {
                        nearest = std::abs(d);
                        normals[i] = normal;
                    }
                };
                face(hit.x - surface->lo.x, {-1, 0, 0});
                face(hit.x - surface->hi.x, {1, 0, 0});
                face(hit.y - surface->lo.y, {0, -1, 0});
                face(hit.y - surface->hi.y, {0, 1, 0});
                face(hit.z - surface->lo.z, {0, 0, -1});
                face(hit.z - surface->hi.z, {0, 0, 1});
            }
        if (rank[2] > reach)
            return {};
        Vec mean = (normals[0] + normals[1] + normals[2]) * (1.f / 3);
        Vec normal = mean.unit();
        float yaw = std::abs(mean.z) > .9f ? std::atan2(up.y, up.x) : std::atan2(-mean.y, -mean.x);
        Vec axis = look(yaw, std::asin(std::clamp(-normal.z, -1.f, 1.f)) + pi * .5f);
        return Placement{s, (hits[0] + hits[1] + hits[2]) * (1.f / 3), normal, axis,
                         look(yaw + pi * .5f)};
    }
};
} // namespace sa
