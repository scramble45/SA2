#include "lobby.hpp"
#include <cassert>
using namespace sa;
int main() {
    World w("build/assets/warehouse.txt");
    Navigation n("build/assets/navigation.txt");
    Room m(w, n, 1, 0, 42);
    int battle = 0;
    std::string out;
    auto request = [&](int player, std::string tag, std::string args = "") {
        std::istringstream in(args);
        out.clear();
        assert(m.command(player, tag, in, out, battle));
        return out;
    };
    assert(m.enter(1, "Host", out) && m.enter(2, "Guest", out));
    assert(request(2, "CQ_StartBattle") == "SA_StartBattleFail -1\n");
    assert(request(1, "CQ_StartBattle") == "SA_StartBattleFail -2\n");
    request(2, "CQ_ChangePlayerState", "Ready");
    request(1, "CQ_SwapTeam");
    assert(m.players.at(1).team == 1);
    request(1, "CQ_StartBattle");
    m.advance();
    assert(battle == 1 && !m.ticks);
    assert(request(1, "CQ_ReadyBattleSuccess", "2") == "SA_ReadyBattleSuccess -1\n");
    request(1, "CQ_ReadyBattleSuccess", "1");
    request(2, "CQ_ReadyBattleSuccess", "1");
    auto &a = m.players.at(1);
    auto &b = m.players.at(2);
    a.pos = {-1300, 200, 1176.9};
    b.pos = {-1150, 200, 1176.9};
    a.shield = b.shield = 0;
    a.action = {1, Fire, 0, .04f};
    for (int i = 0; i < 15 && !m.intermission; i++)
        m.advance();
    assert(m.scores[1] == 1 && m.intermission);
    assert(m.notifications.find("SN_EndBattleBegin 1") != std::string::npos);
    assert(request(1, "CQ_EndBattle") == "SA_EndBattle 0\n");
    for (int i = 0; i < 360; i++)
        m.advance();
    assert(m.loaded.empty() && m.battle == 0 &&
           m.notifications.find("SN_EndBattle 0") != std::string::npos);
    m.rotation = {1, 3};
    a.mp5 = true;
    b.magnum = true;
    a.kills = 10;
    a.route.push_back(b.pos);
    World duo("build/assets/maps/Duo/warehouse.txt");
    Navigation duoNav("build/assets/maps/Duo/navigation.txt");
    Room rotated(duo, duoNav, 1, 4, m.roomID, 3);
    rotated.inheritRoster(m);
    assert(rotated.rotation == std::vector<int>({3, 1}));
    assert(rotated.captain == 1 && rotated.players.size() == 4);
    assert(rotated.players.at(1).team == a.team && rotated.players.at(2).team == b.team);
    assert(rotated.players.at(1).mp5 && rotated.players.at(2).magnum);
    assert(rotated.players.at(1).route.empty() && !rotated.players.at(1).kills);
    assert(!rotated.battle && rotated.loaded.empty() && rotated.ready.empty());
    for (const auto &[id, p] : rotated.players) {
        assert(p.active == p.bot && p.ammo == p.item().capacity);
        const auto &starts = duo.starts[p.team];
        assert(std::any_of(starts.begin(), starts.end(), [&](auto s) { return (p.pos-s.pos).len() < .01f; }));
    }
    m.depart(1);
    assert(m.captain == 2);
    request(2, "CQ_StartBattle");
    assert(battle == 2);
    std::cout << "captain, team swap, readiness, result and rematch passed\n";
}
