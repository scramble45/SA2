#pragma once
#include "dynamics.hpp"
#include "pose.hpp"

namespace sa {
// One bank per installed character, with a separate stride and transition for
// each player using that character. Poses use mesh units before actor scaling.
struct Locomotion : PoseBank {
    Matrices current;

    // Supply the standalone weapon's local coordinates after the body batches.
    Vec position(size_t index, Vec local) const {
        return index < vertices.size() ? skin(current, index) : transform(current.back(), local);
    }

  private:
    enum Gait { Walking, Running, Crouching, Standing, Sitting, Airborne };
    struct Joint {
        uint32_t parent, upper;
        Vec pivot;
    };
    struct Offset {
        Vec axis;
        float w;
        Vec offset;
    };
    struct Action {
        uint32_t count = 0;
        float seconds = 0, blend = 0;
        std::vector<Offset> keys;
    };
    static_assert(sizeof(Joint) == 20 && sizeof(Offset) == 28);
  public:
    struct StrideSpan {
        int weapon = 0, mode = 0, heading = 0;
        float begin = 0, end = 0;
    };
    struct State {
        float lastTime = 0, phase = 0, angle = 0, airborne = 0, landed = -1;
        int mode = -1, weapon = -1, jump = 0;
        int action = -1, actionWeapon = -1, shots = 0;
        float actionStart = 0;
        float changed = 0, duration = 0;
        Matrices previous, from, lastGrenade, grenadeFrom;
        int grenadeKey = -1;
        int primaryKey = -1, lastShots = 0;
        bool scoped = false, shotScoped = false;
        float shotStart = -100, primaryStart = 0;
        Matrices lastPrimary, primaryFrom;
        BodyMotion body;
        Dynamics hair;
    };
  private:
    std::map<int, State> players;
    std::vector<Joint> joints;
    // Each list contains the bones between the fixed shoulder/hip and
    // wrist/ankle, including twist helpers in all three PSK orderings.
    std::array<std::vector<uint8_t>, 4> chains;
    std::vector<Offset> aim, interpolated;
    std::array<Action, 60> signals;
    std::array<Action, 14> actions;
    std::array<Action, 10> grenadeActions;
    std::array<Action, 12> sniperActions, meleeActions;
    std::array<Action, 8> smgActions;
    Dynamics initialHair;
    Matrices extra, correction;
    unsigned spine = 0, helper = 0;
    bool checked = false;
    int groups = 0;
    float reference[6][3][8]{};
    static constexpr const char *types[] = {"AR", "PT", "KN", "GN", "SMG", "SR"};
    static constexpr const char *gaits[] = {"Walk", "Run", "Sit"};
    static constexpr const char *direction[] = {"F", "RF", "R", "RB", "B", "LB", "L", "LF"};
    static constexpr const char *jumps[] = {"M_Jump_", "M_F_jump_", "M_R_jump_", "M_B_jump_",
                                            "M_L_jump_"};
    static std::string stride(int type, int mode, int heading) {
        return std::string("M_") + types[type] + "_" + gaits[mode] + "_" + direction[heading];
    }
    static std::string ready(int type, bool duck) {
        return std::string(duck ? "W_Sit_Ready_" : "W_Ready_") + types[type];
    }

    static void offsets(std::istream &file, std::vector<Offset> &values, size_t count) {
        values.resize(count);
        readBytes(file, values.data(), count * sizeof(Offset));
        for (const auto &v : values)
            if (!(std::abs(v.axis.dot(v.axis) + v.w * v.w - 1) < .003f && v.offset.len() < 1000))
                throw std::runtime_error("Invalid movement offset");
    }

    template <size_t N> void loadActions(const std::string &path, std::array<Action, N> &bank) {
        std::ifstream file(path, std::ios::binary);
        if (!file)
            return;
        uint32_t header[3];
        readBytes(file, header, sizeof header);
        // The ten-entry equipment bank predates AK47 and Magnum reload overrides.
        bool legacy = N == 14 && header[2] == 10;
        if (header[0] != 0x31544341 || header[1] != joints.size() || (!legacy && header[2] != N))
            throw std::runtime_error("Mismatched action set " + path);
        for (size_t index = 0; index < header[2]; ++index) {
            Action &clip = bank[index];
            uint32_t slot;
            readBytes(file, &slot, 4);
            readBytes(file, &clip.count, 4);
            readBytes(file, &clip.seconds, 4);
            readBytes(file, &clip.blend, 4);
            if (slot != index || clip.count < 2 || clip.count > 128 ||
                !(clip.seconds > 0 && clip.seconds < 10 && clip.blend > 0 && (clip.blend < clip.seconds ||
                  (N == 8 && index >= 6 && clip.blend <= .15f))))
                throw std::runtime_error("Invalid action timing " + path);
            offsets(file, clip.keys, clip.count * joints.size());
        }
        if (file.peek() != EOF)
            throw std::runtime_error("Unexpected action data " + path);
    }

