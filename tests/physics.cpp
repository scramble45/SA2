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
        if (!i) {
            World thin = world;
            thin.boxes = {{{-300, -300, -.05f}, {300, 300, 0}}, {{50, -300, 0}, {50.05f, 300, 500}}};
            Pawn p;
            p.pos.z = 90;
            p.vel = {0, 0, -1200};
            Corpse body;
            body.init(rig, thin, p, {}, false);
            assert(std::abs((body.pos[1] - body.prev[1]).len() / Corpse::step - 500) < .01f);
            auto count = body.links.size();
            body.advance(rig, thin, .1f);
            assert(body.ticks == 12);
            p.vel = {};
            body.init(rig, thin, p, {}, false);
            assert(body.ticks == 0 && body.links.size() == count && body.near.empty());
            body.near = {&thin.boxes[0], &thin.boxes[1]};
            Vec from{0, 0, 30};
            body.prev[0] = from;
            body.pos[0] = {95, 25, -55};
            body.continuous(0, from);
            assert(body.pos[0].z >= body.radii[0] && body.pos[0].z < body.radii[0] + .01f);
            assert(body.pos[0].x <= 50 - body.radii[0] && body.pos[0].x > 49.99f - body.radii[0]);
            assert(std::abs(body.pos[0].y - 25) < .001f && body.prev[0].y < body.pos[0].y);
            Impact impact{{1, 0, 0}, true};
            assert(impact.impulse(true).x == 25 && impact.impulse(false).x == 7500);
            Rig::Pose expected;
            for (int hz : {60, 62, 84, 120, 144, 240, 1000}) {
                body.init(rig, thin, p, impact.impulse(false), true);
                for (int n = 0; n < hz; ++n) {
                    body.advance(rig, thin, 1.f / hz);
                    for (int j = 0; j < 18; ++j) {
                        assert(body.pos[j].z >= body.radii[j] - .01f);
                        assert(body.pos[j].x <= 50.01f - body.radii[j]);
                    }
                }
                assert(body.ticks == 120);
                if (hz == 60)
                    expected = body.pos;
                for (int j = 0; j < 18; ++j)
                    assert((body.pos[j] - expected[j]).len() < .0001f);
            }
        }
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
