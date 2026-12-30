// Search beyond the walking graph. For each approach to a low wall with a
// clear launch column and a clear landing, jump from rest against its face.
#include "match.hpp"
using namespace sa;
int main(int argc, char **argv) {
    int errors = 0;
    for (const auto &map : arenas) {
        auto root = (argc > 1 ? std::string(argv[1]) + "/" : "build/assets/") + map.directory();
        World all(root + "warehouse.txt"), local = all;
        Navigation nav(root + "navigation.txt");
        int tried = 0, missed = 0, high = 0;
        for (const auto &n : nav.nodes) {
            // A jump from rest covers <41 units. Include all shapes within
            // that run plus the approach, the pawn's radius and a margin.
            local.boxes.clear();
            for (const auto &b : all.boxes)
                if (b.lo.x <= n.pos.x + 112 && b.hi.x >= n.pos.x - 112 &&
                    b.lo.y <= n.pos.y + 112 && b.hi.y >= n.pos.y - 112)
                    local.boxes.push_back(b);
            for (Vec d : {Vec{1,0}, Vec{-1,0}, Vec{0,1}, Vec{0,-1}}) {
                auto face = local.sweep(n.pos, d * 40, standingHeight);
                if (face.time == 1) continue;
                Pawn p;
                p.pos = n.pos;
                (face.alongX ? p.pos.x : p.pos.y) = face.edge;
                if (!local.clear(p.pos, standingHeight) ||
                    local.clear(p.pos - Vec{0,0,.1f}, standingHeight)) continue;
                auto edge = local.sweep(p.pos, d * 1, standingHeight);
                float rise = edge.top - p.pos.z;
                if (rise <= stepHeight || rise > 116.5f) continue;
                p.duck = rise > 106.5f;
                Vec landing = p.pos + d * 3 + Vec{0,0,rise};
                float apex = p.jumpSpeed() * p.jumpSpeed() / (-2 * gravityZ);
                if (!local.clear(p.pos, p.height() + apex) ||
                    !local.clear(landing, p.height() + apex - rise) ||
                    local.clear(landing - Vec{0,0,.1f}, p.height()) ||
                    local.sweep({p.pos.x, p.pos.y, landing.z}, d * 40, p.height() + apex - rise).time < 1)
                    continue;
                Vec start = p.pos;
                ++tried;
                high += p.duck;
                for (int tick = 0; tick < 54 && (!tick || !p.ground); ++tick)
                    local.move(p, {0, Forward | (tick == 0 ? Jump : 0), std::atan2(d.y, d.x)});
                if (!p.ground || p.pos.z < landing.z - .01f || (p.pos - start).dot(d) <= 0 ||
                    !local.clear(p.pos, p.height())) {
                    if (++missed <= 2)
                        std::cerr << map.code << " start " << start << " target " << landing << " got " << p.pos << '\n';
                }
            }
        }
        std::cout << map.code << " attempts " << tried << " crouched " << high << " missed " << missed << std::endl;
        errors += missed + !tried;
    }
    return errors != 0;
}
