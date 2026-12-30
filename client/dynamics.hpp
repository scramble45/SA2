#pragma once
#include "shared.hpp"

namespace sa {
// Inertial response of a living, animated pawn. Keep velocity changes in
// world space until sampling, so turning the view cannot reverse momentum.
// Components of sway are horizontal deflection and vertical compression.
struct BodyMotion {
    struct Spring {
        Vec offset, speed;
        void step(Vec impulse, float elapsed, float frequency) {
            // Exact solution for constant acceleration over this interval.
            // Solve about the forced equilibrium to avoid frame-rate bias.
            const float d = frequency * .72f, w = frequency * .694f;
            const float decay = std::exp(-d * elapsed);
            const float c = std::cos(w * elapsed), s = std::sin(w * elapsed) / w;
            const float stiffness = d*d + w*w;
            Vec equilibrium = impulse * (1.f / (elapsed * stiffness));
            Vec before = offset - equilibrium;
            offset = (before * (c + d*s) + speed * s) * decay + equilibrium;
            speed = (speed * (c - d*s) - before * (stiffness*s)) * decay;
            if (offset.len() < .000001f && speed.len() < .00001f)
                offset = speed = {};
        }
    };
    Spring sway, twist, arms, legs;
    Vec velocity, position;
    float yaw = 0;
    bool started = false, grounded = true, duck = false;

    void update(const Pawn &p, float elapsed) {
        const float turn = std::remainder(p.yaw - yaw, 2*pi);
        if (!started || elapsed < 0 || elapsed > .25f || std::abs(turn) > pi/2 ||
            (p.pos - position).len() > 64 + elapsed * std::max(p.vel.len(), velocity.len())) {
            sway = twist = arms = legs = {};
        } else if (elapsed > 0) {
            Vec dv = p.vel - velocity;
            // Free fall carries the entire skeleton. Only takeoff, impacts,
            // changes in support and changes of stance bend the spine.
            if (!p.ground && (!grounded || p.vel.z <= 0))
                dv.z = 0;
            const float stance = p.duck == duck ? 0.f : p.duck ? -180.f : 180.f;
            dv.z = std::clamp(dv.z + stance, -900.f, 900.f);
            sway.step({-dv.x * .007f, -dv.y * .007f, dv.z * .004f}, elapsed, 21.f);
            twist.step({0, 0, -turn * 5.f}, elapsed, 25.f);
            // Relative displacement of a driven limb in mesh units. The
            // stronger leg drive keeps a planted foot aligned on landing.
            arms.step(dv * (-.18f / .7f), elapsed, 26.f);
            legs.step(dv * (-.13f / .7f), elapsed, 33.f);
        }
        started = true;
        velocity = p.vel;
        position = p.pos;
        grounded = p.ground;
        duck = p.duck;
        yaw = p.yaw;
    }

    Vec angles() const {
        Vec f = look(yaw), right{-f.y, f.x, 0};
        return {-sway.offset.dot(right), sway.offset.dot(f), twist.offset.z};
    }
};

// Extra inertia from rotating a lobby actor. The pose already includes the
// authored secondary motion, so a resting preview must pass through unmodified.
class Dynamics {
    using Matrix = std::array<float, 12>;
    struct Joint {
        size_t first, last;
        Vec pivot, direction;
        float span, limit;
        float angle = 0, speed = 0;
    };
    std::vector<Joint> joints;
    size_t boneCount = 0;
    float lastTime = 0, lastYaw = 0;
    bool started = false;

    static Vec perpendicular(Vec a, Vec b) {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }
    static Vec column(const Matrix &m, size_t i) { return {m[i], m[i + 4], m[i + 8]}; }
    static Vec transform(const Matrix &m, Vec p) {
        return column(m, 0) * p.x + column(m, 1) * p.y + column(m, 2) * p.z;
    }
    static void swing(std::vector<Matrix> &bones, const Joint &joint, Vec pivot, Vec axis, float angle) {
        const float s = std::sin(angle), c = std::cos(angle);
        for (size_t i = joint.first; i <= joint.last; ++i) {
            Matrix &m = bones[i];
            for (size_t j = 0; j < 4; ++j) {
                const Vec origin = j == 3 ? pivot : Vec{};
                const Vec v = column(m, j) - origin;
                const Vec r =
                    v * c + perpendicular(axis, v) * s + axis * ((1 - c) * axis.dot(v)) + origin;
                m[j] = r.x;
                m[j + 4] = r.y;
                m[j + 8] = r.z;
            }
        }
    }

