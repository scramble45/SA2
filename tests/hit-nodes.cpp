#include "match.hpp"
#include <cassert>
#include <chrono>

using namespace sa;
static void flybys(World world, const Navigation &nav) {
    world.boxes.clear();
    Match m(world, nav, 100, 0);
    assert(m.join(1, "Shooter") && m.join(2, "Listener"));
    auto &s = m.players.at(1);
    auto &t = m.players.at(2);
    s.pos = {0, 0, 0};
    t.pos = {500, 99, -44};
    auto hears = [&] {
        t.flybys.clear();
        m.bulletWhip(s, {1, 0, 0});
        assert(s.flybys.empty());
        return !t.flybys.empty();
    };
    assert(hears() && t.flybys[0].y == -99 && t.flybys[0].z == 0);
    t.pos.y = 100;
    assert(!hears());
    t.pos = {-10, 0, 0};
    assert(!hears());
    t.pos = {500, 0, 0};
    world.boxes = {{{250, -10, 0}, {255, 10, 180}}};
    assert(!hears());
    world.boxes = {{{600, -10, 0}, {605, 10, 180}}};
    assert(hears() && t.flybys[0].z == -44);
    t.duck = true;
    assert(hears() && t.flybys[0].z == -34);
    s.weapon = Gurkha;
    assert(!hears());
    s.weapon = USP45;
    assert(hears());
    t.team = s.team;
    assert(!hears());
    t.team ^= 1;
    t.hp = 0;
    assert(!hears());
    t.hp = 100;
    t.duck = false;
    s.yaw = s.pitch = 0;
    m.fire(s);
    assert(t.flybys.size() == 1);
    assert(m.worldImpacts.empty()); // Pawn blocks the wall even during spawn protection.
    t.pos.y = 300;
    m.fire(s);
    assert(m.worldImpacts.size() == 1);
    const auto &hit = m.worldImpacts.front();
    assert(std::abs(hit.point.x - 600) < .01f);
    assert((hit.point - s.eye() - hit.direction * hit.distance).len() < .01f);
    m.tick();
    assert(t.flybys.empty() && m.worldImpacts.empty());
    world.boxes = {{{48, -50, 0}, {52, 50, 180}}};
    s.weapon = Gurkha;
    s.yaw = s.pitch = s.cool = s.draw = 0;
    s.action.keys = Fire;
    m.attack(s);
    s.action.keys = 0;
    for (int i = 0; i < 90; ++i)
        m.attack(s);
    assert(m.worldImpacts.size() == 2);
    s.action.keys = Alternate;
    m.attack(s);
    s.action.keys = 0;
    for (int i = 0; i < 90; ++i)
        m.attack(s);
    assert(m.worldImpacts.size() == 3);
    for (int i = 0; i < 3; ++i) {
        auto &scratch = m.worldImpacts[i];
        assert(scratch.owner == 1 && scratch.swing == i && std::abs(scratch.point.x - 48) < .01f);
    }
}
static void penetration(World world, const Navigation &nav) {
    world.loadCover("build/assets/cover.txt");
    assert(world.cover.size() == 874 && world.cover[775].thickness == 1000);
    Match m(world, nav, 100, 0);
    assert(m.join(1, "Shooter") && m.join(2, "Target"));
    auto &s = m.players.at(1);
    auto &t = m.players.at(2);
    s.weapon = M4A1;
    s.yaw = s.pitch = 0;
    s.pos = {1960, 310, 1192};
    t.pos = {1960, 410, 1192};
    Vec along{0, 1, 0};
    assert(world.trace(s.eye(), along) == 22);
    auto hit = m.traceShot(s, along, true);
    assert(hit.target == &t && hit.through);
    t.hp = 1;
    t.shield = 0;
    assert(m.applyHit(s, along, hit));
    assert(m.events.find(" Wall\n") != std::string::npos);
    assert((s.killFlags & KillAwards::wall) && t.awards.revenge == s.id);
    t.hp = 100;
    assert(m.worldImpacts.size() == 1 && m.worldImpacts.front().distance == 22);
    m.worldImpacts.clear();

    s.pos = {};
    t.pos = {100, 0, 0};
    t.shield = 0;
    world.boxes = {{{40, -200, 0}, {50, 200, 200}}, {{20, -200, 0}, {30, 200, 200}}};
    world.cover = {{1, 30}, {1, 30}};
    Vec forward{1, 0, 0};
    // Strict threshold includes the gap between pieces of one component.
    assert(m.traceShot(s, forward).distance == 20);
    world.cover = {{1, 31}, {1, 31}};
    assert(m.traceShot(s, forward).target == &t);
    assert(m.traceShot(s, look(pi / 4)).distance < 29);
    s.weapon = Gurkha;
    assert(m.traceShot(s, forward).distance == 20);
    s.weapon = USP45;
    world.cover = {{1, 11}, {2, 11}};
    m.fire(s);
    assert(t.hp < 100 && m.worldImpacts.size() == 2);
    assert(m.worldImpacts[0].distance < m.worldImpacts[1].distance);
    world.cover[0] = {};
    assert(m.traceShot(s, forward).distance == 40);
    t.pos.x = 25;
    t.hp = 100;
    m.worldImpacts.clear();
    assert(m.traceShot(s, forward, true).target == &t && m.worldImpacts.empty());
}

