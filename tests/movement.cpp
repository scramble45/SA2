#include "match.hpp"
#include <cassert>

using namespace sa;

static bool near(float a, float b, float eps = .001f) {
    return std::abs(a - b) < eps;
}
static const Box ground{{-5000, -5000, -500}, {5000, 5000, 0}};

static void directionKeys(World &w) {
    w.boxes = {ground};
    // Forward, back, left, right occupy bits 0 through 3 respectively.
    constexpr int forward[16] = {0, 1, -1, 0, 0, 1, -1, 1, 0, 1, -1, 1, 0, 1, -1, 1};
    constexpr int right[16] = {0, 0, 0, 0, -1, -1, -1, -1, 1, 1, 1, 1, 0, 0, 0, 0};
    for (int keys = 0; keys < 16; ++keys) {
        Pawn p;
        w.move(p, {0, keys | Duck | Fire});
        auto direction = Vec{float(forward[keys]), float(right[keys]), 0}.unit();
        assert(p.duck && (p.vel - direction * (accelRate * crouchedPct * dt)).len() < .001f);
    }
}

static void walkOff(World &w) {
    // A completed walking step spends this tick's time. Falling starts
    // at zero vertical speed, permitting one last jump off the lip.
    w.boxes = {ground, {{-500, -80, 0}, {0, 80, 60}}};
    Pawn p;
    p.name = "Runner";
    p.pos = {pawnRadius - 2, 0, 60};
    p.vel.x = groundSpeed;
    auto motion = w.move(p, {0, Forward});
    assert(motion == Movement::Falling);
    assert(p.pos.x > pawnRadius && p.pos.z == 60 && p.vel.z == 0 && w.canJump(p));
    std::stringstream wire;
    wire << std::fixed << std::setprecision(4) << p;
    Pawn predicted;
    assert((wire >> predicted) && w.canJump(predicted));
    Pawn late = p;
    w.move(p, {0, Jump | Back});
    w.move(predicted, {0, Jump | Back});
    assert(near(p.vel.x, groundSpeed) && near(p.vel.z, jumpZ + gravityZ * dt));
    assert((p.pos - predicted.pos).len() < .001f && (p.vel - predicted.vel).len() < .001f);
    w.move(late, {});
    assert(!w.canJump(late) && near(late.vel.z, gravityZ * dt));
    w.move(late, {0, Jump});
    assert(late.vel.z < 0 && late.pos.z < 60);
}

