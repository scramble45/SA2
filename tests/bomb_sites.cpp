#include "bomb_sites.hpp"
#include "match.hpp"
#include <cassert>

using namespace sa;
int main() {
    int count = 0, brushes = 0;
    for (auto &map : arenas) {
        BombSites sites("build/objectives/" + map.code + ".txt");
        assert(map.hasSites() == !sites.zones[0].empty());
        auto root = "build/assets/" + map.directory();
        Navigation nav(root + "navigation.txt");
        World world(root + "warehouse.txt");
        Pawn p;
        p.duck = true;
        p.pitch = -1.52f;
        for (auto s : {BombSites::A, BombSites::B}) {
            if (sites.zones[s].empty())
                continue;
            auto marker = sites.marker(s);
            p.pos = marker - Vec{0, 0, p.height() * .5f};
            assert(sites.locate(p) == s);
            ++count;
            brushes += sites.zones[s].size();
            int inside = 0, supported = 0;
            for (auto &node : nav.nodes) {
                p.pos = node.pos;
                if (sites.locate(p) != s)
                    continue;
                ++inside;
                auto hit = sites.placement(world, p);
                if (hit) {
                    assert(hit->site == s && (hit->point - p.eye()).len() <= 100.001f);
                    ++supported;
                }
            }
            std::cout << map.code << " " << "AB"[s] << " " << supported << "/" << inside << std::endl;
            if (map.code == "Duo" && !inside) {
                // No navigation nodes inside this brush. Probe the actual collision floor.
                p.pos = {340, -2050, 784.9f};
                assert(world.clear(p.pos, p.height()));
                auto hit = sites.placement(world, p);
                assert(hit && hit->site == s && std::abs(hit->point.z - p.pos.z) < .01f);
            } else {
                assert(inside && supported == inside);
            }
        }
    }
    assert(count == 10 && brushes == 13);
    BombSites sites("build/objectives/3Supply.txt");
    Pawn p;
    p.pos = {2400, 940, 30};
    assert(sites.locate(p) == BombSites::A);
    p.pos.x = 2490;
    assert(sites.locate(p) == BombSites::None);
    p.pos.y = 1100;
    assert(sites.locate(p) == BombSites::A);
    p.pos = {-1500, 3200, 16};
    assert(sites.locate(p) == BombSites::B);
    p.duck = true;
    assert(sites.locate(p) == BombSites::None);
    p.pos.z = 90;
    World world("build/assets/maps/3Supply/warehouse.txt");
    world.boxes = {{{-1600, 3100, 80}, {-1400, 3300, 90}}};
    p.pitch = -pi * .5f;
    auto hit = sites.placement(world, p);
    assert(hit && std::abs(hit->point.z - 90) < .001f);
    p.duck = false;
    assert(!sites.placement(world, p));
    p.pitch = 0;
    world.boxes = {{{-1450, 3199.9f, 197.9f}, {-1449, 3201.1f, 198.1f}}};
    assert(!sites.placement(world, p)); // Only two rays connect.
    world.boxes.front().hi.y += 1;
    hit = sites.placement(world, p);
    assert(hit && std::abs(hit->point.y - 3201) < .001f);
}
