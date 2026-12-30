#include "match.hpp"
#include <cassert>
using namespace sa;
int main() {
    World w("build/assets/warehouse.txt");
    Navigation n("build/assets/navigation.txt");
    assert(n.nodes.size() > 3000);
    for (auto &node : n.nodes)
        assert(w.clear(node.pos, 128));
    for (auto &starts : w.starts)
        for (auto s : starts)
            assert(w.clear(s.pos, 128));
    Match m(w, n, 1);
    assert(m.join(1, "One") && m.players.size() == 2);
    for (int i = 0; i < 60 * 45 && !m.intermission; i++)
        m.tick();
    std::cout << m.snapshot() << std::flush;
    assert(m.intermission && m.scores[1] == 1 && m.players[1].deaths == 1);
    for (int i = 0; i < 360; i++)
        m.tick();
    assert(!m.intermission && m.players[1].hp == 100 && m.scores[1] == 0);
    assert(m.join(2, "Two") && m.players.size() == 2);
    auto &a = m.players[1], &b = m.players[2];
    assert(!a.bot && !b.bot && a.team != b.team);
    a.shield = b.shield = 0;
    a.pos = {-1300, 200, 1176.9};
    b.pos = {-1150, 200, 1176.9};
    a.yaw = 0;
    a.pitch = -.12f;
    assert(w.clear(a.pos, 128) && w.clear(b.pos, 128));
    m.fire(a);
    assert(a.ammo == 29 && a.hits == 1 && b.hp < 100 && b.armor < 100);
    a.setSight(2);
    assert(a.sight == 2);
    a.action.keys = Reload;
    m.tick();
    assert(a.pendingReload && !a.reload);
    a.action.keys = 0;
    for (int i = 0; i < 6; i++)
        m.tick();
    assert(a.reload > 2.91 && !a.pendingReload && a.sight == 1);
    a.setSight(2);
    assert(a.sight == 1);
    for (int i = 0; i < 176; i++)
        m.tick();
    assert(a.ammo == 30 && a.reserve == 149 && a.sight == 1);
    {
        Fighter copy = a;
        copy.setSight(2);
        assert(copy.sight == 2);
        copy.handSignal(0);
        assert(copy.sight == 1);
        copy.setSight(2);
        assert(copy.sight == 1);
        copy.signalClip = -1;
        copy.setSight(2);
        Match::hurt(copy, 100);
        assert(!copy.hp && copy.sight == 1);
        copy.setSight(2);
        assert(copy.sight == 1);
        m.spawn(copy);
        assert(copy.hp && copy.sight == 1);
        copy.setSight(2);
        copy.action.keys = SelectG400;
        m.attack(copy);
        assert(copy.holdingG400 && copy.sight == 1);
    }
    b.pos = {2150, 50, 1242};
    Vec d = b.eye() - a.eye();
    assert(w.trace(a.eye(), d.unit()) < d.len());
    a.yaw = std::atan2(d.y, d.x);
    a.pitch = std::asin(d.z / d.len());
    int hp = b.hp;
    m.fire(a);
    assert(b.hp == hp);
    m.remove(2);
    assert(m.players.size() == 2);
    m.remove(1);
    assert(m.players.empty());
    Match full(w, n, 30, 16);
    for (int i = 1; i <= 16; i++)
        assert(full.join(i, "Guest"));
    assert(!full.join(17, "NoSlot"));
    std::cout << "match simulation passed\n";
}
