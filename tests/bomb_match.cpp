#include "lobby.hpp"
#include <cassert>
using namespace sa;

int main() {
    World world("build/assets/maps/3Supply/warehouse.txt");
    Navigation nav("build/assets/maps/3Supply/navigation.txt");
    Room room(world, nav, 100, 0, 42, 4);
    room.enableBomb(BombSites("build/objectives/3Supply.txt"));
    int serial = 0;
    std::string reply;
    auto command = [&](int id, std::string name, std::string arg = "") {
        std::istringstream in(arg);
        reply.clear();
        assert(room.command(id, name, in, reply, serial));
        assert(reply.find("Fail") == std::string::npos);
    };
    auto step = [&](int n) {
        while (n-- > 0)
            room.advance();
    };
    assert(room.enter(1, "Red", reply) && room.enter(2, "Blue", reply));
    command(2, "CQ_ChangePlayerState", "Ready");
    command(1, "CQ_StartBattle");
    assert(room.startNotice(true).find("SA2Game.SA2TeamBombGame 5 140") != std::string::npos);
    command(1, "CQ_ReadyBattleSuccess", "1");
    step(60);
    assert(!room.ticks);
    command(2, "CQ_ReadyBattleSuccess", "1");
    auto &red = room.players.at(1);
    auto &blue = room.players.at(2);
    auto plant = [&] {
        red.pos = {2600, 1100, 29};
        red.action = {1, Duck | Match::objectiveUse | Fire, 0, -1.52f};
        step(420);
        assert(room.objective.planter == 1 && room.objective.fuse == 2400 && !red.shots);
        red.action.keys = 0;
    };
    plant();
    assert(room.notifications.find("SN_BombPose ") != std::string::npos);
    room.notifications.clear();
    room.hurt(red, 100);
    room.creditKill(blue, red);
    red.action.keys = Respawn;
    step(600);
    assert(room.notifications.find("SN_BombPose ") == std::string::npos);
    assert(!red.hp && !room.scores[1] && !room.roundPause);
    blue.pos = {2600, 1100, 29};
    blue.action = {1, Duck | Match::objectiveUse, 0, -1.52f};
    room.notifications.clear();
    step(30);
    assert(room.notifications == "SN_DefuseStart 2\n");
    blue.action.keys = Duck;
    step(2);
    assert(room.notifications == "SN_DefuseStart 2\nSN_DefuseStop 2\n");
    room.notifications.clear();
    blue.action.keys |= Match::objectiveUse;
    step(405);
    assert(room.notifications == "SN_DefuseStart 2\nSN_DefuseStop 2\n");
    assert(room.objective.defuser == 2 && room.roundPause && room.scores[1] == 1);
    step(180);
    assert(room.roundNumber() == 2 && red.hp && red.deaths == 1 && blue.kills == 1);
    assert(!room.objective.planted && !room.objective.fuse && !red.action.keys);
    plant();
    step(2400);
    assert(room.objective.result == BombRound::Exploded && room.scores[0] == 1);
    step(180);
    for (int round = 3; round <= 9; ++round) {
        assert(room.roundNumber() == round && room.battle == 1);
        auto &victim = round % 2 ? blue : red;
        auto &killer = round % 2 ? red : blue;
        room.hurt(victim, 100);
        room.creditKill(killer, victim);
        step(1);
        assert(room.scores[0] + room.scores[1] == round);
        if (round < 9) {
            assert(room.roundPause && !room.intermission);
            step(180);
        }
    }
    assert(room.intermission && room.scores[0] == 5 && room.scores[1] == 4);
    step(360);
    assert(!room.battle && room.loaded.empty() && room.ready.empty());
    assert(!red.kills && !blue.deaths && room.roundNumber() == 1);
    assert(!room.ticks && room.objective.result == BombRound::Playing);
    command(2, "CQ_ChangePlayerState", "Ready");
    command(1, "CQ_StartBattle");
    command(1, "CQ_ReadyBattleSuccess", "2");
    command(2, "CQ_ReadyBattleSuccess", "2");
    plant();
    blue.pos = {2600, 1100, 29};
    blue.action = {1, Duck | Match::objectiveUse, 0, -1.52f};
    step(30);
    assert(room.defusing.count(2));
    room.notifications.clear();
    room.depart(1);
    step(1);
    assert(room.captain == 2 && room.intermission == 359 && room.defusing.empty());
    assert(!room.objective.planted && !room.objective.fuse && !room.roundPause);
    assert(room.notifications.find("SN_EndBattleBegin 2\n") != std::string::npos);
    assert(room.notifications.find("SN_DefuseStop 2\n") != std::string::npos);
    step(359);
    assert(!room.battle && !room.ticks && !room.scores[0] && !room.scores[1]);
    // Losing one member while loading is harmless if both teams remain.
    assert(room.enter(3, "Red2", reply) && room.enter(4, "Red3", reply));
    assert(room.players.at(4).team == room.players.at(3).team);
    command(3, "CQ_ChangePlayerState", "Ready");
    command(4, "CQ_ChangePlayerState", "Ready");
    command(2, "CQ_StartBattle");
    command(3, "CQ_ReadyBattleSuccess", "3");
    room.depart(4);
    step(1);
    assert(!room.intermission && !room.ticks);
    room.depart(2);
    step(360);
    assert(!room.battle && room.captain == 3 && !room.ticks);
    std::cout << "3Supply room loading, objective inputs, one life, 5-4 series and reset passed\n";
}
