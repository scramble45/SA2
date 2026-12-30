#include "footsteps.hpp"
#include "hit_nodes.hpp"
#include <cassert>
using namespace sa;

static void valid(const Locomotion &m) {
    for (size_t i = 0; i < m.bones; ++i) {
        const auto &r = m.current[i];
        Vec x{r[0], r[4], r[8]}, y{r[1], r[5], r[9]}, z{r[2], r[6], r[10]};
        float orientation = i + 1 == m.bones ? 1 : -1;
        assert(std::abs(cross(x, y).dot(z) - orientation) < .0001f);
        for (auto v : r)
            assert(std::isfinite(v) && std::abs(v) < 1000);
    }
    // The muzzle and weapon origin should remain exactly 50 mesh units apart.
    auto n = m.vertices.size();
    assert(std::abs((m.position(n, {50, 0, 0}) - m.position(n + 1, {})).len() - 50) < .0001f);
}

static void checkFrame(const Locomotion &m, const std::string &name, int frame) {
    const auto &clip = m.clips.at(name);
    for (size_t j = 0; j < m.bones; ++j)
        for (int k = 0; k < 12; ++k)
            assert(std::abs(m.current[j][k] - clip.rows[frame * m.bones + j][k]) < .001f);
}

// Independent reference points from the raw parent-local additive tracks
// composed onto each ready pose. Even-length clips use the earlier middle key.
static constexpr Vec actionSocket[2][14] = {{{41.24134f, 17.11533f, 142.67370f},
                                             {43.54735f, 7.94488f, 104.42722f},
                                             {57.26636f, 12.08454f, 119.34620f},
                                             {64.38834f, 26.87665f, 83.53946f},
                                             {-3.16490f, 46.17525f, 93.85523f},
                                             {7.36077f, 37.09614f, 51.84163f},
                                             {41.40515f, 14.50271f, 132.53987f},
                                             {43.53304f, 12.05167f, 98.07972f},
                                             {47.66823f, 10.98541f, 136.57973f},
                                             {57.09740f, 14.91146f, 101.43373f},
                                             {31.11673f, 12.68545f, 145.24193f},
                                             {33.74182f, 5.26936f, 105.62086f},
                                             {49.45340f, 11.18203f, 113.94287f},
                                             {54.17849f, 19.30126f, 79.89683f}},
                                            {{48.86631f, 15.93783f, 150.16748f},
                                             {42.92860f, 14.29607f, 90.99126f},
                                             {57.45252f, 22.68571f, 104.92104f},
                                             {67.84457f, 7.78381f, 69.90746f},
                                             {-4.80062f, 31.23411f, 102.09502f},
                                             {-6.27451f, 38.45854f, 59.21704f},
                                             {40.90618f, 15.12717f, 131.31585f},
                                             {43.37747f, 14.05679f, 87.44808f},
                                             {53.29443f, 9.54159f, 132.18427f},
                                             {70.23527f, 5.21345f, 78.68337f},
                                             {38.53398f, 9.12619f, 140.91295f},
                                             {38.62629f, 9.97799f, 95.81005f},
                                             {56.42087f, 14.65170f, 111.37866f},
                                             {70.96959f, -4.60168f, 73.68553f}}};

