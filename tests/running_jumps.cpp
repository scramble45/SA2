// Exercise actual running starts and landings beyond the navigation graph,
// including footprints which overlap only an edge or corner of a prop.
#include "match.hpp"
using namespace sa;

struct Audit {
    World empty;
    const World &all;
    std::map<std::pair<int, int>, World> tiles;
    const std::string &map;
    int jumps = 0, raised = 0, edges = 0, corners = 0, walked = 0, falls = 0, invalid = 0;

    Audit(const World &world, const std::string &name) : empty(world), all(world), map(name) {
        empty.boxes.clear();
    }
    // Preserve source order. Each tile includes the full pawn footprint and
    // more than one tick of motion beyond every edge, even at running speed.
    const World &nearby(Vec pos) {
        constexpr float size = 128, pad = pawnRadius + 64;
        int x = int(std::floor(pos.x / size)), y = int(std::floor(pos.y / size));
        auto [it, added] = tiles.try_emplace(std::make_pair(x, y), empty);
        if (added)
            for (const auto &b : all.boxes)
                if (b.lo.x <= (x + 1) * size + pad && b.hi.x >= x * size - pad &&
                    b.lo.y <= (y + 1) * size + pad && b.hi.y >= y * size - pad)
                    it->second.boxes.push_back(b);
        return it->second;
    }
    // Number of horizontal axes where only the pawn's radius supplies support.
    int support(const World &world, Vec pos) const {
        int result = 3;
        for (const Box &b : world.boxes)
            if (std::abs(b.hi.z - pos.z) < .001f && b.over(pos)) {
                int x = pos.x < b.lo.x || pos.x > b.hi.x;
                int y = pos.y < b.lo.y || pos.y > b.hi.y;
                result = std::min(result, x + y);
            }
        return result;
    }
    void run(Vec start, float yaw) {
        Pawn p;
        p.pos = start;
        Vec launch = start, landing = start;
        bool landed = false, off = false;
        // Seven ticks of real acceleration before takeoff. Reject approaches
        // interrupted by a wall, ladder or drop before reaching full speed.
        constexpr int takeoff = 7;
        for (int tick = 0; tick < 260; ++tick) {
            if (tick == takeoff) {
                if (!p.ground || p.vel.len() < groundSpeed - .01f)
                    return;
                launch = p.pos;
                ++jumps;
            }
            int keys = Forward | (tick == takeoff ? Jump : 0) | (landed ? Walk : 0);
            const auto &world = nearby(p.pos);
            Vec before = p.pos;
            if (world.move(p, {0, keys, yaw}) == Movement::Climbing)
                return;
            int where = p.ground ? support(world, p.pos) : 0;
            if (where == 3 || !world.clear(p.pos, p.height())) {
                if (++invalid <= 3)
                    std::cerr << map << " invalid " << start << " yaw " << yaw << " tick " << tick
                              << " before " << before << " after " << p.pos << '\n';
                return;
            }
            if (tick < takeoff) {
                if (!p.ground)
                    return;
                continue;
            }
            if (p.pos.z < all.minHeight || p.pos.z > all.maxHeight || tick == 259) {
                if (++falls <= 6)
                    std::cerr << map << " fell " << start << " yaw " << yaw << " launch " << launch
                              << " landing " << landing << " end " << p.pos << '\n';
                return;
            }
            if (!p.ground) {
                off |= landed;
                continue;
            }
            if (!landed) {
                if (p.pos.z <= launch.z + stepHeight)
                    return;
                landed = true;
                landing = p.pos;
                ++raised;
                edges += where == 1;
                corners += where == 2;
            } else if (off) {
                ++walked;
                return;
            } else if ((p.pos - landing).len() >= walkSpeed || (p.pos - before).len() < .01f)
                return;
        }
    }
};
int main(int argc, char **argv) {
    int errors = 0;
    for (const auto &arena : arenas) {
        auto root = (argc > 1 ? std::string(argv[1]) + "/" : "build/assets/") + arena.directory();
        World world(root + "warehouse.txt");
        Navigation nav(root + "navigation.txt");
        Audit a(world, arena.code);
        for (const auto &n : nav.nodes) {
            const auto &tile = a.nearby(n.pos);
            if (!tile.clear(n.pos, standingHeight) || a.support(tile, n.pos) == 3)
                throw std::runtime_error(arena.code + " invalid running start");
            for (int direction = 0; direction < 8; ++direction)
                a.run(n.pos, direction * pi / 4);
        }
        std::cout << arena.code << " running " << a.jumps << " raised " << a.raised
                  << " edge " << a.edges << " corner " << a.corners << " walked off " << a.walked
                  << " fell " << a.falls << " invalid " << a.invalid << std::endl;
        if (!a.edges || !a.corners || !a.walked || a.invalid || a.falls)
            ++errors;
    }
    return errors != 0;
}
