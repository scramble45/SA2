#pragma once
#include "shared.hpp"
#include <cstdint>
namespace sa {
// Geometry is in the source mesh frame, physics runs in level units at 120 Hz.
struct Rig {
    struct Skin {
        Vec rest;
        uint8_t joint[4];
        float weight[4];
    };
    static_assert(sizeof(Skin) == 32);
    static constexpr int parent[] = {-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 0, 10, 11, 12, 0, 14, 15, 16};
    using Pose = std::array<Vec, 18>;
    Pose centers{};
    std::array<Pose, 9> fall{};
    const Pose &pose(int frame) const { return frame ? fall.at(frame - 1) : centers; }
    std::vector<Skin> vertices;
    void load(const std::string &prefix, size_t count) {
        if (!vertices.empty())
            return;
        std::ifstream f("assets/" + prefix + "soldier.rig", std::ios::binary);
        uint32_t head[3];
        if (!f.read((char *)head, sizeof head) || head[0] != 0x31474952 || head[1] != 18 ||
            head[2] != count)
            throw std::runtime_error("Missing or invalid soldier rig " + prefix);
        vertices.resize(count);
        if (!f.read((char *)centers.data(), sizeof centers) ||
            !f.read((char *)vertices.data(), sizeof(Skin) * count) ||
            !f.read((char *)fall.data(), sizeof fall))
            throw std::runtime_error("Truncated ragdoll");
        for (auto &v : vertices)
            for (auto id : v.joint)
                if (id >= 18)
                    throw std::runtime_error("Invalid skin");
    }
};
inline Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
struct Segment {
    Vec axis, offset;
    float w = 1;
    Vec rotate(Vec p) const { return p + cross(axis, cross(axis, p) + p * w) * 2; }
    void align(Vec a, Vec b, Vec c, Vec d) {
        Vec from = (b - a).unit(), to = (d - c).unit();
        axis = cross(from, to);
        w = 1 + from.dot(to);
        if (w < 1e-5f) {
            axis = cross(from, std::abs(from.x) > .9f ? Vec{0, 1, 0} : Vec{1, 0, 0}).unit();
            w = 0;
        } else {
            float inv = 1 / std::sqrt(w * w + axis.dot(axis));
            axis = axis * inv;
            w *= inv;
        }
        offset = c - rotate(a) * .7f;
    }
};
struct Impact {
    Vec dir;
    bool head = false;
    Vec point{};
    bool located = false;
    Vec impulse(bool supported) const {
        // Default__SA2Weapon and the three AT_Original weapon archetypes.
        return dir * (25.f * (supported ? 1.f : 300.f));
    }
};
struct Corpse {
    static constexpr float step = 1.f / 120;
    std::array<Vec, 18> pos{}, prev{};
    std::array<Segment, 18> bones{};
    std::array<float, 18> radii{};
    struct Joint {
        int a, b;
        float lo, hi;
    };
    std::vector<Joint> links;
    std::vector<const Box *> near;
    int ticks = 0, frame = 0;
    bool frozen = false;
    double remainder = 0;
    float yaw = 0;
    Vec center{1e6f, 0, 0};
    static Vec turn(Vec v, float angle) {
        float s = std::sin(angle), c = std::cos(angle);
        return {c * v.x - s * v.y, s * v.x + c * v.y, v.z};
    }
    void init(const Rig &rig, const World &world, const Pawn &p, Vec impulse, bool head,
              int startFrame = 0, const Vec *point = nullptr) {
        *this = {};
        frame = startFrame;
        auto &rest = rig.pose(frame);
        yaw = p.yaw;
        bool female = p.character >= 6;
        float upper = female ? 4.34 : 5.34, fore = female ? 3.13 : 4.46, thigh = female ? 7.46 : 7.85,
              calf = female ? 5.66 : 6.81;
        radii = {12,    14,   9,     female ? 8.66f : 11.14f,
                 upper, fore, 4,     upper,
                 fore,  4,    thigh, calf,
                 4,     3,    thigh, calf,
                 4,     3};
        Vec inherited = p.vel.len() > 500 ? p.vel.unit() * 500 : p.vel;
        int target = head ? 3 : 1;
        float closest = 1e9f;
        for (int i = 0; i < 18; i++) {
            radii[i] *= .7f;
            auto v = rest[i] - Vec{rig.centers[0].x, rig.centers[0].y, 0};
            if (!frame && p.duck)
                v.z *= .8f;
            pos[i] = p.pos + turn(v, yaw) * .7f;
            // Root motion can carry a limb through a thin wall before the first physics tick.
            Vec anchor = p.pos + Vec{0, 0, 48};
            Vec travel = pos[i] - anchor;
            float dist = travel.len();
            for (const auto &b : world.boxes) {
                Vec radius{radii[i], radii[i], radii[i]};
                Box swept{b.lo - radius, b.hi + radius};
                float limit = swept.ray(anchor, travel.unit(), dist);
                if (limit > 0 && limit < dist)
                    dist = std::max(0.f, limit - .01f);
            }
            pos[i] = anchor + travel.unit() * dist;
            if (point && !head) {
                float distance = (pos[i] - *point).len() - radii[i];
                if (distance < closest) {
                    closest = distance;
                    target = i;
                }
            }
            Vec velocity = frame ? turn(rest[i] - rig.pose(frame - 1)[i], yaw) * 4.2f : inherited;
            prev[i] = pos[i] - velocity * step;
        }
        // AddImpulse with velocity change applies at the hit location. The
        // constraint solve transmits its motion to adjacent links.
        if (!frame)
            prev[target] = prev[target] - impulse * step;
        auto link = [&](int a, int b, float low = 1, float high = 1) {
            float len = (rest[a] - rest[b]).len() * .7f;
            links.push_back({a, b, len * low, len * high});
        };
        for (int i = 1; i < 18; i++)
            link(Rig::parent[i], i);
        // Brace the shoulder and pelvic girdles and limit the joint arcs.
        link(4, 7);
        link(10, 14);
        for (int i : {4, 7}) {
            link(1, i);
            link(0, i, .91f, 1.06f);
            link(i, i + 2, .55f, 1.22f);
            link(2, i + 1, .7f, 1.3f);
        }
        for (int i : {10, 14}) {
            link(i, 1);
            link(i, i + 2, .55f, 1.14f);
            link(0, i + 1, .78f, 1.18f);
            link(i + 1, i + 3, .75f, 1.25f);
        }
        link(0, 2, .9f, 1.05f);
        link(1, 3, .955f, 1.05f);
        link(4, 3, .9f, 1.12f);
        link(7, 3, .9f, 1.12f);
        link(4, 10, .82f, 1.12f);
        link(7, 14, .82f, 1.12f);
        link(4, 14, .84f, 1.1f);
        link(7, 10, .84f, 1.1f);
        link(11, 15, .48f, 3.1f);
        update(rig);
    }
    void update(const Rig &rig) {
        for (int i = 1; i < 18; i++) {
            int a = Rig::parent[i];
            bones[i].align(rig.pose(frame)[a], rig.pose(frame)[i], turn(pos[a], -yaw),
                           turn(pos[i], -yaw));
        }
    }
    Vec skin(const Rig::Skin &v, Vec rest) const {
        Vec sum{};
        for (int i = 0; i < 4; i++)
            if (v.weight[i]) {
                const auto &tr = bones[v.joint[i]];
                sum = sum + (tr.rotate(rest) * .7f + tr.offset) * v.weight[i];
            }
        return turn(sum, yaw);
    }
    static Vec penetration(const Box &box, Vec p, float r) {
        Vec a = box.lo - Vec{r, r, r}, b = box.hi + Vec{r, r, r};
        if (p.x <= a.x || p.y <= a.y || p.z <= a.z || p.x >= b.x || p.y >= b.y || p.z >= b.z)
            return {};
        float dx = p.x - a.x < b.x - p.x ? a.x - p.x : b.x - p.x;
        float dy = p.y - a.y < b.y - p.y ? a.y - p.y : b.y - p.y;
        float dz = p.z - a.z < b.z - p.z ? a.z - p.z : b.z - p.z;
        if (std::abs(dz) <= std::min(std::abs(dx), std::abs(dy)))
            return {0, 0, dz};
        return std::abs(dx) < std::abs(dy) ? Vec{dx, 0, 0} : Vec{0, dy, 0};
    }
    // Clip a moving joint against the same expanded boxes as the contact solve.
    // Use the first entering face so a fast limb cannot emerge on the far side.
    static bool sweep(const Box &box, Vec start, Vec travel, float radius, float &best, Vec &normal) {
        float enter = -1, exit = best;
        Vec face;
        auto axis = [&](float a, float b, float x, float dx, Vec n) {
            a -= radius;
            b += radius;
            if (std::abs(dx) < 1e-6f)
                return x > a && x < b;
            float t0 = (a - x) / dx, t1 = (b - x) / dx;
            if (dx < 0)
                std::swap(t0, t1);
            if (t0 > enter) {
                enter = t0;
                face = dx > 0 ? n * -1 : n;
            }
            exit = std::min(exit, t1);
            return enter <= exit;
        };
        if (!axis(box.lo.x, box.hi.x, start.x, travel.x, {1, 0, 0}) ||
            !axis(box.lo.y, box.hi.y, start.y, travel.y, {0, 1, 0}) ||
            !axis(box.lo.z, box.hi.z, start.z, travel.z, {0, 0, 1}) || enter < 0 || enter >= best)
            return false;
        best = enter;
        normal = face;
        return true;
    }
    void continuous(int i, Vec start) {
        Vec travel = pos[i] - start;
        // Shorter moves cannot cross the midpoint of a slab from outside.
        if (travel.dot(travel) < radii[i] * radii[i])
            return;
        Vec speed = pos[i] - prev[i];
        for (int plane = 0; plane < 3; ++plane) {
            float best = 1;
            Vec normal;
            for (const auto *box : near)
                sweep(*box, start, travel, radii[i], best, normal);
            if (best >= 1)
                break;
            start = start + travel * best + normal * .002f;
            travel = (travel - normal * travel.dot(normal)) * (1 - best);
            speed = (speed - normal * std::min(speed.dot(normal), 0.f)) * .76f;
            pos[i] = start + travel;
            prev[i] = pos[i] - speed;
        }
    }
    void simulate(const World &world) {
        if ((pos[0] - center).len() > 48) {
            center = pos[0];
            near.clear();
            for (auto &box : world.boxes)
                if (box.hi.x >= center.x - 225 && box.lo.x <= center.x + 225 &&
                    box.hi.y >= center.y - 225 && box.lo.y <= center.y + 225 &&
                    box.hi.z >= center.z - 225 && box.lo.z <= center.z + 225)
                    near.push_back(&box);
        }
        for (int i = 0; i < 18; i++) {
            Vec last = pos[i];
            pos[i] = last + (last - prev[i]) * .991f + Vec{0, 0, gravityZ * step * step};
            prev[i] = last;
            continuous(i, last);
        }
        auto checkpoint = pos;
        for (int it = 0; it < 8; it++) {
            for (auto &joint : links) {
                int a = joint.a, b = joint.b;
                Vec d = pos[b] - pos[a];
                float length = std::max(d.len(), .0001f);
                Vec correction = d * (1 - std::clamp(length, joint.lo, joint.hi) / length);
                float share = a < 3 && b >= 3 ? .22f : .5f;
                pos[a] = pos[a] + correction * share;
                pos[b] = pos[b] - correction * (1 - share);
            }
            if (it % 2 == 0)
                continue;
            for (int i = 0; i < 18; i++) {
                continuous(i, checkpoint[i]);
                for (auto box : near) {
                    Vec n = penetration(*box, pos[i], radii[i]);
                    if (n.dot(n) == 0)
                        continue;
                    pos[i] = pos[i] + n;
                    n = n.unit();
                    Vec velocity = pos[i] - prev[i];
                    prev[i] = pos[i] - (velocity - n * velocity.dot(n)) * .76f;
                }
                checkpoint[i] = pos[i];
            }
        }
        if (++ticks % 360 == 0) {
            frozen = true;
            for (int i = 0; i < 18; i++)
                if ((pos[i] - prev[i]).len() / step > 3)
                    frozen = false;
        }
    }
    void advance(const Rig &rig, const World &world, float delta) {
        if (frozen)
            return;
        remainder += 120.0 * std::clamp(delta, 0.f, .1f);
        while (remainder >= 1.0 - 1e-5 && !frozen) {
            simulate(world);
            remainder -= 1;
        }
        update(rig);
    }
};
} // namespace sa
