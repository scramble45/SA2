#include "ragdoll.hpp"
#include <cassert>
using namespace sa;
int main() {
    World world("assets/warehouse.txt");
    world.boxes = {{{-500, -500, -10}, {500, 500, 0}}, {{100, -500, 0}, {130, 500, 400}}};
    int count = 0;
    for (int i = 0; i < int(families.size()); ++i) {
        Rig rig;
        auto prefix = families[i].prefix();
        std::ifstream f("assets/" + prefix + "soldier.rig", std::ios::binary);
        uint32_t header[3];
        assert(f.read((char *)header, 12));
        rig.load(prefix, header[2]);
        for (int frame : {0, 9}) {
            Corpse body;
            Pawn p;
            p.character = i;
            p.yaw = .12f;
            if (!frame) {
                p.pos.z = 110;
                p.vel = {150, -40, 0};
            }
            body.init(rig, world, p, {325, 20, 12}, true, frame);
            if (!frame) {
                Vec origin = rig.centers[0];
                origin.z = 0;
                for (auto &v : rig.vertices) {
                    Vec expected = p.pos + Corpse::turn((v.rest - origin) * .7f, p.yaw);
                    assert((body.skin(v, v.rest) - expected).len() < .002f);
                }
            }
            for (int j = 0; j < 295; ++j) {
                body.advance(rig, world, 1.f / 60);
                for (int k = 0; k < 18; ++k) {
                    Vec q = body.pos[k];
                    assert(std::isfinite(q.len()) && q.z >= body.radii[k] - .01f &&
                           q.x <= 100.01f - body.radii[k]);
                }
            }
            assert(body.pos[0].z < 25 && body.pos[3].z < 35);
            ++count;
        }
    }
    std::cout << count << " simulated falls, floor and wall contacts passed\n";
}
