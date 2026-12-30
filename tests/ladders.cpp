#include "shared.hpp"
#include <cassert>
using namespace sa;

static void crossFloor(const World &world, Vec from, Vec to) {
    Pawn p;
    p.pos = from;
    Vec delta = to - from;
    float yaw = std::atan2(delta.y, delta.x);
    auto require = [&](bool ok) {
        if (!ok) {
            std::cerr << "Blocked crossing " << from << " to " << to << " at " << p.pos << '\n';
            throw std::runtime_error("Unwalkable floor or ramp");
        }
    };
    require(world.clear(from, p.height()));
    require(!world.clear(from - Vec{0, 0, .1f}, p.height()));
    for (int tick = 0; tick < 180 && (to - p.pos).dot(look(yaw)) > 0; ++tick) {
        float before = p.pos.z;
        world.move(p, {0, Forward, yaw, 0});
        require(p.ground && std::abs(p.pos.z - before) <= stepHeight + .01f);
        require(world.clear(p.pos, p.height()));
    }
    require((to - p.pos).len() <= groundSpeed * dt + .01f);
}

// Direct approaches across the supplied ramps and stairs. Keep these independent
// of bot routing, which can find a detour when a whole stairway is missing.
static void checkCrossings(const World &world, const std::string &code) {
    struct Crossing {
        const char *map;
        Vec foot, landing;
        int halfWidth;
    };
    static constexpr Crossing paths[] = {
        {"WareHouse", {-1140, 230, 1176.9f}, {-920, 230, 1243.1f}, 8},
        {"WareHouse", {-1140, -452, 1176.9f}, {-860, -452, 1242}, 24},
        {"3Supply", {1516, 1310, 29}, {1516, 1660, 90}, 56},
        {"3Supply", {-90, 1310, 29}, {-90, 1660, 90}, 64},
        {"ASupply", {1518, 1310, 29}, {1518, 1660, 90}, 56},
        {"CastleTown", {-240, -2226, 1056}, {180, -2226, 1248}, 48},
        {"CastleTown", {-520, -1840, 1056}, {-920, -1840, 1248}, 48},
        {"CrossCounter", {1576, -400, 256.3f}, {1576, -1240, 523.4f}, 24},
        {"CrossCounter", {-1480, -400, 256.3f}, {-1480, -1240, 523.4f}, 48},
        {"Duo", {-810, 1020, 784.9f}, {-810, 480, 940.4f}, 40},
        {"MGarden", {1780, -16, 188}, {2070, -16, 258.1f}, 80},
        {"MGarden", {-1780, -12, 184}, {-2070, -12, 258.1f}, 80},
        {"Mansion", {3584, -940, -76}, {3584, -560, 10}, 64},
        {"NigerDelta", {-2830, -1966, 1280.1f}, {-2340, -1966, 1566.9f}, 24},
        {"NigerDelta", {-2830, -1036, 1280.1f}, {-2340, -1036, 1566.9f}, 24},
        {"NigerDelta", {1900, -1156, 1280}, {1400, -1156, 1566}, 8},
        {"NigerDelta", {1870, -2140, 1280}, {1350, -2140, 1568}, 40},
        {"RadarSite", {-1040, -1928, 0}, {-420, -1928, 208}, 24},
        {"Salvatore", {1550, -784, 732}, {1090, -784, 764}, 128},
        {"Salvatore", {-1340, -342, 764}, {-690, -342, 752}, 64},
        {"StormVill", {-880, -440, 635.2f}, {-880, -40, 735.5f}, 80},
        {"StormVill", {-900, 1824, 635.2f}, {-1820, 1824, 830}, 24},
        {"StormVill", {-1720, -640, 635.2f}, {-2320, -40, 830}, 24},
        {"Waterfall", {-1692, 9950, -144.4f}, {-1692, 9150, 66.7f}, 80},
        {"Waterfall", {-354, 7560, 32.1f}, {-354, 7010, 272}, 32},
    };
    int tested = 0;
    for (const auto &path : paths) {
        if (code != path.map)
            continue;
        Vec d = path.landing - path.foot;
        Vec side = Vec{d.y, -d.x, 0}.unit();
        for (int offset = -path.halfWidth; offset <= path.halfWidth; offset += 8) {
            Vec start = path.foot + side * offset, end = path.landing + side * offset;
            crossFloor(world, start, end);
            crossFloor(world, end, start);
            tested += 2;
        }
    }
    if (!tested)
        throw std::runtime_error("Missing direct crossing tests for " + code);
    std::cout << code << " walked " << tested << " direct crossings\n";
}

