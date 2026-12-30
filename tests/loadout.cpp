#include "match.hpp"
#include <cassert>
using namespace sa;

static void testDamage(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    assert(m.join(1, "One") && m.join(2, "Two"));
    auto &p = m.players.at(1);
    auto &t = m.players.at(2);
    p.pos = {-1300, 200, 1176.9};
    t.pos = {-1210, 200, 1176.9};
    t.shield = 0;
    Vec chest = look(0, -.23f);
    // The closest live pawn stops the trace before damage eligibility is checked.
    auto &blocker = m.players[3];
    blocker.id = 3;
    blocker.pos = {-1255, 200, 1176.9};
    blocker.team = p.team;
    assert(!m.hit(p, chest));
    blocker.team = t.team;
    blocker.shield = 1;
    assert(!m.hit(p, chest));
    assert(t.hp == 100 && blocker.hp == 100 && !p.hits && m.events.empty());
    m.players.erase(3);
    for (int slot : {M4A1, USP45, Gurkha}) {
        p.weapon = slot;
        for (float ap : {100.f, 50.75f, .25f, 0.f}) {
            t.setArmor(ap);
            t.hp = 100;
            auto rng = m.rng;
            float roll = .8f + std::uniform_real_distribution<float>(0, .4f)(rng);
            int damage = int(loadout[slot].damage * roll);
            float absorbed = slot == Gurkha || ap == 0
                                 ? 0.f
                                 : damage * std::uniform_real_distribution<float>(.6f, .7f)(rng);
            assert(m.hit(p, chest));
            assert(t.hp == 100 - damage + int(absorbed));
            assert(std::abs(t.armorPoint() - std::max(0.f, ap - absorbed)) < 1e-5f);
            // Fractional AP must not introduce a new field or a decimal into SA2R4.
            std::stringstream row;
            Pawn wire;
            row << static_cast<const Pawn &>(t);
            assert(row >> wire);
            assert(wire.armor == int(t.armorPoint()) && wire.ammo == t.ammo && wire.name == t.name);
        }
    }
    t.hp = 100;
    t.setArmor(100);
    p.weapon = USP45;
    assert(m.hit(p, look(0)) && t.hp > 0 && t.armorPoint() == 100);
    t.hp = 100;
    p.weapon = Gurkha;
    p.heavy = true;
    assert(m.hit(p, chest) && !t.hp && t.armorPoint() == 100);
    assert(t.deaths == 1 && p.kills == 1 && m.scores[p.team] == 1);
    m.spawn(t);
    assert(t.armorPoint() == 100 && !t.armorFraction);
}

static void testSpread(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    Fighter p;
    for (int slot : {M4A1, USP45}) {
        p.weapon = slot;
        p.resetWeapon();
        auto &spread = p.spread;
        auto settle = [&](int keys) {
            for (int i = 0; i < 60; ++i)
                spread.update(p, keys, false);
            return spread.width(p);
        };
        int standard = slot == M4A1 ? 7 : 17;
        assert(settle(0) == standard);
        assert(settle(Forward) == standard + 4);
        assert(settle(Forward | Walk) == standard);
        p.duck = true;
        assert(settle(Forward) == (slot == M4A1 ? 3 : 5));
        p.duck = false;
        spread.fired = true;
        spread.update(p, 0, false);
        assert(spread.width(p) == (slot == M4A1 ? 15 : 29));
        assert(settle(0) == standard);
        p.ground = false;
        spread.update(p, 0, true);
        assert(spread.width(p) == (slot == M4A1 ? 143 : 145));
        Vec a = m.shotDirection(p);
        assert(std::abs(a.len() - 1) < 1e-5f && a.z > 0 && p.spreadSign == 1);
        Vec b = m.shotDirection(p);
        assert(std::abs(b.len() - 1) < 1e-5f && b.z < 0 && p.spreadSign == -1);
        p.ground = true;
        assert(settle(0) == standard);
        Vec c = m.shotDirection(p);
        assert(std::abs(c.y / c.x) <= .001f * standard && std::abs(c.z / c.x) <= .001f * standard);
        assert(!p.verticalSpread && p.spreadSign == 1);
    }
    p.weapon = Gurkha;
    p.resetWeapon();
    p.spread.update(p, Forward, false);
    assert(p.spread.width(p) == 1);
    p.ground = false;
    p.spread.update(p, 0, true);
    assert(p.spread.width(p) == 141);
}

