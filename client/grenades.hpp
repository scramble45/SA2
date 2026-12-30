#pragma once
#include "shared.hpp"
#include <map>

namespace sa {
struct GrenadeState {
    struct Hand {
        bool available = false;
        int stage = -1, ticks = 0;
    };
    struct Flight {
        int owner, age;
        Vec pos, vel;
        Vec sample(float elapsed) const {
            float t = std::clamp(elapsed, 0.f, .05f);
            return pos + vel * t;
        }
    };
    struct Event {
        int tick, kind, owner, victim;
        Vec pos;
        bool read(std::istream &in) {
            std::string extra;
            return (in >> tick >> kind >> owner >> victim >> pos) && tick >= 0 && kind >= 0 &&
                   kind <= 4 && owner > 0 && victim >= 0 && (kind >= 3) == (victim != 0) &&
                   pos.len() < 120000 && !(in >> extra);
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
        if (in >> extra)
            return false;
        *this = std::move(next);
        return true;
    }
};
} // namespace sa
