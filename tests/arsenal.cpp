#include "lobby.hpp"
#include <cassert>
using namespace sa;

// Exercise player-selected weapons through the actual server attack path.
int main() {
    World world("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    world.boxes = {{{-3000,-3000,-10},{3000,3000,0}}, {{700,-800,0},{810,800,600}}};
    Room room(world, nav, 500, 0, 1);
    assert(room.join(1, "User") && room.join(2, "Opponent"));
    auto &p = room.players.at(1);
    auto &other = room.players.at(2);
    auto reset = [&]() {
        room.spawn(p);
        room.spawn(other);
        room.worldImpacts.clear();
        room.grenades.clear();
        room.events.clear();
        other.shield = 0;
        other.pos = {1000,0,0};
        p.pos = {};
        p.yaw = p.pitch = 0;
    };
    auto input = [&](int keys, int count = 1) {
        p.action.keys = keys;
        while (count-- > 0)
            room.attack(p);
    };
    for (unsigned i = 1; i <= std::size(primaries); ++i) {
        p.primary = i;
        p.melee = (i - 1) % 3 + 1;
        reset();
        auto &gun = primaries[i-1];
        assert(p.ammo == gun.item.capacity && p.reserve == gun.item.reserve);
        assert(room.snapshot().find(" WX1") == std::string::npos);
        assert(room.arsenalState() == " WX1 " + std::to_string(i + 16*p.melee) + " 0");
        if (p.sniper()) {
            input(Alternate);
            assert(p.zoom == 1);
            input(0);
        }
        int shots = p.shots;
        input(Fire);
        assert(p.shots == shots + 1 && p.ammo == gun.item.capacity - 1);
        if (gun.action == FireAction::Launcher) {
            assert(room.grenades.size() == 1 && room.grenades.front().rocket);
            other.pos.x = 520;
            for (int j = 0; j < 20; ++j)
                room.advanceGrenades();
            assert(room.grenades.empty() && !other.hp && p.hp == 100);
            assert(room.grenadeEvents.back().rocket && room.grenadeEvents.back().damage == 100);
        } else
            assert(int(room.worldImpacts.size()) == gun.pellets);
        if (p.sniper())
            assert(p.zoom == (gun.action == FireAction::SelfLoading));
        input(0, 90);
        input(Reload);
        input(0, 330);
        assert(!p.reload && p.ammo == gun.item.capacity);
        assert(p.reserve == gun.item.reserve - (gun.action != FireAction::Launcher));
        if (p.pump()) {
            p.ammo -= 4;
            input(Reload);
            assert(p.shell == Pawn::Open);
            for (int j = 0; j < 80 && p.ammo == gun.item.capacity - 4; ++j)
                input(0);
            assert(p.shell == Pawn::Insert && p.ammo == gun.item.capacity - 3);
            input(Fire);
            assert(p.shell == Pawn::Close);
            input(0, 66);
            assert(!p.reload && p.ammo == gun.item.capacity - 3);
        }
        Room next(world, nav, 500, 0, 1, 2);
        room.rotation = {1, 2};
        next.inheritRoster(room);
        auto &q = next.players.at(1);
        assert(q.primary == i && q.melee == p.melee && q.ammo == q.item().capacity);
    }
    for (unsigned i = 0; i < std::size(blades); ++i)
        for (bool heavy : {false, true}) {
            p.melee = i;
            reset();
            room.select(p, Gurkha);
            input(0, 60);
            other.pos.x = 63;
            p.pitch = -.4f;
            int hits = p.hits;
            input(heavy ? Alternate : Fire);
            assert(p.contacts == (!heavy && !i ? 2 : 1));
            input(0, 76);
            assert(!p.contacts && p.hits > hits);
            std::istringstream in(room.events);
            HitEvent e;
            std::string tag;
            assert(in >> tag && tag == "H" && e.read(in) && e.damage > 0 && e.slot == Gurkha);
        }
    std::cout << "11 primaries, grenade launcher, shell reloads, loadout rotation and 8 melee attacks passed\n";
}