static void testCadence(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    Fighter p;
    m.spawn(p);
    for (int i = 0; i < 25; ++i)
        m.attack(p);
    p.action.keys = Fire;
    // t=0, 7, 13, 20... Maintain the fractional period through a full burst.
    for (int tick = 0; tick < 195; ++tick) {
        m.attack(p);
        assert(p.shots == std::min(30, 1 + int(tick * dt / interval)));
        assert(p.ammo == 30 - p.shots && !p.reload);
    }
    m.attack(p);
    assert(p.emptyReload && p.reload == reloadTime);
    m.select(p, USP45);
    for (int i = 0; i < 46; ++i)
        m.attack(p);
    assert(p.ammo == 12);
    m.attack(p);
    assert(p.ammo == 11);
    for (int shot = 0; shot < 2; ++shot) {
        p.action.keys = 0;
        for (int i = 0; i < 6; ++i)
            m.attack(p);
        assert(p.cool > 0);
        p.action.keys = Fire;
        m.attack(p);
        assert(p.cool == loadout[USP45].interval);
    }
    assert(p.ammo == 9);
    p.action.keys = Reload;
    m.attack(p);
    assert(p.pendingReload);
    p.action.keys = Fire;
    for (int i = 0; i < 6; ++i)
        m.attack(p);
    assert(p.reload == loadout[USP45].reload && !p.pendingReload);
    for (int i = 0; i < 148; ++i)
        m.attack(p);
    assert(p.reload > 0 && p.ammo == 12 && p.reserve == 33);
    m.attack(p);
    assert(!p.reload && p.ammo == 11);
    for (int i = 0; i < 60; ++i)
        m.attack(p);
    assert(p.ammo == 11);
}

static void testMagnum(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    assert(m.join(1, "One") && m.join(2, "Two"));
    auto &p = m.players.at(2);
    p.magnum = true;
    m.spawn(p);
    assert(m.snapshot().find(" MG1") == std::string::npos);
    assert(m.snapshot(nullptr, true, true, true).find(" MG1 2\n") != std::string::npos);
    m.select(p, USP45);
    assert(p.ammo == 8 && p.reserve == 40 && p.draw == .825f);
    assert(p.item().damage == 100 && p.item().reach == 5970);
    p.action.keys = Fire;
    for (int i = 0; i < 80; ++i)
        m.attack(p);
    assert(p.ammo == 7 && p.shots == 1);
    p.action.keys = Reload;
    m.attack(p);
    p.action.keys = 0;
    for (int i = 0; i < 108; ++i)
        m.attack(p);
    assert(p.ammo == 7 && p.reload > 0);
    m.attack(p);
    assert(p.ammo == 8 && p.reserve == 39 && p.reload > 0);
    m.select(p, M4A1);
    m.select(p, USP45);
    assert(p.ammo == 8 && p.reserve == 39);
}

static void testMP5(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    assert(m.join(1, "SMG"));
    auto &p = m.players.at(1);
    p.mp5 = true;
    m.spawn(p);
    assert(p.ammo == 30 && p.reserve == 120 && p.item().damage == 52 && p.item().reach == 6950);
    assert(m.mp5State() == " MP5 1" && m.snapshot().find(" MP5 ") == std::string::npos);
    p.action.keys = Fire;
    for (int i = 0; i < 60; ++i) {
        m.attack(p);
        assert(p.shots == 1 + int(i * dt / .096f));
    }
    p.action.keys = 0;
    for (int i = 0; i < 8; ++i)
        m.attack(p);
    for (int left : {19, 0}) {
        assert(!left || p.ammo == left);
        p.ammo = left;
        p.action.keys = Reload;
        m.attack(p);
        p.action.keys = 0;
        assert(p.reload == 2.52f);
        for (int tick = 1; tick < (left ? 124 : 135); ++tick)
            m.attack(p);
        assert(p.ammo == left);
        m.attack(p);
        assert(p.ammo == 30 && p.reload > 0);
        while (p.reload)
            m.attack(p);
    }
    assert(p.reserve == 79);
}