    void load(const std::string &base, size_t count) {
        checked = true;
        auto path = count ? "assets/movement/" + base + "soldier" : base;
        std::ifstream file(path + ".pose", std::ios::binary), data(path + ".motion", std::ios::binary);
        if (!file || !data)
            return;
        uint32_t header[4];
        readBytes(data, header, sizeof header);
        // MOT3 adds SubMachineGun and SniperRifle, keeping the MOT2 indices.
        groups = header[0] == 0x33544f4d ? 6 : header[0] == 0x32544f4d ? 4 : 3;
        readPoses(file, count, 26 * groups + 20);
        auto requireClip = [&](const std::string &name) {
            if (!clips.count(name))
                throw std::runtime_error("Missing movement clip " + name + " in " + path);
        };
        for (int type = 0; type < groups; ++type) {
            for (int mode = 0; mode < 3; ++mode)
                for (int heading = 0; heading < 8; ++heading)
                    requireClip(stride(type, mode, heading));
            requireClip(ready(type, false));
            requireClip(ready(type, true));
        }
        for (auto stem : jumps)
            for (auto stage : {"Start", "Fall", "PreLand", "Land"})
                requireClip(std::string(stem) + stage);
        spine = header[2];
        helper = header[3];
        if ((groups == 3 && header[0] != 0x31544f4d) || header[1] != bones - 1 || spine >= bones - 1 ||
            helper >= bones - 1)
            throw std::runtime_error("Mismatched movement skeleton " + base);
        readBytes(data, reference, groups * sizeof reference[0]);
        for (int i = 0; i < groups; ++i)
            for (auto &mode : reference[i])
                for (float speed : mode)
                    if (!(speed > 0 && speed < 2000))
                        throw std::runtime_error("Invalid stride speed");
        joints.resize(bones - 1);
        readBytes(data, joints.data(), joints.size() * sizeof(Joint));
        for (size_t i = 0; i < joints.size(); ++i) {
            const auto &j = joints[i];
            pivots[i] = j.pivot;
            if (j.parent >= (i ? i : 1) || j.upper > 1 || !(j.pivot.len() < 10000))
                throw std::runtime_error("Invalid movement joint");
        }
        if (bones == 82 || bones == 118) {
            const auto &ids = physicsOrder();
            for (int limb = 0; limb < 4; ++limb) {
                int start = limbIds[limb];
                for (size_t bone = 1; bone < joints.size(); ++bone) {
                    unsigned ancestor = bone;
                    while (ancestor && ancestor != ids[start] && ancestor != ids[start + 2])
                        ancestor = joints[ancestor].parent;
                    if (ancestor == ids[start])
                        chains[limb].push_back(uint8_t(bone));
                }
            }
        }
        offsets(data, aim, 2 * groups * joints.size());
        if (data.peek() != EOF)
            throw std::runtime_error("Unexpected movement data");
        loadActions(path + ".actions", actions);
        loadActions(path + ".radio", signals);
        loadActions(path + ".sniper", sniperActions);
        loadActions(path + ".smg", smgActions);
        if (count)
            loadActions(path + ".melee", meleeActions);
        if (groups >= 4)
            loadActions(path + ".grenade", grenadeActions);
        // The preview uses the same PSK in the same bone order. Reuse any
        // authored hair chains, with no dependency on the preview pack.
        if (count && std::ifstream("assets/preview/" + base + "soldier.dyn"))
            initialHair.load(base);
    }

    static Vec column(const Matrix &m, int j) { return {m[j], m[j + 4], m[j + 8]}; }
    static void setColumn(Matrix &m, int j, Vec p) {
        m[j] = p.x;
        m[j + 4] = p.y;
        m[j + 8] = p.z;
    }
    static void compose(Matrix &m, const Matrix &parent) {
        for (int j = 0; j < 4; ++j)
            setColumn(m, j, transform(parent, column(m, j), j == 3));
    }