static void killAwards() {
    using A = KillAwards;
    A a;
    auto score = [&](int tick) {
        return A::choose(a.score(tick, 2, !tick, true, true, false, false));
    };
    assert(score(0) == A::First);
    a.revenge = 2;
    assert(score(179) == A::Double && a.revenge == -1);
    assert(score(359) == A::Knife);
    for (auto next : {A::Double, A::Multi, A::Ultra, A::Great, A::Unbelievable,
                      A::GodSend, A::Laugh, A::Laugh})
        assert(score(360 + a.count) == next);
    assert(A::combo(6, true) == A::Fantastic && A::combo(7, true) == A::Crazy);
    a.died();
    a.died();
    a.died();
    assert(score(400) == A::ComeBack && !a.deaths);
    a.died();
    a.revenge = 2;
    assert(score(401) == A::Revenge);
    assert(A::choose(A::wall) == A::None);
}

static void stackedShots(World world, const Navigation &nav, HitTables &tables) {
    using A = KillAwards;
    world.boxes.clear();
    // Five snipers carry one round through the stack. KSG12 and M870
    // still trace each pellet separately, five or six per shell.
    for (unsigned primary : {0u, 2u, 8u, 9u, 10u, 4u, 6u}) {
        Match m(world, nav, 100, 0);
        m.hitTables = &tables;
        assert(m.join(1, "Shooter"));
        auto &s = m.players.at(1);
        s.trg = !primary;
        s.primary = primary;
        m.spawn(s);
        s.pos = {};
        s.yaw = s.pitch = 0;
        if (s.sniper())
            s.desiredZoom = s.zoom = 1;
        for (int id = 2; id <= 4; ++id) {
            assert(m.join(id, "Target" + std::to_string(id)));
            auto &target = m.players.at(id);
            target.team = 1 - s.team;
            target.character = 1;
            target.shield = target.yaw = target.pitch = 0;
            // Align the heads. The closest target has the highest ID.
            target.pos = {float(60 * (5 - id)), 0, 0};
        }
        s.action.keys = Fire;
        m.attack(s);
        int expected = 3;
        assert(s.shots == 1 && s.ammo == s.item().capacity - 1);
        assert(s.hits == expected && s.kills == expected && m.scores[s.team] == expected);
        unsigned flags = A::bit(A::First) | A::bit(A::Head);
        flags |= A::bit(A::Double) | A::bit(A::Multi);
        assert(s.killFlags == flags && A::choose(flags) == A::First);
        // Every lethal hit must carry a separate H/K pair in the feed.
        std::istringstream feed(m.events);
        std::string row;
        for (int i = 0; i < expected; ++i) {
            auto &target = m.players.at(4 - i);
            assert(!target.hp && target.deaths == 1 && target.awards.revenge == s.id);
            assert(std::getline(feed, row) && row.rfind("H ", 0) == 0);
            std::istringstream payload(row.substr(2));
            HitEvent event;
            assert(event.read(payload) && event.from == s.id && event.to == target.id);
            assert(event.head && event.lethal && event.damage == 100 && event.node >= 0);
            assert(std::getline(feed, row) && row.rfind("K Shooter " + target.name + " 1 0 ", 0) == 0);
        }
        assert(!std::getline(feed, row));
        if (!s.sniper())
            continue;
        // A wall, teammate or spawn shield between the first and last
        // contacts blocks the rest, including on rapid follow-up shots.
        for (int blocker : {0, 1, 2}) {
            for (int id : {2, 3, 4})
                m.players.at(id).hp = 100;
            auto &middle = m.players.at(3);
            middle.team = blocker == 1 ? s.team : 1 - s.team;
            middle.shield = blocker == 2 ? 1.f : 0.f;
            if (!blocker)
                world.boxes = {{{85, -50, 0}, {90, 50, 200}}};
            s.zoom = 1;
            s.spread.firing = 1;
            assert(s.spread.width(s) == 0);
            int hits = s.hits;
            m.fire(s);
            assert(s.hits == hits + 1 && !m.players.at(4).hp);
            assert(middle.hp == 100 && m.players.at(2).hp == 100);
            world.boxes.clear();
        }
    }
}