static void footsteps() {
    FootContacts contacts;
    assert(contacts.installed && !FootContacts("assets/missing.txt").installed);
    for (int sex : {0, 1}) {
        int count = 0;
        for (int w = 0; w < 6; ++w)
            for (int gait = 0; gait < 3; ++gait)
                for (int dir = 0; dir < 8; ++dir) {
                    int n = 0;
                    contacts.crossed(sex, {w, gait, dir, 0, 1}, [&](int){ ++n; });
                    assert(n == (gait == 1 || (!w && !gait && dir % 4 == 0) ? 2 : 0));
                    count += n;
                }
        assert(count == 100);
    }
    std::vector<int> feet;
    auto play = [&](int foot) { feet.push_back(foot); };
    contacts.crossed(false, {0, 1, 0, 0, .4f}, play);
    assert(feet.empty());
    contacts.crossed(false, {0, 1, 0, .4f, .41f}, play);
    contacts.crossed(false, {0, 1, 0, .41f, 1.41f}, play);
    assert((feet == std::vector<int>{0, 1, 0}));
    feet.clear();
    contacts.crossed(true, {0, 0, 0, 0, 1}, play);
    assert((feet == std::vector<int>{1, 0}));
    Pawn pawn;
    LocalSteps local;
    for (int i = 0; i < 2; ++i)
        assert(local.tick(pawn, Forward, Movement::Grounded, false) == -1);
    assert(std::abs(local.amplitude - .0669873f) < .00001f);
    for (int i = 0; i < 120; ++i) {
        int foot = local.tick(pawn, Forward, Movement::Grounded, false);
        assert(foot == (i % 20 ? -1 : i % 40 ? 0 : 1));
        if (i == 9) {
            auto full = local.sample(1, true), reduced = local.sample(1, false);
            assert(std::abs(full.x + 2.7f) < .0001f && std::abs(reduced.x + .27f) < .0001f);
            assert(std::abs(full.y - .39f) < .0001f && std::abs(full.z) < .0001f);
            assert((local.sample(.5f, true) - (local.previous + full) * .5f).len() < .0001f);
        }
    }
    for (int i = 0; i < 7; ++i)
        local.tick(pawn, 0, Movement::Grounded, false);
    assert(local.amplitude == 0 && local.current.len() == 0);
    for (int key : {Walk, Duck})
        for (int i = 0; i < 120; ++i)
            assert(local.tick(pawn, Forward | key, Movement::Grounded, false) < 0);
    for (int i = 0; i < 50; ++i)
        assert(local.tick(pawn, Forward, Movement::Falling, !i) < 0);
}

// Compare to the analytic shortest-arc nlerp angle, including rotations
// across the +/-180 seam and each dominant component of a near half turn.
static void rigidBlend() {
    auto setColumn = [](PoseBank::Matrix &m, int j, Vec v) {
        m[j] = v.x;
        m[j + 4] = v.y;
        m[j + 8] = v.z;
    };
    Vec pivot{15, -9, 42}, travel{11, 22, -7};
    for (Vec axis : {Vec{1, 0, 0}, Vec{0, 1, 0}, Vec{0, 0, 1}, Vec{2, -3, 5}.unit()})
        for (float sign : {-1.f, 1.f}) {
            auto pose = [&](float angle, float t) {
                PoseBank::Matrix m{};
                for (int j = 0; j < 3; ++j) {
                    Vec v = j == 0 ? Vec{1, 0, 0} : j == 1 ? Vec{0, 1, 0} : Vec{0, 0, sign};
                    setColumn(m, j,
                              v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
                                  axis * (axis.dot(v) * (1 - std::cos(angle))));
                }
                setColumn(m, 3, travel * t - PoseBank::transform(m, pivot, 0));
                return m;
            };
            float start = 170 * pi / 180;
            auto a = pose(start, 0);
            for (float degrees : {-340.f, -179.f, 0.f, 75.f, 179.f, 181.f}) {
                float delta = degrees * pi / 180;
                auto b = pose(start + delta, 1);
                float half = .5f * std::remainder(delta, 2 * pi);
                for (float t : {0.f, .25f, .5f, .75f, 1.f}) {
                    float angle =
                        start + 2 * std::atan2(t * std::sin(half), 1 - t + t * std::cos(half));
                    auto actual = PoseBank::interpolate(a, b, t, pivot);
                    auto expected = pose(angle, t);
                    for (size_t i = 0; i < actual.size(); ++i)
                        assert(std::abs(actual[i] - expected[i]) < .0001f);
                }
            }
        }
}