    // Restore unit axes after interpolating transforms, keeping the animated
    // pivot fixed. The PSK skin is mirrored on Y. The socket is right-handed.
    void normalize() {
        for (size_t i = 0; i < bones; ++i) {
            Matrix &m = current[i];
            bool socket = i == bones - 1;
            Vec pivot = socket ? Vec{} : joints[i].pivot;
            Vec point = transform(m, pivot);
            Vec x = column(m, 0).unit(), z = cross(x, column(m, 1)).unit();
            setColumn(m, 0, x);
            setColumn(m, 1, cross(z, x));
            setColumn(m, 2, socket ? z : z * -1);
            setColumn(m, 3, point - transform(m, pivot, 0));
        }
    }

    // Aim uses mesh axes. Action deltas are relative to an already posed
    // parent. Both kinds of offset propagate to children and WeaponPoint.
    void adjust(const Offset *profile, float k, bool parentSpace) {
        if (k < .0001f)
            return;
        correction.resize(joints.size());
        for (size_t i = 0; i < joints.size(); ++i) {
            auto &change = correction[i];
            if (i)
                change = correction[joints[i].parent];
            else
                change = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
            auto a = profile[i];
            if (i && parentSpace) {
                const auto &parent = current[joints[i].parent];
                a.axis = transform(parent, a.axis, 0);
                a.offset = transform(parent, a.offset, 0);
            }
            Segment turn;
            turn.axis = a.axis * (a.w < 0 ? -k : k);
            turn.w = 1 + (std::abs(a.w) - 1) * k;
            float inv = 1 / std::sqrt(turn.axis.dot(turn.axis) + turn.w * turn.w);
            turn.axis = turn.axis * inv;
            turn.w *= inv;
            Vec center = transform(change, transform(current[i], joints[i].pivot));
            for (int j = 0; j < 3; ++j)
                setColumn(change, j, turn.rotate(column(change, j)));
            setColumn(change, 3, center + a.offset * k + turn.rotate(column(change, 3) - center));
            compose(current[i], change);
        }
        compose(current.back(), correction[helper]);
    }

    void equipment(State &state, const Pawn &p, float time) {
        if (actions.front().keys.empty())
            return;
        bool reload = p.reload > 0 && p.weapon != Gurkha;
        float left = reload ? p.reload : p.draw;
        // The weapon timer identifies the onset. SA2Pawn uses Rate 1 for
        // both actions and lets the clip finish after EACTION_NONE.
        if (left > 0) {
            const auto &weapon = p.item();
            float length = reload ? p.reloadDuration() : weapon.swap;
            float began = time - std::clamp(length - left, 0.f, length);
            int pair = (reload ? 3 : 0) + p.weapon;
            if (reload && p.weapon == M4A1 && p.ak47 && !actions[10].keys.empty())
                pair = 5;
            if (reload && p.weapon == USP45 && (p.magnum || p.pistol == Pistol::Anaconda) && !actions[12].keys.empty())
                pair = 6;
            if (state.action < 0 || state.action / 2 != pair ||
                std::abs(state.actionStart - began) > .10f) {
                state.action = pair * 2 + p.duck;
                state.actionWeapon = p.weapon;
                state.actionStart = began;
                state.shots = p.shots;
            }
        } else if (state.shots != p.shots || state.actionWeapon != p.weapon)
            state.action = -1;
        if (state.action < 0)
            return;
        const auto &clip = actions[state.action];
        constexpr float fade = .25f; // Default__SA2WeaponAttachment.ActionBlendOutTime
        float elapsed = time - state.actionStart;
        if (elapsed >= clip.seconds + fade) {
            state.action = -1;
            return;
        }
        applyAction(clip, elapsed,
                    std::min({1.f, elapsed / clip.blend, (clip.seconds + fade - elapsed) / fade}));
    }

    void applyAction(const Action &clip, float elapsed, float weight) {
        float frame = std::clamp(elapsed / clip.seconds, 0.f, 1.f) * (clip.count - 1);
        auto a = std::min(clip.count - 2, uint32_t(frame));
        float mix = frame - a;
        interpolated.resize(joints.size());
        for (size_t i = 0; i < joints.size(); ++i) {
            const auto &start = clip.keys[a * joints.size() + i];
            const auto &end = clip.keys[(a + 1) * joints.size() + i];
            float sign = start.axis.dot(end.axis) + start.w * end.w < 0 ? -1 : 1;
            auto &out = interpolated[i];
            out.axis = start.axis * (1 - mix) + end.axis * (mix * sign);
            out.w = start.w * (1 - mix) + end.w * mix * sign;
            out.offset = start.offset * (1 - mix) + end.offset * mix;
        }
        adjust(interpolated.data(), weight, true);
    }

