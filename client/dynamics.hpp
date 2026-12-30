#pragma once
#include "shared.hpp"

namespace sa {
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
    static void swing(std::vector<Matrix> &bones, const Joint &joint, Vec pivot, Vec axis) {
        const float s = std::sin(joint.angle), c = std::cos(joint.angle);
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
    void update(std::vector<Matrix> &bones, float seconds, float rotationRadians) {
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
            if (turn == 0 && j.angle == 0 && j.speed == 0)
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
            if (j.angle != 0 && axis.len() > .0001f)
                swing(bones, j, pivot, axis.unit());
        }
    }
};
} // namespace sa
