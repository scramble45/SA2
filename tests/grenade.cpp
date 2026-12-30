#include "match.hpp"
#include <cassert>
#include <set>
using namespace sa;
static void replacementChecks(World &world) {
    Navigation nav("build/assets/navigation.txt");
    Match match(world, nav, 100, 2);
    assert(match.join(1, "First"));
    auto &player = match.players.at(1);
    auto &bot = match.players.at(1000);
    match.creditKill(bot, player);
    assert(player.awards.revenge == bot.id);
    match.grenades.emplace_back(bot, 0);
    match.grenades.emplace_back(player, 0);
    assert(match.join(2, "Second"));
    assert(player.awards.revenge == -1);
    assert(match.grenades.size() == 1 && match.grenades.front().owner == 1);
    match.remove(2);
    auto &replacement = match.players.at(1000);
    match.creditKill(player, replacement);
    assert(!(player.killFlags & KillAwards::bit(KillAwards::Revenge)));
    match.creditKill(replacement, player);
    assert(replacement.killFlags & KillAwards::bit(KillAwards::Revenge));
    match.grenades.emplace_back(replacement, 0);
    match.remove(1);
    assert(match.players.empty() && match.grenades.empty());
}

static void goalChecks(World &world) {
    // SA2TeamGame SA-14281. One explosion at 99 must never display 102.
    Navigation nav("build/assets/navigation.txt");
    Match match(world, nav, 100, 0);
    for (int id = 1; id <= 6; ++id)
        assert(match.join(id, "Player" + std::to_string(id)));
    world.boxes.clear();
    auto &owner = match.players.at(1);
    for (auto &[id, p] : match.players) {
        p.shield = 0;
        p.pos = {float(id * 10), 0, 0};
    }
    match.scores[0] = match.scores[1] = 99;
    G400 first(owner, 0), second(match.players.at(2), 0);
    first.pos = second.pos = {0, 0, 48};
    match.detonate(first);
    assert(owner.kills == 3 && match.intermission);
    assert(match.scores[owner.team] == 100);
    // Another grenade in the same simulation tick still damages players.
    match.detonate(second);
    assert(match.players.at(2).kills == 2);
    assert(match.scores[1 - owner.team] == 99);
    match.intermission = 1;
    match.tick();
    match.creditKill(owner, match.players.at(2));
    assert(match.scores[owner.team] == 1 && !match.intermission);
}

static void stackedBlasts(World &world) {
    using A = KillAwards;
    Navigation nav("build/assets/navigation.txt");
    world.boxes.clear();
    // A point-blank blast kills three enemies and its owner. A suicide
    // between two enemies in player ID order must not split the combo.
    for (bool rocket : {false, true})
        for (int ownerID : {2, 3, 1, 4}) {
            Match match(world, nav, 100, 0);
            for (int id = 1; id <= 6; ++id) {
                assert(match.join(id, "Player" + std::to_string(id)));
                auto &p = match.players.at(id);
                p.team = id != ownerID && id != 5;
                p.shield = id == 6 ? 4 : 0;
                p.pos = {float(id * 10), 0, 0};
            }
            auto &owner = match.players.at(ownerID);
            G400 blast(owner, 0);
            blast.pos = {0, 0, 64};
            blast.rocket = rocket;
            match.detonate(blast);
            assert(!owner.hp && owner.deaths == 1 && owner.kills == 3 && owner.hits == 3);
            assert(match.scores[0] == 3 && !match.scores[1]);
            assert(owner.killFlags == (A::bit(A::First) | A::bit(A::Double) | A::bit(A::Multi)));
            assert(A::choose(owner.killFlags) == A::First);
            assert(A::choose(owner.killFlags & ~A::bit(A::First)) == A::Multi);
            assert(!owner.awards.count); // death still ends the chain
            assert(match.players.at(5).hp == 100 && match.players.at(6).hp == 100);
            assert(match.grenadeEvents.size() == 5);
            std::set<int> victims;
            for (const auto &e : match.grenadeEvents) {
                if (e.kind == Match::GrenadeEvent::Explode)
                    continue;
                assert(e.kind == Match::GrenadeEvent::Kill && e.damage == 100 && e.rocket == rocket);
                assert(e.owner == ownerID && victims.insert(e.victim).second);
            }
            assert(victims == std::set<int>({1, 2, 3, 4}));
        }
}

