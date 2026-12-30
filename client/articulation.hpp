#pragma once
#include "locomotion.hpp"
#include <btBulletDynamicsCommon.h>
#include <memory>

namespace sa {
// PHS1 stores the actual PSK bone frames and the source PhysicsAsset in mesh
// centimeters. Bullet uses meters. Actor coordinates are already scaled.
struct PhysicsAsset {
    static constexpr float mesh = .007f, level = .01f;
    static btVector3 vector(Vec a) { return {a.x, a.y, a.z}; }
    static Vec vec(btVector3 a) { return {a.x(), a.y(), a.z()}; }
    static btTransform matrix(const PoseBank::Matrix &m) {
        return btTransform(btMatrix3x3(m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]),
                           btVector3(m[3], m[7], m[11]) * mesh);
    }
    struct Part {
        uint32_t bone, parent, hair;
        btTransform bind, center, pivot, socket;
        btVector3 limits, inertia;
        float mass;
        std::vector<std::unique_ptr<btCollisionShape>> shapes;
        std::unique_ptr<btCompoundShape> hull;
    };
    std::vector<Part> parts;
    std::vector<uint8_t> owner;
    std::array<uint8_t, 18> bones{};
    std::array<PoseBank::Matrices, 10> clip;
    float friction = 0, restitution = 0, linear = 0, angular = 0;
    void load(const std::string &prefix, size_t count) {
        std::string path = "assets/" + prefix + "soldier.phys";
        std::ifstream file(path, std::ios::binary);
        if (!file)
            return; // Older data packs use RIG1.
        auto check = [&](bool ok) {
            if (!ok)
                throw std::runtime_error("Invalid character physics " + path);
        };
        auto read = [&](auto &v) { PoseBank::readBytes(file, &v, sizeof v); };
        auto scalar = [&](float lo, float hi) {
            float x;
            read(x);
            check(x >= lo && x <= hi);
            return x;
        };
        auto xyz = [&](float lo, float hi) {
            Vec v;
            read(v);
            for (float x : {v.x, v.y, v.z})
                check(x >= lo && x <= hi);
            return vector(v);
        };
        auto validated = [&](const PoseBank::Matrix &m, bool mirrored) {
            auto t = matrix(m);
            auto &r = t.getBasis();
            check(t.getOrigin().length2() < 100 &&
                  std::abs(r.determinant() - (mirrored ? -1 : 1)) < .002f);
            for (int i = 0; i < 3; ++i)
                check(std::abs(r[i].length2() - 1) < .002f);
            return t;
        };
        auto frame = [&](bool mirrored = false) {
            PoseBank::Matrix m;
            read(m);
            return validated(m, mirrored);
        };
        uint32_t h[4];
        read(h);
        check(h[0] == 0x31534850 && h[1] >= 20 && h[1] <= 32 && (h[2] == 81 || h[2] == 117) &&
              h[3] == count);
        friction = scalar(0, 10);
        restitution = scalar(0, 1);
        linear = scalar(0, 20);
        angular = scalar(0, 20);
        parts.resize(h[1]);
        owner.resize(h[2]);
        PoseBank::readBytes(file, owner.data(), owner.size());
        read(bones);
        for (auto id : owner)
            check(id < parts.size());
        for (auto id : bones)
            check(id < owner.size());
        float total = 0;
        for (size_t i = 0; i < parts.size(); ++i) {
            auto &p = parts[i];
            read(p.bone);
            read(p.parent);
            read(p.hair);
            check(p.bone < owner.size() && owner[p.bone] == i && p.hair <= 1 &&
                  (i ? p.parent < i : p.parent == 0));
            p.bind = frame(true);
            uint32_t n;
            read(n);
            check(n && n <= 8);
            p.mass = scalar(.001f, 100000);
            total += p.mass;
            p.inertia = xyz(.0001f, 1.e5f) * (mesh * mesh);
            p.center = frame();
            p.hull = std::make_unique<btCompoundShape>();
            for (unsigned k = 0; k < n; ++k) {
                uint32_t type;
                read(type);
                auto dim = xyz(0, 100) * mesh;
                auto local = p.center.inverse() * frame();
                check(type <= 2 && dim.x() > .001f);
                if (!type) {
                    check(dim.y() > .001f && dim.z() > .001f);
                    p.shapes.emplace_back(new btBoxShape(dim * .5f));
                    p.shapes.back()->setMargin(.001f);
                } else if (type == 1)
                    p.shapes.emplace_back(new btSphereShape(dim.x()));
                else
                    p.shapes.emplace_back(new btCapsuleShapeZ(dim.x(), dim.y()));
                p.hull->addChildShape(local, p.shapes.back().get());
            }
            if (i) {
                p.pivot = p.center.inverse() * frame();
                p.socket = parts[p.parent].center.inverse() * frame();
                p.limits = xyz(0, pi + .0001f);
            }
        }
        // Keep the original relative masses and inertia per unit mass.
        for (auto &p : parts) {
            p.mass *= 70 / total;
            p.inertia *= p.mass;
        }
        for (auto &pose : clip) {
            pose.resize(owner.size());
            PoseBank::readBytes(file, pose.data(), sizeof(PoseBank::Matrix) * pose.size());
            for (const auto &m : pose)
                validated(m, true);
        }
        check(file.peek() == EOF);
    }
};

