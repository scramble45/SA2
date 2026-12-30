#pragma once
#include "shared.hpp"
#include <map>
#include <random>

namespace sa {
// SA2PlayerController.WorldShake and GetWorldShake. Evaluate on the simulation
// clock so uncapped rendering cannot increase the vibration frequency.
struct BlastShake {
    float start = -1, amplitude = 0;
    unsigned seed = 0;
    void begin(Vec origin, const Pawn &p, float now, unsigned serial) {
        float distance = (origin - p.pos - Vec{0, 0, p.height() * .5f}).len();
        if (distance > 800 || !p.hp)
            return;
        amplitude = 4.8f * std::min(1.f, (800 - distance) / 100);
        start = now;
        seed = serial;
    }
    Vec sample(float now, float yaw, float pitch) const {
        float elapsed = now - start;
        if (elapsed < 0 || elapsed >= .28f || amplitude <= 0)
            return {};
        std::minstd_rand rng(seed * 2654435761u + unsigned(elapsed / dt) * 2246822519u);
        std::uniform_real_distribution<float> axis(-amplitude, amplitude);
        Vec f = look(yaw, pitch), r = look(yaw + pi * .5f);
        float x = axis(rng), y = axis(rng), z = axis(rng);
        return f * x + r * y + look(yaw, pitch + pi * .5f) * z;
    }
};
struct GrenadeState {
    struct Hand {
        bool available = false;
        int stage = -1, ticks = 0;
    };
    struct Flight {
        int owner, age;
        Vec pos, vel;
        bool rocket = false;
        Vec sample(float elapsed) const {
            float t = std::clamp(elapsed, 0.f, .05f);
            return pos + vel * t;
        }
    };
    struct Event {
        int tick, kind, owner, victim;
        Vec pos;
        int damage = 0;
        bool rocket = false;
        bool read(std::istream &in) {
            std::string extra;
            return (in >> tick >> kind >> owner >> victim >> pos) && tick >= 0 && kind >= 0 &&
                   kind <= 4 && owner > 0 && victim >= 0 && (kind >= 3) == (victim != 0) &&
                   pos.len() < 120000 && ((in >> std::ws).eof() ||
                   (in >> damage >> rocket && damage >= 0 && damage <= 100 && !(in >> extra)));
        }
    };
    std::map<int, Hand> hands;
    std::vector<Flight> flights;
    float received = 0;
    Hand hand(int id) const {
        auto it = hands.find(id);
        return it == hands.end() ? Hand{} : it->second;
    }
    bool read(std::istream &in, float now) {
        int tick, n;
        if (!(in >> tick >> n) || tick < 0 || n < 1 || n > maxPlayers)
            return false;
        GrenadeState next;
        next.received = now;
        for (int i = 0; i < n; ++i) {
            int id;
            Hand h;
            if (!(in >> id >> h.available >> h.stage >> h.ticks) || id <= 0 || h.stage < -1 ||
                h.stage > 4 || h.ticks < 0 || h.ticks > 36000 || !next.hands.emplace(id, h).second)
                return false;
        }
        if (!(in >> n) || n < 0 || n > 2 * maxPlayers)
            return false;
        next.flights.resize(n);
        for (auto &g : next.flights)
            if (!(in >> g.owner >> g.age >> g.pos >> g.vel) || !next.hands.count(g.owner) ||
                g.age < 0 || g.age > 120 || !(g.pos.len() < 120000 && g.vel.len() < 5000))
                return false;
        std::string extra;
        if (in >> extra) {
            unsigned mask;
            if (extra != "RX" || !(in >> mask) || (n < 32 && (mask >> n)) || (in >> extra))
                return false;
            for (int i = 0; i < n; ++i)
                next.flights[i].rocket = mask & (1u << i);
        }
        *this = std::move(next);
        return true;
    }
};
} // namespace sa