static void testCM901(const World &w, const Navigation &nav) {
    Match match(w, nav, 100, 0);
    assert(match.join(1, "Rifle"));
    auto &p = match.players.at(1);
    p.cm901 = true;
    match.spawn(p);
    assert(p.item().damage == 75 && p.item().reach == 7430 && p.ammo == 30 && p.reserve == 150);
    assert(match.cm901State() == " CM1 1" && match.snapshot().find(" CM1 ") == std::string::npos);
    for (int remaining : {12, 0}) {
        p.setSight(2);
        assert(p.sight == 2 && p.spreadProfile().verticalLimit == 28);
        p.ammo = remaining;
        p.action.keys = Reload;
        match.attack(p);
        p.action.keys = 0;
        assert(p.sight == 1 && p.reload == cm901Tuning.reload && p.spreadProfile().verticalLimit == 55);
        for (int tick = 1; tick < 153; ++tick)
            match.attack(p);
        assert(p.ammo == remaining);
        match.attack(p);
        assert(p.ammo == 30 && p.reload > 0);
        while (p.reload)
            match.attack(p);
    }
    assert(p.reserve == 102);
}

static void testM16(const World &w, const Navigation &nav) {
    Match match(w, nav, 100, 0);
    assert(match.join(1, "M16"));
    auto &p = match.players.at(1);
    p.m16 = true;
    match.spawn(p);
    assert(p.item().damage == 64 && p.item().reach == 7430 && p.reserve == 150);
    unsigned mask;
    match.snapshot(&mask);
    assert(mask == 1);
    for (int remaining : {12, 0}) {
        p.ammo = remaining;
        p.action.keys = Reload;
        match.attack(p);
        p.action.keys = 0;
        assert(p.reload == 3);
        for (int tick = 1; tick < (remaining ? 153 : 156); ++tick)
            match.attack(p);
        assert(p.ammo == remaining);
        match.attack(p);
        assert(p.ammo == 30 && p.reload > 0);
        while (p.reload)
            match.attack(p);
    }
    assert(p.reserve == 102);
}

static void testAK(const World &w, const Navigation &nav) {
    Match match(w, nav, 100, 0);
    assert(match.join(1, "AK") && match.join(2, "M4"));
    auto &p = match.players.at(1);
    p.ak47 = true;
    match.spawn(p);
    assert(p.item().damage == 85 && p.item().reach == 7750 && p.reserve == 150);
    assert(match.players.at(2).item().damage == 71);
    p.action.keys = Fire;
    for (int tick = 0; tick < 210; ++tick) {
        match.attack(p);
        assert(p.shots == 1 + int(tick * dt / .12001f));
    }
    assert(!p.ammo);
    while (!p.reload && p.cool > 0)
        match.attack(p);
    assert(p.reload == 3.024f && p.emptyReload);
    assert(match.snapshot().find(" AK 1\n") != std::string::npos);
    p.action.keys = 0;
    for (int tick = 0; tick < 158; tick++)
        match.attack(p);
    assert(!p.ammo);
    match.attack(p);
    assert(p.ammo == 30 && p.reserve == 120 && p.reload > 0);
    match.select(p, USP45);
    assert(p.item().damage == 38);
    match.select(p, M4A1);
    assert(p.draw == 1.22f && p.reserve == 120);
}