// Keep two actual displayed transforms. Finite differences across a teleport,
// source change, paused frame or camera cut do not describe limb momentum.
struct PhysicalPose : FallPose {
    PoseBank::Matrices previous;
    float elapsed = 0, priorYaw = 0;
    void record(const Locomotion &motion, const Pawn &p, float now) {
        elapsed = fresh(p, now) && std::cos(p.yaw - yaw) > .5f ? now - time : 0;
        priorYaw = yaw;
        if (elapsed > .0001f)
            previous.swap(matrices);
        else
            elapsed = 0;
        FallPose::record(motion, p, now);
    }
};

struct Articulation {
    using Asset = PhysicsAsset;
    using Matrices = PoseBank::Matrices;
    using Matrix = PoseBank::Matrix;
    const Asset &asset;
    // One island per cosmetic body, with a local set of nearby static shapes.
    btDefaultCollisionConfiguration config;
    btCollisionDispatcher dispatcher{&config};
    btDbvtBroadphase broadphase;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld simulation{&dispatcher, &broadphase, &solver, &config};
    std::vector<std::unique_ptr<btRigidBody>> bodies;
    std::vector<std::unique_ptr<btTypedConstraint>> joints;
    struct Obstacle {
        btBoxShape shape;
        btCollisionObject object;
        explicit Obstacle(const Box &b) : shape(Asset::vector(b.hi - b.lo) * .005f) {
            shape.setMargin(.0005f);
            object.setCollisionShape(&shape);
            object.setWorldTransform(
                btTransform(btQuaternion::getIdentity(), Asset::vector(b.lo + b.hi) * .005f));
            object.setFriction(.55f);
            object.setRestitution(.25f);
        }
    };
    std::vector<std::unique_ptr<Obstacle>> solids;
    btVector3 neighborhood{1e6f, 0, 0};
    std::vector<btTransform> initial, last, relative;
    float connection = 0;
    Matrices base, displayed;
    btTransform root;
    explicit Articulation(const Asset &a) : asset(a) {}
    ~Articulation() {
        for (auto &joint : joints)
            simulation.removeConstraint(joint.get());
        for (auto &body : bodies)
            simulation.removeRigidBody(body.get());
        for (auto &box : solids)
            simulation.removeCollisionObject(&box->object);
    }
    void terrain(const World &world, btVector3 center) {
        if ((center - neighborhood).length2() < 1)
            return;
        for (auto &box : solids)
            simulation.removeCollisionObject(&box->object);
        solids.clear();
        neighborhood = center;
        auto p = Asset::vec(center * 100);
        for (const auto &box : world.boxes) {
            if (box.hi.x < p.x - 350 || box.lo.x > p.x + 350 || box.hi.y < p.y - 350 ||
                box.lo.y > p.y + 350 || box.hi.z < p.z - 350 || box.lo.z > p.z + 350)
                continue;
            Vec extent = box.hi - box.lo;
            if (std::min({extent.x, extent.y, extent.z}) <= 0)
                continue;
            solids.emplace_back(new Obstacle(box));
            simulation.addCollisionObject(&solids.back()->object, 2, 1);
        }
    }
    void constrain(size_t i) {
        const auto &part = asset.parts[i];
        auto &a = *bodies[i], &b = *bodies[part.parent];
        auto limits = part.limits;
        if (limits.y() == 0 && limits.z() == 0) {
            // The elbows and knees have only Swing1, about the joint Z axis.
            auto hinge = new btHingeConstraint(a, b, part.pivot, part.socket);
            joints.emplace_back(hinge);
            hinge->setLimit(-limits.x(), limits.x(), .97f, .25f, 1);
        } else {
            auto cone = new btConeTwistConstraint(a, b, part.pivot, part.socket);
            joints.emplace_back(cone);
            cone->setLimit(limits.x(), limits.y(), limits.z(), .97f, .25f, 1);
            cone->setDamping(.08f);
        }
        simulation.addConstraint(joints.back().get(), true);
    }
    static btVector3 limited(btVector3 v, float maximum) {
        return v.length2() > maximum * maximum ? v.normalized() * maximum : v;
    }
    void start(const World &world, const Pawn &p, const Rig &rig, const PhysicalPose *live, int frame,
               const Impact &hit, bool supported) {
        simulation.setGravity({0, 0, gravityZ * Asset::level});
        auto &info = simulation.getSolverInfo();
        info.m_numIterations = 50;
        info.m_splitImpulse = true;
        info.m_splitImpulsePenetrationThreshold = -.001f;
        info.m_erp = 0.23f;
        info.m_erp2 = 0.15f;
        info.m_solverMode |= SOLVER_USE_2_FRICTION_DIRECTIONS;
        float yaw = live ? live->yaw : p.yaw;
        Vec origin = live ? live->origin + Vec{0, 0, -2}
                          : p.pos - Corpse::turn({rig.centers[0].x, rig.centers[0].y, 0}, yaw) * .7f;
        root = btTransform(btQuaternion({0, 0, 1}, yaw), Asset::vector(origin) * Asset::level);
        terrain(world, Asset::vector(p.pos) * Asset::level);
        base = live ? live->matrices : asset.clip[frame];
        displayed.resize(asset.owner.size());
        const auto *before = live    ? (live->elapsed ? &live->previous : nullptr)
                             : frame ? &asset.clip[frame - 1]
                                     : nullptr;
        auto prior = root;
        if (live)
            prior.setRotation(btQuaternion({0, 0, 1}, live->priorYaw));
        btVector3 mean(0, 0, 0);
        float total = 0;
        size_t target = asset.owner[asset.bones[hit.head ? 3 : 1]];
        float nearest = 1e9f;
        auto point = Asset::vector(hit.point) * Asset::level;
        for (size_t i = 0; i < asset.parts.size(); ++i) {
            const auto &s = asset.parts[i];
            auto local = s.bind * s.center;
            auto at = root * Asset::matrix(base[s.bone]) * local;
            initial.push_back(at.inverse());
            // An animation can already be reaching through a thin barrier.
            // Start the body on the same side as the pawn's collision center.
            auto anchor = Asset::vector(p.pos + Vec{0, 0, 48}) * Asset::level;
            btCollisionWorld::ClosestRayResultCallback ray(anchor, at.getOrigin());
            ray.m_collisionFilterMask = 2;
            simulation.rayTest(anchor, at.getOrigin(), ray);
            if (ray.hasHit() && std::abs(ray.m_hitNormalWorld.z()) < .9f) {
                btVector3 lo, hi;
                s.hull->getAabb(at, lo, hi);
                float radius = (hi - lo).dot(ray.m_hitNormalWorld.absolute()) * .5f;
                at.setOrigin(ray.m_hitPointWorld + ray.m_hitNormalWorld * radius);
            }
            last.push_back(at);
            btRigidBody::btRigidBodyConstructionInfo ci(s.mass, nullptr, s.hull.get(), s.inertia);
            ci.m_startWorldTransform = at;
            ci.m_friction = asset.friction;
            ci.m_restitution = asset.restitution;
            ci.m_linearDamping = 1 - std::exp(-asset.linear);
            ci.m_angularDamping = 1 - std::exp(-asset.angular);
            bodies.emplace_back(new btRigidBody(ci));
            auto &body = *bodies.back();
            body.setSleepingThresholds(.08f, .35f);
            if (before) {
                auto from = prior * Asset::matrix((*before)[s.bone]) * local;
                btVector3 v, w;
                btTransformUtil::calculateVelocity(from, at, live ? live->elapsed : 1.f / 6, v, w);
                body.setLinearVelocity(limited(v, 5));
                body.setAngularVelocity(limited(w, 18));
                mean += body.getLinearVelocity() * s.mass;
                total += s.mass;
            }
            simulation.addRigidBody(&body, 1, 3);
            if (i)
                constrain(i);
            if (!hit.head && hit.located && !s.hair) {
                btVector3 lo, hi;
                s.hull->getAabb(at, lo, hi);
                auto closest = point;
                closest.setMax(lo);
                closest.setMin(hi);
                float gap = closest.distance2(point) + .001f * point.distance2(at.getOrigin());
                if (gap < nearest) {
                    nearest = gap;
                    target = i;
                }
            }
        }
        if (!frame) {
            auto inherited = limited(Asset::vector(p.vel) * Asset::level, 5);
            if (total)
                inherited -= mean / total;
            for (auto &b : bodies)
                b->setLinearVelocity(b->getLinearVelocity() + inherited);
            auto &body = *bodies[target];
            auto arm = hit.located ? limited(point - body.getCenterOfMassPosition(), .15f)
                                   : btVector3(0, 0, 0);
            body.applyImpulse(
                Asset::vector(hit.impulse(supported)) * (Asset::level / body.getInvMass()), arm);
            body.setAngularVelocity(limited(body.getAngularVelocity(), 45));
        }
        relative.resize(bodies.size());
        interpolate(0);
    }
    void step(const World &world) {
        terrain(world, bodies.front()->getCenterOfMassPosition());
        float speed = 0;
        for (size_t i = 0; i < bodies.size(); ++i) {
            last[i] = bodies[i]->getWorldTransform();
            speed = std::max(speed, bodies[i]->getLinearVelocity().length());
        }
        // Compound shapes do not use Bullet's single-convex CCD shortcut.
        // Keep travel below the thinnest hand even on unsupported hits.
        int n = std::clamp(int(std::ceil(speed * Corpse::step / .012f)), 2, 64);
        for (int j = 0; j < n; ++j)
            simulation.stepSimulation(Corpse::step / n, 0);
        connection = std::min(1.f, connection + 1.f / 12);
    }
    void interpolate(float t) {
        for (size_t i = 0; i < bodies.size(); ++i) {
            const auto &a = last[i], &b = bodies[i]->getWorldTransform();
            btTransform pose(a.getRotation().slerp(b.getRotation(), t),
                             a.getOrigin().lerp(b.getOrigin(), t));
            // Interpolate rotations, then join the displayed bone frames at
            // their authored anchors. Feeding this back into the contact solve
            // would move pinned hands through thin surfaces. Blend in over
            // 100 ms to preserve the exact first frame of the animation.
            if (i) {
                const auto &s = asset.parts[i];
                auto gap = relative[s.parent] * s.socket.getOrigin() - pose * s.pivot.getOrigin();
                pose.getOrigin() += gap * connection;
            }
            relative[i] = pose;
        }
        for (size_t i = 0; i < bodies.size(); ++i)
            relative[i] = relative[i] * initial[i] * root;
        for (size_t j = 0; j < displayed.size(); ++j) {
            auto tr = relative[asset.owner[j]] * Asset::matrix(base[j]);
            auto &m = displayed[j];
            for (int k = 0; k < 3; ++k) {
                for (int col = 0; col < 3; ++col)
                    m[4 * k + col] = tr.getBasis()[k][col] * .7f;
                m[4 * k + 3] = tr.getOrigin()[k] * 100;
            }
        }
    }
};
// Older packs have the reduced RIG1 solver. New profiles retain the original
// four skin influences, including separate clavicles, hands, feet and hair.
struct FallenBody : Corpse {
    std::unique_ptr<Articulation> physical;
    std::vector<Vec> kick;

