#include "shared.hpp"
#include <cassert>
using namespace sa;

static void crossFloor(const World &world, Vec from, Vec to) {
    Pawn p;
    p.pos = from;
    Vec delta = to - from;
    float yaw = std::atan2(delta.y, delta.x);
    assert(world.clear(from, p.height()));
    assert(!world.clear(from - Vec{0, 0, .1f}, p.height()));
    for (int tick = 0; tick < 180 && (to - p.pos).dot(look(yaw)) > 0; ++tick) {
        float before = p.pos.z;
        world.move(p, {0, Forward, yaw, 0});
        assert(p.ground && std::abs(p.pos.z - before) <= stepHeight + .01f);
        assert(world.clear(p.pos, p.height()));
    }
    assert((to - p.pos).len() <= groundSpeed * dt + .01f);
}

int main() {
    int count = 0;
    for (const auto &map : arenas) {
        World world("build/assets/" + map.directory() + "warehouse.txt");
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
    // Walk from the courtyard through the church entrance and back without jumping.
    crossFloor(church, {-1340, -350, 764}, {-690, -350, 752});
    crossFloor(church, {-690, -350, 752}, {-1340, -350, 764});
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