static void response() {
    Vec peak;
    for (int fps : {240, 144, 60, 30}) {
        BodyMotion motion;
        Pawn p;
        motion.update(p, 0);
        for (int i = 1; i <= fps / 6; ++i) {
            float k = 6.f * i / fps;
            p.vel = {0, groundSpeed * k, 0};
            p.yaw = .5f * k;
            motion.update(p, 1.f / fps);
        }
        Vec a = motion.angles();
        assert(a.x > .01f && a.z < -.005f);
        if (fps == 240)
            peak = a;
        assert((peak - a).len() < .002f);
        p.vel = {};
        for (int i = 0; i < fps; ++i)
            motion.update(p, 1.f / fps);
        assert(motion.angles().len() < .00001f);
        p.ground = false;
        p.vel.z = -700;
        motion.update(p, 1.f / fps);
        p.ground = true;
        p.vel = {};
        motion.update(p, 1.f / fps);
        motion.update(p, 1.f / fps);
        assert(motion.sway.offset.z > 0);
        p.pos.x += 500;
        motion.update(p, 1.f / fps);
        assert(!motion.sway.offset.len() && !motion.angles().len());
    }
}

static void liveBody(Locomotion &m, const World &world, const Family &family, HitTables &tables) {
    Pawn p;
    p.character = &family - families.data();
    HitGeometry geometry;
    geometry.loadNodes("assets/movement/" + family.prefix() + "soldier", m.bones);
    HitSkeleton::Pose server;
    HitGeometry::Centers visible;
    Locomotion::State actor;
    Rig rig;
    rig.load(family.prefix(), m.vertices.size());
    bool flexed[4]{};
    FallPose last;
    World empty = world;
    empty.boxes.clear();
    for (int step = 0; step < 120; ++step) {
        float time = step * dt;
        p.yaw = std::clamp((step - 22) * .05f, 0.f, .9f);
        p.pitch = .25f * std::sin(time * 4);
        p.vel.y = step >= 4 && step < 30 ? groundSpeed : 0;
        p.duck = step >= 33 && step < 45;
        p.ground = step < 50 || step >= 95;
        p.vel.z = p.ground ? 0 : jumpZ + gravityZ * (step - 50) * dt;
        p.pos = p.pos + p.vel * dt;
        m.evaluate(actor, p, time, &world, -1, 0);
        valid(m);
        last.record(m, p, time);
        if (step == 12 || step == 39 || step == 69) {
            // Mid-stride, crouched and in the air, before any contact correction.
            assert(last.fresh(p, time + .05f) && !last.fresh(p, time + .5f));
            Pawn changed = p;
            changed.character = (p.character + 1) % families.size();
            assert(!last.fresh(changed, time));
            changed = p;
            changed.pos.x += 500;
            assert(!last.fresh(changed, time));
            Corpse body;
            body.init(rig, empty, p, {}, false, 0, nullptr, &last);
            assert(body.fromLive);
            Vec momentum{};
            float peak = 0;
            for (size_t i = 0; i < last.velocity.size(); ++i) {
                momentum = momentum + last.velocity[i] * (1 / body.inv[i]);
                peak = std::max(peak, last.velocity[i].len());
                auto velocity = (body.pos[i] - body.prev[i]) * (1 / Corpse::step);
                assert((velocity - p.vel - last.velocity[i]).len() < .01f);
            }
            assert(momentum.len() < .005f && peak <= 500.01f);
            if (step == 12)
                assert(peak > 1);
            for (size_t j = 0; j < rig.vertices.size(); j += 53) {
                Vec vertex = m.skin(last.matrices, j);
                Vec shown = p.pos + Vec{0, 0, -2} + Corpse::turn(vertex, p.yaw) * .7f;
                assert((body.skin(rig.vertices[j], vertex) - shown).len() < .003f);
            }
            for (int i = 0; i < 30; ++i)
                body.advance(rig, empty, 1.f / 60);
            for (auto v : body.pos)
                assert((v - p.pos).len() < 600);
            last.record(m, changed, time + dt);
            for (auto v : last.velocity)
                assert(v.len() == 0);
        }
        geometry.place(visible, p, m.current);
        tables.forPawn(p).sample(server, p, time, world);
        for (size_t j = 0; j < visible.centers.size(); ++j)
            assert((visible.centers[j] - server.centers[j]).len() < .01f);
        if (step == 7 || step == 24 || step == 35 || step == 51 || step == 97) {
            // Remove just the limb response. The torso and weapon stay posed.
            auto without = actor;
            without.body.arms = without.body.legs = {};
            m.evaluate(without, p, time, &world, -1, 0);
            auto atRest = m.physicsPose();
            for (int k = 0; k < 4; ++k) {
                int root = Locomotion::limbIds[k];
                for (int j : {root,root+2})
                    assert((atRest[j] - last.joints[j]).len() < .001f);
                for (int j : {root,root+1})
                    assert(std::abs((atRest[j+1] - atRest[j]).len() -
                                    (last.joints[j+1] - last.joints[j]).len()) < .001f);
                flexed[k] |= (atRest[root+1] - last.joints[root+1]).len() > .005f;
            }
        }
        if (step == 7 || step == 97) {
            auto neutral = actor;
            neutral.body = {};
            m.evaluate(neutral, p, time, &world, -1, 0);
            HitGeometry::Centers resting;
            geometry.place(resting, p, m.current);
            assert((visible.centers[0] - resting.centers[0]).len() > .05f);
            assert((visible.centers[17] - resting.centers[17]).len() < .001f);
        }
    }
    for (bool moved : flexed)
        assert(moved);
    if (p.character < 6)
        return;
    // The jump helpers keep their animated local rotation under the gun stance.
    actor = {};
    p = {};
    p.ground = false;
    p.vel = {groundSpeed, 0, jumpZ + gravityZ * .1f};
    m.evaluate(actor, p, .1f, &world, -1, 0);
    PoseBank::Matrices authored;
    auto &clip = m.clips.at("M_F_jump_Start");
    m.PoseBank::sample(clip, .1f / clip.seconds, authored);
    for (int joint : {9, 31, 42, 94, 95})
        for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 3; ++y) {
                auto local = [&](const auto &pose) {
                    int parent = joint < 94 ? 8 : 6;
                    return PoseBank::transform(pose[parent], Vec{float(x==0),float(x==1),float(x==2)}, false)
                        .dot(PoseBank::transform(pose[joint], Vec{float(y==0),float(y==1),float(y==2)}, false));
                };
                assert(std::abs(local(m.current) - local(authored)) < .0001f);
            }
}

