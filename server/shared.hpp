#pragma once
#include "catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sa {
constexpr float dt = 1.f / 60, pi = 3.14159265f, reloadTime = 2.916f, interval = .10805f;
enum Weapon { M4A1, USP45, Gurkha };
struct Tuning {
    const char *name;
    int capacity, reserve;
    float damage, reach, interval, reload, swap, partialNotify, emptyNotify;
};
inline constexpr Tuning loadout[] = {
    {"M4A1", 30, 150, 71, 7600, interval, reloadTime, 1.161f, 2.522340f, 2.207064f},
    {"USP45", 12, 36, 38, 5730, .108f, 2.472f, .778f, 1.768856f, 1.903441f},
    {"Gurkha", 0, 0, 70, 120, 1.16384f, 0, .681f, 0, 0}};
constexpr int maxPlayers = 16, autoRespawnDelay = 10, quickRespawnDelay = 2;
enum Key {
    Forward = 1,
    Back = 2,
    Left = 4,
    Right = 8,
    Jump = 16,
    Duck = 32,
    Fire = 64,
    Reload = 128,
    Walk = 256,
    SelectMask = 1536,
    Alternate = 2048,
    Respawn = 4096
};
struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(Vec b) const { return x * b.x + y * b.y + z * b.z; }
    float len() const { return std::sqrt(dot(*this)); }
    Vec unit() const { return *this * (1 / std::max(.00001f, len())); }
};
inline Vec look(float yaw, float pitch = 0) {
    return {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
}
inline std::istream &operator>>(std::istream &in, Vec &v) {
    return in >> v.x >> v.y >> v.z;
}
inline std::ostream &operator<<(std::ostream &out, Vec v) {
    return out << v.x << ' ' << v.y << ' ' << v.z;
}
// The first four H fields also serve older SA2R4 peers that play only audio.
struct HitEvent {
    int from = 0, to = 0, slot = 0;
    bool critical = false;
    Vec point, direction;
    bool head = false, lethal = false;
    bool located() const { return direction.dot(direction) > .99f; }
    bool read(std::istream &in) {
        if (!(in >> from >> to >> slot >> critical) || slot < M4A1 || slot > Gurkha)
            return false;
        if ((in >> std::ws).eof()) {
            direction = {};
            return true;
        }
        return (in >> point >> direction >> head >> lethal) && point.len() < 101000 &&
               std::abs(direction.len() - 1) < .001f && critical == (head || lethal);
    }
    std::string line() const {
        std::ostringstream out;
        out << std::setprecision(8) << "H " << from << ' ' << to << ' ' << slot << ' ' << critical
            << ' ' << point << ' ' << direction << ' ' << head << ' ' << lethal << '\n';
        return out.str();
    }
};
struct Input {
    int seq = 0, keys = 0;
    float yaw = 0, pitch = 0;
};
struct Pawn {
    int character = 0, weapon = M4A1;
    float draw = 0;
    bool heavy = false, emptyReload = false;
    int id = 0, team = 0, hp = 100, armor = 100, ammo = 30, reserve = 150, kills = 0, deaths = 0,
        shots = 0, hits = 0, seq = 0;
    std::string name;
    Vec pos, vel;
    float yaw = 0, pitch = 0, reload = 0, dead = 0, cool = 0, shield = 0;
    bool duck = false, ground = true;
    float height() const { return duck ? 108 : 128; }
    Vec eye() const { return pos + Vec{0, 0, height() - 20}; }
};
inline std::ostream &operator<<(std::ostream &o, const Pawn &p) {
    return o << p.id << ' ' << p.team << ' ' << p.name << ' ' << p.seq << ' ' << p.pos << ' ' << p.vel
             << ' ' << p.yaw << ' ' << p.pitch << ' ' << p.hp << ' ' << p.armor << ' ' << p.ammo << ' '
             << p.reserve << ' ' << p.kills << ' ' << p.deaths << ' ' << p.shots << ' ' << p.hits << ' '
             << p.duck << ' ' << p.ground << ' ' << p.reload << ' ' << p.dead << ' ' << p.shield << ' '
             << p.character << ' ' << p.weapon << ' ' << p.draw << ' ' << p.heavy << ' '
             << p.emptyReload;
}
inline std::istream &operator>>(std::istream &i, Pawn &p) {
    return i >> p.id >> p.team >> p.name >> p.seq >> p.pos >> p.vel >> p.yaw >> p.pitch >> p.hp >>
           p.armor >> p.ammo >> p.reserve >> p.kills >> p.deaths >> p.shots >> p.hits >> p.duck >>
           p.ground >> p.reload >> p.dead >> p.shield >> p.character >> p.weapon >> p.draw >> p.heavy >>
           p.emptyReload;
}
struct Box {
    Vec lo, hi;
    bool over(Vec p) const {
        return p.x + 24 > lo.x && p.x - 24 < hi.x && p.y + 24 > lo.y && p.y - 24 < hi.y;
    }
    // Slab intersection. The direction is normalized and the result is in Unreal units.
    float ray(Vec o, Vec d, float limit) const {
        float enter = 0, leave = limit;
        auto axis = [&](float a, float b, float x, float v) {
            if (std::abs(v) < .000001f)
                return x >= a && x <= b;
            float t = (a - x) / v, u = (b - x) / v;
            enter = std::max(enter, std::min(t, u));
            leave = std::min(leave, std::max(t, u));
            return enter <= leave;
        };
        return axis(lo.x, hi.x, o.x, d.x) && axis(lo.y, hi.y, o.y, d.y) && axis(lo.z, hi.z, o.z, d.z)
                   ? enter
                   : limit;
    }
};
struct Spawn {
    Vec pos;
    float yaw;
};
struct World {
    float minHeight = 1e7f, maxHeight = -1e7f;
    struct Ladder {
        Vec foot, top;
    };
    std::vector<Ladder> ladders;
    std::vector<Box> boxes;
    std::vector<Spawn> starts[2];
    explicit World(const std::string &path) {
        std::ifstream in(path);
        std::string kind;
        while (in >> kind) {
            if (kind == "box") {
                Box b;
                in >> b.lo >> b.hi;
                boxes.push_back(b);
            } else if (kind == "ladder") {
                Ladder l;
                if (!(in >> l.foot >> l.top) || l.top.z <= l.foot.z ||
                    std::hypot(l.top.x - l.foot.x, l.top.y - l.foot.y) > 25)
                    throw std::runtime_error("Bad ladder");
                ladders.push_back(l);
            } else if (kind == "spawn") {
                int team;
                Spawn s;
                if (!(in >> team >> s.pos >> s.yaw) || team < 0 || team > 1)
                    throw std::runtime_error("Bad spawn");
                starts[team].push_back(s);
                minHeight = std::min(minHeight, s.pos.z - 1400);
                maxHeight = std::max(maxHeight, s.pos.z + 1600);
            } else
                throw std::runtime_error("Unknown map record");
        }
        if (boxes.empty() || starts[0].empty() || starts[1].empty())
            throw std::runtime_error("Missing or invalid map: " + path);
    }
    float trace(Vec from, Vec direction, float range = 7600) const {
        for (auto &b : boxes)
            range = b.ray(from, direction, range);
        return range;
    }
    bool clear(Vec pos, float height) const {
        for (auto &b : boxes)
            if (b.over(pos) && pos.z + height > b.lo.z + .001f && pos.z < b.hi.z - .001f)
                return false;
        return true;
    }
    bool climb(Pawn &p, Vec wish, bool jump) const {
        for (const auto &ladder : ladders) {
            Vec from = p.pos - ladder.foot;
            if (std::abs(from.x) > 60 || std::abs(from.y) > 60 || from.z < -3 ||
                p.pos.z > ladder.top.z + 12)
                continue;
            Vec axis = ladder.top - ladder.foot;
            axis.z = 0;
            Vec inward = axis.unit();
            float depth = from.dot(inward), side = from.dot({-inward.y, inward.x, 0});
            float drive = wish.dot(inward);
            bool attached = !p.ground && std::abs(depth) < .02f && std::abs(side) < .02f &&
                            std::abs(p.vel.z) <= 211 && std::hypot(p.vel.x, p.vel.y) < .1f;
            bool enter = p.ground && std::abs(side) < 28 &&
                         ((from.z < 20 && drive > .65f && depth >= -12 && depth <= 6) ||
                          (std::abs(p.pos.z - ladder.top.z) < 18 && drive < -.65f && depth >= 0 &&
                           depth <= axis.len() + 4));
            if (!attached && !enter)
                continue;
            if (jump || (attached && wish.len() > .1f && std::abs(drive) < .4f)) {
                if (attached)
                    p.vel = wish * 160 - inward * 200 + Vec{0, 0, jump ? 300.f : 0.f};
                return false;
            }
            Vec target = ladder.foot;
            target.z = std::clamp(p.pos.z + drive * 210.f * dt, ladder.foot.z, ladder.top.z);
            // Clear the lip before stepping in. On descent first move out of it.
            bool top = drive > 0 && target.z >= ladder.top.z;
            if (top)
                target = ladder.top;
            if (!clear(target, p.height()))
                continue;
            p.ground = top || target.z <= ladder.foot.z;
            p.pos = target;
            p.vel = {0, 0, p.ground ? 0 : drive * 210};
            return true;
        }
        return false;
    }
    void move(Pawn &p, Input input) const {
        p.yaw = input.yaw;
        p.pitch = input.pitch;
        if (!p.hp)
            return;
        int k = input.keys;
        p.duck = (k & Duck) || (p.duck && !clear(p.pos, 128));
        Vec forward = look(p.yaw), right = {-forward.y, forward.x, 0};
        Vec wish = (forward * float(!!(k & Forward) - !!(k & Back)) +
                    right * float(!!(k & Right) - !!(k & Left)))
                       .unit();
        if (climb(p, wish, k & Jump))
            return;
        if (p.ground) {
            Vec dv = wish * (p.duck ? 142.f : (k & Walk) ? 180.f : 330.f) - p.vel;
            Vec change = dv.unit() * std::min(3000 * dt, dv.len());
            p.vel = p.vel + change;
            if (k & Jump) {
                p.vel.z = 566;
                p.ground = false;
            }
        }
        auto slide = [&](float dx, float dy) {
            if (!dx && !dy)
                return;
            Vec trial = p.pos + Vec{dx, dy, 0};
            float floor = trial.z;
            for (auto &b : boxes)
                if (b.over(trial) && trial.z + p.height() > b.lo.z + .001f && trial.z < b.hi.z - .001f)
                    floor = std::max(floor, b.hi.z);
            if (floor > trial.z) {
                if (!p.ground || floor - trial.z > 28.01f)
                    return;
                trial.z = floor;
                if (!clear(trial, p.height()))
                    return;
            }
            p.pos = trial;
        };
        slide(p.vel.x * dt, 0);
        slide(0, p.vel.y * dt);
        p.vel.z = std::max(-2000.f, p.vel.z - 1500 * dt);
        float next = p.pos.z + p.vel.z * dt;
        p.ground = false;
        for (auto &b : boxes)
            if (b.over(p.pos)) {
                if (p.vel.z <= 0 && p.pos.z >= b.hi.z - .001f && next <= b.hi.z) {
                    next = b.hi.z;
                    p.ground = true;
                }
                if (p.vel.z > 0 && p.pos.z + p.height() <= b.lo.z + .001f &&
                    next + p.height() >= b.lo.z) {
                    next = b.lo.z - p.height();
                    p.vel.z = 0;
                }
            }
        if (p.ground)
            p.vel.z = 0;
        p.pos.z = next;
    }
};
inline bool messageText(const std::string &text) {
    return !text.empty() && text.size() <= 96 &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c < 127; });
}
inline bool label(const std::string &s, size_t max) {
    return !s.empty() && s.size() <= max &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
               std::string::npos;
}
} // namespace sa