static void jumping(World &w) {
    w.boxes = {ground};
    Pawn runner;
    for (int i = 1; i <= 10; ++i) {
        w.move(runner, {0, Forward | Right});
        assert(near(runner.vel.len(), std::min(50.f * i, 330.f)));
        assert(near(runner.vel.x, runner.vel.y));
    }
    w.move(runner, {0, Walk | Forward});
    assert(near(runner.vel.len(), 180) && runner.vel.y > 0);
    runner = {};
    w.move(runner, {0, Forward | Walk});
    assert(near(runner.vel.x, 50.f * 180 / 330));
    for (int i = 0; i < 7; ++i)
        w.move(runner, {0, Walk | Forward});
    assert(near(runner.vel.x, 180));
    w.move(runner, {0, Duck | Forward});
    assert(near(runner.vel.x, 141.9f) && runner.height() == 108);

    runner = {};
    runner.vel.x = 330;
    w.move(runner, {0, Right});
    assert(near(runner.vel.x, 302.5f) && near(runner.vel.y, 77.5f));
    runner.vel = {330, 0, 0};
    w.move(runner, {0, Back});
    assert(near(runner.vel.x, 225));
    runner.vel.x = 330;
    w.move(runner, {});
    assert(near(runner.vel.x, 275));
    for (int i = 2; i <= 19; ++i) {
        w.move(runner, {});
        assert(near(runner.vel.x, 330 * std::pow(5.f / 6, i)));
    }
    w.move(runner, {});
    assert(runner.vel.len() == 0);
    w.move(runner, {0, Duck | Forward | Walk});
    assert(near(runner.vel.x, 21.5f));

    auto arc = [&](bool crouched) {
        Pawn p;
        w.move(p, {0, crouched ? Duck : 0});
        // Press both from standing, or release crouch on takeoff. The stance
        // at the start of this tick controls the entire jump.
        w.move(p, {0, Jump | Forward | (crouched ? 0 : Duck)});
        float expected = crouched ? std::sqrt(566.f * 566 + 30000.f) : 566;
        assert(!p.ground && p.duck == crouched && near(p.vel.z, expected - 25));
        assert(near(p.pos.z, expected / 60 - 1500.f / 7200));
        float apex = 0;
        for (int i = 0; i < 60 && !p.ground; ++i) {
            apex = std::max(apex, p.pos.z);
            w.move(p, {0, Back | (crouched ? 0 : Duck)});
            assert(p.duck == crouched && near(p.vel.x, crouched ? 21.5f : 50.f));
        }
        assert(p.ground && p.pos.z == 0 && p.vel.z == 0);
        w.move(p, {0, crouched ? 0 : Duck});
        assert(p.duck != crouched);
        return apex;
    };
    float normal = arc(false);
    assert(near(normal, 566.f * 566 / 3000, .06f));
    assert(near(arc(true) - normal, 10, .06f));

    // Closest ceiling and highest floor win regardless of source box order.
    w.boxes = {ground, {{-90, -90, 135}, {90, 90, 171}}, {{-90, -90, 132}, {90, 90, 192}}};
    for (int i = 0; i < 2; ++i) {
        Pawn p;
        w.move(p, {0, Jump});
        assert(near(p.pos.z, 4) && p.vel.z == 0 && !p.ground);
        assert(!w.canJump(p));
        w.move(p, {0, Jump});
        assert(p.vel.z < 0 && p.pos.z < 4);
        std::reverse(w.boxes.begin(), w.boxes.end());
    }
    w.boxes = {ground, {{-90, -90, -50}, {90, 90, 3}}};
    Pawn p;
    p.ground = false;
    p.pos.z = 500;
    p.vel.z = -3990;
    w.move(p, {});
    assert(near(p.vel.z, -4000));
    Pawn diagonal;
    diagonal.pos.z = 500;
    diagonal.ground = false;
    diagonal.vel = {330, 0, -3990};
    w.move(diagonal, {});
    assert(near(diagonal.vel.len(), 4000));
    assert(near(diagonal.vel.x / diagonal.vel.z, -330.f / 4015));
    for (int i = 0; i < 12 && !p.ground; ++i)
        w.move(p, {});
    assert(p.ground && p.pos.z == 3);
}