int main() {
    response();
    HitTables tables;
    tables.load("assets");
    assert(tables.enabled);
    rigidBlend();
    footsteps();
    Pawn p;
    Locomotion absent;
    assert(!absent.sample(p, 0, "uninstalled/", 20000));
    World world("assets/warehouse.txt");
    world.boxes = {{{-1000, -1000, -10}, {1000, 1000, 0}}};
    world.ladders = {{{400, 400, 0}, {410, 400, 220}}};
    int banks = 0, headings = 0, hair = 0;
    for (const auto &family : families) {
        std::string base = family.prefix();
        std::ifstream file("assets/movement/" + base + "soldier.pose", std::ios::binary);
        uint32_t header[4];
        assert(file.read((char *)header, sizeof header));
        size_t n = header[1];
        Locomotion m;
        if (banks == 0) {
            FootContacts contacts;
            std::vector<int> reference;
            for (int fps : {30, 60, 144, 240}) {
                Pawn runner;
                runner.id = fps;
                runner.vel = {groundSpeed, 0, 0};
                std::vector<int> played;
                for (int frame = 0; frame <= 2 * fps; ++frame) {
                    Locomotion::StrideSpan span;
                    assert(m.sample(runner, float(frame) / fps, base, n, &world, -1, 0, &span));
                    contacts.crossed(false, span, [&](int foot) { played.push_back(foot); });
                }
                assert(played.size() >= 4);
                if (fps == 30)
                    reference = played;
                assert(played == reference);
            }
        }
        auto apply = [&](float t) {
            assert(m.sample(p, t, base, n, &world));
            valid(m);
        };
        for (bool duck : {false, true}) {
            p = {};
            p.duck = duck;
            for (int stage = 0; stage < 5; ++stage) {
                for (float age : {0.f, .075f, .2f, .4f}) {
                    assert(m.sample(p, stage * .5f + age, base, n, &world, stage, age));
                    valid(m);
                    if (!stage && !age)
                        checkFrame(m, duck ? "W_Sit_Ready_GN" : "W_Ready_GN", 0);
                }
            }
        }
        // All three additional blades animate the actual attachment socket
        // over both stance poses. Endpoints return to the unmodified stance.
        for (unsigned blade : {1u, 2u, 3u})
            for (bool duck : {false, true})
                for (bool heavy : {false, true}) {
                    p = {};
                    p.id = 100 + blade;
                    p.weapon = Gurkha;
                    p.melee = blade;
                    p.duck = duck;
                    apply(duck ? 5.f : 1.f);
                    Vec start = m.position(n, {0, 0, 20});
                    m.applyMelee(blade, heavy, duck, 0);
                    m.applyMelee(blade, heavy, duck, 1);
                    assert((m.position(n, {0, 0, 20}) - start).len() < .0001f);
                    m.applyMelee(blade, heavy, duck, .4f);
                    valid(m);
                    assert((m.position(n, {0, 0, 20}) - start).len() > 1);
                }
        // Nonzero actor yaw separates local strafing from world velocity.
        for (int w : {0, 1, 2, 4, 5}) {
            std::string type = std::array{"AR", "PT", "KN", "GN", "SMG", "SR"}[w];
            for (int gait = 0; gait < 3; ++gait) {
                std::string mode = std::array{"Walk", "Run", "Sit"}[gait];
                for (int dir = 0; dir < 8; ++dir) {
                    std::string suffix = std::array{"F", "RF", "R", "RB", "B", "LB", "L", "LF"}[dir];
                    p = {};
                    p.weapon = w >= 4 ? int(M4A1) : w;
                    p.mp5 = w == 4;
                    p.trg = w == 5;
                    p.yaw = 1.2f;
                    p.vel = look(p.yaw + dir * pi / 4) * (gait == 1 ? groundSpeed : walkSpeed);
                    p.duck = gait == 2;
                    apply(++headings);
                    auto name = "M_" + type + "_" + mode + "_" + suffix;
                    if (w < 4)
                        checkFrame(m, name, 0);
                    else {
                        // Inspect the base stride before attachment actions and vertical aim.
                        Locomotion::State state;
                        m.evaluate(state, p, 1.f, &world, -1, 0);
                        assert(state.weapon == w);
                        auto &rows = m.clips.at(name).rows;
                        for (size_t j = 0; j < m.bones; ++j)
                            for (int k = 0; k < 12; ++k)
                                assert(std::abs(state.previous[j][k] - rows[j][k]) < .001f);
                    }
                }
            }
        }
        // Playback speed follows the rate tables rather than a common clock.
        p = {};
        p.vel.x = 183.663025f;
        apply(0);
        apply(7.f / 20 * (19.f / 30));
        checkFrame(m, "M_AR_Walk_F", 7);
        p = {};
        p.id = 1;
        p.weapon = USP45;
        p.vel.y = 332.66f;
        apply(0);
        auto &right = m.clips.at("M_PT_Run_R");
        apply(4.f / right.count * right.seconds);
        checkFrame(m, "M_PT_Run_R", 4);
        p = {};
        p.vel.x = 183.663025f;
        apply(8.f / 20 * (19.f / 30));
        checkFrame(m, "M_AR_Walk_F", 8);

        // Aim offsets change the gun angle while preserving its attachment.
        p = {};
        apply(1);
        checkFrame(m, "W_Ready_AR", 0);
        p.pitch = 1.2f;
        apply(1.01f);
        assert(m.current.back()[8] > .60f);
        p.pitch = -1.2f;
        apply(1.02f);
        assert(m.current.back()[8] < -.70f);
        p.hp = 0;
        assert(!m.sample(p, 1.03f, base, n));

        // Sample all four jump stages with an actual physics trajectory.
        for (int heading = 0; heading < 5; ++heading) {
            p = {};
            p.weapon = heading % 3;
            p.yaw = heading * pi / 2;
            p.vel = look(p.yaw) * (heading ? groundSpeed : 0);
            p.yaw = 0;
            float time = 2.f + heading * 2;
            apply(time);
            for (int step = 1; step <= 72; ++step) {
                if (step == 1) {
                    p.ground = false;
                    p.vel.z = jumpZ;
                }
                world.vertical(p);
                apply(time + step * dt);
                if (step == 20)
                    assert(!p.ground);
            }
            assert(p.ground);
        }

        liveBody(m, world, family, tables);
        // The two players must not share secondary hair state.
        p = {};
        apply(13);
        auto original = m.current;
        Locomotion::State rigid;
        m.evaluate(rigid, p, 13, &world, -1, 0);
        rigid.hair = {};
        p.yaw = .5f;
        apply(13.05f);
        assert(m.current != original); // Turning moves every upper body.
        auto turned = m.current;
        m.evaluate(rigid, p, 13.05f, &world, -1, 0);
        bool moved = m.current != turned;
        if (moved)
            ++hair;
        bool hasHair = family.key == "f_red01" || family.key == "f_red02";
        if (std::ifstream("assets/preview/" + base + "soldier.dyn"))
            assert(moved == hasHair);
        else
            assert(!moved);
        p.id = 1;
        apply(13.05f);
        assert(m.current == original);

        for (int key = 0; key < 14; ++key) {
            p = {};
            p.ak47 = key / 2 == 5;
            p.magnum = key / 2 == 6;
            p.weapon = p.ak47 ? int(M4A1) : p.magnum ? int(USP45) : key / 2 % 3;
            p.duck = key % 2;
            constexpr int frames[] = {15, 15, 15, 15, 12, 12, 50, 50, 32, 32, 45, 45, 32, 32};
            float elapsed = (frames[key] + (key == 1 && family.key.front() == 'f' ? 4 : 0)) / 30.f;
            if (key < 6)
                p.draw = loadout[p.weapon].swap - elapsed;
            else
                p.reload = p.item().reload - elapsed;
            apply(14 + key);
            Vec socket = m.position(n, {});
            assert((socket - actionSocket[family.key.front() == 'f'][key]).len() < .001f);
        }
        // The same bank must retain the player's stride through the action.
        p = {};
        p.vel = {0, groundSpeed, 0};
        p.reload = 1.4f;
        p.pitch = .5f;
        apply(25);
        auto first = m.current;
        p.reload -= .1f;
        apply(25.1f);
        assert(m.current != first);

        // PHYS_Ladder in the original tree uses the ground motion branch.
        p = {};
        p.pos = {400, 400, 85};
        p.ground = false;
        p.vel.z = ladderSpeed;
        apply(26);
        checkFrame(m, "M_AR_Run_F", 0);
        p.vel.z = -ladderSpeed;
        apply(27);
        checkFrame(m, "M_AR_Run_B", 0);
        p.vel.z = 0;
        apply(28);
        checkFrame(m, "W_Ready_AR", 0);

        // The USP45 is usable before its one-second select clip finishes.
        // Keep playing until a new action, then relinquish the slot.
        p = {};
        p.weapon = USP45;
        p.draw = .078f;
        apply(29);
        p.draw = 0;
        apply(29.1f);
        auto finishing = m.current;
        ++p.shots;
        apply(29.2f);
        checkFrame(m, "W_Ready_PT", 0);
        assert(m.current != finishing);
        ++banks;
    }
    std::cout << banks << " movement banks, " << headings << " direction checks, " << hair
              << " dynamic hairstyles passed\n";
}
