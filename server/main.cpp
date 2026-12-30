#include "lobby.hpp"
#include "net.hpp"
#include <chrono>
#include <cstdlib>
#include <deque>
#include <thread>
using namespace sa;
using Clock = std::chrono::steady_clock;
struct Peer : net::Stream {
    int id, sequence = 0, stale = 0;
    std::string room, name, requested;
    bool sendSight = false, sendSignals = false, bomb = false, mapSites = false;
    bool supportsRotation = false, loadingMap = false;
    int expectedMap = 0;
    std::vector<int> playlist;
    void sendSites(const Room &m) {
        if (mapSites) {
            std::ostringstream out;
            out << std::setprecision(9);
            for (int site : {0, 1})
                for (const Box &box : m.sites->zones[site])
                    out << "SN_BombSite " << site << ' ' << box.lo << ' ' << box.hi << '\n';
            output += out.str();
        }
    }
    bool visible(const Room &room) const {
        if (!room.rotation.empty() && (!supportsRotation || (bomb && !mapSites)))
            return false;
        return room.sites.has_value() == bomb && (!bomb || mapSites || room.mapID == 4);
    }
    bool sendWX = false;
    unsigned primary = 0, melee = 0;
    bool cm901 = false, sendCM = false;
    bool mp5 = false, sendMP5 = false;
    bool magnum = false, sendMG = false, sendPT = false;
    Pistol pistol = Pistol::Standard;
    bool trg = false, sendSR = false, sendShotScope = false;
    bool ak47 = false, m16 = false, sendM16 = false, sendSpread = false, sendGrenades = false;
    bool sendFlybys = false, sendImpacts = false, sendDecals = false, sendKnife = false, sendAwards = false;
    int chats = 0;
    // Directory sockets may opt into a separate, public lobby channel.
    // Use real time so a burst spanning a simulation frame cannot refill it.
    bool lobbyChat = false;
    int lobbyTokens = 3;
    Clock::time_point refill = Clock::now();
    bool takeChatToken(Clock::time_point now) {
        auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now - refill);
        if (seconds.count() > 0) {
            lobbyTokens = std::min(3, lobbyTokens + int(seconds.count()));
            refill += seconds;
        }
        if (!lobbyTokens)
            return false;
        --lobbyTokens;
        return true;
    }
    int requests = 0, mapID = 1, character = -1;
    std::deque<Input> queue;
    int lastSnapshot = -1;
    Clock::time_point last = Clock::now();
    Peer(net::Socket fd, int id) : Stream(fd), id(id) {}
    void resetInput() {
        sequence = stale = 0;
        lastSnapshot = -1;
        queue.clear();
    }
    void applyInput(Fighter &p) {
        if (queue.empty()) {
            // Keep held movement through short gaps. A jump is a press for
            // one simulation tick, including when it was rejected in air.
            p.action.keys &= ~Jump;
            if (++stale > 9) {
                // A connection stall is not a release of a pulled grenade pin.
                p.action.keys = p.holdingG400 ? (p.action.keys & (SelectG400 | Fire)) : 0;
            }
            return;
        }
        // Limit the backlog to six ticks without advancing simulation time.
        // Carry a short jump tap into the first retained movement sample.
        int jump = 0;
        while (queue.size() > 6) {
            jump |= queue.front().keys & Jump;
            queue.pop_front();
        }
        p.action = queue.front();
        queue.pop_front();
        p.action.keys |= jump;
        p.seq = p.action.seq;
        stale = 0;
    }
};
int main(int argc, char **argv) try {
    net::init();
    std::string bindIP = "127.0.0.1", assets = "assets", bombPath;
    int port = 7450, fill = 2, goal = 100;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (i + 1 >= argc)
            throw std::runtime_error("Missing argument to " + arg);
        if (arg == "--bind")
            bindIP = argv[++i];
        else if (arg == "--port")
            port = std::stoi(argv[++i]);
        else if (arg == "--assets")
            assets = argv[++i];
        else if (arg == "--bomb-sites")
            bombPath = argv[++i];
        else if (arg == "--fill")
            fill = std::stoi(argv[++i]);
        else if (arg == "--goal")
            goal = std::stoi(argv[++i]);
        else
            throw std::runtime_error("Unknown server option " + arg);
    }
    if (port <= 0 || port > 65535 || fill < 0 || fill > maxPlayers || goal < 1 || goal > 500)
        throw std::runtime_error("Invalid server settings");
    const char *lock = std::getenv("SA2_ROOM");
    if (lock && !label(lock, 40))
        throw std::runtime_error("Invalid SA2_ROOM");
    struct Level {
        World world;
        Navigation nav;
        explicit Level(std::string directory)
            : world(directory + "warehouse.txt"), nav(directory + "navigation.txt") {
            world.loadCover(directory + "cover.txt");
        }
    };
    HitTables hitTables;
    hitTables.load(assets);
    if (hitTables.enabled)
        std::cout << "Loaded animated damage nodes" << std::endl;
    std::map<int, Level> levels;
    for (auto &map : arenas) {
        auto path = assets + "/" + map.directory();
        if (map.id == 1 || std::ifstream(path + "warehouse.txt").good())
            levels.try_emplace(map.id, path);
    }
    std::map<int, BombSites> objectives;
    if (!bombPath.empty()) {
        for (const auto &map : arenas) {
            if (!map.hasSites() || !levels.count(map.id))
                continue;
            auto path = bombPath + "/" + map.code + ".txt";
            if (map.id != 4 && !std::ifstream(path))
                continue; // Older installations have only 3Supply.
            const auto &zones = objectives.try_emplace(map.id, path).first->second.zones;
            if (zones[0].empty() || (map.id == 4 && zones[1].empty()))
                throw std::runtime_error("Missing objective data for " + map.code);
        }
        if (objectives.empty())
            throw std::runtime_error("No playable objective maps");
    }
    bool coverLoaded = std::all_of(levels.begin(), levels.end(), [](const auto &level) {
        return !level.second.world.cover.empty();
    });
    if (fill > 1 && levels.at(1).nav.nodes.empty())
        throw std::runtime_error("Missing navigation.txt for bots");
    auto listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == net::invalid)
        throw std::runtime_error("Socket failure");
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
#ifndef _WIN32
    int one = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    if (inet_pton(AF_INET, bindIP.c_str(), &addr.sin_addr) != 1 ||
        bind(listener, (sockaddr *)&addr, sizeof addr) || listen(listener, 32))
        throw std::runtime_error("Cannot listen at " + bindIP + ":" + std::to_string(port));
    net::configure(listener);
    std::map<std::string, Room> rooms;
    int roomSerial = 0, battleSerial = 0;
    std::map<int, Peer> peers;
    std::map<std::string, int> reserved;
    int nextID = 1;
    std::cout << "SA2 server (" << levels.size() << " maps) listening on " << bindIP << ":" << port
              << ", fill " << fill << ", goal " << goal << std::endl;
    auto next = Clock::now();
    int frame = 0, secondsFrame = 0;
    for (;;) {
        auto now = Clock::now();
        if (frame == 0) {
            for (auto it = reserved.begin(); it != reserved.end();) {
                bool used = false;
                for (auto &[id, p] : peers)
                    if (p.requested == it->first)
                        used = true;
                if (!used)
                    it = reserved.erase(it);
                else
                    ++it;
            }
        }
        auto fd = accept(listener, nullptr, nullptr);
        if (fd != net::invalid) {
            if (std::getenv("SA2_LOG_CONNECTIONS"))
                std::cout << "Accepted a TCP connection" << std::endl;
            if (peers.size() >= 64)
                net::close(fd);
            else {
                net::configure(fd);
                if (nextID == 1000)
                    nextID = 2000;
                peers.try_emplace(nextID, fd, nextID);
                nextID++;
            }
        }
        for (auto it = peers.begin(); it != peers.end();) {
            Peer &c = it->second;
            if (frame == 0)
                c.requests = 0;
            if (!secondsFrame)
                c.chats = 0;
            auto parse = [&](const std::string &line) {
                std::istringstream in(line);
                std::string tag, extra;
                in >> tag;
                c.last = now;
                if (tag != "I" && ++c.requests > 64)
                    return false;
                if (c.name.empty()) {
                    if (tag != "SA2R4" || !(in >> c.name) || in >> extra || !label(c.name, 16))
                        return false;
                    c.output += "W " + std::to_string(c.id) + " SP1 R1 G4 M16 BW1 BI1 BD1 KI1 KA1 SR1 SS1 MG1 MP5 HS1 ADS1 PT1 CM1 WX1 VT1" +
                                (lock ? "" : " LC1") +
                                (!objectives.empty() ? " B1 B2" : "") + (coverLoaded ? " WP1" : "") + (hitTables.enabled ? " HN1\n" : "\n");
                    return true;
                }
                // Only fresh public directory connections may subscribe.
                // A chat socket cannot reserve or join rooms, even while idle.
                if (tag == "CQ_Lobby" && !lock && c.room.empty() && c.requested.empty()) {
                    if (in >> extra)
                        return false;
                    int online = std::count_if(peers.begin(), peers.end(),
                        [](const auto &entry) { return entry.second.lobbyChat; });
                    // Leave half of the socket budget for matches and lookups.
                    if (!c.lobbyChat) {
                        if (online >= 32) {
                            c.output += "SA_LobbyFull\n";
                            return true;
                        }
                        c.lobbyChat = true;
                        ++online;
                    }
                    c.output += "SA_Lobby " + std::to_string(online) + "\n";
                    return true;
                }
                if (c.lobbyChat) {
                    std::string text;
                    if (tag != "CQ_LobbyChat" || !std::getline(in >> std::ws, text) || !messageText(text))
                        return false;
                    if (!c.takeChatToken(now)) {
                        c.output += "SA_LobbySlow\n";
                        return true;
                    }
                    auto msg = "SN_LobbyChat " + c.name + " " + text + "\n";
                    for (auto &[id, peer] : peers)
                        if (peer.lobbyChat && peer.output.size() < 32768)
                            peer.output += msg;
                    return true;
                }
                if (tag == "CQ_KillAwards") {
                    if (in >> extra)
                        return false;
                    c.sendAwards = true;
                    return true;
                }
                if (tag == "CQ_KnifeImpact") {
                    if (in >> extra)
                        return false;
                    c.sendKnife = true;
                    return true;
                }
                if (tag == "CQ_BulletDecal") {
                    if (in >> extra)
                        return false;
                    c.sendDecals = true;
                    return true;
                }
                if (tag == "CQ_BulletImpact") {
                    if (in >> extra)
                        return false;
                    c.sendImpacts = true;
                    return true;
                }
                if (tag == "CQ_BulletWhip") {
                    if (in >> extra)
                        return false;
                    c.sendFlybys = true;
                    return true;
                }
                if (tag == "CQ_SR1" || tag == "CQ_SS1") {
                    if (in >> extra)
                        return false;
                    c.sendSR = true;
                    if (tag == "CQ_SS1")
                        c.sendShotScope = true;
                    return true;
                }
                if (tag == "CQ_HS1") {
                    if (in >> extra)
                        return false;
                    c.sendSignals = true;
                    return true;
                }
                if (tag == "CQ_WX1") {
                    if (in >> extra)
                        return false;
                    c.sendWX = true;
                    return true;
                }
                if (tag == "CQ_CM1") {
                    if (in >> extra)
                        return false;
                    c.sendCM = true;
                    return true;
                }
                if (tag == "CQ_MP5") {
                    if (in >> extra)
                        return false;
                    c.sendMP5 = true;
                    return true;
                }
                if (tag == "CQ_PT1") {
                    if (in >> extra)
                        return false;
                    c.sendPT = true;
                    return true;
                }
                if (tag == "CQ_MG1") {
                    if (in >> extra)
                        return false;
                    c.sendMG = true;
                    return true;
                }
                if (tag == "CQ_M16") {
                    if (in >> extra)
                        return false;
                    c.sendM16 = true;
                    return true;
                }
                if (tag == "CQ_G400") {
                    if (in >> extra)
                        return false;
                    c.sendGrenades = true;
                    return true;
                }
                if (tag == "CQ_Spread") {
                    if (in >> extra)
                        return false;
                    c.sendSpread = true;
                    return true;
                }
                if (c.room.empty()) {
                    if (tag == "CQ_R1") {
                        // Zero is for directory requests. The first playlist entry
                        // must match the map the creator has already loaded.
                        if (!c.requested.empty() || !(in >> c.expectedMap) ||
                            (c.expectedMap && !levels.count(c.expectedMap)))
                            return false;
                        c.supportsRotation = true;
                        c.playlist.clear();
                        while (in >> std::ws && !in.eof()) {
                            int map;
                            if (!(in >> map) || !levels.count(map) ||
                                std::find(c.playlist.begin(), c.playlist.end(), map) != c.playlist.end())
                                return false;
                            c.playlist.push_back(map);
                        }
                        return c.playlist.empty() || (c.playlist.size() >= 2 && c.playlist.front() == c.expectedMap);
                    }
                    if (tag == "CQ_Bomb1") {
                        int enabled;
                        if (objectives.empty() || !(in >> enabled) || enabled < 0 || enabled > 2 ||
                            in >> extra || !c.requested.empty())
                            return false;
                        c.bomb = enabled != 0;
                        c.mapSites = enabled == 2;
                        return true;
                    }
                    if (tag == "CQ_Secondary") {
                        std::string pistol;
                        if (!(in >> pistol) || in >> extra)
                            return false;
                        if (c.sendMG && (pistol == "Magnum" || pistol == "USP45")) {
                            c.magnum = pistol == "Magnum";
                            c.pistol = Pistol::Standard;
                            return true;
                        }
                        if (!c.sendPT)
                            return false;
                        auto it = std::find_if(std::begin(extraPistols), std::end(extraPistols),
                                               [&](const Tuning &item) { return pistol == item.name; });
                        if (it == std::end(extraPistols))
                            return false;
                        c.magnum = false;
                        c.pistol = Pistol(1 + (it - std::begin(extraPistols)));
                        return true;
                    }
                    if (tag == "CQ_Melee" && c.sendWX) {
                        std::string name;
                        if (!(in >> name) || in >> extra)
                            return false;
                        for (unsigned i = 0; i < std::size(blades); ++i)
                            if (name == blades[i].item.name) {
                                c.melee = i;
                                return true;
                            }
                        return false;
                    }
                    if (tag == "CQ_Primary") {
                        std::string rifle;
                        if (!(in >> rifle) || in >> extra)
                            return false;
                        c.primary = 0;
                        if (c.sendWX)
                            for (unsigned i = 0; i < std::size(primaries); ++i)
                                if (rifle == primaries[i].item.name)
                                    c.primary = i + 1;
                        if (!c.primary && (rifle != "AK47" && rifle != "M16" && rifle != "TRG21" &&
                             rifle != "M4A1" && !(c.sendCM && rifle == "CM901") && !(c.sendMP5 && rifle == "MP5")))
                            return false;
                        c.cm901 = rifle == "CM901";
                        c.mp5 = rifle == "MP5";
                        c.trg = rifle == "TRG21";
                        c.m16 = rifle == "M16";
                        c.ak47 = rifle == "AK47";
                        return true;
                    }
                    if (tag == "CQ_ListRooms") {
                        if (in >> extra)
                            return false;
                        // A locked host never advertises its room or accepts direct joins.
                        if (lock) {
                            c.output += "SA_ListRooms -1\n";
                            return true;
                        }
                        std::ostringstream list;
                        list << "SA_ListRooms " << std::count_if(rooms.begin(), rooms.end(),
                            [&](const auto &r) { return c.visible(r.second); });
                        for (auto &[name, r] : rooms) {
                            if (!c.visible(r))
                                continue;
                            int humans = 0;
                            for (auto &[pid, p] : r.players)
                                humans += !p.bot;
                            list << ' ' << r.roomID << ' ' << name << ' ' << r.mapID << ' ' << humans
                                 << ' ' << r.players.size() - humans << ' ' << r.scores[0] << ' '
                                 << r.scores[1] << ' ' << r.limit << ' '
                                 << (r.intermission ? 2
                                     : r.battle     ? 1
                                                    : 0);
                        }
                        c.output += list.str() + "\n";
                        return true;
                    }
                    if (tag == "CQ_RoomList") {
                        std::string code;
                        if (!(in >> code) || in >> extra || !label(code, 40))
                            return false;
                        if (lock && lock != code) {
                            c.output += "SA_RoomList -1\n";
                            return true;
                        }
                        auto it = rooms.find(code);
                        if (it == rooms.end() || !c.visible(it->second)) {
                            c.output += "SA_RoomList 0\n";
                            return true;
                        }
                        auto &r = it->second;
                        c.output += "SA_RoomList " + std::to_string(r.mapID) + " " +
                                    std::to_string(r.scores[0]) + " " + std::to_string(r.scores[1]) +
                                    " " + std::to_string(r.limit) + " " +
                                    std::to_string(r.players.size());
                        for (auto &[pid, p] : r.players)
                            c.output += " " + p.name + " " + std::to_string(p.character) + " " +
                                        std::to_string(p.kills) + " " + std::to_string(p.deaths);
                        c.output += "\n";
                        return true;
                    }
                    if (tag == "CQ_CreateRoom") {
                        if (!(in >> c.requested >> c.mapID >> c.character) || in >> extra ||
                            !label(c.requested, 40) || !levels.count(c.mapID) || c.character < -1 ||
                            c.character >= int(families.size()) || (lock && c.requested != lock))
                            return false;
                        if (rooms.size() >= 16 && !rooms.count(c.requested))
                            return false;
                        auto it = rooms.find(c.requested);
                        if ((c.bomb && (!objectives.count(c.mapID) || (!c.mapSites && c.mapID != 4))) ||
                            (it != rooms.end() && !c.visible(it->second))) {
                            c.output += "SA_CreateRoom 0 -1 0\n";
                            c.requested.clear();
                            return true;
                        }
                        if (!c.playlist.empty() &&
                            (c.playlist.front() != c.mapID || (c.bomb && (!c.mapSites ||
                             std::any_of(c.playlist.begin(), c.playlist.end(),
                                         [&](int map) { return !objectives.count(map); }))))) {
                            c.output += "SA_CreateRoom 0 -1 0\n";
                            c.requested.clear();
                            return true;
                        }
                        if (it == rooms.end() && !reserved.count(c.requested))
                            reserved.emplace(c.requested, ++roomSerial);
                        int room = it == rooms.end() ? reserved.at(c.requested) : it->second.roomID;
                        int map = it == rooms.end() ? c.mapID : it->second.mapID;
                        c.output += "SA_CreateRoom " + std::to_string(room) + " 0 " +
                                    std::to_string(map) + "\n";
                        return true;
                    }
                    int number;
                    if (tag != "CQ_JoinRoom" || !(in >> number))
                        return false;
                    if (c.requested.empty()) {
                        // Joining a listed room never reserves or creates a new match,
                        // even if the previous room with that name just disbanded.
                        if (!(in >> c.character) || in >> extra || c.character < -1 ||
                            c.character >= int(families.size()))
                            return false;
                        auto found = std::find_if(rooms.begin(), rooms.end(),
                                                  [&](auto &kv) { return kv.second.roomID == number; });
                        if (lock || found == rooms.end() || !c.visible(found->second)) {
                            c.output += "SA_JoinRoom 0 -1 0 0\n";
                            return true;
                        }
                        c.requested = found->first;
                        c.mapID = found->second.mapID;
                    } else if (in >> extra)
                        return false;
                    if (!rooms.count(c.requested) &&
                        (rooms.size() >= 16 || !reserved.count(c.requested) ||
                         reserved.at(c.requested) != number))
                        return false;
                    if (c.expectedMap && c.expectedMap != c.mapID) {
                        c.output += "SA_JoinRoom 0 -1 0 0\n";
                        c.requested.clear();
                        return true;
                    }
                    auto &level = levels.at(c.mapID);
                    Room &m = rooms
                                  .try_emplace(c.requested, level.world, level.nav, goal,
                                               c.bomb || level.nav.nodes.empty() ? 0 : fill, number, c.mapID)
                                  .first->second;
                    if (m.players.empty())
                        m.rotation = c.playlist;
                    if (m.players.empty() && c.bomb)
                        m.enableBomb(objectives.at(c.mapID));
                    if (!c.visible(m) || (c.bomb && m.battle)) {
                        c.output += "SA_JoinRoom 0 -1 0 0\n";
                        c.requested.clear();
                        return true;
                    }
                    m.hitTables = hitTables.enabled ? &hitTables : nullptr;
                    if (m.roomID != number || m.mapID != c.mapID ||
                        !m.enter(c.id, c.name, c.output, c.character))
                        return false;
                    auto &joined = m.players.at(c.id);
                    joined.magnum = c.magnum;
                    joined.pistol = c.pistol;
                    c.sendSites(m);
                    joined.magazines[USP45] = joined.item(USP45).capacity;
                    joined.spares[USP45] = joined.item(USP45).reserve;
                    joined.trg = c.trg;
                    joined.mp5 = c.mp5;
                    joined.cm901 = c.cm901;
                    joined.primary = c.primary;
                    joined.melee = c.melee;
                    joined.m16 = c.m16;
                    joined.ak47 = c.ak47;
                    joined.ammo = joined.magazines[M4A1] = joined.item(M4A1).capacity;
                    joined.reserve = joined.spares[M4A1] = joined.item(M4A1).reserve;
                    reserved.erase(c.requested);
                    c.room = c.requested;
                    std::cout << "Joined player " << c.id << " (" << m.players.size() << " in match)"
                              << std::endl;
                    return true;
                }
                auto &room = rooms.at(c.room);
                if (tag == "CQ_MapLoaded") {
                    int map;
                    if (!c.loadingMap || !(in >> map) || in >> extra || map != room.mapID)
                        return false;
                    c.loadingMap = false;
                    c.sendSites(room);
                    c.output += "SA_JoinRoom " + std::to_string(room.roomID) + " 0 " +
                                std::to_string(room.captain) + " 0\n";
                    return true;
                }
                if (c.loadingMap && tag != "CQ_LeaveRoom")
                    return true;
                if (tag == "CQ_ADS1") {
                    int mode;
                    if (!(in >> mode) || in >> extra || mode < 0 || mode > 2)
                        return false;
                    c.sendSight = true;
                    auto &player = room.players.at(c.id);
                    player.setSight(mode);
                    return true;
                }
                if (tag == "CQ_Radio") {
                    int code;
                    if (!(in >> code) || in >> extra || code < 0 || code >= 24)
                        return false;
                    if (!room.loaded.count(c.id) || ++c.chats > 3)
                        return true;
                    auto &sender = room.players.at(c.id);
                    if (!sender.hp)
                        return true;
                    sender.handSignal(code);
                    for (auto &[pid, peer] : peers)
                        if (peer.room == c.room && room.loaded.count(pid) &&
                            room.players.at(pid).team == sender.team)
                            peer.output +=
                                "SN_Radio " + std::to_string(c.id) + " " + std::to_string(code) + "\n";
                    return true;
                }
                if (tag == "CQ_Chat") {
                    std::string text;
                    std::getline(in >> std::ws, text);
                    if (messageText(text) && ++c.chats <= 3)
                        room.notifications += "SN_Chat " + c.name + " " + text + "\n";
                    return true;
                }
                if (tag == "CQ_LeaveRoom") {
                    room.depart(c.id);
                    if (room.players.empty())
                        rooms.erase(c.room);
                    c.pistol = Pistol::Standard;
                    c.primary = c.melee = 0;
                    c.cm901 = c.mp5 = c.magnum = c.trg = c.m16 = c.ak47 = false;
                    c.requested.clear();
                    c.room.clear();
                    c.playlist.clear();
                    c.loadingMap = false;
                    c.expectedMap = 0;
                    c.resetInput();
                    c.output += "SA_LeaveRoom 0\n";
                    return true;
                }
                if (tag != "I")
                    return room.command(c.id, tag, in, c.output, battleSerial, c.sendM16, c.sendSR, c.sendMG, c.sendMP5, c.sendPT, c.sendCM, c.sendWX);
                if (!room.loaded.count(c.id) || room.intermission || room.roundPause)
                    return true;
                Input a;
                int allowed = 8191 | (c.sendGrenades ? SelectG400 : 0) |
                              (c.bomb ? Match::objectiveUse : 0);
                if (!(in >> a.seq >> a.keys >> a.yaw >> a.pitch) ||
                    a.seq <= c.sequence || a.keys < 0 || (a.keys & ~allowed) ||
                    !std::isfinite(a.yaw) || !std::isfinite(a.pitch) || std::abs(a.pitch) > 1.56f ||
                    std::abs(a.yaw) > 6.29f || c.queue.size() >= 80)
                    return false;
                if (in >> extra) {
                    if (extra != "VT1" || !(a.keys & Fire) || !(in >> a.viewTick) ||
                        a.viewTick < 0 || in >> extra)
                        return false;
                    if (a.viewTick > c.lastSnapshot)
                        a.viewTick = -1;
                }
                c.sequence = a.seq;
                c.queue.push_back(a);
                return true;
            };
            if (!c.flush() || !c.receive(160, parse) ||
                now - c.last > std::chrono::seconds(c.loadingMap ? 60 : c.room.empty() ? 8 : 20)) {
                if (!c.room.empty()) {
                    Room &m = rooms.at(c.room);
                    m.depart(c.id);
                    if (m.players.empty())
                        rooms.erase(c.room);
                    std::cout << "Left player " << c.id << std::endl;
                }
                net::close(c.fd);
                it = peers.erase(it);
                continue;
            }
            if (!c.room.empty()) {
                auto &room = rooms.at(c.room);
                if (room.roundPause)
                    c.queue.clear();
                if (!room.intermission && !room.roundPause && room.loaded.count(c.id))
                    c.applyInput(room.players.at(c.id));
            }
            ++it;
        }
        std::vector<std::string> changes;
        for (auto &[key, room] : rooms) {
            bool wasPlaying = room.battle != 0;
            room.advance();
            if (wasPlaying && !room.battle && room.rotation.size() > 1)
                changes.push_back(key);
            unsigned m16Mask = 0;
            auto snap = (frame == 0 && !room.loaded.empty()) ? room.events + room.snapshot(&m16Mask) : "";
            unsigned scopedShots = 0;
            unsigned mounted = 0, aiming = 0, bit = 1;
            if (!snap.empty())
                for (const auto &[id, p] : room.players) {
                    if (p.sight && p.supportsSight()) {
                        mounted |= bit;
                        if (p.sight == 2 && p.canAimSight())
                            aiming |= bit;
                    }
                    bit <<= 1;
                }
            auto signals = snap.empty() ? std::string{} : room.signalState();
            auto wx = snap.empty() ? std::string{} : room.arsenalState();
            auto cm = snap.empty() ? std::string{} : room.cm901State();
            auto mp5 = snap.empty() ? std::string{} : room.mp5State();
            auto pt = snap.empty() ? std::string{} : room.pistolState();
            auto mg = snap.empty() ? std::string{} : room.secondaryState();
            auto sr = snap.empty() ? std::string{} : room.sniperState(&scopedShots);
            auto shotScope = sr.empty() ? std::string{} : " SS1 " + std::to_string(scopedShots);
            std::string grenades;
            if (!room.grenadeEvents.empty() || !snap.empty() ||
                std::any_of(room.grenades.begin(), room.grenades.end(),
                            [](const G400 &g) { return g.slowed; }))
                grenades = room.grenadeUpdate();
            auto extendedGrenades = room.grenadeEvents.empty() ? std::string{} : room.grenadeUpdate(true);
            unsigned rockets = 0;
            for (size_t i = 0; i < room.grenades.size() && i < 32; ++i)
                if (room.grenades[i].rocket)
                    rockets |= 1u << i;
            for (auto &[id, c] : peers)
                if (c.room == key) {
                    if (wasPlaying && !room.battle) {
                        // The next battle's first ready reply includes a snapshot.
                        // Clear its acknowledgement before the client can request it.
                        c.resetInput();
                        auto &p = room.players.at(id);
                        p.seq = p.action.seq = 0;
                    }
                    c.output += room.notifications;
                    if ((c.sendImpacts || c.sendKnife) && room.loaded.count(id)) {
                        Vec ear = room.players.at(id).eye();
                        for (const auto &hit : room.worldImpacts) {
                            bool knife = hit.swing >= 0;
                            if (!(knife ? c.sendKnife : c.sendImpacts))
                                continue;
                            float range = c.sendDecals && hit.distance < 4000 ? 4000 : 350;
                            if ((hit.point - ear).len() >= range)
                                continue;
                            std::ostringstream out;
                            out << std::setprecision(8) << (knife ? "SN_KnifeImpact " : "SN_BulletImpact ")
                                << hit.point << ' ' << hit.direction << ' ' << hit.distance;
                            if (knife)
                                out << ' ' << hit.swing << ' ' << hit.owner;
                            out << '\n';
                            c.output += out.str();
                        }
                    }
                    if (c.sendFlybys && room.loaded.count(id)) {
                        for (Vec offset : room.players.at(id).flybys) {
                            std::ostringstream notice;
                            notice << "SN_BulletWhip " << offset << '\n';
                            c.output += notice.str();
                        }
                    }
                    if (c.sendAwards && room.loaded.count(id)) {
                        auto flags = room.players.at(id).killFlags;
                        if (flags)
                            c.output += "SN_KillAwards " + std::to_string(flags) + "\n";
                    }
                    if (c.sendGrenades && room.loaded.count(id) && !grenades.empty()) {
                        c.output += c.sendWX && !extendedGrenades.empty() ? extendedGrenades : grenades;
                        if (c.sendWX && rockets) {
                            c.output.pop_back();
                            c.output += " RX " + std::to_string(rockets) + "\n";
                        }
                    }
                    if (room.loaded.count(id) && !snap.empty()) {
                        if (room.sites)
                            c.output += room.bombState(id);
                        c.output += snap;
                        c.lastSnapshot = room.ticks;
                        if (c.sendM16 && m16Mask) {
                            c.output.pop_back();
                            c.output += " M16 " + std::to_string(m16Mask) + "\n";
                        }
                        if (c.sendSR && !sr.empty()) {
                            c.output.pop_back();
                            c.output += sr;
                            if (c.sendShotScope)
                                c.output += shotScope;
                            c.output += "\n";
                        }
                        if (c.sendMG && !mg.empty()) {
                            c.output.pop_back();
                            c.output += mg + "\n";
                        }
                        if (c.sendMP5 && !mp5.empty()) {
                            c.output.pop_back();
                            c.output += mp5 + "\n";
                        }
                        if (c.sendCM && !cm.empty()) {
                            c.output.pop_back();
                            c.output += cm + "\n";
                        }
                        if (c.sendPT && !pt.empty()) {
                            c.output.pop_back();
                            c.output += pt + "\n";
                        }
                        if (c.sendWX && !wx.empty()) {
                            c.output.pop_back();
                            c.output += wx + "\n";
                        }
                        if (c.sendSight && mounted) {
                            c.output.pop_back();
                            c.output += " ADS1 " + std::to_string(mounted) + " " + std::to_string(aiming) + "\n";
                        }
                        if (c.sendSignals && !signals.empty()) {
                            c.output.pop_back();
                            c.output += signals + "\n";
                        }
                        if (c.sendSpread) {
                            // Only the owner needs the full precision reticle state.
                            const auto &p = room.players.at(id);
                            std::ostringstream tail;
                            tail << std::setprecision(9) << " SP1 " << p.spread.movement << ' '
                                 << p.spread.firing << ' ' << p.spread.fired << ' ' << p.jumped << '\n';
                            c.output.pop_back();
                            c.output += tail.str();
                        }
                    }
                }
            room.notifications.clear();
            if (frame == 0)
                room.events.clear();
        }
        for (const auto &key : changes) {
            auto node = rooms.extract(key);
            auto &old = node.mapped();
            int map = old.rotation[1];
            auto &level = levels.at(map);
            Room &nextRoom = rooms.try_emplace(key, level.world, level.nav, goal,
                old.sites || level.nav.nodes.empty() ? 0 : fill, old.roomID, map).first->second;
            if (old.sites)
                nextRoom.enableBomb(objectives.at(map));
            nextRoom.inheritRoster(old);
            for (auto &[id, c] : peers) {
                if (c.room != key)
                    continue;
                c.mapID = map;
                c.loadingMap = true;
                c.output += "SN_ModifyRoom " + std::to_string(map) + "\n";
            }
        }
        frame = (frame + 1) % 3;
        secondsFrame = (secondsFrame + 1) % 60;
        next += std::chrono::nanoseconds(16666667);
        if (now - next > std::chrono::milliseconds(200))
            next = now;
        std::this_thread::sleep_until(next);
    }
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
