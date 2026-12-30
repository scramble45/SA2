#include "grenade.hpp"
#include <cassert>
using namespace sa;
int main() {
    World world("build/assets/warehouse.txt");
    world.boxes.clear();
    for (bool tap : {true, false}) {
        G400Hand hand;
        for (int i = 0; i < 30; ++i)
            assert(!hand.step(true) && hand.stage == G400Hand::Selecting);
        assert(!hand.step(true) && hand.stage == G400Hand::Pulling);
        for (int i = 0; i < 37; ++i)
            assert(!hand.step(!tap));
        if (!tap) {
            for (int i = 0; i < 180; ++i)
                assert(!hand.step(true) && hand.stage == G400Hand::Held);
            assert(!hand.step(false));
        }
        assert(hand.stage == G400Hand::Throwing);
        for (int i = 1; i <= 60; ++i)
            assert(hand.step(false) == (i == 9));
        assert(hand.stage == G400Hand::Spent);
    }
    Pawn p;
    p.id = 8;
    p.vel = {900, 0, 0};
    assert(G400(p, Forward).vel.x == 2600);
    assert(G400(p, Back).vel.x == 1000);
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
    assert(!wall.step(world));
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
    std::cout << "G400 pin, hold, throw, flight, fuse, bounce, cover and falloff passed\n";
}