static void testSniper(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    assert(m.join(1, "Scope") && m.join(2, "Target"));
    auto &p = m.players.at(1);
    auto &t = m.players.at(2);
    p.trg = true;
    m.spawn(p);
    p.pos = {-1300, 200, 1176.9};
    t.pos = {-1210, 200, 1176.9};
    p.yaw = p.pitch = t.shield = 0;
    assert(p.ammo == 5 && p.reserve == 25 && p.spread.width(p) == 80);
    auto step = [&](int keys) {
        p.action.keys = keys;
        ++m.ticks;
        m.attack(p);
    };
    step(Alternate);
    step(Alternate);
    assert(p.zoom == 1 && p.spread.width(p) == 0);
    p.vel.x = 20;
    assert(p.spread.width(p) == 80);
    p.vel.x = 0;
    step(0);
    step(Alternate);
    assert(p.zoom == 2);
    step(Fire);
    assert(!t.hp && !p.zoom && p.ammo == 4);
    unsigned mask = 0;
    assert(m.sniperState(&mask) == " SR1 1 0 0" && mask == 1);
    assert(p.killFlags & KillAwards::bit(KillAwards::FlashZoom));
    for (int i = 0; i < 80; ++i)
        step(Fire);
    assert(p.shots == 1 && p.zoom == 2);
    step(Alternate);
    assert(!p.zoom);
    step(Reload);
    for (int i = 0; i < 171; ++i)
        step(0);
    assert(p.ammo == 4);
    step(0);
    assert(p.ammo == 5 && p.reserve == 24);
    while (p.reload > 0)
        step(0);
    step(Fire);
    assert(p.scopedShot == 0);
    step(0);
    for (int i = 0; i < 80; ++i)
        step(0);
    step(Alternate | Fire);
    assert(!p.zoom && p.scopedShot == 1 && p.ammo == 3);
    m.select(p, Gurkha);
    assert(!p.zoom && !p.desiredZoom && !p.sniper());
}

static void testPistols(const World &w, const Navigation &nav) {
    Match m(w, nav, 100, 0);
    assert(m.join(1, "Pistol"));
    auto &p = m.players.at(1);
    for (auto pistol : {Pistol::DesertEagle, Pistol::Anaconda, Pistol::B93R}) {
        p.pistol = pistol;
        m.spawn(p);
        m.select(p, USP45);
        const auto &spec = p.item();
        assert(p.ammo == spec.capacity && p.reserve == spec.reserve);
        p.action.keys = 0;
        while (p.draw > 0)
            m.attack(p);
        int before = p.shots;
        p.action.keys = Fire;
        for (int i = 0; i < 60; ++i)
            m.attack(p);
        assert(p.shots - before == (pistol == Pistol::B93R ? 11 : 1));
        assert(p.ammo == spec.capacity - (p.shots - before));
        for (bool empty : {false, true}) {
            p.ammo = empty ? 0 : 1;
            p.reserve = spec.reserve;
            p.cool = 0;
            p.action.keys = Reload;
            m.attack(p);
            p.action.keys = 0;
            assert(p.reload == (empty && pistol == Pistol::B93R ? 2.3f : spec.reload));
            int mark = int(std::ceil((empty ? spec.emptyNotify : spec.partialNotify) / dt));
            for (int i = 1; i < mark; ++i)
                m.attack(p);
            assert(!p.transferred && p.reserve == spec.reserve);
            m.attack(p);
            assert(p.transferred && p.ammo == spec.capacity);
            assert(p.reserve == spec.reserve - spec.capacity + !empty);
            while (p.reload > 0)
                m.attack(p);
        }
    }
    for (int i = 2; i <= maxPlayers; ++i)
        m.players[i].pistol = Pistol::B93R;
    assert(m.pistolState() == " PT1 4294967295");
}