static void pointAt(Fighter &shooter, Vec target) {
    Vec delta = target - shooter.eye();
    shooter.yaw = std::atan2(delta.y, delta.x);
    shooter.pitch = std::atan2(delta.z, std::hypot(delta.x, delta.y));
}

static void movingTarget(World world, const Navigation &nav, HitTables &tables) {
    world.boxes.clear();
    world.cover.clear();
    for (int team : {0, 1}) {
        Match m(world, nav, 100, 0);
        m.hitTables = &tables;
        assert(m.join(1, "Shooter", team) && m.join(2, "Runner", 17 - team));
        auto &s = m.players.at(1), &t = m.players.at(2);
        s.primary = 2;
        m.spawn(s);
        s.zoom = s.desiredZoom = 1;
        s.pos = {};
        t.pos = {1600, 0, 0};
        t.shield = t.pitch = 0;
        t.yaw = pi;
        t.vel = {0, groundSpeed, 0};
        for (int i = 0; i <= Fighter::maxRewind; ++i) {
            m.ticks = 12 + i;
            m.sampleHitPose(t);
            if (!i)
                pointAt(s, t.pos + t.pose.centers[0]);
            if (i < Fighter::maxRewind)
                t.pos = t.pos + t.vel * dt;
        }
        Vec dir = look(s.yaw, s.pitch);
        for (int time : {-1, 11, 24, 25}) {
            s.action.viewTick = time;
            assert(!m.traceShot(s, dir).target);
        }
        s.action.viewTick = 12;
        assert(m.traceShot(s, dir).target == &t);
        world.boxes = {{{800,-40,0}, {810,40,250}}};
        assert(!m.traceShot(s, dir).target);
        world.boxes.clear();
        auto current = t.pos;
        m.fire(s);
        assert(s.hits == 1 && s.kills == 1 && (t.pos-current).len() == 0);
        m.spawn(t);
        assert(!t.atTick(12, m.ticks));
    }
}