    void primaryPose(State &s, const Pawn &p, float time, bool smg) {
        // Zoom drops on the firing tick. Only older servers require inference.
        if (s.primaryKey >= 0 && p.shots > s.lastShots) {
            s.shotStart = time;
            s.shotScoped = p.scopedShot < 0 ? s.scoped : p.scopedShot == 1;
        }
        s.lastShots = p.shots;
        s.scoped = p.zoom != 0;
        int key = 4 + 2 * (!smg && s.scoped) + p.duck;
        float age = time - s.shotStart;
        if (p.draw > 0 || p.reload > 0) {
            key = (p.reload > 0 ? 2 : 0) + p.duck;
            age = p.reload > 0 ? p.item().reload - p.reload : p.item().swap - p.draw;
            s.shotStart = -100;
        } else if (age >= 0 && age < (smg ? smgActions[6 + p.duck].seconds : p.item().interval))
            key = (smg ? 6 : 8 + 2 * s.shotScoped) + p.duck;
        // Automatic fire loops continuously across shots, including the initial blend.
        bool loop = key >= 4 && key < 8;
        if (key != s.primaryKey) {
            s.primaryFrom = std::move(s.lastPrimary);
            s.primaryStart = time;
            s.primaryKey = key;
        }
        const auto &clip = smg ? smgActions[key] : sniperActions[key];
        float elapsed = time - s.primaryStart;
        applyAction(clip, loop ? std::fmod(elapsed, clip.seconds) : age, 1);
        if (!s.primaryFrom.empty() && elapsed < clip.blend) {
            blend(s.primaryFrom, 1 - elapsed / clip.blend);
            normalize();
        }
        s.lastPrimary = current;
    }

    static bool onLadder(const Pawn &p, const World *world, float horizontal) {
        if (!world || p.ground || horizontal > .1f || std::abs(p.vel.z) > ladderSpeed + 1)
            return false;
        // Replication has no ladder flag. World::climb constrains the pawn
        // to the vertical line above the foot until it reaches the top.
        for (const auto &ladder : world->ladders)
            if (p.pos.z >= ladder.foot.z - 1 && p.pos.z <= ladder.top.z + 1 &&
                std::hypot(p.pos.x - ladder.foot.x, p.pos.y - ladder.foot.y) < 2)
                return true;
        return false;
    }

    void blend(const Matrices &other, float alpha) {
        for (size_t i = 0; i < bones; ++i)
            current[i] = interpolate(current[i], other[i], alpha, pivots[i]);
    }

    void ground(State &state, int weapon, int mode, float speed, float dt, StrideSpan *span) {
        if (mode >= Standing) {
            PoseBank::sample(clips.at(ready(weapon, mode == Sitting)), 0, current);
            return;
        }
        float sector = state.angle * 4 / pi;
        if (sector < 0)
            sector += 8;
        int a = int(sector) % 8, b = (a + 1) % 8;
        float mix = sector - int(sector);
        const auto &left = clips.at(stride(weapon, mode, a));
        const auto &right = clips.at(stride(weapon, mode, b));
        auto &rates = reference[weapon][mode];
        // The loops have different key counts and SequenceLength values.
        // Use a single stride phase across adjacent synchronized clips.
        float step = left.seconds * rates[a] * (1 - mix) + right.seconds * rates[b] * mix;
        float end = state.phase + speed * dt / step;
        if (span)
            *span = {weapon, mode, mix > .5f ? b : a, state.phase, end};
        state.phase = std::fmod(end, 1.f);
        PoseBank::sample(left, state.phase, current, true);
        if (mix > .0001f) {
            PoseBank::sample(right, state.phase, extra, true);
            blend(extra, mix);
        }
    }

    // Transfer the original jump's secondary tracks into the active gun
    // stance. Both skin matrices have mirrored axes, so transpose cancels
    // the old parent's rotation without changing the child's handedness.
    void jumpHelpers() {
        if (joints.size() != 117)
            return;
        auto attach = [&](int first, int last, int parent) {
            const auto &from = extra[parent], &to = current[parent];
            for (int i = first; i <= last; ++i)
                for (int j = 0; j < 4; ++j) {
                    Vec v = column(extra[i], j);
                    if (j == 3)
                        v = v - column(from, 3);
                    Vec local{v.dot(column(from, 0)), v.dot(column(from, 1)), v.dot(column(from, 2))};
                    setColumn(current[i], j, transform(to, local, j == 3));
                }
        };
        attach(9, 42, 8);  // Ani_Hair_Root through BoneHair_F_R03
        attach(94, 95, 6); // left and right chest helpers on Spine003
    }