  public:
    void load(const std::string &prefix) {
        *this = {};
        std::ifstream input("assets/preview/" + prefix + "soldier.dyn");
        std::string magic;
        size_t count;
        if (!(input >> magic >> boneCount >> count) || magic != "DYN1" || boneCount == 0 ||
            boneCount > 255 || count > boneCount)
            throw std::runtime_error("Invalid preview dynamics " + prefix);
        joints.resize(count);
        for (Joint &j : joints) {
            if (!(input >> j.first >> j.last >> j.pivot >> j.direction >> j.span >> j.limit) ||
                j.first > j.last || j.last >= boneCount || !(j.pivot.len() < 1024) ||
                !(std::abs(j.direction.len() - 1) < .001f) || !(j.span > 0 && j.span < 30) ||
                !(j.limit > 0 && j.limit <= pi / 2))
                throw std::runtime_error("Invalid preview joint " + prefix);
        }
    }

    // Call once per frame on freshly interpolated 3x4 skin matrices, before
    // blending vertices. Use a monotonic clock, independent of clip loops.
    struct Contacts {
        std::array<Vec, 4> centers;
        Vec lag;
    };
    bool active() const { return !joints.empty(); }
    void update(std::vector<Matrix> &bones, float seconds, float rotationRadians,
                const Contacts *contact = nullptr) {
        if (joints.empty())
            return;
        if (bones.size() < boneCount)
            throw std::runtime_error("Preview pose does not match dynamics");
        const float elapsed = seconds - lastTime;
        const float turn = std::remainder(rotationRadians - lastYaw, 2 * pi);
        lastTime = seconds;
        lastYaw = rotationRadians;
        if (!started || !(elapsed >= 0 && elapsed <= .25f) || !(std::abs(turn) <= pi / 2)) {
            started = true;
            for (auto &j : joints)
                j.angle = j.speed = 0;
            return;
        }
        const int steps = std::max(1, int(std::ceil(elapsed * 120)));
        const float h = elapsed / steps;
        for (auto &j : joints) {
            if (turn == 0 && j.angle == 0 && j.speed == 0 && (!contact || !contact->lag.dot(contact->lag)))
                continue;
            // A parent swing also rotates the child's current pivot and basis.
            const Matrix &m = bones[j.first];
            const Vec pivot = transform(m, j.pivot) + column(m, 3);
            const Vec link = transform(m, j.direction).unit();
            const Vec tip = pivot + link * j.span;
            const Vec axis = perpendicular(link, {tip.y, -tip.x, 0});
            const float omega = std::sqrt(980.f / j.span);
            const float impulse = .12f * turn * axis.len() / (steps * j.span);
            const float bound = j.limit / 3;
            for (int i = 0; i < steps; ++i) {
                j.angle += impulse;
                j.speed -= h * omega * (omega * j.angle + 1.3f * j.speed);
                j.angle += h * j.speed;
                if (std::abs(j.angle) > bound) {
                    j.angle = std::copysign(bound, j.angle);
                    if (j.angle * j.speed > 0)
                        j.speed = 0;
                }
            }
            if (std::abs(j.angle) < .00001f && std::abs(j.speed) < .0001f)
                j.angle = j.speed = 0;
            Vec rotation = axis.unit() * j.angle;
            if (contact) {
                rotation = rotation + perpendicular(link, contact->lag) * (.32f / j.span);
                if (rotation.len() > bound)
                    rotation = rotation.unit() * bound;
                // Do not push the moving tip deeper into the head, neck or
                // shoulders than its authored position. Keep tangential drag.
                constexpr float radii[] = {8.66f, 4.27f, 4.34f, 4.34f};
                Vec desired = (link + perpendicular(rotation, link)).unit();
                for (size_t k = 0; k < contact->centers.size(); ++k) {
                    Vec center = contact->centers[k];
                    Vec d = pivot + desired * j.span - center;
                    float radius = std::min(radii[k] + 1.f, (tip - center).len());
                    if (d.len() < radius)
                        desired = (center + d.unit() * radius - pivot).unit();
                }
                rotation = perpendicular(link, desired);
            }
            if (rotation.len() > .00001f)
                swing(bones, j, pivot, rotation.unit(), std::min(bound, rotation.len()));
        }
    }
};
} // namespace sa