static void obstacles(World &w) {
    // A standing box hits x=28 when its center reaches x=4. Scrubbing
    // against a wall must not store velocity for a burst past its end.
    const Box wall{{28, -100, 0}, {35, 100, 500}};
    w.boxes = {ground, wall};
    Pawn p;
    p.vel.x = 330;
    w.move(p, {0, Forward});
    assert(near(p.pos.x, 4) && p.vel.x == 0);
    w.move(p, {0, Back});
    assert(near(p.vel.x, -50) && near(p.pos.x, 4 - 50 * dt));
    w.boxes.back().lo.x = 24.0001f;
    p.pos.x = .0001f; // Four-decimal snapshot of the exact wall contact.
    p.vel.x = 0;
    w.move(p, {0, Forward});
    assert(near(p.pos.x, .0001f) && p.vel.x == 0 && w.clear(p.pos, p.height()));
    w.boxes.back() = wall;
    p = {};
    p.pos = {3, 0, 30};
    p.ground = false;
    p.vel = {240, 180, 0};
    w.move(p, {});
    assert(near(p.pos.x, 4) && near(p.pos.y, 3) && p.vel.x == 0 && p.vel.y == 180);
    w.boxes.push_back({{-100, 29, 0}, {100, 70, 500}});
    w.move(p, {});
    assert(near(p.pos.x, 4) && near(p.pos.y, 5) && p.vel.y == 0 && w.clear(p.pos, p.height()));

    // Keep an ordinary running jump moving when it brushes the lip.
    // A higher wall and a low ceiling must still stop the same jump.
    for (int limit : {0, 1, 2}) {
        w.boxes = {ground, {{40, -50, 0}, {350, 50, limit == 1 ? 118.f : 100.f}}};
        if (limit == 2)
            w.boxes.push_back({{-100, -100, 212}, {350, 100, 240}});
        p = {};
        p.vel.x = groundSpeed;
        for (int i = 0; i < 60 && (!i || !p.ground); ++i) {
            auto before = p.pos;
            w.move(p, {0, Forward | (i ? 0 : Jump)});
            assert(p.pos.x - before.x <= groundSpeed * dt + .001f && w.clear(p.pos, p.height()));
        }
        assert(p.ground && (limit ? (near(p.pos.x, 16) && !p.pos.z) : (p.pos.x > 16 && p.pos.z == 100)));
    }

    // Two overlapping stair slices must be cleared in one step.
    w.boxes = {ground, {{28, -50, 0}, {120, 50, 15}}, {{28, -50, 0}, {120, 50, 28}}};
    p = {};
    p.vel.x = 330;
    w.move(p, {0, Forward});
    assert(p.ground && p.pos.z == 28 && near(p.pos.x, 5.5f));
    p.vel.x = -330;
    w.move(p, {0, Back});
    assert(p.ground && p.pos.z == 0);
    w.boxes.back().hi.z = 29;
    p.vel.x = 330;
    w.move(p, {0, Forward});
    assert(near(p.pos.x, 4) && p.pos.z == 0 && p.vel.x == 0);
    p.pos = {5, 0, 29};
    p.vel.x = -330;
    w.move(p, {0, Back});
    assert(!p.ground && p.pos.z > 28);

    w.boxes.back().hi.z = 28;
    w.boxes.push_back({{-100, -100, 138}, {100, 100, 155}});
    p = {};
    p.vel.x = 330;
    w.move(p, {0, Forward});
    assert(p.pos.z == 0 && near(p.pos.x, 4));
    w.move(p, {0, Duck | Forward});
    w.move(p, {});
    assert(p.duck && p.pos.z == 28 && w.clear(p.pos, p.height()));
}

// Falling damage is server-only. Every motion prediction here starts from
// an ordinary four-decimal SA2R4 snapshot without a last-floor field.
static void falling(World &w, const Navigation &nav) {
    w.boxes = {ground};
    w.minHeight = -1000;
    Match m(w, nav, 1, 0);
    assert(m.join(1, "Faller") && m.join(2, "Other"));
    Fighter &p = m.players.at(1);
    Fighter &other = m.players.at(2);
    other.pos = {700, 0, 0};
    p.pos = {};
    for (int keys : {int(Forward), int(Right), int(Back), Walk | Left, Duck | Right, 0}) {
        p.action.keys = keys;
        for (int i = 0; i < 22; ++i) {
            std::stringstream wire;
            wire << std::fixed << std::setprecision(4) << static_cast<const Pawn &>(p);
            Pawn predicted;
            assert(wire >> predicted);
            w.move(predicted, p.action);
            m.tick();
            assert((p.pos - predicted.pos).len() < .001f && (p.vel - predicted.vel).len() < .001f);
        }
    }
    assert(p.vel.len() == 0);
    auto drop = [&](float z, int keys = 0, bool shield = false) {
        m.spawn(p);
        p.shield = shield ? 4 : 0;
        p.pos = {0, 0, z};
        p.action.keys = keys;
        for (int i = 0; i < 130; ++i) {
            std::stringstream snapshot;
            snapshot << std::fixed << std::setprecision(4) << static_cast<const Pawn &>(p);
            Pawn predicted;
            assert(snapshot >> predicted);
            assert((snapshot >> std::ws).eof());
            w.move(predicted, p.action);
            m.tick();
            assert((p.pos - predicted.pos).len() < .001f && (p.vel - predicted.vel).len() < .001f);
            assert(p.ground == predicted.ground && p.duck == predicted.duck);
            p.action.keys = 0;
            if (p.ground)
                break;
        }
        assert(p.ground && near(p.pos.z, 0) && p.armor == 100);
        assert(!m.intermission && !m.scores[0] && !m.scores[1]);
        assert(!other.kills && !other.hits && !p.kills && m.events.empty());
    };
    drop(309.9f);
    assert(p.hp == 100);
    drop(300, Jump); // Peak exceeds 400, last grounded position is only 300 up.
    assert(p.hp == 100);
    drop(310);
    assert(p.hp == 95 && p.landing == 1);
    m.tick();
    assert(p.hp == 95 && !p.landing);
    drop(400);
    assert(p.hp == 60 && p.landing == 2);
    drop(800, 0, true);
    assert(p.hp == 100);
    drop(548);
    assert(p.hp == 1);
    drop(1500, 0, true);
    assert(p.landing == 3);
    drop(549);
    assert(!p.hp && p.deaths == 1 && p.dead == autoRespawnDelay);
    p.action.keys = Respawn;
    for (int i = 0; i < 120; ++i)
        m.tick();
    assert(p.hp == 100 && p.shield > 0 && p.deaths == 1 && p.lastFloorZ == p.pos.z);

    // A prior nonlethal hit does not make its shooter the killer on a fall.
    // Bots use the same landing path, including the normal respawn timer.
    p.bot = true;
    p.shield = 0;
    p.pos = {0, 0, 700};
    other.pos = {-100, 0, 700};
    assert(m.hit(other, look(0, -.25f)) && p.hp > 0 && p.hp < 100);
    m.events.clear();
    other.active = false;
    for (int i = 0; i < 90 && p.hp; ++i)
        m.tick();
    assert(p.hp == 0 && p.deaths == 2 && other.hits == 1 && !other.kills);
    assert(m.events.empty() && !m.intermission && !m.scores[other.team]);
}