    // Project inertial lag onto the free swivel of a two-link chain.
    // Rotating around the endpoints preserves both bone lengths, the elbow
    // or knee bend, the grip, and the exact planted foot position.
    void applyLimbs(const BodyMotion &motion) {
        if (bones != 82 && bones != 118)
            return;
        const auto &ids = physicsOrder();
        Vec f = look(motion.yaw), right{-f.y, f.x, 0};
        auto joint = [&](int i) { return transform(current[ids[i]], pivots[ids[i]]); };
        for (int limb = 0; limb < 4; ++limb) {
            bool arm = limb < 2;
            Vec inertial = arm ? motion.arms.offset : motion.legs.offset;
            if (!inertial.dot(inertial) && !motion.twist.offset.z)
                continue;
            int i = limbIds[limb];
            Vec pivot = joint(i), mid = joint(i+1);
            Vec axis = (joint(i+2) - pivot).unit();
            Vec tangent = cross(axis, mid - pivot);
            Vec target{inertial.dot(f), inertial.dot(right), inertial.z};
            target = target + Vec{-mid.y,mid.x,0} * (motion.twist.offset.z * (arm ? .7f : .4f));
            float limit = (arm ? 6.f : 4.f) * pi / 180;
            float angle = std::clamp(tangent.dot(target) / (tangent.dot(tangent) + 36.f), -limit, limit);
            Segment r;
            r.axis = axis * std::sin(angle * .5f);
            r.w = std::cos(angle * .5f);
            for (uint8_t id : chains[limb]) {
                auto &m = current[id];
                for (int j = 0; j < 3; ++j)
                    setColumn(m, j, r.rotate(column(m, j)));
                setColumn(m, 3, pivot + r.rotate(column(m, 3) - pivot));
            }
        }
    }

    // Bend at the actual posed pivots. Inherit each correction through
    // the hierarchy so hands, equipment and the head stay attached.
    void applyMotion(const BodyMotion &motion) {
        Vec angles = motion.angles();
        float compression = motion.sway.offset.z;
        if ((!angles.dot(angles) && !compression) || (joints.size() != 81 && joints.size() != 117))
            return;
        const bool female = joints.size() == 117;
        // Male rigs with leg bones first place the spine at 17 instead of 3.
        const size_t neck = spine + (female ? 4 : 55);
        if (neck + 1 >= joints.size() || joints[neck].parent != spine + 3 ||
            joints[neck + 1].parent != neck)
            return;
        const Matrix identity{1,0,0,0, 0,1,0,0, 0,0,1,0};
        correction.resize(joints.size());
        for (size_t i = 0; i < joints.size(); ++i) {
            Matrix &change = correction[i];
            change = i ? correction[joints[i].parent] : identity;
            if (!joints[i].upper)
                continue;
            // PC_TP_{Male,Female}_PhysicsAsset. Lower spine has 10/7
            // degrees of swing, mid 10, upper and neck 5, head 10.
            float share = 0, flex = 0, swing = 0, twist = 0;
            if (i == spine + 1) {
                share = .55f; flex = .7f; swing = twist = female ? 7 : 10;
            } else if (i == spine + 2) {
                share = .35f; flex = -.3f; swing = 10; twist = 5;
            } else if (i == spine + 3) {
                share = .1f; flex = -.4f; swing = 5;
            } else if (i == neck) {
                share = -.4f; swing = twist = 5;
            } else if (i == neck + 1) {
                share = -.35f; swing = 10; twist = 20;
            }
            if (swing) {
                Vec axis{angles.x * share, angles.y * share + compression * flex, 0};
                float lateral = axis.len();
                if (lateral > swing * pi / 180)
                    axis = axis * (swing * pi / (180 * lateral));
                axis.z = std::clamp(angles.z * share, -twist * pi / 180, twist * pi / 180);
                float half = axis.len() * .5f;
                Segment turn;
                turn.axis = axis * (half > .00001f ? .5f * std::sin(half) / half : .5f);
                turn.w = std::cos(half);
                Vec pivot = transform(change, transform(current[i], joints[i].pivot));
                for (int j = 0; j < 3; ++j)
                    setColumn(change, j, turn.rotate(column(change, j)));
                setColumn(change, 3, pivot + turn.rotate(column(change, 3) - pivot));
            }
            compose(current[i], change);
        }
        compose(current.back(), correction[helper]);
    }

