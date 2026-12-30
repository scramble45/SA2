#include "match.hpp"
#include "shared.hpp"

using namespace sa;

// Exercise the same clearance, step-up, acceleration and gravity as the game.
// Follow a single route without opponents or weapon logic changing our target.
static bool walk(const World &world, const Navigation &nav, Vec from, Vec to) {
    Pawn pawn;
    pawn.pos = from;
    auto path = nav.path(from, to);
    if (path.empty())
        return false;
    for (int tick = 0; tick < 30 * 60; ++tick) {
        while (!path.empty() && std::hypot(path.back().x - pawn.pos.x, path.back().y - pawn.pos.y) < 8)
            path.pop_back();
        if (path.empty())
            return (to - pawn.pos).len() < 32;
        Vec d = path.back() - pawn.pos;
        world.move(pawn, {0, Forward, std::atan2(d.y, d.x), 0});
    }
    std::cerr << "Blocked near " << pawn.pos << " walking from " << from << " to " << to << '\n';
    return false;
}

int main() {
    World world("build/assets/warehouse.txt");
    Navigation nav("build/assets/navigation.txt");
    if (nav.nodes.empty() || world.starts[0].size() != 8 || world.starts[1].size() != 8)
        throw std::runtime_error("Expected Warehouse navigation and eight starts per team");
    int completed = 0;
    for (int team : {0, 1})
        for (auto from : world.starts[team])
            for (auto to : world.starts[1 - team])
                completed += walk(world, nav, from.pos, to.pos);
    std::cout << completed << "/128 cross-team spawn routes passed\n";
    return completed == 128 ? 0 : 1;
}
