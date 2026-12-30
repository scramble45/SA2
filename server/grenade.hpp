#pragma once
#include "shared.hpp"

namespace sa {
// SA2WeapGrenade.TakePinOut, TakenPinOut and WeaponFiring. Releasing
// during the pin animation queues the throw. Holding never starts the fuse.
struct G400Hand {
    enum Stage { Selecting, Ready, Pulling, Held, Throwing, Spent } stage = Selecting;
    int ticks = 0;
    bool released = false;
    bool step(bool pressed) {
        ++ticks;
        if (stage == Selecting && ticks * dt >= .5146f) {
            stage = Ready;
            ticks = 0;
        }
        if (stage == Ready && pressed) {
            stage = Pulling;
            ticks = 0;
        }
        if (stage == Pulling) {
            released |= !pressed;
            if (ticks * dt >= .612f) {
                stage = Held;
                ticks = 0;
            }
        }
        if (stage == Held && (released || !pressed)) {
            stage = Throwing;
            ticks = 0;
        }
        if (stage == Throwing) {
            if (ticks * dt >= .625f)
                stage = Spent;
            return ticks == 9; // ProjectileFromHandTime = .15 s
        }
        return false;
    }
};

struct G400 {
    int owner, team;
    Vec pos, vel;
    int ticks = 0;
    bool resting = false, bounced = false;
    Vec contactPoint, lastSound;
    static constexpr float radius = .2f, fuse = 2.012f;
    G400(const Pawn &p, int keys) : owner(p.id), team(p.team), pos(p.eye()) {
        float bonus = std::min(800.f, p.vel.len());
        float speed = !p.hp ? 100.f : 1800.f + (keys & Forward ? bonus : keys & Back ? -bonus : 0);
        vel = look(p.yaw, p.pitch) * speed;
    }
    // SA2Proj_GrenadeBase.HitWall applies the surface factor three times.
    static Vec bounce(Vec v, Vec normal) {
        float inward = v.dot(normal);
        if (inward < 0)
            v = v + normal * (1.5f * (-inward - .05f));
        for (int i = 0; i < 3; ++i) {
            v = v * .8f;
            if (normal.z > .75f && v.x * v.x + v.y * v.y < 100)
                return {};
        }
        return v;
    }
    // Sweep the projectile extent against the map's solid boxes. An exit
    // from a touching face must not reflect the projectile a second time.
    static bool contact(const Box &box, Vec start, Vec delta, float &first, Vec &normal) {
        float enter = 0, leave = first;
        Vec face;
        auto slab = [&](float lo, float hi, float x, float d, Vec axis) {
            lo -= radius;
            hi += radius;
            if (std::abs(d) < 1.e-7f)
                return lo <= x && x <= hi;
            float a = (lo - x) / d, b = (hi - x) / d;
            if (a > b)
                std::swap(a, b);
            if (a >= enter) {
                enter = a;
                face = axis * (d > 0 ? -1.f : 1.f);
            }
            leave = std::min(leave, b);
            return enter <= leave;
        };
        if (!slab(box.lo.x, box.hi.x, start.x, delta.x, {1, 0, 0}) ||
            !slab(box.lo.y, box.hi.y, start.y, delta.y, {0, 1, 0}) ||
            !slab(box.lo.z, box.hi.z, start.z, delta.z, {0, 0, 1}) || !face.dot(face))
            return false;
        first = enter;
        normal = face;
        return true;
    }
    // Advance one server tick. Keep the 50 ms script trajectory on clear
    // paths by splitting its displacement into three equal swept segments.
    Vec segment;
    int remaining = 0;
    bool step(const World &world) {
        bounced = false;
        if (ticks * dt >= fuse)
            return false;
        ++ticks;
        if (resting)
            return ticks * dt >= fuse;
        if (!remaining) {
            segment = (vel + Vec{0, 0, -2000 * .05f * .25f}) * dt;
            remaining = 3;
        }
        --remaining;
        Vec direction = segment;
        float time = dt;
        for (int n = 0; n < 4 && time > 0; ++n) {
            float first = 1;
            Vec normal;
            for (const auto &box : world.boxes)
                contact(box, pos, direction, first, normal);
            pos = pos + direction * first;
            vel.z = std::max(-3500.f, vel.z - 2000 * time * first);
            if (!normal.dot(normal))
                break;
            pos = pos + normal * .001f;
            if ((pos - lastSound).len() > 10) {
                bounced = true;
                contactPoint = lastSound = pos;
            }
            vel = bounce(vel, normal);
            remaining = 0;
            if (!vel.dot(vel)) {
                resting = true;
                break;
            }
            time *= 1 - first;
            direction = vel * time;
        }
        return ticks * dt >= fuse;
    }
    // Script's CalcHurtRadius result before the victim's damage modifiers.
    float damage(const World &world, const Pawn &p) const {
        if (!p.hp || (p.team == team && p.id != owner))
            return 0;
        Vec offset = p.pos + Vec{0, 0, p.height() * .5f} - pos;
        float distance = offset.len();
        if (distance >= 400 ||
            (distance > 0 && world.trace(pos, offset * (1 / distance), distance) < distance))
            return 0;
        return 260 * std::min(1.f, (400 - distance) / 300);
    }
};
} // namespace sa