    void jump(State &state, const Pawn &p, float time, const World *world) {
        std::string prefix = jumps[state.jump];
        auto &start = clips.at(prefix + "Start");
        auto &fall = clips.at(prefix + "Fall");
        auto &pre = clips.at(prefix + "PreLand");
        auto &land = clips.at(prefix + "Land");
        float elapsed = time - state.airborne;
        if (p.ground) {
            PoseBank::sample(land, (time - state.landed) / land.seconds, extra);
        } else if (elapsed < start.seconds && p.vel.z > 0) {
            PoseBank::sample(start, elapsed / start.seconds, extra);
        } else {
            constexpr float window = .23f;
            float until = (p.jumpSpeed() + p.vel.z) / -gravityZ;
            if (world && p.vel.z < 0) {
                // Use the actual level below the player when available, so
                // long falls don't enter their pre-landing pose prematurely.
                float drop = (-.5f * gravityZ * window - p.vel.z) * window;
                float height = world->trace(p.pos, {0, 0, -1}, drop);
                until = (p.vel.z + std::sqrt(p.vel.z * p.vel.z - 2 * gravityZ * height)) / -gravityZ;
            }
            if (p.vel.z < 0 && until < window)
                PoseBank::sample(pre, 1 - until / window, extra);
            else
                PoseBank::sample(fall, (elapsed - start.seconds) / fall.seconds, extra);
        }
        // The common jump has a rifle grip. Retain the active weapon pose
        // above the authored spine branch, following its translated pivot.
        if (!p.ground)
            PoseBank::sample(clips.at(ready(state.weapon, p.duck)), 0, current);
        Vec pivot = joints[spine].pivot;
        Vec shift = transform(extra[spine], pivot) - transform(current[spine], pivot);
        // Preserve the unmodified walking pose for the landing crossfade.
        if (p.ground)
            correction = current;
        jumpHelpers();
        for (size_t i = 0; i < bones; ++i) {
            if (i < joints.size() && !joints[i].upper)
                std::swap(current[i], extra[i]);
            else {
                setColumn(current[i], 3, column(current[i], 3) + shift);
            }
        }
        if (p.ground) {
            // Blend the landing compression back into the current stride.
            float k = std::clamp((time - state.landed - .5f * land.seconds) / .15f, 0.f, 1.f);
            blend(correction, k);
        }
    }

  public:
    bool hasSMG() const { return !smgActions.front().keys.empty(); }
    bool hasSniper() const { return !sniperActions.front().keys.empty(); }

    // RIG1 joint order in the three shipped movement skeletons. Keep the
    // original asset format so existing installations need no reconversion.
    using Order = std::array<uint8_t, 18>;
    static constexpr int limbIds[] = {4, 7, 10, 14};
    const Order &physicsOrder() const {
        static constexpr Order female{2, 5, 7, 8, 70, 74, 75, 44, 45, 46, 98, 100, 102, 103, 104, 106, 108, 109};
        static constexpr Order male{2, 5, 58, 59, 8, 12, 16, 33, 37, 41, 67, 70, 71, 72, 60, 63, 64, 65};
        static constexpr Order legsFirst{2, 19, 72, 73, 22, 23, 25, 47, 48, 50, 3, 5, 6, 7, 10, 12, 13, 14};
        return bones == 118 ? female : spine == 17 ? legsFirst : male;
    }
    Rig::Pose physicsPose() const {
        const auto &order = physicsOrder();
        Rig::Pose pose;
        for (size_t i = 0; i < order.size(); ++i) {
            unsigned bone = order[i];
            Vec point = pivots[bone];
            // PhysicsAsset head center relative to the jaw in bind-mesh axes.
            if (i == 3)
                point = point + (bones == 118 ? Vec{1.84311f, -.00006f, 9.92933f}
                                              : Vec{.64214f, -.00007f, 9.29181f});
            pose[i] = transform(current[bone], point);
        }
        return pose;
    }

