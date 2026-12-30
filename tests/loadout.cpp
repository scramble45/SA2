#include "match.hpp"
#include <cassert>
using namespace sa;
int main() {
    World w("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    Match m(w, nav, 100, 0);
    assert(m.join(1, "Test") && m.join(2, "Target"));
    auto &p = m.players.at(1);
    auto &other = m.players.at(2);
    auto place = [&]() {
        p.pos = {-1300, 200, 1176.9};
        p.action = {0, 0, 0, -.23f};
        other.pos = {-1210, 200, 1176.9};
        other.shield = 0;
        other.hp = other.armor = 100;
    };
    auto ticks = [&](int n, int keys) {
        p.action.keys = keys;
        while (n-- > 0)
            m.tick();
    };
    place();
    ticks(90, Alternate);
    assert(!p.shots && p.ammo == 30 && !p.heavy);
    ticks(1, Fire);
    ticks(1, Reload);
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
    ticks(2, Fire);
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
    std::cout << "Three weapons, ammo persistence, timed reloads, trigger release and melee contacts "
                 "passed\n";
}
