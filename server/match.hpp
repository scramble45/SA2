#pragma once
#include "grenade.hpp"
#include "bomb_round.hpp"
#include "awards.hpp"
#include "hit_nodes.hpp"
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
    KillAwards awards;
    BombRound::Kit kit = BombRound::Standard;
    unsigned killFlags = 0;
    HitSkeleton::Pose pose;
    // 200 ms of server poses, scoped to one life. The client can only
    // select a recent time. World geometry and damage stay authoritative.
    struct Frame {
        int tick = -1;
        Vec position;
        HitGeometry::Centers nodes;
    };
    static constexpr int maxRewind = 12;
    std::array<Frame, maxRewind + 1> history{};
    const Frame *atTick(int tick, int now) const {
        if (tick < 0 || tick >= now || now - tick > maxRewind)
            return nullptr;
        const Frame &f = history[tick % history.size()];
        return f.tick == tick ? &f : nullptr;
    }
    G400Hand grenade;
    bool holdingG400 = false, hasG400 = true;
    int seen = 0;
    std::array<int, 3> magazines{}, spares{};
    bool trigger = false, transferred = false, pendingReload = false, jumped = false;
    WeaponSpread spread;
    float verticalSpread = 0, spreadSign = 1;
    float armorFraction = 0;
    int contacts = 0, desiredZoom = 0, zoomTick = -100;
    bool scopePressed = false;
    float lastFloorZ = 0;
    int landing = 0;
    std::vector<Vec> route, flybys;
    bool canAimSight() const {
        return hp && supportsSight() && weapon == M4A1 && !draw && !reload && !holdingG400 &&
               (signalClip < 0 || signalAge >= 1.5f);
    }
    void setSight(int mode) {
        sight = !supportsSight() ? 0 : mode == 2 && !canAimSight() ? 1 : mode;
    }
    void lowerSight() {
        if (sight == 2)
            sight = 1;
    }
    void handSignal(int code) {
        // Go, backup, no, OK, hold. The fourth radio menu is voice only.
        static constexpr int commands[] = {0,1,1,1,4,0, 0,0,1,1,3,3, 3,0,2,3,2,2};
        if (code < 0 || code >= 18 || signalClip >= 0 || !hp || draw > 0 || reload > 0 ||
            cool > 0 || (holdingG400 && grenade.stage != G400Hand::Ready))
            return;
        lowerSight();
        signalClip = 10 * movementGroup(holdingG400) + 2 * commands[code] + duck;
        signalAge = 0;
    }
    void resetWeapon() {
        lowerSight();
        signalClip = -1;
        zoom = desiredZoom = 0;
        scopedShot = 0;
        zoomTick = -100;
        scopePressed = false;
        shell = Insert;
        contacts = 0;
        trigger = heavy = emptyReload = transferred = pendingReload = false;
        draw = reload = cool = 0;
        spread = {};
        verticalSpread = 0;
        spreadSign = 1;
    }
    // SA2Pawn keeps floating-point AP. The HUD and the wire show its integer part.
    void setArmor(float value) {
        value = std::max(0.f, value);
        armor = int(value);
        armorFraction = value - armor;
    }
    float armorPoint() const { return armor + armorFraction; }
};
struct Match {
    const World &world;
    const Navigation &nav;
    HitTables *hitTables = nullptr;
    std::map<int, Fighter> players;
    int scores[2] = {}, ticks = 0, intermission = 0, limit, fill;
    static constexpr int objectiveUse = 1 << 14;
    std::optional<BombSites> sites;
    BombRound objective;
    int roundPause = 0;
    int roundNumber() const { return scores[0] + scores[1] + (objective.winner() < 0); }
    void enableBomb(BombSites data) {
        if (!players.empty() || (data.zones[0].empty() && data.zones[1].empty()))
            throw std::runtime_error("Bomb mode requires an empty room and a site");
        sites = std::move(data);
        limit = 5; // SA2ServerDev.InGame3Supply
    }
    std::mt19937 rng, awardRandom{726};
    bool firstBlood = false;
    std::string events;
    std::vector<G400> grenades;
    struct WorldImpact {
        Vec point, direction;
        float distance;
        int swing = -1, owner = 0;
    };
    std::vector<WorldImpact> worldImpacts;
    // One tick of notifications, separate from the legacy three-weapon feed.
    struct GrenadeEvent {
        enum Kind { Throw, Bounce, Explode, Damage, Kill } kind;
        int owner;
        Vec pos;
        int victim = 0, damage = 0;
        bool rocket = false;
    };
    std::vector<GrenadeEvent> grenadeEvents;
    Match(const World &w, const Navigation &n, int goal = 100, int bots = 2)
        : world(w), nav(n), limit(goal), fill(bots), rng(1211) {}
    int balance() const {
        int delta = 0;
        for (auto &[id, p] : players)
            delta += p.team ? 1 : -1;
        return delta < 0 ? 1 : 0;
    }
    void spawn(Fighter &p) {
        p.pose = {};
        p.history = {};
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
        p.duck = p.jumped = false;
        p.weapon = M4A1;
        p.hasG400 = true;
        p.holdingG400 = false;
        p.grenade = {};
        p.resetWeapon();
        for (int i = 0; i < 3; i++) {
            p.magazines[i] = p.item(i).capacity;
            p.spares[i] = p.item(i).reserve;
        }
        p.ammo = p.magazines[M4A1];
        p.reserve = p.spares[M4A1];
        p.hp = 100;
        p.setArmor(100);
        p.dead = 0;
        p.shield = sites ? 0.f : 4.f;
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
            grenades.clear();
            return;
        }
        const int desired = std::max(humans, fill);
        while (int(players.size()) > desired) {
            auto it =
                std::find_if(players.begin(), players.end(), [](auto &x) { return x.second.bot; });
            if (it == players.end())
                break;
            eraseFighter(it->first);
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
                eraseFighter(it->first);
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
    void eraseFighter(int id) {
        // RevengeTargetPRI identifies a player, not a reusable bot slot.
        for (auto &[pid, p] : players)
            if (p.awards.revenge == id)
                p.awards.revenge = -1;
        grenades.erase(std::remove_if(grenades.begin(), grenades.end(),
                                      [id](const G400 &g) { return g.owner == id; }), grenades.end());
        objective.actions.erase(id);
        players.erase(id);
    }
    void remove(int id) {
        eraseFighter(id);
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
            bool see = world.shotTrace(p.eye(), d.unit(), dist) >= dist;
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
    Vec shotDirection(Fighter &p) {
        // SA2Weapon.AddSpread alternates vertical drift on wide bursts.
        float n = p.spread.width(p);
        auto random = [&](float low, float high) {
            return std::uniform_real_distribution<float>(low, high)(rng);
        };
        float x = random(-n, n), y;
        if (n > 25) {
            float limit = p.spreadProfile().verticalLimit;
            if (std::abs(p.verticalSpread) > limit) {
                p.spreadSign *= -1;
                p.verticalSpread = std::copysign(limit, p.verticalSpread);
            }
            p.verticalSpread += p.spreadSign * n / random(1.5f, 3.f);
            y = p.verticalSpread * random(.9f, 1.1f);
        } else {
            p.spreadSign = 1;
            p.verticalSpread = 0;
            y = random(-n, n);
        }
        Vec right{-std::sin(p.yaw), std::cos(p.yaw), 0};
        Vec up = look(p.yaw, p.pitch + pi / 2);
        return (look(p.yaw, p.pitch) + right * (.001f * x) + up * (.001f * y)).unit();
    }
    // SA2WeaponAttachment uses an eye-derived direction but passes the pawn
    // center as the ray origin. CheckBulletWhip traces to the closest point
    // on that forward ray, independently of the impact distance.
    void bulletWhip(const Fighter &shooter, Vec direction) {
        if (shooter.weapon == Gurkha)
            return;
        Vec origin = shooter.pos + Vec{0, 0, shooter.height() * .5f};
        for (auto &[id, listener] : players) {
            if (!listener.active || !listener.hp || listener.bot || listener.team == shooter.team)
                continue;
            Vec ear = listener.pos + Vec{0, 0, listener.height() * .5f + 44};
            float forward = (ear - origin).dot(direction);
            if (forward < .000001f)
                continue;
            Vec offset = direction * forward - (ear - origin);
            if (offset.dot(offset) < 100 * 100 && world.shotTrace(origin, direction, forward) >= forward)
                listener.flybys.push_back(offset);
        }
    }
    void fire(Fighter &p) {
        p.scopedShot = p.sniper() && p.zoom;
        p.ammo--;
        p.shots++;
        p.cool += p.item().interval;
        p.shield = 0;
        p.spread.fired = true;
        if (p.weapon == M4A1 && p.actionType() == FireAction::Launcher) {
            auto &rocket = grenades.emplace_back(p, 0);
            rocket.rocket = true;
            return;
        }
        int pellets = p.pump() ? primaries[p.primary - 1].pellets : 1;
        for (int i = 0; i < pellets; ++i) {
            Vec direction = shotDirection(p);
            if (!i)
                bulletWhip(p, direction);
            std::vector<Impact> contacts;
            auto impact = traceShot(p, direction, true, p.sniper() ? &contacts : nullptr);
            if (!impact.target && impact.distance < p.item().reach)
                worldImpacts.push_back({p.eye() + direction * impact.distance, direction, impact.distance});
            if (contacts.empty())
                applyHit(p, direction, impact);
            else
                for (const auto &contact : contacts)
                    if (!applyHit(p, direction, contact))
                        break; // A teammate or protected pawn stops the round.
        }
    }
    static void hurt(Fighter &p, int damage) {
        if (!p.hp || p.shield > 0)
            return;
        p.hp = std::max(0, p.hp - damage);
        if (!p.hp) {
            p.lowerSight();
            p.dead = autoRespawnDelay;
            p.deaths++;
            p.awards.died();
        }
    }
    void move(Fighter &p) const {
        if (p.ground)
            p.lastFloorZ = p.pos.z;
        bool takeoff = (p.action.keys & Jump) && world.canJump(p);
        float impactSpeed = -(p.vel.z + gravityZ * dt);
        Movement motion = world.move(p, p.action);
        p.jumped = motion == Movement::Falling && (p.jumped || takeoff);
        p.spread.update(p, p.action.keys, p.jumped || motion == Movement::Climbing);
        if (motion == Movement::Climbing) {
            // A jump off a ladder starts its drop at the last occupied rung.
            p.lastFloorZ = p.pos.z;
        } else if (motion == Movement::Grounded) {
            // SA2Pawn.TakeFallingDamage compares the last floor to the landing,
            // excluding the height gained from jumping. SA2DmgType_Fell #7
            // bypasses armor. No shooter, hit event, team credit or kill award.
            float drop = p.lastFloorZ - p.pos.z;
            if (drop >= 310 && !world.inWater(p)) {
                p.landing = impactSpeed > 2000 ? 3 : impactSpeed > 1000 ? 2 : 1;
                hurt(p, int(5 + 195 * (drop - 310) / 490));
            }
            p.lastFloorZ = p.pos.z;
        }
    }
    struct Impact {
        Fighter *target;
        float distance, weight;
        int location = 0;
        bool through = false;
        int node = -1;
    };
    void sampleHitPose(Fighter &p) {
        if (hitTables) {
            hitTables->forPawn(p).sample(p.pose, p, ticks * dt, world,
                                         p.holdingG400 ? int(p.grenade.stage) : -1,
                                         p.grenade.ticks * dt);
            p.history[ticks % p.history.size()] = {ticks, p.pos, p.pose};
        }
    }
    Impact traceShot(const Fighter &p, Vec dir, bool emitCover = false,
                     std::vector<Impact> *contacts = nullptr) {
        Vec o = p.eye();
        Impact best{nullptr, p.item().reach, 0};
        // TraceComponent in SA2Weapon tests the opposite side of the entire
        // component, including disjoint pieces and diagonal collision slices.
        struct Span { float entry, exit, limit; };
        std::map<int, Span> components;
        if (p.weapon == Gurkha || world.cover.size() != world.boxes.size()) {
            best.distance = world.shotTrace(o, dir, best.distance);
        } else {
            for (size_t i = 0; i < world.boxes.size(); ++i) {
                const auto &box = world.boxes[i];
                auto material = world.cover[i];
                if (material.detailed)
                    continue;
                if (!material.component) {
                    best.distance = box.ray(o, dir, best.distance);
                    continue;
                }
                float exit = 0;
                float entry = box.ray(o, dir, 1e9f, &exit);
                if (entry == 1e9f)
                    continue;
                auto &span = components.try_emplace(material.component,
                    Span{entry, exit, material.thickness}).first->second;
                span.entry = std::min(span.entry, entry);
                span.exit = std::max(span.exit, exit);
            }
            for (auto &[id, span] : components)
                if (span.exit - span.entry >= span.limit)
                    best.distance = std::min(best.distance, span.entry);
            best.distance = world.traceSurfaces(o, dir, best.distance);
        }
        // Find at most one contact per pawn, bounded by the first solid
        // surface. For a sniper round collect all contacts before damage
        // changes any poses, then resolve in distance order, never ID order.
        for (auto &[id, t] : players) {
            if (!t.active || id == p.id || !t.hp)
                continue;
            Impact candidate{nullptr, best.distance, 0};
            if (hitTables) {
                if (!t.pose.ready)
                    sampleHitPose(t);
                float distance = best.distance;
                const auto &geometry = hitTables->forPawn(t);
                auto *frame = p.bot || p.weapon == Gurkha ? nullptr : t.atTick(p.action.viewTick, ticks);
                const auto &nodes = frame ? frame->nodes : static_cast<const HitGeometry::Centers &>(t.pose);
                Vec origin = o - (frame ? frame->position : t.pos);
                if (auto *node = geometry.trace(nodes, origin, dir, distance))
                    candidate = {&t, distance, node->factor, node->location, false,
                                 int(node - geometry.nodes.data())};
            } else {
                float h = t.height();
                auto zone = [&](float radius, float bottom, float top, float factor) {
                    Box b{t.pos + Vec{-radius, -radius, bottom}, t.pos + Vec{radius, radius, top}};
                    float f = b.ray(o, dir, candidate.distance);
                    if (f < candidate.distance)
                        candidate = {&t, f, factor, factor == 1 ? 2 : factor > 1 ? 1 : 4};
                };
                zone(13, h - 25, h, 2.1f);
                zone(22, h * .43f, h - 25, 1);
                zone(16, 0, h * .43f, .3f);
            }
            if (candidate.target) {
                if (contacts)
                    contacts->push_back(candidate);
                else
                    best = candidate;
            }
        }
        if (contacts && !contacts->empty()) {
            std::stable_sort(contacts->begin(), contacts->end(), [](const Impact &a, const Impact &b) {
                return a.distance < b.distance;
            });
            best = contacts->front();
        }
        float stop = best.distance;
        if (contacts)
            for (const auto &contact : *contacts) {
                stop = contact.distance;
                if (contact.target->team == p.team || contact.target->shield > 0)
                    break;
            }
        if (!components.empty()) {
            std::vector<float> entries;
            for (auto &[id, span] : components)
                if (span.entry < stop)
                    entries.push_back(span.entry);
            if (!entries.empty()) {
                float first = *std::min_element(entries.begin(), entries.end());
                best.through = first < best.distance;
                if (contacts)
                    for (auto &contact : *contacts)
                        contact.through = first < contact.distance;
            }
            if (!emitCover)
                return best;
            std::sort(entries.begin(), entries.end());
            for (float distance : entries)
                worldImpacts.push_back({o + dir * distance, dir, distance});
        }
        return best;
    }
    bool hit(Fighter &p, Vec dir) { return applyHit(p, dir, traceShot(p, dir)); }
    void creditKill(Fighter &killer, Fighter &victim, bool head = false, bool through = false,
                    bool knife = false) {
        victim.awards.revenge = killer.id;
        killer.killFlags |= killer.awards.score(ticks, victim.id, !firstBlood, head, knife, through,
                                               (awardRandom() & 1) != 0);
        firstBlood = true;
        ++killer.kills;
        // SA2TeamGame.ScoreKill locks both team scores at the first goal.
        // The rest of this tick can still award individual grenade kills.
        if (!sites && !intermission && ++scores[killer.team] >= limit)
            intermission = 360;
    }
    bool applyHit(Fighter &p, Vec dir, Impact impact) {
        if (!p.hp || !impact.target || !impact.target->hp || impact.target->team == p.team ||
            impact.target->shield > 0)
            return false;
        auto &t = *impact.target;
        float weight = impact.weight;
        float base = p.heavy ? blades[p.melee].heavyDamage : p.item().damage;
        float roll = .8f + std::uniform_real_distribution<float>(0, .4f)(rng);
        int damage = int(base * (roll * weight));
        // SA2Pawn.AdjustDamage caps the roll at 100, even if the last
        // fraction of an armor point is all that is left. Gurkha bypasses AP.
        if (p.weapon != Gurkha && impact.location == 2)
            damage = absorb(t, damage);
        int lost = std::min(t.hp, damage);
        hurt(t, damage);
        p.hits++;
        Vec point = p.eye() + dir * impact.distance;
        bool head = weight > 1;
        events += HitEvent{p.id, t.id, p.weapon, head || !t.hp, point, dir, head, !t.hp, lost, impact.node}.line();
        if (!t.hp) {
            creditKill(p, t, head, impact.through, p.weapon == Gurkha);
            if (p.sniper() && p.zoom && ticks - p.zoomTick < 6)
                p.killFlags |= KillAwards::bit(KillAwards::FlashZoom);
            events += "K " + p.name + " " + t.name + " " + (head ? "1" : "0") + " " +
                      std::to_string(p.weapon) + " " + std::to_string(t.id) + " " +
                      std::to_string(dir.x) + " " + std::to_string(dir.y) + " " +
                      std::to_string(dir.z) + (impact.through ? " Wall\n" : "\n");
        }
        return true;
    }
    int absorb(Fighter &target, int damage) {
        if (target.armorPoint() <= 0 || damage <= 0)
            return damage;
        float ratio = std::uniform_real_distribution<float>(.6f, .7f)(rng);
        float absorbed = std::min(100.f, damage * ratio);
        target.setArmor(target.armorPoint() - absorbed);
        return damage - int(absorbed);
    }
    void detonate(const G400 &g) {
        grenadeEvents.push_back({GrenadeEvent::Explode, g.owner, g.pos, 0, 0, g.rocket});
        auto shooter = players.find(g.owner);
        if (shooter == players.end())
            return;
        auto applyBlast = [&](Fighter &target) {
            if (!target.active || target.shield > 0)
                return;
            int damage = int(g.damage(world, target));
            if (!damage)
                return;
            int before = target.hp;
            // SA2Pawn.TakeRadiusDamage and G400_DmgType.DoubleRadiusDamage.
            for (int pass = 0; pass < (g.rocket ? 1 : 2) && target.hp; ++pass)
                hurt(target, absorb(target, damage));
            grenadeEvents.push_back({target.hp ? GrenadeEvent::Damage : GrenadeEvent::Kill,
                                     g.owner, g.pos, target.id, before - target.hp, g.rocket});
            if (target.id == g.owner)
                return;
            ++shooter->second.hits;
            if (!target.hp)
                creditKill(shooter->second, target);
        };
        // A single blast can also kill its owner. Credit the whole group
        // before died() clears the streak, independent of player ID order.
        for (auto &[id, target] : players)
            if (id != g.owner)
                applyBlast(target);
        applyBlast(shooter->second);
    }
    void advanceGrenades() {
        if (grenades.empty())
            return;
        std::vector<const Pawn *> bodies;
        for (const auto &[id, p] : players)
            if (p.active && p.hp)
                bodies.push_back(&p);
        for (auto it = grenades.begin(); it != grenades.end();) {
            if (it->step(world, bodies)) {
                detonate(*it);
                it = grenades.erase(it);
            } else {
                if (it->bounced)
                    grenadeEvents.push_back({GrenadeEvent::Bounce, it->owner, it->contactPoint});
                ++it;
            }
        }
    }
    void select(Fighter &p, int slot) {
        p.magazines[p.weapon] = p.ammo;
        p.spares[p.weapon] = p.reserve;
        p.weapon = slot;
        p.ammo = p.magazines[slot];
        p.reserve = p.spares[slot];
        p.resetWeapon();
        p.draw = p.item(slot).swap;
        if (!p.ammo && p.reserve) {
            p.draw = 0;
            p.emptyReload = true;
            if (p.pump())
                p.shell = Pawn::Open;
            p.reload = p.reloadDuration();
        }
    }
    void attack(Fighter &p) {
        int keys = p.action.keys;
        int want = ((keys & SelectMask) >> 9) - 1;
        if (p.hasG400 && !p.holdingG400 && (keys & SelectG400)) {
            p.resetWeapon();
            p.holdingG400 = true;
            p.grenade = {};
        }
        if (p.holdingG400) {
            auto &hand = p.grenade;
            if (!(keys & SelectG400) && hand.stage <= G400Hand::Ready) {
                p.holdingG400 = false;
                select(p, want >= 0 ? want : p.weapon);
                return;
            }
            if (hand.step(keys & Fire)) {
                p.hasG400 = false;
                p.shield = 0;
                grenades.emplace_back(p, keys);
                grenadeEvents.push_back({GrenadeEvent::Throw, p.id, p.eye()});
            }
            if (hand.stage == G400Hand::Spent) {
                p.holdingG400 = false;
                select(p, want >= 0 ? want : p.weapon);
            }
            return;
        }
        if (keys & SelectG400)
            return; // A stale grenade selection must never discharge the previous gun.
        if (want >= 0 && want != p.weapon) {
            select(p, want);
            return;
        }
        if (p.sniper()) {
            if ((keys & Alternate) && !p.scopePressed)
                p.desiredZoom = (p.desiredZoom + 1) % p.zoomStates();
            p.scopePressed = keys & Alternate;
        }
        if (p.draw > 0) {
            p.draw = std::max(0.f, p.draw - dt);
            if (p.draw > 0)
                return;
        }
        auto &item = p.item();
        // Carry only the fractional overshoot of a running timer into the
        // next automatic shot. An idle weapon starts a full interval.
        p.cool = p.cool > 0 ? p.cool - dt : 0;
        if (p.weapon == Gurkha) {
            if (p.contacts > 0) {
                float elapsed = p.strikeDuration() - p.cool;
                auto &blade = blades[p.melee];
                float contact = p.heavy ? blade.heavyContact :
                                !p.melee && p.contacts == 1 ? .85996f : blade.contact;
                if (elapsed >= contact) {
                    p.contacts--;
                    // Each contact samples its base aim once before the four
                    // SA2WeapMelee.MakeWeaponSpreadForTrace alternatives.
                    Vec base = shotDirection(p);
                    float yaw = std::atan2(base.y, base.x);
                    float pitch = std::atan2(base.z, std::hypot(base.x, base.y));
                    WorldImpact wall{};
                    for (float angle : {0.f, -12.5f, -2.5f, 2.5f}) {
                        float shift = angle * pi / 180;
                        Vec dir = look(yaw + (p.heavy ? 0 : shift), pitch - (p.heavy ? shift : 0));
                        Impact impact = traceShot(p, dir);
                        if (impact.target) {
                            applyHit(p, dir, impact);
                            wall.swing = -1;
                            break;
                        }
                        // Keep the first scenery candidate unless a later ray hits a pawn.
                        if (wall.swing < 0 && impact.distance < item.reach)
                            wall = {p.eye() + dir * impact.distance, dir, impact.distance,
                                    p.heavy ? 2 : p.melee ? 0 : 1 - p.contacts, p.id};
                    }
                    if (wall.swing >= 0)
                        worldImpacts.push_back(wall);
                }
            }
            if (p.cool <= 0 && (keys & (Fire | Alternate))) {
                p.heavy = keys & Alternate;
                p.contacts = p.heavy || p.melee ? 1 : 2;
                p.cool = p.strikeDuration();
                p.shots++;
                p.shield = 0;
            }
            return;
        }
        if (p.reload > 0) {
            p.reload = std::max(0.f, p.reload - dt);
            float mark = p.emptyReload ? item.emptyNotify : item.partialNotify;
            if (!p.transferred && p.shell == Pawn::Insert && p.reloadDuration() - p.reload >= mark) {
                int n = std::min(p.pump() ? 1 : item.capacity - p.ammo, p.reserve);
                p.ammo += n;
                if (p.weapon != M4A1 || p.actionType() != FireAction::Launcher)
                    p.reserve -= n;
                p.transferred = true;
            }
            if (p.pump() && p.shell != Pawn::Close) {
                bool stop = p.ammo && (keys & Fire);
                if (!p.reload || stop) {
                    p.shell = stop || !p.reserve || p.ammo == item.capacity ? Pawn::Close : Pawn::Insert;
                    p.reload = p.reloadDuration();
                    p.transferred = false;
                }
            }
            if (p.reload > 0)
                return;
            p.shell = Pawn::Insert;
            // SA2WeapPistol.Active rechecks held input after ReloadMagazine.
            p.trigger = false;
        }
        if (!p.trigger && p.cool < 0)
            p.cool = 0;
        bool automatic = (p.weapon == M4A1 && p.actionType() == FireAction::Auto) ||
                         (p.weapon == USP45 && p.pistol == Pistol::B93R);
        bool pressed = (keys & Fire) && (!p.trigger || automatic);
        p.trigger = keys & Fire;
        if (((keys & Reload) || !p.ammo) && p.ammo < item.capacity && p.reserve)
            p.pendingReload = true;
        if (p.cool > 0)
            return;
        if (p.pendingReload) {
            p.zoom = 0;
            p.pendingReload = false;
            p.lowerSight();
            p.emptyReload = !p.ammo;
            if (p.pump())
                p.shell = Pawn::Open;
            p.reload = p.reloadDuration();
            p.transferred = false;
        } else {
            if (p.sniper() && p.desiredZoom != p.zoom) {
                if (!p.zoom && p.desiredZoom)
                    p.zoomTick = ticks;
                p.zoom = p.desiredZoom;
            }
            if (pressed && p.ammo) {
                fire(p);
                if (p.actionType() != FireAction::SelfLoading)
                    p.zoom = 0; // Restore the selected level after cycling the bolt.
            }
        }
    }
    std::string bombState(int id) const {
        const auto &b = objective;
        auto a = b.actions.find(id);
        Vec point = b.planted ? b.planted->point : Vec{};
        std::ostringstream out;
        out << std::setprecision(9) << "B1 " << ticks << ' ' << roundNumber() << ' ' << b.remaining << ' ' << b.fuse
            << ' ' << (b.planted ? b.planted->site : BombSites::None) << ' ' << point << ' '
            << b.planter << ' ' << b.defuser << ' ' << int(b.result) << ' ' << roundPause << ' '
            << (a == b.actions.end() ? 0 : a->second.ticks) << '\n';
        return out.str();
    }
    bool usingObjective(const Fighter &p) const {
        return (p.action.keys & objectiveUse) && !p.holdingG400 && !p.reload && !p.draw &&
               p.cool <= 0 && p.team == int(objective.planted.has_value());
    }
    void resolveObjective() {
        std::vector<BombRound::Actor> actors;
        for (const auto &[id, p] : players)
            if (p.active)
                actors.push_back({p, p.kit, usingObjective(p), p.bot});
        objective.step(world, *sites, actors);
        int winner = objective.winner();
        if (winner < 0)
            return;
        if (++scores[winner] >= limit)
            intermission = 360;
        else
            roundPause = 180;
    }
    void tick() {
        worldImpacts.clear();
        for (auto &[id, p] : players) {
            p.landing = 0;
            p.killFlags = 0;
            p.flybys.clear();
        }
        grenadeEvents.clear();
        ticks++;
        if (intermission) {
            grenades.clear();
            if (--intermission == 0) {
                scores[0] = scores[1] = ticks = 0;
                firstBlood = false;
                objective = {};
                for (auto &[id, p] : players) {
                    p.kills = p.deaths = 0;
                    p.awards = {};
                    spawn(p);
                }
            }
            return;
        }
        if (roundPause) {
            grenades.clear();
            if (!--roundPause) {
                objective = {};
                firstBlood = false;
                for (auto &[id, p] : players) {
                    p.awards.count = 0;
                    spawn(p);
                }
            }
            return;
        }
        advanceGrenades();
        if (intermission)
            return;
        for (auto &[id, p] : players) {
            if (!p.active)
                continue;
            if (!p.hp) {
                if (p.holdingG400 && p.hasG400 && p.grenade.stage == G400Hand::Held) {
                    grenades.emplace_back(p, 0);
                    grenadeEvents.push_back({GrenadeEvent::Throw, p.id, p.eye()});
                    p.hasG400 = false;
                }
                p.holdingG400 = false;
                if (sites)
                    continue;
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
                if (sites) {
                    p.shield = 0;
                    hurt(p, p.hp);
                } else
                    spawn(p);
                continue;
            }
            p.shield = std::max(0.f, p.shield - dt);
            if (p.signalClip >= 0) {
                p.signalAge += dt;
                // Female crouched knife backup has one additional 30 Hz key.
                float duration = (p.character >= 6 && p.signalClip == 23 ? 41 : 40) / 30.f;
                if (p.signalAge >= duration + .25f)
                    p.signalClip = -1;
            }
            sampleHitPose(p);
            if (!sites || !usingObjective(p))
                attack(p);
            if (p.cool > 0 || p.draw > 0 || p.reload > 0 ||
                (p.holdingG400 && p.grenade.stage != G400Hand::Ready))
                p.signalClip = -1;
            if (intermission)
                break;
        }
        if (sites)
            resolveObjective();
        else if (ticks >= 600 * 60)
            intermission = 360;
    }
    std::string grenadeUpdate(bool extended = false) const {
        std::ostringstream out;
        out << std::setprecision(8);
        for (const auto &e : grenadeEvents) {
            out << "G4E " << ticks << ' ' << int(e.kind) << ' ' << e.owner << ' ' << e.victim << ' '
                << e.pos;
            if (extended)
                out << ' ' << e.damage << ' ' << e.rocket;
            out << '\n';
        }
        // Pair the event batch with its own tick's hand and projectile state.
        out << "G4 " << ticks << ' ' << players.size();
        for (const auto &[id, p] : players)
            out << ' ' << id << ' ' << p.hasG400 << ' '
                << (p.holdingG400 && p.hp ? int(p.grenade.stage) : -1) << ' '
                << (p.holdingG400 ? p.grenade.ticks : 0);
        out << ' ' << grenades.size();
        for (const auto &g : grenades)
            out << ' ' << g.owner << ' ' << g.ticks << ' ' << g.pos << ' ' << g.vel;
        out << '\n';
        return out.str();
    }
    std::string sniperState(unsigned *scopedShots = nullptr) const {
        if (scopedShots)
            *scopedShots = 0;
        unsigned rifle = 0, low = 0, high = 0, bit = 1;
        for (auto &[id, p] : players) {
            if (p.trg) {
                rifle |= bit;
                if (scopedShots && p.sniper() && p.hp && p.scopedShot == 1)
                    *scopedShots |= bit;
                if (p.hp && p.zoom == 1)
                    low |= bit;
                if (p.hp && p.zoom == 2)
                    high |= bit;
            }
            bit <<= 1;
        }
        return rifle ? " SR1 " + std::to_string(rifle) + " " + std::to_string(low) + " " +
                           std::to_string(high) : "";
    }
    std::string loadoutMask(const char *tag, bool Pawn::*flag) const {
        unsigned mask = 0, bit = 1;
        for (const auto &[id, p] : players) {
            if (p.*flag)
                mask |= bit;
            bit <<= 1;
        }
        return mask ? std::string(tag) + std::to_string(mask) : "";
    }
    std::string signalState() const {
        std::string values;
        unsigned mask = 0, bit = 1;
        for (const auto &[id, p] : players) {
            if (p.hp && p.signalClip >= 0) {
                mask |= bit;
                values += " " + std::to_string(p.signalClip) + " " +
                          std::to_string(std::lround(p.signalAge / dt));
            }
            bit <<= 1;
        }
        return mask ? " HS1 " + std::to_string(mask) + values : "";
    }
    std::string pistolState() const {
        static_assert(maxPlayers <= 16);
        unsigned mask = 0, shift = 0;
        for (const auto &[id, player] : players) {
            mask |= unsigned(player.pistol) << shift;
            shift += 2;
        }
        return mask ? " PT1 " + std::to_string(mask) : "";
    }
    std::string secondaryState() const { return loadoutMask(" MG1 ", &Pawn::magnum); }
    std::string arsenalState() const {
        std::string values;
        bool used = false;
        for (auto &[id,p] : players) {
            unsigned code = p.primary | (p.melee << 4);
            if (p.primary && p.sniper() && p.hp)
                code |= (unsigned(p.zoom) << 6) | (unsigned(p.scopedShot == 1) << 8);
            if (p.pump() && p.reload)
                code |= unsigned(p.shell) << 9;
            used |= code != 0;
            values += " " + std::to_string(code);
        }
        return used ? " WX1" + values : "";
    }
    std::string cm901State() const { return loadoutMask(" CM1 ", &Pawn::cm901); }
    std::string mp5State() const {
        return loadoutMask(" MP5 ", &Pawn::mp5);
    }
    std::string snapshot(unsigned *m16Mask = nullptr, bool includeM16 = false, bool includeSR = false, bool includeMG = false,
                         bool includeMP5 = false, bool includePT = false, bool includeCM = false, bool includeWX = false) const {
        unsigned mask = 0;
        std::ostringstream out;
        out << std::fixed << std::setprecision(4) << "S " << ticks << ' ' << scores[0] << ' '
            << scores[1] << ' ' << limit << ' ' << intermission << ' ' << players.size();
        unsigned rifles = 0, index = 0;
        for (auto &[id, p] : players) {
            if (p.m16)
                mask |= 1u << index;
            if (p.ak47)
                rifles |= 1u << index;
            ++index;
            if (!p.baseRifle() && p.weapon == M4A1) {
                // Older clients validate timers against M4A1 limits.
                Pawn wire = p;
                wire.draw *= loadout[M4A1].swap / p.item().swap;
                wire.reload *= reloadTime / p.reloadDuration();
                out << ' ' << wire;
            } else
                out << ' ' << static_cast<const Pawn &>(p);
        }
        if (rifles)
            out << " AK " << rifles;
        if (m16Mask)
            *m16Mask = mask;
        if (includeM16 && mask)
            out << " M16 " << mask;
        if (includeSR)
            out << sniperState();
        if (includeMG)
            out << secondaryState();
        if (includeMP5)
            out << mp5State();
        if (includeCM)
            out << cm901State();
        if (includePT)
            out << pistolState();
        if (includeWX)
            out << arsenalState();
        return out.str() + "\n";
    }
};
} // namespace sa