    // The three additional blades have separate primary and heavy additive
    // actions for each stance. Align each full swing with its weapon timer.
    void applyMelee(unsigned variant, bool heavy, bool crouched, float phase) {
        if (!variant || variant > meleeActions.size() / 4 || meleeActions.front().keys.empty())
            return;
        const auto &clip = meleeActions[4 * (variant - 1) + 2 * heavy + crouched];
        float elapsed = std::clamp(phase, 0.f, 1.f) * clip.seconds;
        applyAction(clip, elapsed, std::min({1.f, elapsed / clip.blend,
                                             (clip.seconds - elapsed) / clip.blend}));
    }

    static Matrix recoil(Matrix base, const Matrix &delta) {
        // Restore a rigid rotation after linear blending between firing keys.
        Vec x = column(delta, 0).unit(), z = cross(x, column(delta, 1)).unit();
        Vec y = cross(z, x);
        for (int j = 0; j < 3; ++j) {
            Vec axis = column(base, j);
            setColumn(base, j, x * axis.x + y * axis.y + z * axis.z);
        }
        setColumn(base, 3, column(base, 3) + column(delta, 3));
        return base;
    }

    bool prepare(const std::string &base, size_t count) {
        if (!checked)
            load(base, count);
        return !joints.empty();
    }
    bool sample(const Pawn &p, float time, const std::string &base, size_t count,
                const World *world = nullptr, int stage = -1, float elapsed = 0, StrideSpan *span = nullptr) {
        if (span)
            *span = {};
        if (!p.hp || p.weapon < M4A1 || p.weapon > Gurkha)
            return false;
        if (!prepare(base, count))
            return false;
        if (players.size() >= 2 * maxPlayers && !players.count(p.id))
            players.clear();
        return evaluate(players[p.id], p, time, world, stage, elapsed, span);
    }