static void matchChecks(World &world) {
    Navigation nav("build/assets/navigation.txt");
    Match match(world, nav, 1, 0);
    assert(match.join(1, "Thrower") && match.join(2, "Target"));
    auto &owner = match.players.at(1);
    auto &target = match.players.at(2);
    world.boxes.clear();
    owner.pos = {};
    owner.pitch = owner.yaw = 0;
    target.pos = {40, 0, 0};
    match.grenades.emplace_back(owner, 0);
    match.advanceGrenades();
    assert(match.grenades.front().slowed && match.grenades.front().vel.x == 1170);
    assert(match.grenadeEvents.empty() && target.hp == 100);
    match.grenades.clear();
    owner.ammo = 17;
    owner.action.keys = SelectG400;
    match.attack(owner);
    assert(owner.holdingG400);
    owner.action.keys = 0;
    match.attack(owner);
    assert(!owner.holdingG400 && owner.hasG400 && owner.ammo == 17);
    owner.action.keys = SelectG400 | Fire;
    for (int i = 0; i < 70; ++i)
        match.attack(owner);
    assert(owner.grenade.stage == G400Hand::Held && match.grenades.empty());
    owner.action.keys = SelectG400;
    for (int i = 0; i < 10; ++i)
        match.attack(owner);
    assert(!owner.hasG400 && !owner.shield && match.grenades.size() == 1);
    assert(match.grenadeEvents.back().kind == Match::GrenadeEvent::Throw);
    owner.action.keys |= Fire;
    for (int i = 0; i < 150; ++i)
        match.attack(owner);
    assert(!owner.holdingG400 && owner.ammo == 17 && match.grenades.size() == 1);
    // The projectile survives its owner, but never damages a protected player.
    owner.hp = 0;
    owner.dead = 10;
    auto &blast = match.grenades.front();
    blast.resting = true;
    blast.pos = {0, 0, 64};
    target.pos = {300, 0, 0};
    world.boxes.clear();
    match.detonate(blast);
    assert(target.hp == 100 && target.armor == 100);
    target.shield = 0;
    match.detonate(blast);
    assert(target.hp > 0 && target.hp < 50 && target.armor == 0);
    target.hp = 100;
    for (int i = 0; i < 120; ++i)
        match.advanceGrenades();
    assert(target.hp == 100);
    match.advanceGrenades();
    assert(match.grenades.empty() && !target.hp && target.deaths == 1);
    assert(owner.killFlags == KillAwards::bit(KillAwards::First));
    assert(owner.kills == 1 && match.scores[owner.team] == 1 && match.intermission);
    assert(match.grenadeEvents.back().kind == Match::GrenadeEvent::Kill);
    match.grenades.emplace_back(owner, 0);
    match.intermission = 1;
    match.tick();
    assert(match.grenades.empty() && match.grenadeEvents.empty() && owner.hasG400);
    assert(!match.firstBlood && !owner.killFlags && !owner.awards.count);
    assert(!owner.kills && !target.deaths && !match.scores[owner.team]);
    owner.holdingG400 = true;
    owner.grenade.stage = G400Hand::Held;
    owner.hp = 0;
    owner.dead = 10;
    match.tick();
    match.tick();
    assert(match.grenades.size() == 1 && !owner.hasG400);
    match.remove(owner.id);
    assert(match.grenades.empty());
}
int main() {
    World world("build/assets/warehouse.txt");
    world.boxes.clear();
    G400Hand idle;
    for (int i = 0; i < 31; ++i)
        assert(!idle.step(false));
    assert(idle.stage == G400Hand::Ready && idle.ticks == 0);
    assert(!idle.step(false) && idle.ticks == 1);
    for (bool tap : {true, false}) {
        G400Hand hand;
        for (int i = 0; i < 30; ++i)
            assert(!hand.step(true) && hand.stage == G400Hand::Selecting);
        assert(!hand.step(true) && hand.stage == G400Hand::Pulling);
        for (int i = 0; i < 37; ++i)
            assert(!hand.step(!tap));
        if (!tap) {
            assert(hand.stage == G400Hand::Held && hand.ticks == 0);
            for (int i = 0; i < 180; ++i)
                assert(!hand.step(true) && hand.stage == G400Hand::Held);
            assert(!hand.step(false));
        }
        assert(hand.stage == G400Hand::Throwing && hand.ticks == 0);
        for (int i = 1; i <= 60; ++i)
            assert(hand.step(false) == (i == 9));
        assert(hand.stage == G400Hand::Spent);
    }
    Pawn p;
    p.id = 8;
    p.vel = {900, 0, 0};
    assert(G400(p, Forward).vel.x == 2600);
    assert(G400(p, Back).vel.x == 1000);
    Pawn enemy;
    enemy.id = 9;
    enemy.pos = {40, 0, 0};
    G400 pass(p, 0);
    pass.step(world, {&enemy});
    assert(!pass.slowed && pass.vel.x == 1800); // same team
    enemy.team = 1;
    G400 hit(p, 0);
    hit.step(world, {&enemy});
    assert(hit.slowed && !hit.bounced && hit.vel.x == 1170);
    assert(std::abs(hit.pos.x - (15.8f + 14.2f * .65f)) < .001f);
    for (int i = 0; i < 3; ++i) {
        hit.step(world, {&enemy});
        assert(!hit.slowed && hit.vel.x == 1170);
    }
    assert(hit.touching.empty());
    hit.vel.x = -1800;
    hit.remaining = 0;
    hit.step(world, {&enemy});
    assert(hit.slowed && hit.vel.x == -1170);
    enemy.hp = 0;
    G400 dead(p, 0);
    dead.step(world, {&enemy});
    assert(!dead.slowed);
    enemy.hp = 100;
    enemy.duck = true;
    G400 high(p, 0);
    high.pos.z = 120;
    high.step(world, {&enemy});
    assert(!high.slowed);
    assert(G400::pawnEntry(enemy, {40, 0, 150}, {0, 0, -80}) < 1);
    assert(G400::pawnEntry(enemy, {0, 24, 50}, {90, 0, 0}) < 1);
    assert(G400::pawnEntry(enemy, {0, 25, 50}, {90, 0, 0}) > 1);
    G400 g(p, Left);
    assert(g.vel.x == 1800);
    for (int i = 1; i <= 120; ++i) {
        assert(!g.step(world));
        if (i % 3 == 0 && i <= 90) {
            float k = i / 3;
            assert(std::abs(g.pos.z - (p.eye().z - 1.25f * k - 2.5f * k * (k - 1))) < .005f);
            assert(std::abs(g.pos.x - 90 * k) < .005f);
        }
    }
    assert(g.step(world) && !g.step(world));
    world.boxes = {{{15, -50, 0}, {15.01f, 50, 150}}};
    G400 wall(p, 0);
    assert(!wall.step(world, {&enemy}) && !wall.slowed);
    assert(wall.pos.x < 14.8f && wall.vel.x < 0);
    assert(std::abs(wall.vel.x + 460.7616f) < .01f);
    world.boxes = {{{-100, -100, -20}, {100, 100, 0}}};
    G400 floor(p, 0);
    floor.vel = {0, 0, -900};
    for (int i = 0; i < 20; ++i)
        floor.step(world);
    assert(floor.resting && std::abs(floor.pos.z - .201f) < .001f);
    g.pos = {0, 0, 64};
    assert(g.damage(world, p) == 260);
    ++p.id;
    assert(g.damage(world, p) == 0);
    p.team = 1;
    p.pos.x = 250;
    assert(g.damage(world, p) == 130);
    world.boxes.push_back({{10, -5, 0}, {12, 5, 90}});
    assert(g.damage(world, p) == 0);
    p.pos.x = -400;
    assert(g.damage(world, p) == 0);
    matchChecks(world);
    goalChecks(world);
    stackedBlasts(world);
    replacementChecks(world);
    std::cout << "G400 pin, hold, throw, enemy contact, flight, fuse, bounce, cover and falloff passed\n";
}
