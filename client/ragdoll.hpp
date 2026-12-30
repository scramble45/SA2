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
    struct Motion {
        Pose joints{}, velocity{};
        Vec origin{};
        float yaw = 0;
    };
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
    float scale = 1;
    // SA2Pawn.GetRadialImpulseScale, using the explosion's damage radius.
    static float radialScale(float distance, float radius) {
        return radius > 0 ? std::clamp(1.f - distance / (2 * radius), 0.f, 1.f) : 0;
    }
    Vec impulse(bool supported) const {
        // Default__SA2Weapon and the three AT_Original weapon archetypes.
        return dir * (25.f * scale * (supported ? 1.f : 300.f));
    }
};
struct Corpse {
    static constexpr float step = 1.f / 120;
    Rig::Pose pos{}, prev{}, lastPose{}, liveRest{};
    std::vector<Vec> liveVertices;
    bool fromLive = false;
    std::array<Segment, 18> bones{};
    using Weights = std::array<float, 18>;
    // tools/ragdoll.py inverse_masses, relative to the pelvis. Keep RIG1 files usable.
    static constexpr Weights maleMassInv = {
        1.00000f, 0.70204f, 1.52827f, 2.07597f,
        7.42024f, 5.50265f, 6.26478f, 7.42024f, 5.50265f, 6.26478f,
        4.15502f, 2.17019f, 3.44705f, 14.28854f, 4.15502f, 2.17019f, 3.44705f, 14.28854f};
    static constexpr Weights femaleMassInv = {
        1.00000f, 1.37017f, 2.88946f, 2.23025f,
        6.42098f, 6.43225f, 7.98954f, 6.42098f, 6.43225f, 7.98954f,
        3.19412f, 1.86137f, 2.99273f, 9.09267f, 3.19412f, 1.86137f, 2.99273f, 9.09267f};
    Weights radii{}, inv = maleMassInv;
    struct Joint {
        int a, b;
        float lo, hi, share;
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
              int startFrame = 0, const Vec *point = nullptr, const Rig::Motion *live = nullptr) {
        *this = {};
        frame = startFrame;
        fromLive = live && !frame;
        if (fromLive)
            liveRest = live->joints;
        const auto &rest = fromLive ? liveRest : rig.pose(frame);
        yaw = fromLive ? live->yaw : p.yaw;
        Vec origin = fromLive ? live->origin : p.pos;
        bool female = p.character >= 6;
        inv = female ? femaleMassInv : maleMassInv;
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
            if (fromLive) {
                // Same component transform as View::actor. Crouching is already posed.
                pos[i] = origin + Vec{0, 0, -2} + turn(rest[i], yaw) * .7f;
            } else {
                auto v = rest[i] - Vec{rig.centers[0].x, rig.centers[0].y, 0};
                if (!frame && p.duck)
                    v.z *= .8f;
                pos[i] = origin + turn(v, yaw) * .7f;
            }
            // Root motion can carry a limb through a thin wall before the first physics tick.
            Vec anchor = origin + Vec{0, 0, 48};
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
            if (fromLive)
                velocity = velocity + live->velocity[i];
            prev[i] = pos[i] - velocity * step;
        }
        // AddImpulse with velocity change applies at the hit location. The
        // constraint solve transmits its motion to adjacent links.
        if (!frame)
            prev[target] = prev[target] - impulse * step;
        auto link = [&](int a, int b, float low = 1, float high = 1) {
            float len = (rest[a] - rest[b]).len() * .7f;
            // A bent limb must still be able to straighten after the handoff.
            float nominal = fromLive && low != high ? (rig.centers[a] - rig.centers[b]).len() * .7f : len;
            links.push_back({a, b, std::min(len, nominal * low), std::max(len, nominal * high),
                             inv[a] / (inv[a] + inv[b])});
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
        // Unilateral contacts for free limb joints against the trunk, head and
        // other limbs. Never force the source animation apart in its rest pose.
        for (int a : {5, 6, 8, 9, 11, 12, 13, 15, 16, 17}) {
            for (int b = 0; b < a; ++b) {
                if (Rig::parent[a] == b || Rig::parent[Rig::parent[a]] == b)
                    continue;
                float gap = std::min(radii[a] + radii[b], (rest[a] - rest[b]).len() * .7f);
                links.push_back({a, b, gap, 1e9f, inv[a] / (inv[a] + inv[b])});
            }
        }
        lastPose = pos;
        update(rig);
    }
    void update(const Rig &rig) {
        // The high refresh path samples between complete, constrained
        // poses. Verlet's prev is velocity history and may lie inside a wall.
        auto visible = [&](int i) {
            return turn(frozen ? pos[i] : lastPose[i] + (pos[i] - lastPose[i]) * float(remainder), -yaw);
        };
        const auto &rest = fromLive ? liveRest : rig.pose(frame);
        for (int i = 1; i < 18; i++) {
            int a = Rig::parent[i];
            bones[i].align(rest[a], rest[i], visible(a), visible(i));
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
    // Swept interior supports catch bars and edges that fit between two joints.
    // A support is a point on the segment, not an independent simulated mass.
    void limb(int a, const Rig::Pose &before) {
        int b = a + 1;
        float r = std::min(radii[a], radii[b]);
        Vec old = before[b] - before[a];
        int count = 2 * std::clamp(int(std::ceil(std::max(old.len(), (pos[b] - pos[a]).len()) /
                                               (2 * r))), 1, 10);
        for (const Box *box : near) {
            auto outside = [&](float x, float y, float u, float v, float lo, float hi) {
                return std::min({x, y, u, v}) >= hi + r || std::max({x, y, u, v}) <= lo - r;
            };
            if (outside(before[a].x, before[b].x, pos[a].x, pos[b].x, box->lo.x, box->hi.x) ||
                outside(before[a].y, before[b].y, pos[a].y, pos[b].y, box->lo.y, box->hi.y) ||
                outside(before[a].z, before[b].z, pos[a].z, pos[b].z, box->lo.z, box->hi.z))
                continue;
            // Start at the middle to avoid turning a broad, flat contact
            // into a strike at one end merely due to sample ordering.
            for (int sample = 0; sample < count - 1; ++sample) {
                int j = count / 2 + (sample % 2 ? -(sample + 1) / 2 : sample / 2);
                float v = float(j) / count, u = 1 - v;
                Vec start = before[a] + old * v;
                Vec now = pos[a] * u + pos[b] * v;
                Vec travel = now - start, normal, push;
                float t = 1;
                if (sweep(*box, start, travel, r, t, normal))
                    push = normal * (.002f - (1 - t) * travel.dot(normal));
                else {
                    push = penetration(*box, now, r);
                    if (push.dot(push) < 1e-10f)
                        continue;
                    normal = push.unit();
                }
                // Project the contact onto both ends in proportion to their
                // inverse masses and leverage. Remove only incoming normal speed.
                float denom = inv[a] * u * u + inv[b] * v * v;
                float wa = inv[a] * u / denom, wb = inv[b] * v / denom;
                float inward = std::min(0.f, (now - prev[a] * u - prev[b] * v).dot(normal));
                Vec history = push + normal * inward;
                pos[a] = pos[a] + push * wa;
                pos[b] = pos[b] + push * wb;
                prev[a] = prev[a] + history * wa;
                prev[b] = prev[b] + history * wb;
            }
        }
    }
    void contacts(const Rig::Pose &before) {
        for (int a : {4, 5, 7, 8, 10, 11, 14, 15})
            limb(a, before);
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
        auto checkpoint = pos;
        for (int i = 0; i < 18; i++) {
            Vec last = pos[i];
            pos[i] = last + (last - prev[i]) * .991f + Vec{0, 0, gravityZ * step * step};
            prev[i] = last;
            continuous(i, last);
        }
        contacts(checkpoint);
        for (int i = 0; i < 18; ++i)
            continuous(i, checkpoint[i]);
        checkpoint = pos;
        for (int it = 0; it < 8; it++) {
            for (auto &joint : links) {
                int a = joint.a, b = joint.b;
                Vec d = pos[b] - pos[a];
                float squared = d.dot(d);
                if (squared >= joint.lo * joint.lo && squared <= joint.hi * joint.hi)
                    continue;
                if (squared < 1.e-8f)
                    d = {0, .0001f, 0};
                float length = d.len();
                Vec correction = d * (1 - std::clamp(length, joint.lo, joint.hi) / length);
                float share = joint.share;
                pos[a] = pos[a] + correction * share;
                pos[b] = pos[b] - correction * (1 - share);
            }
            if (it % 2 == 0)
                continue;
            contacts(checkpoint);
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
        remainder += 120.0 * std::clamp(delta, 0.f, .25f);
        while (remainder >= 1.0 - 1e-5 && !frozen) {
            lastPose = pos;
            simulate(world);
            remainder = std::max(0., remainder - 1);
        }
        update(rig);
    }
};
} // namespace sa
