// Exercise both directions of every opposing start pair in the additional PvP maps.
#include "match.hpp"
#include <limits>

using namespace sa;

static int walk(const World &world, const Navigation &nav, Vec from, Vec to) {
    Pawn pawn;
    pawn.pos = from;
    auto route = nav.path(from, to);
    if (route.empty())
        return -1;
    for (int tick = 0; tick <= 50 * 60; ++tick) {
        while (!route.empty() && std::hypot(route.back().x - pawn.pos.x, route.back().y - pawn.pos.y) < 8)
            route.pop_back();
        if (route.empty())
            return (to - pawn.pos).len() < 32 ? tick : -1;
        Vec d = route.back() - pawn.pos;
        world.move(pawn, {0, Forward, std::atan2(d.y, d.x), 0});
    }
    return -1;
}

static bool check(const std::string &base, const std::string &name, size_t perTeam) {
    std::string path = base + "/" + name;
    World world(path + "/warehouse.txt");
    Navigation nav(path + "/navigation.txt");
    if (nav.nodes.empty() || world.starts[0].size() != perTeam || world.starts[1].size() != perTeam)
        throw std::runtime_error(name + " has unexpected team sizes or missing navigation");
    int tests = 0, passed = 0, longest = 0;
    float minZ = std::numeric_limits<float>::max(), maxZ = -minZ;
    for (int team : {0, 1}) {
        for (auto from : world.starts[team]) {
            Vec feet = from.pos;
            minZ = std::min(minZ, feet.z);
            maxZ = std::max(maxZ, feet.z);
            if (!world.clear(feet, 128) || world.clear(feet - Vec{0, 0, .1f}, 128) ||
                (nav.nodes[nav.closest(feet)].pos - feet).len() > .001f)
                throw std::runtime_error(name + " has an obstructed, unsupported or isolated start");
            for (auto to : world.starts[1 - team]) {
                ++tests;
                int ticks = walk(world, nav, feet, to.pos);
                if (ticks < 0) {
                    std::cerr << "Failed route in " << name << " from " << feet << " to " << to.pos << '\n';
                    continue;
                }
                ++passed;
                longest = std::max(longest, ticks);
            }
        }
    }
    std::cout << "  \"" << name << "\": {\"starts_per_team\": " << perTeam
              << ", \"floor_z\": [" << minZ << ", " << maxZ << "], \"boxes\": " << world.boxes.size()
              << ", \"nodes\": " << nav.nodes.size() << ", \"routes\": " << tests
              << ", \"passed\": " << passed << ", \"max_ticks\": " << longest << "}";
    return passed == tests;
}

int main(int argc, char **argv) {
    std::string base = argc > 1 ? argv[1] : "build/assets/maps";
    const std::map<std::string, size_t> expected = {
        {"3Supply", 8},    {"ASupply", 8},    {"CastleTown", 8}, {"CrossCounter", 8},
        {"Duo", 3},        {"MGarden", 8},    {"Mansion", 8},    {"NigerDelta", 6},
        {"RadarSite", 8},  {"Salvatore", 8},  {"StormVill", 12}, {"Waterfall", 8},
    };
    bool ok = true;
    std::cout << "{\n";
    for (auto &[name, count] : expected) {
        if (name != expected.begin()->first)
            std::cout << ",\n";
        ok &= check(base, name, count);
    }
    std::cout << "\n}\n";
    return ok ? 0 : 1;
}