    // A dedicated server shares the clips across rooms. Animation history
    // belongs to the fighter because bot IDs can repeat in different rooms.
    void loadSkeleton(const std::string &path) {
        load(path, 0);
        if (joints.empty())
            throw std::runtime_error("Missing hit skeleton " + path);
    }
    bool evaluate(State &s, const Pawn &p, float time, const World *world, int stage, float elapsed,
                  StrideSpan *span = nullptr) {
        bool grenade = stage >= 0 && stage < 5 && !grenadeActions.front().keys.empty();
        int weapon = grenade ? 3 : int(p.weapon);
        if (groups >= 6)
            weapon = p.movementGroup(grenade);
        float delta = time - s.lastTime;
        if (delta < 0 || delta > .35f)
            s = {};
        bool fresh = s.previous.empty();
        if (fresh) {
            delta = 0;
            s.hair = initialHair;
        }
        float speed = std::hypot(p.vel.x, p.vel.y);
        float angle = std::remainder(std::atan2(p.vel.y, p.vel.x) - p.yaw, 2 * pi);
        bool ladder = onLadder(p, world, speed);
        if (ladder) {
            speed = std::abs(p.vel.z);
            angle = p.vel.z < 0 ? pi : 0;
            s.landed = -1;
        }
        Gait mode = speed > (walkSpeed + groundSpeed) * .5f ? Running : Walking;
        if (!p.ground && !ladder)
            mode = Airborne;
        else if (speed <= 5)
            mode = p.duck ? Sitting : Standing;
        else if (p.duck)
            mode = Crouching;
        if (!fresh) {
            bool turn = mode < Standing && std::abs(std::remainder(angle - s.angle, 2 * pi)) > pi / 4;
            if (s.mode != mode || s.weapon != weapon || turn) {
                s.from = s.previous;
                s.changed = time;
                s.duration = .10f;
                if (s.weapon != weapon || mode == Airborne)
                    s.duration = .15f;
                else if (s.mode < Crouching && mode < Crouching && s.mode != mode)
                    s.duration = .25f;
            }
        }
        if (mode == Airborne && s.mode != Airborne) {
            s.airborne = time - std::clamp((p.jumpSpeed() - p.vel.z) / -gravityZ, 0.f, .7f);
            s.jump = speed <= 5 ? 0 : 1 + (int(std::round(angle * 2 / pi)) + 4) % 4;
        } else if (p.ground && s.mode == Airborne)
            s.landed = time;
        s.mode = mode;
        s.weapon = weapon;
        s.lastTime = time;
        s.angle = angle;
        if (p.ground || ladder)
            ground(s, weapon, mode, speed, delta, span);
        if (mode == Airborne || (s.landed >= 0 && time - s.landed < .3f))
            jump(s, p, time, world);
        if (!s.from.empty()) {
            float remaining = 1 - (time - s.changed) / s.duration;
            if (remaining > 0)
                blend(s.from, remaining);
            else
                s.from.clear();
        }
        normalize();
        s.previous = current;
        bool sniper = !grenade && p.sniper() && hasSniper();
        bool smg = !grenade && p.weapon == M4A1 && p.mp5 && hasSMG();
        if (!sniper && !smg) {
            s.primaryKey = -1;
            s.shotStart = -100;
            s.lastPrimary.clear();
        }
        if (grenade) {
            s.action = -1;
            int key = 2 * stage + int(p.duck);
            if (key != s.grenadeKey) {
                s.grenadeFrom = std::move(s.lastGrenade);
                s.grenadeKey = key;
            }
            const auto &clip = grenadeActions[key];
            bool loop = stage == 1 || stage == 3;
            // Crossfade from the last replicated pose before applying vertical aim.
            float weight = std::clamp(elapsed / clip.blend, 0.f, 1.f);
            applyAction(clip, loop ? std::fmod(elapsed, clip.seconds) : elapsed,
                        s.grenadeFrom.empty() ? weight : 1.f);
            if (!s.grenadeFrom.empty() && weight < 1) {
                blend(s.grenadeFrom, 1 - weight);
                normalize();
            }
            s.lastGrenade = current;
        } else {
            s.grenadeKey = -1;
            s.lastGrenade.clear();
            if (sniper || smg) {
                s.action = -1;
                primaryPose(s, p, time, smg);
            } else
                equipment(s, p, time);
        }
        if (p.signalClip >= 0 && p.signalClip < int(signals.size()) &&
            p.signalClip / 10 == weapon && !signals.front().keys.empty()) {
            const auto &clip = signals[p.signalClip];
            float weight = std::min(p.signalAge / clip.blend, (clip.seconds + .25f - p.signalAge) / .25f);
            if (weight > 0)
                applyAction(clip, p.signalAge, std::min(1.f, weight));
        }
        const auto *profile = aim.data() + (2 * weapon + (p.pitch < 0)) * joints.size();
        adjust(profile, std::min(1.f, std::abs(p.pitch) * 2 / pi), false);
        s.body.update(p, delta);
        applyMotion(s.body);
        applyLimbs(s.body);
        if (s.hair.active()) {
            auto points = physicsPose();
            Vec f = look(p.yaw), right{-f.y,f.x,0}, lag = s.body.arms.offset;
            Dynamics::Contacts contact{{points[3],points[2],points[4],points[7]},
                                       {lag.dot(f),lag.dot(right),lag.z}};
            s.hair.update(current, time, p.yaw, &contact);
        }
        return true;
    }
};

// Saved per player, since the next draw can reuse this same animation bank.
struct FallPose : Rig::Motion {
    PoseBank::Matrices matrices;
    int character = -1;
    float time = -1;

    bool fresh(const Pawn &p, float now) const {
        return character == p.character && now >= time && now - time <= .2f &&
               (origin - p.pos).len() < 100;
    }
    void record(const Locomotion &motion, const Pawn &p, float now) {
        if (motion.bones != 82 && motion.bones != 118) {
            character = -1;
            return;
        }
        auto next = motion.physicsPose();
        velocity = {};
        if (fresh(p, now) && now - time > .0001f && std::cos(p.yaw - yaw) > .5f) {
            // Preserve limb swing and turning without adding a second root
            // velocity to the authoritative pawn momentum.
            const auto &inv = p.character >= 6 ? Corpse::femaleMassInv : Corpse::maleMassInv;
            Vec momentum{};
            float mass = 0;
            for (size_t i = 0; i < next.size(); ++i) {
                Vec delta = Corpse::turn(next[i], p.yaw) - Corpse::turn(joints[i], yaw);
                velocity[i] = delta * (.7f / (now - time));
                momentum = momentum + velocity[i] * (1 / inv[i]);
                mass += 1 / inv[i];
            }
            float peak = 0;
            for (auto &v : velocity) {
                v = v - momentum * (1 / mass);
                peak = std::max(peak, v.len());
            }
            if (peak > 500)
                for (auto &v : velocity)
                    v = v * (500 / peak);
        }
        joints = next;
        matrices = motion.current;
        origin = p.pos;
        yaw = p.yaw;
        time = now;
        character = p.character;
    }
};
} // namespace sa
