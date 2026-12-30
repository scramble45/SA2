#pragma once
#include "bomb_sites.hpp"
#include <map>

namespace sa {
// One authoritative simulation step per tick. Only include active combatants.
struct BombRound {
    enum Result { Playing, RedElimination, BlueElimination, Timeout, Exploded, Defused };
    enum Kit { NoKit, Standard, Tech };
    struct Actor {
        const Pawn &pawn;
        Kit kit;
        bool holding;
        bool bot = false;
    };
    struct Action {
        int ticks = 0;
        Kit kit = NoKit;
    };
    static constexpr int roundTicks = 140 * 60, fuseTicks = 40 * 60;
    int remaining = roundTicks, fuse = 0, planter = -1, defuser = -1;
    Result result = Playing;
    std::optional<BombSites::Placement> planted;
    std::map<int, Action> actions;
    int winner() const {
        if (result == Playing)
            return -1;
        return result == RedElimination || result == Exploded ? 0 : 1;
    }
    static int duration(Kit kit, bool defusing) {
        // SA2TeamBombGamePlayerController.GetBombDefuseTime uses the game
        // default without a kit and subtracts 0.25 seconds on a server.
        return (kit == Standard ? 7 : 5) * 60 - (defusing ? 15 : 0);
    }
    bool aimed(const World &world, const Pawn &p) const {
        if (!planted)
            return false;
        // Approximate C4_Pivot with its scaled local bounds in the surface frame.
        const auto &b = *planted;
        Vec delta = p.eye() - b.point;
        auto local = [&](Vec v) -> Vec {
            return {v.dot(b.axis), v.dot(b.side), v.dot(b.normal)};
        };
        Vec dir = look(p.yaw, p.pitch);
        Box target{{-28.923f, -23.061f, -3.381f}, {26.24f, 22.824f, 6.522f}};
        float distance = target.ray(local(delta), local(dir), 101);
        return distance <= 100 && world.trace(p.eye(), dir, 101) >= distance;
    }
    void finish(Result value) {
        result = value;
        actions.clear();
    }
    void step(const World &world, const BombSites &sites, const std::vector<Actor> &actors) {
        if (result != Playing || actors.empty())
            return;
        bool alive[2] = {};
        int humans = 0;
        for (auto &a : actors) {
            humans += !a.bot;
            if (a.pawn.hp > 0)
                alive[a.pawn.team] = true;
        }
        // Before a plant, simultaneous elimination goes to blue. After a
        // plant, red need not survive and blue must finish the defuse.
        if (!planted && humans != 1 && !alive[0])
            return finish(BlueElimination);
        if ((planted || humans != 1) && !alive[1])
            return finish(RedElimination);
        if (planted && --fuse == 0)
            return finish(Exploded);
        std::map<int, Action> next;
        for (auto &a : actors) {
            const Pawn &p = a.pawn;
            if (!a.holding || p.hp <= 0 || p.team != (planted ? 1 : 0))
                continue;
            if (planted) {
                if (!aimed(world, p))
                    continue;
            } else if (a.kit == NoKit || !p.ground || p.vel.dot(p.vel) > 0 ||
                       sites.locate(p) == BombSites::None ||
                       world.trace(p.eye(), look(p.yaw, p.pitch), 100) >= 100) {
                continue;
            }
            auto old = actions.find(p.id);
            int ticks = old != actions.end() && old->second.kit == a.kit ? old->second.ticks + 1 : 1;
            if (ticks < duration(a.kit, planted.has_value())) {
                next.emplace(p.id, Action{ticks, a.kit});
            } else if (planted) {
                defuser = p.id;
                return finish(Defused);
            } else if (auto hit = sites.placement(world, p)) {
                planted = hit;
                planter = p.id;
                fuse = fuseTicks;
                actions.clear();
                return;
            }
        }
        actions.swap(next);
        if (!planted && --remaining == 0)
            finish(Timeout);
    }
};
} // namespace sa