    void begin(const PhysicsAsset &asset, const Rig &rig, const World &world, const Pawn &p,
               const Impact &hit, bool supported, int startFrame, const PhysicalPose *live) {
        if (asset.parts.empty()) {
            init(rig, world, p, hit.impulse(supported), hit.head, startFrame,
                 hit.located ? &hit.point : nullptr, live);
            return;
        }
        frame = startFrame;
        fromLive = live != nullptr;
        physical = std::make_unique<Articulation>(asset);
        physical->start(world, p, rig, live, frame, hit, supported);
    }
    void advance(const Rig &rig, const World &world, float delta) {
        if (!physical)
            return Corpse::advance(rig, world, delta);
        if (frozen)
            return;
        remainder += 120.0 * std::clamp(delta, 0.f, .25f);
        while (remainder >= 1.0 - 1e-5 && !frozen) {
            physical->step(world);
            ++ticks;
            remainder = std::max(0., remainder - 1);
            frozen = std::none_of(physical->bodies.begin(), physical->bodies.end(),
                                  [](const auto &b) { return b->isActive(); });
        }
        physical->interpolate(frozen ? 1 : float(remainder));
        const auto &a = physical->asset;
        for (size_t i = 0; i < pos.size(); ++i)
            pos[i] =
                PhysicsAsset::vec(physical->bodies[a.owner[a.bones[i]]]->getCenterOfMassPosition()) *
                100;
    }
    Vec vertex(const Locomotion &motion, size_t index) const {
        Vec v = motion.skin(physical->displayed, index);
        if (!kick.empty()) {
            auto id = physical->asset.owner[motion.vertices[index].joint[0]];
            v = v + PhysicsAsset::vec(physical->relative[id].getBasis() *
                                      PhysicsAsset::vector(kick[index])) *
                        .7f;
        }
        return v;
    }
};
} // namespace sa
