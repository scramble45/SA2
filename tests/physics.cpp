#include "ragdoll.hpp"
#include <cassert>
using namespace sa;
static void checkSupports(const Rig &rig, const World &world, int character) {
    Pawn p;
    p.character = character;
    Corpse body;
    p.pos.z = 100;
    body.init(rig, world, p, {}, false);
    assert(body.inv[0] == 1 && body.inv[6] > body.inv[1] && body.inv[3] < body.inv[13]);
    for (auto link : body.links) {
        // Equal and opposite constraint impulses preserve center of mass.
        assert(std::abs(link.share / body.inv[link.a] - (1 - link.share) / body.inv[link.b]) < 1.e-5f);
    }
    for (int a : {4, 5, 7, 8, 10, 11, 14, 15}) {
        int b = a + 1;
        float radius = std::min(body.radii[a], body.radii[b]);
        for (bool wall : {false, true}) {
            auto orient = [wall](float x, float y, float z) {
                return wall ? Vec{z, y, x} : Vec{x, y, z};
            };
            Box rail{orient(-.1f, -20, -.05f), orient(.1f, 20, 0)};
            body.near = {&rail};
            for (float start : {30.f, radius + .01f, radius - .2f}) {
                const float end = start == 30 ? -30 : radius - .2f;
                body.prev[a] = orient(-12, 0, start);
                body.prev[b] = orient(12, 0, start);
                body.pos[a] = orient(-12, 1, end);
                body.pos[b] = orient(12, 1, end);
                auto before = body.prev;
                body.limb(a, before);
                Vec n = orient(0, 0, 1);
                Vec mid = (body.pos[a] + body.pos[b]) * .5f;
                assert(mid.dot(n) >= radius - .01f);
                Vec velocity = mid - (body.prev[a] + body.prev[b]) * .5f;
                // Equal and opposite impulses at the contact can rotate the
                // shaft about its center of mass. They must not create energy.
                Vec va = body.pos[a] - body.prev[a], vb = body.pos[b] - body.prev[b];
                float incoming = (1 + (end - start) * (end - start)) * (1 / body.inv[a] + 1 / body.inv[b]);
                float outgoing = va.dot(va) / body.inv[a] + vb.dot(vb) / body.inv[b];
                assert(outgoing <= incoming * 1.00001f);
                assert(std::abs(velocity.y - 1) < .001f && velocity.dot(n) >= -.001f);
            }
            body.near.clear();
        }
    }
}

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
        checkSupports(rig, world, i);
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
            Vec hips = body.pos[0];
            body.advance(rig, thin, Corpse::step * 1.5f);
            auto &segment = body.bones[1];
            Vec visible = segment.rotate(rig.centers[0]) * .7f + segment.offset;
            assert((visible - (hips + body.pos[0]) * .5f).len() < .001f);
            body.init(rig, thin, p, {}, false);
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
            impact.scale = Impact::radialScale(200, blastRadius);
            assert(impact.impulse(true).x == 18.75f && impact.impulse(false).x == 5625);
            assert(Impact::radialScale(0, blastRadius) == 1 && Impact::radialScale(400, blastRadius) == .5f);
            assert(Impact::radialScale(1000, blastRadius) == 0);
            impact.scale = 1;
            Rig::Pose expected;
            for (int hz : {60, 4, 5, 8, 10, 30, 62, 84, 120, 144, 240, 1000}) {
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
    std::cout << count << " simulated falls and 864 limb contact checks passed\n";
}
