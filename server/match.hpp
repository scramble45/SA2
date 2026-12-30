#pragma once
#include "shared.hpp"
#include <map>
#include <queue>
#include <random>
namespace sa {
struct Navigation {
    struct Node {
        Vec pos;
        std::vector<int> edges;
    };
    std::vector<Node> nodes;
    explicit Navigation(const std::string &file) {
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line)) {
            Node n;
            std::istringstream row(line);
            if (!(row >> n.pos))
                continue;
            int i;
            while (row >> i)
                n.edges.push_back(i);
            nodes.push_back(n);
        }
        for (auto &n : nodes)
            for (int i : n.edges)
                if (i < 0 || size_t(i) >= nodes.size())
                    throw std::runtime_error("Invalid navigation edge");
    }
    int closest(Vec pos) const {
        float best = 1e20f;
        int idx = -1;
        for (size_t i = 0; i < nodes.size(); i++) {
            Vec d = nodes[i].pos - pos;
            float cost = d.dot(d);
            if (cost < best) {
                best = cost;
                idx = int(i);
            }
        }
        return idx;
    }
    // A shortest route in reverse order, popped as the bot reaches each waypoint.
    std::vector<Vec> path(Vec pos, Vec target) const {
        int start = closest(pos), end = closest(target);
        if (start < 0 || start == end)
            return {target};
        std::vector<int> prev(nodes.size(), -1);
        std::queue<int> q;
        q.push(start);
        prev[start] = start;
        while (!q.empty() && prev[end] < 0) {
            int i = q.front();
            q.pop();
            for (int k : nodes[i].edges)
                if (prev[k] < 0) {
                    prev[k] = i;
                    q.push(k);
                }
        }
        if (prev[end] < 0)
            return {};
        std::vector<Vec> route;
        for (int i = end; i != start; i = prev[i])
            route.push_back(nodes[i].pos);
        route.push_back(nodes[start].pos);
        return route;
    }
};
struct Fighter : Pawn {
    bool bot = false, active = true;
    Input action;
    int seen = 0;
    std::array<int, 3> magazines{}, spares{};
    bool trigger = false, transferred = false;
    int contacts = 0;
    float lastFloorZ = 0;
    std::vector<Vec> route;
};
struct Match {
    const World &world;
    const Navigation &nav;
    std::map<int, Fighter> players;
    int scores[2] = {}, ticks = 0, intermission = 0, limit, fill;
    std::mt19937 rng;
    std::string events;
    Match(const World &w, const Navigation &n, int goal = 100, int bots = 2)
        : world(w), nav(n), limit(goal), fill(bots), rng(1211) {}
    int balance() const {
        int delta = 0;
        for (auto &[id, p] : players)
            delta += p.team ? 1 : -1;
        return delta < 0 ? 1 : 0;
    }
    void spawn(Fighter &p) {
        auto &starts = world.starts[p.team];
        size_t first = rng() % starts.size();
        auto s = starts[first];
        for (size_t k = 0; k < starts.size(); ++k) {
            auto candidate = starts[(first + k) % starts.size()];
            bool free = true;
            for (auto &[id, other] : players)
                if (id != p.id && other.hp && (other.pos - candidate.pos).len() < 70)
                    free = false;
            if (free) {
                s = candidate;
                break;
            }
        }
        p.pos = s.pos;
        p.lastFloorZ = p.pos.z;
        p.yaw = s.yaw;
        p.pitch = 0;
        p.vel = {};
        p.ground = true;
        p.duck = false;
        p.weapon = M4A1;
        p.draw = 0;
        p.contacts = 0;
        p.trigger = p.heavy = p.emptyReload = p.transferred = false;
        for (int i = 0; i < 3; i++) {
            p.magazines[i] = loadout[i].capacity;
            p.spares[i] = loadout[i].reserve;
        }
        p.ammo = p.magazines[M4A1];
        p.reserve = p.spares[M4A1];
        p.hp = p.armor = 100;
        p.dead = p.reload = p.cool = 0;
        p.shield = 4.f;
        p.action = {p.seq, 0, p.yaw, 0};
        p.route.clear();
        p.seen = 0;
    }
    void add(int id, const std::string &name, bool bot = false) {
        int team = balance();
        Fighter &p = players[id];
        p.id = id;
        p.name = name;
        p.team = team;
        p.character = team;
        p.bot = bot;
        spawn(p);
    }
    void adjustBots() {
        int humans = 0;
        for (auto &[id, p] : players)
            if (!p.bot)
                humans++;
        if (!humans) {
            players.clear();
            return;
        }
        const int desired = std::max(humans, fill);
        while (int(players.size()) > desired) {
            auto it =
                std::find_if(players.begin(), players.end(), [](auto &x) { return x.second.bot; });
            if (it == players.end())
                break;
            players.erase(it);
        }
        for (int n = 0; int(players.size()) < desired; n++)
            if (!players.count(1000 + n))
                add(1000 + n, "AI-" + std::to_string(n + 1), true);
    }
    bool join(int id, const std::string &name, int character = -1) {
        if (character < -1 || character >= int(families.size()))
            return false;
        if (character >= 0) {
            int team = families[character].team;
            int ours = 0, theirs = 0;
            for (auto &[pid, t] : players)
                if (!t.bot) {
                    if (t.team == team)
                        ours++;
                    else
                        theirs++;
                }
            // Do not put both friends on the same side in a two-player match.
            if (ours > theirs || ours >= 8)
                character = -1;
        }
        // Humans take the next bot's team, keeping the teams balanced.
        for (auto it = players.begin(); it != players.end(); ++it)
            if (it->second.bot) {
                players.erase(it);
                break;
            }
        if (players.size() >= maxPlayers)
            return false;
        add(id, name);
        if (character >= 0) {
            auto &p = players.at(id);
            if (p.team != families[character].team) {
                p.team = families[character].team;
                spawn(p);
            }
            p.character = character;
        }
        adjustBots();
        return true;
    }
    void remove(int id) {
        players.erase(id);
        adjustBots();
    }
    void think(Fighter &p) {
        Fighter *target = nullptr;
        float best = 1e9;
        bool visible = false;
        for (auto &[id, t] : players) {
            if (!t.active || t.team == p.team || !t.hp)
                continue;
            Vec d = t.eye() - Vec{0, 0, 16} - p.eye();
            float dist = d.len();
            bool see = world.trace(p.eye(), d.unit(), dist) >= dist;
            float cost = dist + (see ? 0 : 10000);
            if (cost < best) {
                target = &t;
                best = cost;
                visible = see;
            }
        }
        auto &a = p.action;
        a.keys = 0;
        if (!target)
            return;
        if (visible) {
            p.seen++;
            p.route.clear();
            Vec d = target->eye() - Vec{0, 0, 14} - p.eye();
            a.yaw = std::atan2(d.y, d.x) + .025f * std::sin(ticks * .046f);
            a.pitch = std::atan2(d.z, std::hypot(d.x, d.y)) + .014f * std::cos(ticks * .033f);
            if (p.seen > 36 && ticks % 93 < 35)
                a.keys |= Fire;
            if (d.len() > 1200)
                a.keys |= Forward;
            return;
        }
        p.seen = 0;
        if (p.ammo < 10)
            a.keys |= Reload;
        if (p.route.empty() || ticks % 180 == 0)
            p.route = nav.path(p.pos, target->pos);
        while (!p.route.empty() &&
               std::hypot(p.route.back().x - p.pos.x, p.route.back().y - p.pos.y) < 8)
            p.route.pop_back();
        if (p.route.empty())
            return;
        Vec d = p.route.back() - p.pos;
        a.yaw = std::atan2(d.y, d.x);
        a.pitch = 0;
        a.keys |= Forward;
    }
    void fire(Fighter &p) {
        p.ammo--;
        p.shots++;
        p.cool += loadout[p.weapon].interval;
        p.shield = 0;
        hit(p, look(p.yaw, p.pitch));
    }
    static void hurt(Fighter &p, int damage) {
        if (!p.hp || p.shield > 0)
            return;
        p.hp = std::max(0, p.hp - damage);
        if (!p.hp) {
            p.dead = autoRespawnDelay;
            p.deaths++;
        }
    }
    void move(Fighter &p) const {
        if (p.ground)
            p.lastFloorZ = p.pos.z;
        Movement motion = world.move(p, p.action);
        if (motion == Movement::Climbing) {
            // A jump off a ladder starts its drop at the last occupied rung.
            p.lastFloorZ = p.pos.z;
        } else if (motion == Movement::Grounded) {
            // SA2Pawn.TakeFallingDamage compares the last floor to the landing,
            // excluding the height gained from jumping. SA2DmgType_Fell #7
            // bypasses armor. No shooter, hit event, team credit or kill award.
            float drop = p.lastFloorZ - p.pos.z;
            if (drop >= 310 && !world.inWater(p))
                hurt(p, int(5 + 195 * (drop - 310) / 490));
            p.lastFloorZ = p.pos.z;
        }
    }
    bool hit(Fighter &p, Vec dir) {
        Vec o = p.eye();
        float best = world.trace(o, dir, loadout[p.weapon].reach);
        Fighter *victim = nullptr;
        float weight = 0;
        for (auto &[id, t] : players) {
            if (!t.active || t.team == p.team || !t.hp || t.shield > 0)
                continue;
            float h = t.height();
            auto zone = [&](float radius, float bottom, float top, float factor) {
                Box b{t.pos + Vec{-radius, -radius, bottom}, t.pos + Vec{radius, radius, top}};
                float f = b.ray(o, dir, best);
                if (f < best) {
                    victim = &t;
                    weight = factor;
                    best = f;
                }
            };
            zone(13, h - 25, h, 2.1f);
            zone(22, h * .43f, h - 25, 1);
            zone(16, 0, h * .43f, .3f);
        }
        if (!victim)
            return false;
        auto &t = *victim;
        float base = p.heavy ? 250 : loadout[p.weapon].damage;
        int damage = std::lround(base * weight * std::uniform_real_distribution<float>(.8f, 1.2f)(rng));
        if (weight == 1) {
            int absorbed =
                std::min(t.armor, int(damage * std::uniform_real_distribution<float>(.60f, .70f)(rng)));
            t.armor -= absorbed;
            damage -= absorbed;
        }
        hurt(t, damage);
        p.hits++;
        events +=
            HitEvent{p.id, t.id, p.weapon, weight > 1 || !t.hp, o + dir * best, dir, weight > 1, !t.hp}
                .line();
        if (!t.hp) {
            p.kills++;
            scores[p.team]++;
            events += "K " + p.name + " " + t.name + " " + (weight > 1 ? "1" : "0") + " " +
                      std::to_string(p.weapon) + " " + std::to_string(t.id) + " " +
                      std::to_string(dir.x) + " " + std::to_string(dir.y) + " " +
                      std::to_string(dir.z) + "\n";
            if (scores[p.team] >= limit)
                intermission = 360;
        }
        return true;
    }
    void select(Fighter &p, int slot) {
        p.magazines[p.weapon] = p.ammo;
        p.spares[p.weapon] = p.reserve;
        p.weapon = slot;
        p.ammo = p.magazines[slot];
        p.reserve = p.spares[slot];
        p.cool = p.reload = 0;
        p.contacts = 0;
        p.heavy = p.transferred = p.emptyReload = p.trigger = false;
        p.draw = loadout[slot].swap;
        if (!p.ammo && p.reserve) {
            p.draw = 0;
            p.emptyReload = true;
            p.reload = loadout[slot].reload;
        }
    }
    void attack(Fighter &p) {
        int keys = p.action.keys;
        int want = ((keys & SelectMask) >> 9) - 1;
        if (want >= 0 && want != p.weapon) {
            select(p, want);
            return;
        }
        if (p.draw > 0) {
            p.draw = std::max(0.f, p.draw - dt);
            return;
        }
        auto &item = loadout[p.weapon];
        p.cool = std::max(-dt + .00001f, p.cool - dt);
        if (p.weapon == Gurkha) {
            if (p.contacts > 0) {
                float elapsed = (p.heavy ? 1.08f : item.interval) - p.cool;
                float contact = p.heavy ? .45f : p.contacts == 2 ? .25996f : .85996f;
                if (elapsed >= contact) {
                    p.contacts--;
                    for (float angle : {0.f, -12.5f, -2.5f, 2.5f}) {
                        float shift = angle * pi / 180;
                        if (hit(p,
                                look(p.yaw + (p.heavy ? 0 : shift), p.pitch - (p.heavy ? shift : 0))))
                            break;
                    }
                }
            }
            if (p.cool <= 0 && (keys & (Fire | Alternate))) {
                p.heavy = keys & Alternate;
                p.contacts = p.heavy ? 1 : 2;
                p.cool = p.heavy ? 1.08f : item.interval;
                p.shots++;
                p.shield = 0;
            }
            return;
        }
        bool pressed = (keys & Fire) && (!p.trigger || p.weapon == M4A1);
        p.trigger = keys & Fire;
        if (p.reload > 0) {
            p.reload = std::max(0.f, p.reload - dt);
            float mark = p.emptyReload ? item.emptyNotify : item.partialNotify;
            if (!p.transferred && item.reload - p.reload >= mark) {
                int n = std::min(item.capacity - p.ammo, p.reserve);
                p.ammo += n;
                p.reserve -= n;
                p.transferred = true;
            }
        } else if (((keys & Reload) || !p.ammo) && p.ammo < item.capacity && p.reserve) {
            p.reload = item.reload;
            p.emptyReload = !p.ammo;
            p.transferred = false;
        } else if (pressed && p.ammo && p.cool <= 0)
            fire(p);
    }
    void tick() {
        ticks++;
        if (intermission) {
            if (--intermission == 0) {
                scores[0] = scores[1] = ticks = 0;
                for (auto &[id, p] : players) {
                    p.kills = p.deaths = 0;
                    spawn(p);
                }
            }
            return;
        }
        for (auto &[id, p] : players) {
            if (!p.active)
                continue;
            if (!p.hp) {
                p.dead -= dt;
                // Friends matches waive the account points charge. The server
                // still enforces the original delay, including on repeated taps.
                if (p.dead <= 0 || ((p.action.keys & Respawn) &&
                                    p.dead <= autoRespawnDelay - quickRespawnDelay + .0001f))
                    spawn(p);
                continue;
            }
            if (p.bot)
                think(p);
            move(p);
            if (!p.hp)
                continue;
            if (p.pos.z < world.minHeight || p.pos.z > world.maxHeight) {
                spawn(p);
                continue;
            }
            p.shield = std::max(0.f, p.shield - dt);
            attack(p);
            if (intermission)
                break;
        }
        if (ticks >= 600 * 60)
            intermission = 360;
    }
    std::string snapshot() const {
        std::ostringstream out;
        out << std::fixed << std::setprecision(4) << "S " << ticks << ' ' << scores[0] << ' '
            << scores[1] << ' ' << limit << ' ' << intermission << ' ' << players.size();
        for (auto &[id, p] : players)
            out << ' ' << static_cast<const Pawn &>(p);
        return out.str() + "\n";
    }
};
} // namespace sa