static void crossCounter(HitTables &tables) {
    const std::string dir = "build/assets/maps/CrossCounter/";
    World world(dir + "warehouse.txt");
    world.loadCover(dir + "cover.txt");
    assert(!world.surfaces.empty());
    Navigation nav(dir + "navigation.txt");
    // The old truck's movement box clipped both directions of this open lane.
    Vec ends[] = {{-1568, -352, 256.3f}, {1568, -64, 256.3f}};
    for (int team : {0, 1}) {
        Match m(world, nav, 100, 0);
        m.hitTables = &tables;
        assert(m.join(1, "Kim", 16 + team) && m.join(2, "Target", 1 - team));
        auto &s = m.players.at(1), &t = m.players.at(2);
        assert(s.team == team && t.team == 1 - team);
        s.primary = 2;
        s.pistol = Pistol::B93R;
        m.spawn(s);
        s.pos = ends[team];
        t.pos = ends[1 - team];
        t.shield = t.pitch = 0;
        t.yaw = team ? 0 : pi;
        m.sampleHitPose(t);
        pointAt(s, t.pos + t.pose.centers[3]);
        Vec dir = look(s.yaw, s.pitch);
        float range = (s.pos - t.pos).len() - 30;
        assert(world.trace(s.eye(), dir, range) < range);
        assert(world.shotTrace(s.eye(), dir, range) == range);
        s.action.keys = Alternate;
        m.attack(s);
        assert(s.zoom == 1 && s.spread.width(s) == 0);
        s.action.keys = Fire;
        m.attack(s);
        assert(s.shots == 1 && s.hits == 1 && t.hp < 100);
        for (int round = 2; round <= 5; ++round) {
            t.hp = 100;
            s.action.keys = 0;
            while (s.cool > dt) {
                s.spread.update(s, 0, false);
                m.attack(s);
            }
            assert(s.spread.firing > .5f && s.spread.width(s) == 0);
            s.action.keys = Fire;
            m.attack(s);
            assert(s.shots == round && s.hits == round && t.hp < 100);
        }
    }
    // Solid metal in the same truck still stops a shot.
    assert(world.shotTrace({800, 100, 320}, {1, 0, 0}, 600) < 500);
}

static void bothTeams(World world, const Navigation &nav, HitTables &tables) {
    world.boxes.clear();
    world.cover.clear();
    for (int team : {0, 1}) {
        Match m(world, nav, 1000, 0);
        m.hitTables = &tables;
        assert(m.join(1, "One", 16 + team) && m.join(2, "Two", 17 - team));
        auto &s = m.players.at(1), &t = m.players.at(2);
        int tested = 0;
        auto exercise = [&](int slot, bool heavy = false) {
            m.events.clear();
            m.grenadeEvents.clear();
            m.spawn(s);
            m.spawn(t);
            assert(s.team == team && t.team == 1 - team);
            s.pos = {};
            t.pos = {(team ? -1.f : 1.f) * (slot == Gurkha ? 52 : 160), 0, 0};
            t.yaw = team ? 0 : pi;
            t.shield = 0;
            m.sampleHitPose(t);
            pointAt(s, t.pos + t.pose.centers[3]);
            int hits = s.hits;
            if (slot == 3) {
                G400 g(s, 0);
                g.pos = t.pos + Vec{0, 0, 64};
                m.detonate(g);
            } else {
                m.select(s, slot);
                s.draw = 0;
                if (s.sniper())
                    s.desiredZoom = s.zoom = 1;
                s.action.keys = heavy ? Alternate : Fire;
                m.attack(s);
                s.action.keys = 0;
                for (int tick = 0; s.contacts && tick < 60; ++tick)
                    m.attack(s);
                for (int tick = 0; !m.grenades.empty() && tick < 120; ++tick)
                    m.advanceGrenades();
            }
            assert(s.hits > hits && t.hp < 100);
            if (slot == 3 || (slot == M4A1 && s.actionType() == FireAction::Launcher)) {
                assert(std::any_of(m.grenadeEvents.begin(), m.grenadeEvents.end(), [&](auto &e) {
                    return e.owner == s.id && e.victim == t.id && e.damage == 100 - t.hp;
                }));
            } else {
                std::istringstream data(m.events);
                std::string line;
                int total = 0;
                while (std::getline(data, line)) {
                    if (line.rfind("H ", 0) != 0)
                        continue;
                    std::istringstream in(line.substr(2));
                    HitEvent hit;
                    assert(hit.read(in) && hit.from == s.id && hit.to == t.id);
                    assert(hit.damage > 0 && hit.slot == slot && hit.node >= 0);
                    total += hit.damage;
                }
                assert(total == 100 - t.hp);
            }
            ++tested;
        };
        for (auto flag : {&Pawn::ak47, &Pawn::m16, &Pawn::trg, &Pawn::mp5, &Pawn::cm901}) {
            s.*flag = true;
            exercise(M4A1);
            s.*flag = false;
        }
        for (s.primary = 0; s.primary <= std::size(primaries); ++s.primary)
            exercise(M4A1);
        s.primary = 0;
        s.magnum = true;
        exercise(USP45);
        s.magnum = false;
        for (auto pistol : {Pistol::Standard, Pistol::DesertEagle, Pistol::Anaconda, Pistol::B93R}) {
            s.pistol = pistol;
            exercise(USP45);
        }
        for (s.melee = 0; s.melee < std::size(blades); ++s.melee) {
            exercise(Gurkha);
            exercise(Gurkha, true);
        }
        s.melee = 0;
        exercise(3);
        assert(tested == 31);
    }
    std::cout << "Both teams: 17 primaries, 5 pistols, 8 melee attacks and G400 passed\n";
}

