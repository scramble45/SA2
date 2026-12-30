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
    bool rocket = false;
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
    // Intersect the swept grenade with a vertical pawn cylinder. Clip the
    // horizontal chord to the pawn's current standing or crouched height.
    static float pawnEntry(const Pawn &p, Vec start, Vec delta) {
        Vec r = start - p.pos;
        float lo = 0, hi = 1;
        float a = delta.x * delta.x + delta.y * delta.y;
        float b = r.x * delta.x + r.y * delta.y;
        float c = r.x * r.x + r.y * r.y - (pawnRadius + radius) * (pawnRadius + radius);
        if (a > 1.e-10f) {
            float disc = b * b - a * c;
            if (disc < 0)
                return 2;
            float root = std::sqrt(disc);
            lo = std::max(lo, (-b - root) / a);
            hi = std::min(hi, (-b + root) / a);
        } else if (c > 0)
            return 2;
        if (std::abs(delta.z) > 1.e-6f) {
            float bottom = (-radius - r.z) / delta.z;
            float top = (p.height() + radius - r.z) / delta.z;
            lo = std::max(lo, std::min(bottom, top));
            hi = std::min(hi, std::max(bottom, top));
        } else if (r.z < -radius || r.z > p.height() + radius)
            return 2;
        return lo <= hi ? lo : 2;
    }
    std::vector<int> touching;
    bool slowed = false;

    // Advance one server tick. Keep the 50 ms script trajectory on clear
    // paths by splitting its displacement into three equal swept segments.
    Vec segment;
    int remaining = 0;
    bool step(const World &world, const std::vector<const Pawn *> &pawns = {}) {
        bounced = slowed = false;
        if (rocket) {
            // RPG7 uses a straight swept flight, without bounce or gravity.
            Vec delta = vel * dt, normal;
            float first = 1;
            for (size_t i = 0; i < world.boxes.size(); ++i)
                if (!world.detailed(i))
                    contact(world.boxes[i], pos, delta, first, normal);
            float length = delta.len();
            if (length > 0 && !world.surfaces.empty())
                first = world.traceSurfaces(pos, delta.unit(), length * first) / length;
            for (auto *p : pawns)
                if (p->hp && p->team != team)
                    first = std::min(first, pawnEntry(*p, pos, delta));
            pos = pos + delta * first;
            ++ticks;
            return first < 1 || normal.dot(normal) > 0 || ticks >= 120;
        }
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
        int impacts = 0;
        while (impacts < 4 && time > 0) {
            float first = 1;
            Vec normal;
            for (const auto &box : world.boxes)
                contact(box, pos, direction, first, normal);
            // SA2Proj_GrenadeBase.IgnoreCollideActor lets grenades pass
            // through enemies, losing velocity once per contact.
            const Pawn *enemy = nullptr;
            for (const Pawn *p : pawns) {
                if (!p->hp || p->team == team || p->id == owner)
                    continue;
                float entry = pawnEntry(*p, pos, direction);
                if (entry < first && std::find(touching.begin(), touching.end(), p->id) == touching.end()) {
                    enemy = p;
                    first = entry;
                }
            }
            pos = pos + direction * first;
            vel.z = std::max(-3500.f, vel.z - 2000 * time * first);
            if (enemy) {
                touching.push_back(enemy->id);
                slowed = true;
                vel = vel * .65f;
                remaining = 0;
                time *= 1 - first;
                direction = vel * time;
                continue;
            }
            if (!normal.dot(normal))
                break;
            ++impacts;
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
        touching.erase(std::remove_if(touching.begin(), touching.end(), [&](int id) {
            return std::none_of(pawns.begin(), pawns.end(), [&](const Pawn *p) {
                return p->id == id && p->hp && pawnEntry(*p, pos, {}) == 0;
            });
        }), touching.end());
        return ticks * dt >= fuse;
    }
    // Script's CalcHurtRadius result before the victim's damage modifiers.
    float damage(const World &world, const Pawn &p) const {
        if (!p.hp || (p.team == team && p.id != owner))
            return 0;
        Vec offset = p.pos + Vec{0, 0, p.height() * .5f} - pos;
        float distance = offset.len();
        if (distance >= blastRadius ||
            (distance > 0 && world.shotTrace(pos, offset * (1 / distance), distance) < distance))
            return 0;
        return 260 * std::min(1.f, (blastRadius - distance) / (blastRadius - 100));
    }
};
} // namespace sa
