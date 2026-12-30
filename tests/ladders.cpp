#include "shared.hpp"
#include <cassert>
using namespace sa;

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
    for (Vec floor : {Vec{-1070, -510, 776}, Vec{-1030, -470, 776}, Vec{-2310, -1430, 1104},
                      Vec{-470, -2830, 1068}}) {
        Pawn player;
        player.pos = floor + Vec{0, 0, 8};
        player.ground = false;
        for (int i = 0; i < 60; i++)
            church.move(player, {});
        assert(player.ground && (player.pos - floor).len() < .1f);
        assert(church.clear(player.pos, player.height()));
    }
}