int main() {
    killAwards();
    World world("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    flybys(world, nav);
    penetration(world, nav);
    HitTables tables;
    tables.load("build/assets");
    assert(tables.enabled);
    movingTarget(world, nav, tables);
    crossCounter(tables);
    bothTeams(world, nav, tables);
    stackedShots(world, nav, tables);
    Match m(world, nav, 100, 0);
    m.hitTables = &tables;
    assert(m.join(1, "One") && m.join(2, "Two"));
    auto &p = m.players.at(1);
    auto &t = m.players.at(2);
    p.pos = {-1300, 200, 1176.9};
    t.pos = {-1210, 200, 1176.9};
    t.shield = t.yaw = t.pitch = 0;
    for (int family : {0, 6}) {
        t.character = family;
        t.pose = {};
        t.duck = false;
        auto &rig = tables.forPawn(t);
        m.sampleHitPose(t);
        assert(rig.motion.hasSMG());
        for (int slot : {M4A1, USP45}) {
            for (bool duck : {false, true}) {
                Pawn alternate = t;
                alternate.ak47 = alternate.magnum = true;
                alternate.weapon = slot;
                alternate.duck = duck;
                alternate.draw = 0;
                alternate.reload = .05f;
                HitSkeleton::Pose reload;
                rig.sample(reload, alternate, 1, world);
                int key = (slot == M4A1 ? 10 : 12) + duck;
                assert(reload.history.action == key);
                // The attachment finishes independently of the magazine timer.
                alternate.reload = 0;
                rig.sample(reload, alternate, 1.06f, world);
                assert(reload.history.action == key);
                ++alternate.shots;
                rig.sample(reload, alternate, 1.08f, world);
                assert(reload.history.action == -1);
                alternate.reload = 1;
                rig.sample(reload, alternate, 1.1f, world);
                assert(reload.history.action == key);
                alternate.weapon = Gurkha;
                alternate.reload = 0;
                rig.sample(reload, alternate, 1.12f, world);
                assert(reload.history.action == -1);
            }
        }
        for (int code = 0; code < 24; ++code) {
            Fighter caller = t;
            caller.draw = caller.cool = caller.reload = 0;
            caller.duck = true;
            caller.handSignal(code);
            constexpr int expected[] = {1,3,3,3,9,1, 1,1,3,3,7,7, 7,1,5,7,5,5};
            assert(caller.signalClip == (code < 18 ? expected[code] : -1));
            if (code >= 18)
                continue;
            HitSkeleton::Pose gesturing, resting;
            caller.signalAge = .6f;
            rig.sample(gesturing, caller, 1, world);
            caller.signalClip = -1;
            rig.sample(resting, caller, 1, world);
            float delta = 0;
            for (size_t j = 0; j < resting.centers.size(); ++j)
                delta += (resting.centers[j] - gesturing.centers[j]).len();
            assert(delta > 1);
            caller.reload = 1;
            caller.handSignal(code);
            assert(caller.signalClip == -1);
        }
        Pawn smg = t;
        smg.mp5 = true;
        smg.draw = 0;
        HitSkeleton::Pose pose;
        rig.sample(pose, smg, 1, world);
        assert(pose.history.primaryKey == 4 && pose.history.weapon == 4);
        Pawn sniper = smg;
        sniper.mp5 = false;
        sniper.trg = true;
        sniper.vel = {0, -groundSpeed, 0};
        HitSkeleton::Pose scoped;
        rig.sample(scoped, sniper, 1, world);
        assert(scoped.history.weapon == 5 && scoped.history.angle < -1.5f);
        ++smg.shots;
        rig.sample(pose, smg, 1.05f, world);
        assert(pose.history.primaryKey == 6);
        smg.reload = 2;
        rig.sample(pose, smg, 1.2f, world);
        rig.sample(pose, smg, 1.4f, world);
        assert(pose.history.primaryKey == 2);
        assert((pose.centers[0] - t.pose.centers[0]).len() > .01f);
        auto head = t.pose.centers.front();
        std::cout << "Head " << family << " " << head << std::endl;
        assert(head.z > 107 && head.z < 110 && head.x > 11 && head.x < 17);
        auto aim = [&](Vec point) { return (t.pos + point - p.eye()).unit(); };
        auto hit = m.traceShot(p, aim(head));
        assert(hit.target == &t && hit.location == 1 && hit.weight > 2);
        assert(!m.traceShot(p, aim({0, 0, 126})).target);
        float limited = 30;
        assert(!rig.trace(t.pose, p.eye() - t.pos, aim(head), limited) && limited == 30);
        for (size_t i = 0; i < rig.nodes.size(); ++i) {
            if (rig.nodes[i].name != "HitNode_R_Forearm")
                continue;
            Vec arm = t.pose.centers[i];
            float distance = 100;
            auto node = rig.trace(t.pose, arm + Vec{0, 80, 0}, {0, -1, 0}, distance);
            assert(node && node->location == 3 && node->factor == .3f);
        }
        t.duck = true;
        m.ticks += 12;
        m.sampleHitPose(t);
        m.ticks += 12;
        m.sampleHitPose(t);
        assert(t.pose.centers[0].z < 82 && t.pose.centers[0].z > 75);
        assert(!m.traceShot(p, aim(head)).target);
        assert(m.traceShot(p, aim(t.pose.centers[0])).location == 1);
        // A separate room can use the same player ID and pose bank.
        HitSkeleton::Pose other;
        Pawn standing = t;
        standing.duck = false;
        standing.yaw = pi;
        rig.sample(other, standing, m.ticks * dt, world);
        assert(std::abs(other.centers[0].x + head.x) < .01f);
        assert(t.pose.centers[0].z < 82);
        Vec before = other.centers[0];
        standing.pitch = .65f;
        rig.sample(other, standing, m.ticks * dt + dt, world);
        assert((other.centers[0] - before).len() > 1);
    }
    // The upper arm has location 2 and receives armor. The pelvis also has
    // factor 1 like the chest but its location 4 bypasses armor.
    for (int loc : {2, 3, 4}) {
        t.hp = 100;
        t.setArmor(100);
        assert(m.applyHit(p, look(0), {&t, 90, loc == 2 ? .8f : loc == 3 ? .3f : 1.f, loc}));
        assert((t.armorPoint() < 100) == (loc == 2));
    }
    std::array<Fighter, 32> squad;
    auto begin = std::chrono::steady_clock::now();
    for (int tick = 0; tick < 600; ++tick) {
        m.ticks++;
        for (int i = 0; i < 32; ++i) {
            auto &a = squad[i];
            a.id = i;
            a.character = i % 18;
            a.vel = {200, 150, 0};
            a.pitch = .25f;
            a.yaw = tick * .01f;
            m.sampleHitPose(a);
            assert(a.pose.centers[0].len() < 150);
        }
    }
    std::cout
        << "32 moving fighters, ms per tick for hit poses "
        << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() /
               600
        << std::endl;
}
