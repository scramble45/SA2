#include "match.hpp"
#include "net.hpp"
#include <chrono>
#include <cstdlib>
#include <deque>
#include <thread>
using namespace sa;
using Clock = std::chrono::steady_clock;
struct Peer : net::Stream {
    int id, sequence = 0, stale = 0;
    std::string room;
    std::deque<Input> queue;
    Clock::time_point last = Clock::now();
    Peer(net::Socket fd, int id) : Stream(fd), id(id) {}
};
int main(int argc, char **argv) try {
    net::init();
    std::string bindIP = "127.0.0.1", assets = "assets";
    int port = 7450, fill = 2, goal = 30;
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
    World world(assets + "/warehouse.txt");
    Navigation nav(assets + "/navigation.txt");
    if (fill > 1 && nav.nodes.empty())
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
    std::map<std::string, Match> rooms;
    std::map<int, Peer> peers;
    int nextID = 1;
    std::cout << "Warehouse listening on " << bindIP << ":" << port << ", fill " << fill << ", goal "
              << goal << std::endl;
    auto next = Clock::now();
    int frame = 0;
    for (;;) {
        auto now = Clock::now();
        auto fd = accept(listener, nullptr, nullptr);
        if (fd != net::invalid) {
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
            auto parse = [&](const std::string &line) {
                std::istringstream in(line);
                std::string tag, extra;
                in >> tag;
                c.last = now;
                if (c.room.empty()) {
                    std::string room, name;
                    if (tag != "SA2R1" || !(in >> room >> name) || in >> extra || !label(room, 40) ||
                        !label(name, 16))
                        return false;
                    if (lock && room != lock)
                        return false;
                    if (rooms.size() >= 16 && !rooms.count(room))
                        return false;
                    Match &m = rooms.try_emplace(room, world, nav, goal, fill).first->second;
                    if (!m.join(c.id, name))
                        return false;
                    c.room = room;
                    c.output = "W " + std::to_string(c.id) + "\n" + m.snapshot();
                    std::cout << "Joined player " << c.id << " (" << m.players.size() << " in match)"
                              << std::endl;
                    return true;
                }
                Input a;
                if (tag != "I" || !(in >> a.seq >> a.keys >> a.yaw >> a.pitch) || in >> extra ||
                    a.seq <= c.sequence || a.keys < 0 || a.keys > 511 || !std::isfinite(a.yaw) ||
                    !std::isfinite(a.pitch) || std::abs(a.pitch) > 1.56f || std::abs(a.yaw) > 6.29f ||
                    c.queue.size() >= 80)
                    return false;
                c.sequence = a.seq;
                c.queue.push_back(a);
                return true;
            };
            if (!c.flush() || !c.receive(160, parse) ||
                now - c.last > std::chrono::seconds(c.room.empty() ? 8 : 20)) {
                if (!c.room.empty()) {
                    Match &m = rooms.at(c.room);
                    m.remove(c.id);
                    if (m.players.empty())
                        rooms.erase(c.room);
                    std::cout << "Left player " << c.id << std::endl;
                }
                net::close(c.fd);
                it = peers.erase(it);
                continue;
            }
            if (!c.room.empty()) {
                Fighter &p = rooms.at(c.room).players.at(c.id);
                // Discard old jitter backlog instead of simulating extra movement per client.
                while (c.queue.size() > 6)
                    c.queue.pop_front();
                if (!c.queue.empty()) {
                    p.action = c.queue.front();
                    c.queue.pop_front();
                    p.seq = p.action.seq;
                    c.stale = 0;
                } else if (++c.stale > 9)
                    p.action.keys = 0;
            }
            ++it;
        }
        for (auto &[key, room] : rooms) {
            room.tick();
            if (frame % 3 == 0) {
                auto snap = room.events + room.snapshot();
                room.events.clear();
                for (auto &[id, c] : peers)
                    if (c.room == key)
                        c.output += snap;
            }
        }
        frame = (frame + 1) % 3;
        next += std::chrono::nanoseconds(16666667);
        if (now - next > std::chrono::milliseconds(200))
            next = now;
        std::this_thread::sleep_until(next);
    }
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