int main() {
    World w("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    testMagnum(w, nav);
    testCM901(w, nav);
    testMP5(w, nav);
    testM16(w, nav);
    testSniper(w, nav);
    testAK(w, nav);
    testPistols(w, nav);
    testDamage(w, nav);
    testSpread(w, nav);
    testCadence(w, nav);
    Match m(w, nav, 100, 0);
    assert(m.join(1, "Test") && m.join(2, "Target"));
    auto &p = m.players.at(1);
    auto &other = m.players.at(2);
    auto place = [&]() {
        p.pos = {-1300, 200, 1176.9};
        p.action = {0, 0, 0, -.23f};
        other.pos = {-1210, 200, 1176.9};
        other.shield = 0;
        other.hp = 100;
        other.setArmor(100);
    };
    auto ticks = [&](int n, int keys) {
        p.action.keys = keys;
        while (n-- > 0)
            m.tick();
    };
    place();
    auto impact = [&](Vec direction) {
        assert(m.hit(p, direction));
        std::istringstream event(m.events);
        std::string type;
        HitEvent result;
        assert(event >> type && type == "H" && result.read(event));
        assert(result.located() && result.from == 1 && result.to == 2 && result.slot == M4A1);
        assert((result.direction - direction).len() < 1e-5f);
        m.events.clear();
        return result;
    };
    other.shield = 2;
    assert(!m.hit(p, look(0)) && m.events.empty());
    other.shield = 0;
    assert(!m.hit(p, look(pi)) && m.events.empty());
    auto body = impact(look(0, -.23f));
    assert(!body.head && !body.lethal && std::abs(body.point.x - (other.pos.x - 22)) < .001f);
    auto head = impact(look(0));
    assert(head.head && head.lethal && std::abs(head.point.x - (other.pos.x - 13)) < .001f);
    HitEvent legacy;
    std::istringstream shortLine("1 2 0 1"), bad("1 2 0 1 0 0 0 0 0 0 1 1");
    assert(legacy.read(shortLine) && !legacy.located() && !legacy.read(bad));
    other.action.keys = Respawn;
    for (int i = 0; i < 119; i++)
        m.tick();
    assert(!other.hp);
    m.tick();
    assert(other.hp == 100 && other.shield > 0);
    m.spawn(other);
    p.hits = 0;
    place();
    ticks(90, Alternate);
    assert(!p.shots && p.ammo == 30 && !p.heavy);
    ticks(1, Fire);
    ticks(1, Reload);
    ticks(5, 0);
    assert(p.pendingReload && p.reload == 0);
    ticks(1, 0);
    assert(!p.pendingReload && p.reload == reloadTime);
    ticks(150, 0);
    assert(p.ammo == 29 && p.reload > 0 && !p.emptyReload);
    ticks(3, 0);
    assert(p.ammo == 30 && p.reserve == 149 && p.reload > 0);
    ticks(1, 2 << 9);
    assert(p.weapon == USP45 && p.draw > 0 && !p.reload && p.ammo == 12 && p.reserve == 36);
    ticks(45, Alternate);
    assert(p.ammo == 12 && !p.heavy);
    ticks(16, Alternate);
    assert(p.ammo == 12 && !p.heavy);
    ticks(40, Fire);
    assert(p.ammo == 11);
    ticks(1, 0);
    ticks(8, Fire);
    assert(p.ammo == 10 && p.hits >= 2);
    ticks(1, Reload);
    ticks(4, 0);
    ticks(1, 1 << 9);
    assert(p.weapon == M4A1 && !p.reload && p.ammo == 30 && p.reserve == 149);
    ticks(1, 2 << 9);
    assert(p.ammo == 10 && p.reserve == 36);
    ticks(50, 0);
    p.ammo = 1;
    ticks(7, Fire);
    assert(!p.ammo && !p.reload);
    ticks(1, Fire);
    assert(!p.ammo && p.emptyReload && p.reload > 0);
    ticks(114, 0);
    assert(!p.ammo);
    ticks(1, 0);
    assert(p.ammo == 12 && p.reserve == 24);
    ticks(1, 3 << 9);
    assert(p.weapon == Gurkha);
    ticks(43, 0);
    place();
    int hits = p.hits;
    ticks(1, Fire);
    ticks(15, 0);
    assert(p.hits == hits);
    ticks(1, 0);
    assert(p.hits == ++hits);
    ticks(36, 0);
    assert(p.hits == ++hits);
    ticks(30, 0);
    place();
    ticks(1, Alternate);
    ticks(26, 0);
    assert(p.heavy && p.hits == hits);
    ticks(2, 0);
    assert(p.hits == ++hits);
    int before = p.shots;
    ticks(36, Alternate);
    assert(p.shots == before);
    ticks(2, Alternate);
    assert(p.shots == before + 1 && p.heavy && p.contacts == 1);
    ticks(70, 0);
    place();
    ticks(1, Fire);
    ticks(1, 1 << 9);
    ticks(80, 0);
    assert(hits == p.hits && !p.contacts);
    std::cout << "Armor, spread, burst cadence, ammo persistence, timed reloads, trigger release and "
                 "melee contacts "
                 "passed\n";
}
