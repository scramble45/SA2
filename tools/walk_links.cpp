// Validate directed bot links against the same movement and geometry as matches.
// Run offline so that a server restart never has to simulate the graph.
#include "match.hpp"
#include <filesystem>
#include <iomanip>

using namespace sa;
namespace fs = std::filesystem;

static bool walk(const World &world, Vec start, Vec end) {
    Pawn pawn;
    pawn.pos = start;
    for (int tick = 0; tick <= 30; ++tick) {
        Vec d = end - pawn.pos;
        if (std::hypot(d.x, d.y) < 8)
            return std::abs(d.z) <= stepHeight + .01f;
        if (world.move(pawn, {0, Forward, std::atan2(d.y, d.x), 0}) == Movement::Climbing)
            return false; // Walking links have no ladder action.
    }
    return false;
}

static std::vector<bool> reachable(const Navigation &nav, int start, bool reverse) {
    std::vector<std::vector<int>> edges(nav.nodes.size());
    for (size_t i = 0; i < nav.nodes.size(); ++i)
        for (int j : nav.nodes[i].edges)
            if (reverse)
                edges[j].push_back(i);
            else
                edges[i].push_back(j);
    std::vector<bool> seen(nav.nodes.size());
    std::vector<int> pending{start};
    seen[start] = true;
    for (size_t i = 0; i < pending.size(); ++i)
        for (int j : edges[pending[i]])
            if (!seen[j]) {
                seen[j] = true;
                pending.push_back(j);
            }
    return seen;
}

static void filter(const fs::path &source, const fs::path &dest, const Arena &map) {
    World world((source / "warehouse.txt").string());
    Navigation nav((source / "navigation.txt").string());
    if (nav.nodes.empty())
        throw std::runtime_error(map.code + " missing bot graph");
    size_t tested = 0, rejected = 0;
    for (auto &node : nav.nodes) {
        if (!world.clear(node.pos, standingHeight) ||
            world.clear(node.pos - Vec{0, 0, .1f}, standingHeight)) {
            std::cerr << map.code << " blocked or unsupported waypoint " << node.pos << '\n';
            throw std::runtime_error("Invalid navigation surface");
        }
        auto &edges = node.edges;
        tested += edges.size();
        auto last = std::remove_if(edges.begin(), edges.end(), [&](int j) {
            return !walk(world, node.pos, nav.nodes[j].pos);
        });
        rejected += edges.end() - last;
        edges.erase(last, edges.end());
    }

    // Nearest-point lookup must never send a bot into a one-way trap.
    int start = nav.closest(world.starts[0].front().pos);
    auto out = reachable(nav, start, false), back = reachable(nav, start, true);
    std::vector<int> ids(nav.nodes.size(), -1);
    int count = 0;
    for (size_t i = 0; i < ids.size(); ++i)
        if (out[i] && back[i])
            ids[i] = count++;
    for (auto &team : world.starts)
        for (auto &spawn : team)
            if (ids[nav.closest(spawn.pos)] < 0)
                throw std::runtime_error(map.code + " disconnected team start");

    fs::create_directories(dest);
    std::ofstream file;
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(dest / "navigation.txt");
    file << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] < 0)
            continue;
        file << nav.nodes[i].pos;
        for (int j : nav.nodes[i].edges)
            if (ids[j] >= 0)
                file << ' ' << ids[j];
        file << '\n';
    }
    file.close();
    std::cout << map.code << " tested " << tested << " rejected " << rejected << " isolated "
              << ids.size() - count << std::endl;
}

int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    for (auto &map : arenas)
        filter(fs::path(argv[1]) / map.directory(), fs::path(argv[2]) / map.directory(), map);
}
