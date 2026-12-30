#pragma once
#include "blood.hpp"
#include <optional>

namespace sa {
// SA2Proj_GrenadeBase.CreateSideDecals. Receiver indices refer to the
// current level's opaque triangles and never survive a level change.
struct BlastDecals {
    std::optional<Sprite> scorch;
    std::deque<Blood::Mark> marks;

    BlastDecals() {
        if (std::ifstream("assets/weapon-fx/g400-scorch.rgba")) {
            scorch.emplace("weapon-fx/g400-scorch");
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        }
    }

    void project(const Receiver &level, const Blood::Projection &map, float depth, float now) {
        Blood::Mark mark{0, now, {}};
        const auto &v = level.positions;
        for (const auto &g : level.groups) {
            auto a = g.box.lo - map.center, b = g.box.hi - map.center;
            if (std::max({a.x, a.y, a.z, -b.x, -b.y, -b.z}) > 214)
                continue;
            for (size_t i = g.start; i < g.end; i += 3) {
                if (!map.covers(v[i], v[i + 1], v[i + 2], depth))
                    continue;
                Vec face = cross(v[i + 1] - v[i], v[i + 2] - v[i]).unit();
                if (std::abs(face.dot(map.normal)) < .95f)
                    continue;
                for (size_t j = i; j < i + 3; ++j)
                    mark.add(v[j], j, map);
            }
        }
        if (!mark.points.empty())
            marks.push_back(std::move(mark));
        while (marks.size() > 160)
            marks.pop_front();
    }

    Vec explode(const Receiver &level, Vec origin, const std::string &surface, float now) {
        if (surface == "Water" || surface == "StagWater" || surface == "StagnantWater")
            return {0, 0, 1};
        // G4E has no impact normal. Find the nearest visible face within
        // the primary decal depth, including the underside of a ceiling.
        Vec center, n;
        float range = 10;
        for (Vec axis : std::array<Vec, 6>{
                 {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}}}) {
            Vec hit, normal;
            if (level.trace(origin, axis, range, hit, normal)) {
                center = hit;
                n = normal;
                range = (center - origin).len();
            }
        }
        if (range == 10)
            return {0, 0, 1};
        if (!scorch)
            return n;
        Blood::Projection floor(center, n, 300, 0);
        project(level, floor, 10, now);
        Vec start = center + n * 10, u = floor.u * 300, v = floor.v * 300;
        std::vector<Vec> sides;
        for (Vec axis : {u, u * -1, v * -1, v}) {
            Vec hit, normal;
            if (!level.trace(start, axis, 150, hit, normal) || std::abs(normal.dot(n)) > .95f)
                continue;
            Vec closer, facing;
            if (level.trace(start, normal * -1, 150, closer, facing)) {
                hit = closer;
                normal = facing;
            }
            Vec d = hit - start;
            hit = hit - n * (10 + d.dot(d) / 150);
            if (std::any_of(sides.begin(), sides.end(),
                            [&](Vec s) { return (s - hit).dot(s - hit) < 2; }))
                continue;
            sides.push_back(hit);
            Vec tangent = (d - n * d.dot(n)).unit();
            float angle = std::acos(std::clamp(tangent.dot(v), -1.f, 1.f)) -
                          std::acos(std::clamp(n.z, -1.f, 1.f));
            project(level, {hit, normal, 300, tangent.dot(u) > 0 ? -angle : angle}, 15, now);
        }
        return n;
    }

    static float fade(float age) {
        // MITV_Grenade_Decal_01 starts Fade at 3 seconds. Its normalized
        // seven-second linear curve has keys (0.3, 1) and (1, 0).
        return std::clamp((10.f - age) / 4.9f, 0.f, 1.f);
    }
    void draw(const Receiver &level, float now) {
        while (!marks.empty() && (now < marks.front().born || now - marks.front().born >= 10))
            marks.pop_front();
        if (marks.empty() || !scorch)
            return;
        Blood::begin();
        glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
        glBindTexture(GL_TEXTURE_2D, scorch->tex);
        glBegin(GL_TRIANGLES);
        for (const auto &mark : marks) {
            float amount = fade(now - mark.born);
            glColor4f(amount, amount, amount, 1);
            for (const auto &ink : mark.points) {
                Vec p = level.positions[ink.index];
                glTexCoord2f(.5f + ink.u, .5f + ink.v);
                glVertex3f(p.x, p.y, p.z);
            }
        }
        glEnd();
        glPopAttrib();
    }
};
} // namespace sa
