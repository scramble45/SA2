#include "articulation.hpp"
#include <cassert>
#include <chrono>
using namespace sa;

static float gap(const Articulation &sim) {
    float worst = 0;
    for (size_t i = 1; i < sim.bodies.size(); ++i) {
        const auto &joint = sim.asset.parts[i];
        auto a = sim.bodies[i]->getWorldTransform() * joint.pivot;
        auto b = sim.bodies[joint.parent]->getWorldTransform() * joint.socket;
        worst = std::max(worst, a.getOrigin().distance(b.getOrigin()));
    }
    return worst;
}

static float energy(const Articulation &sim) {
    float sum = 0;
    for (const auto &b : sim.bodies) {
        auto w = b->getAngularVelocity();
        sum += b->getLinearVelocity().length2() / b->getInvMass() +
               w.dot(b->getInvInertiaTensorWorld().inverse() * w);
    }
    return .5f * sum;
}

static void checkConnected(const Articulation &sim) {
    auto point = [&](size_t i, btVector3 joint) {
        auto local = sim.root.invXform(sim.initial[i].invXform(joint));
        return sim.relative[i] * local;
    };
    for (size_t i = 1; i < sim.bodies.size(); ++i) {
        const auto &s = sim.asset.parts[i];
        auto a = point(i, s.pivot.getOrigin());
        auto b = point(s.parent, s.socket.getOrigin());
        assert(a.distance(b) < .0001f);
    }
}

static void rates(const World &world, const PhysicsAsset &asset, const Rig &rig) {
    Pawn p;
    p.pos = {4, 7, 80};
    p.vel = {0, 0, -800};
    std::vector<btTransform> reference;
    for (int fps : {60, 4, 30, 62, 120, 144, 240, 1000}) {
        FallenBody body;
        body.begin(asset, rig, world, p, {{1, 0, 0}, true}, false, 0, nullptr);
        for (int i = 0; i < fps; ++i)
            body.advance(rig, world, 1.f / fps);
        assert(body.ticks == 120);
        auto &frames = body.physical->relative;
        if (reference.empty())
            reference = frames;
        for (size_t i = 0; i < frames.size(); ++i) {
            assert(frames[i].getOrigin().distance(reference[i].getOrigin()) < .0001f);
            assert(std::abs(frames[i].getRotation().dot(reference[i].getRotation())) > .99999f);
        }
    }
}

int main() {
    World world("assets/warehouse.txt");
    world.boxes = {{{-1500, -1500, -.1f}, {1500, 1500, 0}}, {{100, -500, 0}, {100.1f, 500, 500}}};
    int falls = 0, joints = 0;
    float residual = 0, peak = 0, depth = 0, stretch = 0;
    auto start = std::chrono::steady_clock::now();
    for (int character = 0; character < 18; ++character) {
        const auto prefix = families.at(character).prefix();
        std::ifstream in("assets/" + prefix + "soldier.rig", std::ios::binary);
        uint32_t h[3];
        assert(in.read((char *)h, sizeof h));
        Rig rig;
        rig.load(prefix, h[2]);
        Locomotion motion;
        assert(motion.prepare(prefix, h[2]));
        PhysicsAsset asset;
        asset.load(prefix, h[2]);
        assert(asset.parts.size() == (character == 6 ? 23 : character == 8 ? 26 : 20));
        if (!character || character == 6)
            rates(world, asset, rig);
        joints += asset.parts.size() - 1;
        for (int trial = 0; trial < 5; ++trial) {
            Pawn p;
            p.id = trial;
            p.character = character;
            p.duck = trial == 1;
            p.ground = trial != 2;
            p.pos = {-45, 0, p.ground ? 0.f : 65.f};
            p.vel = trial == 0 ? Vec{330, 0, 0} : trial == 2 ? Vec{180, 0, -250} : Vec{};
            PhysicalPose last;
            int frame = trial == 3 ? 9 : 0;
            const auto *pose = trial < 3 ? &last : nullptr;
            if (pose)
                for (int i = 0; i < 6; ++i) {
                    p.pos = p.pos + p.vel * dt;
                    p.yaw = .03f * i;
                    assert(motion.sample(p, i * dt, prefix, h[2], &world));
                    last.record(motion, p, i * dt);
                }
            FallenBody body;
            Impact hit{{1, 0, 0}, trial == 2, p.pos + Vec{0, 0, 70}, trial == 0};
            body.begin(asset, rig, world, p, hit, p.ground, frame, pose);
            body.advance(rig, world, 0);
            assert(body.physical && body.physical->joints.size() + 1 == asset.parts.size());
            auto &sim = *body.physical;
            if (pose) {
                for (size_t v = 0; v < h[2]; v += 37) {
                    Vec original = p.pos + Vec{0, 0, -2} +
                                   Corpse::turn(motion.skin(last.matrices, v), p.yaw) * .7f;
                    assert((body.vertex(motion, v) - original).len() < .002f);
                }
            } else {
                std::vector<Vec> clip(h[2]);
                std::ifstream source("assets/" + prefix + "soldier-death.frames",
                                     std::ios::binary | std::ios::ate);
                source.seekg(frame * (source.tellg() / 10));
                assert(source.read((char *)clip.data(), sizeof(Vec) * h[2]));
                for (size_t v = 0; v < h[2]; v += 37) {
                    Vec v0 = clip[v] - Vec{rig.centers[0].x, rig.centers[0].y, 0};
                    assert((body.vertex(motion, v) - (p.pos + v0 * .7f)).len() < .002f);
                }
            }
            assert(sim.simulation.getNumConstraints() == int(asset.parts.size()) - 1);
            for (int i = 0; i < 240; ++i) {
                body.advance(rig, world, 1.f / 60);
                if (i >= 6)
                    checkConnected(sim);
                float e = energy(sim);
                assert(std::isfinite(e));
                peak = std::max(peak, e);
                for (const auto &b : sim.bodies) {
                    auto pos = b->getCenterOfMassPosition();
                    depth = std::max({depth, -pos.z(), pos.x() - 1.f});
                    assert(pos.length() < 12);
                }
                if (i > 60)
                    stretch = std::max(stretch, gap(sim));
            }
            // A running body can settle with the shoulders braced against
            // the wall. A high head in free space would indicate a stuck rig.
            if (body.pos[3].z >= 55) {
                bool braced = false;
                for (int i = 0; i < sim.dispatcher.getNumManifolds(); ++i) {
                    auto *contact = sim.dispatcher.getManifoldByIndexInternal(i);
                    for (int j = 0; j < contact->getNumContacts(); ++j) {
                        auto &point = contact->getContactPoint(j);
                        braced |= point.getDistance() < .005f &&
                                  std::abs(point.getPositionWorldOnB().x() - 1.f) < .01f &&
                                  std::abs(point.m_normalWorldOnB.x()) > .9f;
                    }
                }
                assert(braced && body.pos[3].z < 85);
            }
            assert(body.pos[0].z < 40);
            residual = std::max(residual, energy(sim));
            ++falls;
        }
    }
    std::cout << falls << " falls, " << joints << " joints. Worst energy " << peak << " final "
              << residual << " floor/wall crossing " << depth << " joint gap " << stretch << " m, "
              << std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count() << " s"
              << std::endl;
    assert(depth < .001f && stretch < .05f && residual < 10 && peak < 10000);
}
