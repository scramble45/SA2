#pragma once
#include "shared.hpp"
#include <optional>

namespace sa {
struct BombSites {
    enum Site { A, B, None };
    std::array<std::vector<Box>, 2> zones;

    explicit BombSites(const std::string &path) {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error("Missing site table " + path);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream row(line);
            int site;
            Box b;
            if (!(row >> site >> b.lo >> b.hi) || !(row >> std::ws).eof() ||
                site < A || site > B || b.lo.x >= b.hi.x || b.lo.y >= b.hi.y || b.lo.z >= b.hi.z)
                throw std::runtime_error("Invalid site brush " + path);
            zones[site].push_back(b);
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
        Vec point;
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
        Vec hits[3];
        for (int h = -12; h <= 12; ++h)
            for (int v = -9; v <= 9; ++v) {
                Vec start = origin + right * h + up * v;
                float distance = reach + 1;
                for (auto b : nearBoxes)
                    distance = b->ray(start, dir, distance);
                Vec hit = start + dir * distance;
                float r = (hit - origin).len();
                if (distance > reach || r > reach || r >= rank[2])
                    continue;
                int i = 2;
                while (i && r < rank[i - 1]) {
                    rank[i] = rank[i - 1];
                    hits[i] = hits[i - 1];
                    --i;
                }
                rank[i] = r;
                hits[i] = hit;
            }
        if (rank[2] > reach)
            return {};
        return Placement{s, (hits[0] + hits[1] + hits[2]) * (1.f / 3)};
    }
};
} // namespace sa