int main() {
    int count = 0;
    for (const auto &map : arenas) {
        World world("build/assets/" + map.directory() + "warehouse.txt");
        checkCrossings(world, map.code);
        for (const auto &l : world.ladders) {
            ++count;
            Pawn p;
            Vec d = l.top - l.foot;
            float yaw = std::atan2(d.y, d.x);
            auto step = [&](int keys) {
                world.move(p, {0, keys, yaw, 0});
                assert(world.clear(p.pos, p.height()));
            };
            p.pos = l.foot - look(yaw) * 10;
            step(Duck | Forward);
            assert(!world.onLadder(p));
            // Jump onto each ladder at full speed. Check an actual floor
            // launch, not just a pawn placed on the climbing path.
            p = {};
            p.pos = l.foot - look(yaw) * 30;
            p.vel = look(yaw) * groundSpeed;
            assert(world.clear(p.pos, standingHeight));
            assert(!world.clear(p.pos - Vec{0, 0, .1f}, standingHeight));
            step(Jump | Forward);
            for (int i = 0; i < 5 && !world.onLadder(p); ++i)
                step(Forward);
            assert(world.onLadder(p) && p.vel.z == ladderSpeed && p.pos.z > l.foot.z + 20);
            step(Jump);
            step(Forward);
            assert(!world.onLadder(p) && p.vel.dot(look(yaw)) < 0);
            // Catch the rungs with momentum alone or by pressing toward
            // the ladder while falling straight down.
            for (bool moving : {false, true}) {
                p = {};
                p.pos = l.foot - look(yaw) * 6;
                p.pos.z += (l.top.z - l.foot.z) * .5f;
                p.ground = false;
                if (moving)
                    p.vel = look(yaw) * groundSpeed;
                p.vel.z = -360;
                assert(world.clear(p.pos, p.height()));
                step(moving ? 0 : Forward);
                assert(world.onLadder(p) && p.vel.z == (moving ? 0 : ladderSpeed));
            }
            p = {};
            p.pos = l.foot - look(yaw) * 10;
            step(Forward);
            assert(!p.ground && p.pos.z > l.foot.z);
            assert(std::abs(p.pos.z - l.foot.z - 5) < .001f && p.vel.z == 300);
            step(Forward | Left);
            assert(std::abs(p.pos.z - l.foot.z - 10) < .001f && p.vel.z == 300);
            auto held = p.pos;
            for (int i = 0; i < 30; i++)
                step(0);
            assert((p.pos - held).len() < .01f);
            for (int i = 0; i < 200 && !p.ground; i++)
                step(Forward);
            std::cout << map.code << " climbed " << p.pos << std::endl;
            assert(p.ground && (p.pos - l.top).len() < .01f);
            step(0);
            step(Back);
            assert(!p.ground && p.pos.z < l.top.z && p.vel.z == -300);
            for (int i = 0; i < 200 && !p.ground; i++)
                step(Back);
            assert(p.ground && (p.pos - l.foot).len() < .01f);
            step(Forward);
            assert(world.canJump(p));
            step(Jump | Forward);
            assert(!world.canJump(p));
            assert(!p.ground && std::abs(p.vel.dot(look(yaw)) + 300) < .01f);
            assert(p.vel.z < 0);
        }
    }
    assert(count == 9);
    World church("build/assets/maps/Salvatore/warehouse.txt");
    for (Vec floor : {Vec{-1070, -510, 776}, Vec{-1030, -470, 776}, Vec{-2310, -1430, 1104},
                      Vec{-470, -2830, 1068}, Vec{-1160, -720, 768}, Vec{-400, 130, 756},
                      Vec{-600, -800, 756}, Vec{500, -900, 740}}) {
        Pawn player;
        player.pos = floor + Vec{0, 0, 8};
        player.ground = false;
        for (int i = 0; i < 60; i++)
            church.move(player, {});
        assert(player.ground && (player.pos - floor).len() < .1f);
        assert(church.clear(player.pos, player.height()));
    }
    World mansion("build/assets/maps/Mansion/warehouse.txt");
    // Both edges and the middle of the diagonal marble stairs beside the pool.
    Vec uphill = look(-5 * pi / 8), across = look(-pi / 8);
    for (float offset : {-75.f, -40.f, 0.f, 40.f, 75.f}) {
        Vec foot = Vec{3596, -2025, -110} - uphill * 65 + across * offset;
        Vec landing = foot + uphill * 398 + Vec{0, 0, 170};
        crossFloor(mansion, foot, landing);
        crossFloor(mansion, landing, foot);
    }
    // The separate blue spawn steps used to lose a tread along these lines.
    for (float y : {-1016.f, -950.f, -890.f, -828.f}) {
        crossFloor(mansion, {4500, y, -160}, {4030, y, -110});
        crossFloor(mansion, {4030, y, -110}, {4500, y, -160});
    }
}
