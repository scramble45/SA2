#pragma once
#include "match.hpp"
#include <set>
namespace sa {
// The names and order come from SA2Server / SA2ServerImp. Payloads use the
// revival transport. All identifiers below belong to this process only.
struct Room : Match {
    int mapID;
    std::vector<int> rotation;
    // Rebuild world-bound state only after the complete series. Carry no
    // scores, pending shots, bot routes, poses or objective timers across maps.
    void inheritRoster(const Room &old) {
        if (old.rotation.size() < 2 || old.rotation.front() != old.mapID || old.rotation[1] != mapID)
            throw std::logic_error("Mismatched room rotation");
        rotation = old.rotation;
        std::rotate(rotation.begin(), rotation.begin() + 1, rotation.end());
        captain = old.captain;
        hitTables = old.hitTables;
        for (const auto &[id, source] : old.players) {
            if (source.bot)
                continue;
            auto &p = players[id];
            p.id = id;
            p.name = source.name;
            p.team = source.team;
            p.character = source.character;
            p.ak47 = source.ak47;
            p.m16 = source.m16;
            p.mp5 = source.mp5;
            p.cm901 = source.cm901;
            p.primary = source.primary;
            p.melee = source.melee;
            p.trg = source.trg;
            p.magnum = source.magnum;
            p.pistol = source.pistol;
            p.sight = source.sight;
            p.active = false;
            spawn(p);
        }
        adjustBots();
    }
    int roomID, captain = 0, battle = 0;
    std::set<int> ready, loaded;
    std::string notifications;
    std::set<int> defusing;
    Room(const World &world, const Navigation &nav, int goal, int fill, int number, int map = 1)
        : Match(world, nav, goal, fill), mapID(map), roomID(number) {}
    void notice(std::string key, int id) { notifications += key + " " + std::to_string(id) + "\n"; }
    std::string startNotice(bool fresh) const {
        return "SN_StartBattle " + std::to_string(captain) + " " + std::to_string(battle) +
               (fresh ? " 1 " : " 0 ") + arena(mapID).source() +
               (sites ? " SA2Game.SA2TeamBombGame " : " SA2Game.SA2TeamGame ") +
               std::to_string(limit) + (sites ? " 140\n" : " 600\n");
    }
    bool enter(int id, const std::string &name, std::string &reply, int character = -1) {
        if (!join(id, name, character))
            return false;
        players.at(id).active = false;
        if (!captain)
            captain = id;
        reply += "SA_JoinRoom " + std::to_string(roomID) + " 0 " + std::to_string(captain) + " " +
                 std::to_string(battle) + "\n";
        notice("SN_JoinRoomPlayer", id);
        if (battle)
            reply += startNotice(false);
        return true;
    }
    bool bothTeamsPresent() const {
        bool present[2] = {};
        for (const auto &[id, player] : players)
            present[player.team] = true;
        return present[0] && present[1];
    }
    void depart(int id) {
        ready.erase(id);
        loaded.erase(id);
        remove(id);
        notice("SN_LeaveRoomPlayer", id);
        // SA2ServerImp treats EmptyTeam as final even below the round target.
        // Count connected members, including dead and still-loading players.
        if (sites && battle && !intermission && !players.empty() && !bothTeamsPresent()) {
            objective = {};
            roundPause = 0;
            intermission = 360;
            notice("SN_EndBattleBegin", battle);
        }
        if (id == captain) {
            captain = 0;
            for (auto &[pid, p] : players)
                if (!p.bot) {
                    captain = pid;
                    break;
                }
            notice("SN_ChangePlayerOption", captain);
        }
    }
    bool command(int id, const std::string &tag, std::istringstream &in, std::string &reply,
                 int &serial, bool sendM16 = false, bool sendSR = false, bool sendMG = false,
                 bool sendMP5 = false, bool sendPT = false, bool sendCM = false, bool sendWX = false) {
        int n;
        std::string extra;
        if (tag == "CQ_ChangePlayerState") {
            std::string state;
            if (!(in >> state) || in >> extra || (state != "Ready" && state != "Wait"))
                return false;
            if (battle) {
                reply += "SA_ChangePlayerStateFail -1\n";
                return true;
            }
            if (state == "Ready")
                ready.insert(id);
            else
                ready.erase(id);
            notice("SN_ChangePlayerOption", id);
        } else if (tag == "CQ_StartBattle") {
            if (in >> extra)
                return false;
            if (battle || id != captain) {
                reply += "SA_StartBattleFail -1\n";
                return true;
            }
            if (sites && !bothTeamsPresent()) {
                reply += "SA_StartBattleFail -2\n";
                return true;
            }
            for (auto &[pid, p] : players)
                if (!p.bot && pid != captain && !ready.count(pid)) {
                    reply += "SA_StartBattleFail -2\n";
                    return true;
                }
            battle = ++serial;
            notifications += startNotice(true);
        } else if (tag == "CQ_ReadyBattleSuccess") {
            if (!(in >> n) || in >> extra)
                return false;
            if (n != battle || !battle) {
                reply += "SA_ReadyBattleSuccess -1\n";
                return true;
            }
            loaded.insert(id);
            players.at(id).active = true;
            reply += "SA_ReadyBattleSuccess 0 " + std::to_string(quickRespawnDelay) + "\n" + snapshot(nullptr, sendM16, sendSR, sendMG, sendMP5, sendPT, sendCM, sendWX);
            notice("SN_ChangePlayerOption", id);
        } else if (tag == "CQ_EndBattle") {
            reply += intermission ? "SA_EndBattle 0\n" : "SA_EndBattle -1\n";
        } else if (tag == "CQ_ChangeCaptain") {
            if (!(in >> n) || in >> extra)
                return false;
            if (id != captain || !players.count(n) || players.at(n).bot)
                reply += "SA_ChangeCaptainFail -1\n";
            else {
                captain = n;
                notice("SN_ChangePlayerOption", n);
            }
        } else if (tag == "CQ_ChangeTeam") {
            if (!(in >> n) || in >> extra)
                return false;
            int total = 0;
            for (auto &[pid, p] : players)
                total += p.team == n;
            if (battle || n < 0 || n > 1 || total >= 8)
                reply += "SA_ChangeTeamFail -1\n";
            else {
                auto &p = players.at(id);
                p.team = n;
                p.character = n;
                spawn(p);
                notice("SN_ChangePlayerOption", id);
            }
        } else if (tag == "CQ_SwapTeam") {
            if (id != captain || battle)
                reply += "SA_SwapTeamFail -1\n";
            else {
                for (auto &[pid, p] : players) {
                    p.team = 1 - p.team;
                    p.character = p.team;
                    spawn(p);
                }
                notice("SN_ChangeAllPlayerOption", id);
            }
        } else if (tag == "CQ_RoomCurrent") {
            reply += "SN_RoomCurrent " + std::to_string(captain) + " " + std::to_string(battle) + " " +
                     std::to_string(players.size());
            for (auto &[pid, p] : players)
                reply += " " + std::to_string(pid) + " " + p.name + " " + std::to_string(p.team) + " " +
                         (loaded.count(pid)           ? "Battle"
                          : ready.count(pid) || p.bot ? "Ready"
                                                      : "Wait");
            reply += "\n";
        } else
            return false;
        return true;
    }
    void advance() {
        if (!battle || loaded.empty() ||
            (sites && !ticks && std::any_of(players.begin(), players.end(), [](const auto &entry) {
                return !entry.second.bot && !entry.second.active;
            }))) {
            grenadeEvents.clear();
            return;
        }
        int before = intermission;
        bool wasPlanted = objective.planted.has_value();
        tick();
        if (sites) {
            if (!wasPlanted && objective.planted) {
                const auto &p = *objective.planted;
                std::ostringstream out;
                out << std::setprecision(9) << "SN_BombPose " << p.axis << ' ' << p.side << ' ' << p.normal << '\n';
                notifications += out.str();
            }
            std::set<int> active;
            if (objective.planted && !objective.result)
                for (auto &[id, action] : objective.actions) {
                    active.insert(id);
                    if (!defusing.count(id))
                        notice("SN_DefuseStart", id);
                }
            for (int id : defusing)
                if (!active.count(id))
                    notice("SN_DefuseStop", id);
            defusing.swap(active);
        }
        for (auto &[id, p] : players)
            if (p.landing)
                notifications += "SN_Landing " + std::to_string(id) + " " + std::to_string(p.landing) + "\n";
        if (!before && intermission)
            notice("SN_EndBattleBegin", battle);
        if (before && !intermission) {
            notice("SN_EndBattle", 0);
            battle = 0;
            ready.clear();
            loaded.clear();
            for (auto &[id, p] : players)
                p.active = p.bot;
        }
    }
};
} // namespace sa