static void exclusions(const Navigation &nav) {
    World garden("build/assets/maps/MGarden/warehouse.txt");
    Match dry(garden, nav, 1, 0);
    assert(dry.join(1, "Climber"));
    auto &climber = dry.players.at(1);
    const auto &ladder = garden.ladders.at(0);
    climber.pos = ladder.top;
    climber.shield = 0;
    climber.action = {0, Back, std::atan2(ladder.top.y - ladder.foot.y, ladder.top.x - ladder.foot.x)};
    assert(ladder.top.z - ladder.foot.z > 310 && garden.water.empty());
    for (int i = 0; i < 180 && (i == 0 || !climber.ground); ++i)
        dry.tick();
    assert((climber.pos - ladder.foot).len() < .01f && climber.hp == 100 && !climber.landing);

    World storm("build/assets/maps/StormVill/warehouse.txt");
    Match m(storm, nav, 1, 0);
    assert(m.join(1, "Climber"));
    Fighter &p = m.players.at(1);
    const auto &l = storm.ladders.at(0);
    p.pos = l.top;
    p.shield = 0;
    p.action = {0, Back, std::atan2(l.top.y - l.foot.y, l.top.x - l.foot.x)};
    for (int i = 0; i < 180 && (i == 0 || !p.ground); ++i)
        m.tick();
    assert((p.pos - l.foot).len() < .01f && p.hp == 100 && p.lastFloorZ == p.pos.z);
    assert(storm.inWater(p));
    storm.boxes = {{{-5000, -5000, 0}, {5000, 5000, 120}}};
    p.pos = {-2900, 300, 820};
    p.action = {};
    for (int i = 0; i < 90 && (i == 0 || !p.ground); ++i)
        m.tick();
    assert(storm.inWater(p) && p.pos.z == 120 && p.hp == 100 && !p.landing);
    // Keep the same landing geometry just outside the actual water volume.
    p.pos = {-2700, 300, 820};
    for (int i = 0; i < 90 && (i == 0 || !p.ground); ++i)
        m.tick();
    assert(!storm.inWater(p) && !p.hp && p.deaths == 1 && p.landing == 2);
}

int main() {
    World world("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    assert(world.water.empty());
    directionKeys(world);
    walkOff(world);
    jumping(world);
    obstacles(world);
    falling(world, nav);
    exclusions(nav);
    std::cout << "Jump, crouch, swept walls, stairs, fall damage and prediction passed\n";
}
