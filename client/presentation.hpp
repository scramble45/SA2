#pragma once
#include "shared.hpp"
#include <deque>
#include <map>

namespace sa {
// Scenery follows match time. A late snapshot can report an earlier time
// than we showed last frame. Ease out drift without rewinding animated props.
struct SceneClock {
    int lastTick = -1;
    double seconds = 0, last = 0;
    float sample(int tick, float now, float received) {
        double target = tick / 60.0 + std::max(0.f, now - received);
        if (lastTick < 0 || tick < lastTick || now < last)
            seconds = target;
        else {
            double elapsed = now - last;
            seconds += elapsed;
            seconds += std::clamp(target - seconds, -.10 * elapsed, .10 * elapsed);
        }
        lastTick = tick;
        last = now;
        return float(seconds);
    }
};

// SA2DeathCameraWork uses separate position and rotation clocks. Camera.ini
// was not supplied, so the distances, speeds, pitch and exponents are estimates.
struct DeathCamera {
    Vec start, travel;
    float yaw = 0, pitch = 0, turn = 0, tilt = 0, began = 0, duration = 0, rotation = 0;
    static float ease(float age, float seconds, float exponent) {
        // Core.Object.FInterpEaseOut, lines 811-814.
        return seconds > 0 ? std::pow(std::clamp(age / seconds, 0.f, 1.f), 1.f / exponent) : 1.f;
    }
    void begin(const World &world, const Pawn &view, float now, const Vec *killer, bool fell) {
        *this = {};
        began = now;
        start = view.eye();
        yaw = view.yaw;
        pitch = view.pitch;
        if (!killer && !fell)
            return;
        Vec dir = fell ? look(yaw, -.43f) : *killer - start;
        dir = dir.len() < .1f ? look(yaw, pitch) : dir.unit();
        turn = std::remainder(std::atan2(dir.y, dir.x) - yaw, 2 * pi);
        tilt = std::atan2(dir.z, std::sqrt(dir.x * dir.x + dir.y * dir.y)) - pitch;
        float distance = world.trace(start, dir * -1, 180);
        if (distance < 180)
            distance = std::max(0.f, distance - 3);
        travel = dir * -distance;
        duration = distance / 400;
        rotation = fell ? .4f : .3f;
    }
    void apply(Pawn &camera, float now) const {
        float age = now - began;
        Vec eye = start + travel * ease(age, duration, 2);
        camera.pos = eye - Vec{0, 0, camera.height() - 20};
        float t = ease(age, rotation, 2);
        camera.yaw = yaw + turn * t;
        camera.pitch = pitch + tilt * t;
    }
};

struct DeathFrames {
    std::map<int, float> since;
    void receive(const std::map<int, Pawn> &players, float now) {
        for (auto it = since.begin(); it != since.end();)
            it = !players.count(it->first) || players.at(it->first).hp ? since.erase(it) : std::next(it);
        for (auto &[id, p] : players)
            if (!p.hp)
                since.emplace(id, now);
    }
    float remaining(int id, float now) const {
        return std::max(0.f, autoRespawnDelay - (now - since.at(id)));
    }
};

// SA2SpectatorPlayerController starts in FirstPersonCam. Bomb rooms have
// human players only. A dead player's team stays fixed until the next round.
struct TeamSpectator {
    int target = 0, deathTick = -1, previous = 0, resume = 0;
    void watchedDeath(int tick) {
        previous = target;
        target = 0;
        resume = tick + 3 * 60;
    }
    void update(const Pawn &self, const std::map<int, Pawn> &players, int tick, int direction = 0) {
        if (self.hp) {
            *this = {};
            return;
        }
        if (deathTick < 0)
            deathTick = tick;
        if (previous && tick < resume && !direction)
            return;
        if (!previous && !target && tick - deathTick < 4 * 60 && direction <= 0)
            return;
        auto eligible = [&](const Pawn &p) {
            return p.id != self.id && p.hp && p.team == self.team;
        };
        if (previous) {
            target = previous;
            previous = 0;
        }
        auto current = players.find(target);
        if (!direction && current != players.end() && eligible(current->second))
            return;
        // Wrap in stable player ID order, even after a disconnect.
        auto it = direction < 0 ? players.lower_bound(target) : players.upper_bound(target);
        for (size_t count = 0; count < players.size(); ++count) {
            if (direction < 0) {
                if (it == players.begin())
                    it = players.end();
                --it;
            } else if (it == players.end())
                it = players.begin();
            if (eligible(it->second)) {
                target = it->first;
                return;
            }
            if (direction >= 0)
                ++it;
        }
        target = 0;
    }
};

struct ObjectivePose {
    Vec axis, side, normal;
    bool valid = false;
    bool read(std::istream &in) {
        valid = false;
        std::string extra;
        if (!(in >> axis >> side >> normal) || in >> extra)
            return false;
        Vec up{axis.y * side.z - axis.z * side.y, axis.z * side.x - axis.x * side.z,
               axis.x * side.y - axis.y * side.x};
        valid = std::abs(axis.len() - 1) < .001f && std::abs(side.len() - 1) < .001f &&
                std::abs(axis.dot(side)) < .001f && (normal - up).len() < .001f;
        return valid;
    }
};

struct ObjectiveState {
    int display(float age) const {
        return std::max(0, int((fuse / 60.0 - std::clamp(age, 0.f, .05f)) * 10000));
    }
    int tick = 0, round = 1, remaining = 8400, fuse = 0, site = 2;
    Vec point;
    int planter = -1, defuser = -1, result = 0, pause = 0, progress = 0;
    // Planting stops the round clock. The device uses a separate countdown.
    int seconds() const { return (remaining + 59) / 60; }
    bool stopped() const { return site != 2 || result != 0; }
    bool read(std::istream &in) {
        std::string extra;
        return (in >> tick >> round >> remaining >> fuse >> site >> point >> planter >> defuser >>
                result >> pause >> progress) && !(in >> extra) && tick >= 0 && round >= 1 && round <= 9 &&
               remaining >= 0 && remaining <= 8400 && fuse >= 0 && fuse <= 2400 && site >= 0 &&
               site <= 2 && result >= 0 && result <= 5 && pause >= 0 && pause <= 180 &&
               progress >= 0 && progress <= 420 && std::isfinite(point.len());
    }
};

// SA2GFxHUD_BombNotice smooths replicated time at 90% speed and holds
// the final digits for one second. The server alone decides detonation.
struct BombNotice {
    float zoneStart = -1, planted = -1, finished = -1;
    double seconds = 0;
    int round = 0;
    void update(const ObjectiveState &o, bool inside, float now, float delta) {
        if (o.round != round) {
            *this = {};
            round = o.round;
        }
        if (!inside || o.stopped())
            zoneStart = -1;
        else if (zoneStart < 0)
            zoneStart = now;
        if (o.site == 2) {
            planted = finished = -1;
            seconds = 0;
            return;
        }
        if (planted < 0)
            planted = now;
        double authoritative = o.fuse / 60.0;
        if (o.result && finished < 0)
            finished = now;
        if (o.result || seconds <= 0 || seconds > authoritative || authoritative - seconds > 2)
            seconds = authoritative;
        else
            seconds = std::max(0.0, seconds - .9 * delta);
    }
    bool visible(float now) const { return planted >= 0 && (finished < 0 || now - finished < 1); }
    int hundredths() const { return int(seconds * 100 + 1.e-7); }
};

// SA2WeapC4_Proj.PlayBeep schedules each interval from the remaining fuse.
struct ObjectiveAudio {
    int nextBeep = 2340;
    bool planted = false, finished = false;
    static std::string briefing(int round, int score, int goal) {
        if (score == goal - 1)
            return "MatchPoint";
        return round > 1 ? "Briefing_2" : "Briefing";
    }
    bool beep(int fuse) {
        if (fuse <= 0 || fuse > nextBeep)
            return false;
        do {
            nextBeep -= nextBeep > 1200 ? 120 : nextBeep > 600 ? 60 :
                        nextBeep > 300 ? 30 : nextBeep > 150 ? 15 : 9;
        } while (nextBeep >= fuse);
        return true;
    }
};

struct PrecisionAim {
    bool active = false;
    float amount = 0;
    bool update(bool ready, bool hold, bool pressed, bool down, float delta) {
        bool before = active;
        active = ready && (hold ? down : active != pressed);
        amount = ready ? std::clamp(amount + (active ? delta : -delta) / .2f, 0.f, 1.f) : 0;
        return before != active;
    }
    float world(float base, bool cm901 = false) const { return base + ((cm901 ? 57.f : 38.f) - base) * amount; }
};

struct SpectatorAim {
    int target = 0;
    PrecisionAim aim;
    // A camera cut starts at the observed pose. Only subsequent changes play a cue.
    bool update(int watching, bool ready, bool aiming, float delta) {
        if (!watching || watching != target) {
            target = watching;
            bool raised = watching && ready && aiming;
            aim = {raised, raised ? 1.f : 0.f};
            return false;
        }
        return aim.update(ready, true, false, aiming, delta);
    }
};

// SA2FirstPersonCameraWork.SA1AdjustFOV, with SA2WeapSniper timings.
struct ScopeCamera {
    int from = 0;
    float changed = -10;
    bool fired = false;

    bool keep(float now) const {
        return fired && from && now - changed < (from == 2 ? .023333f : .000001f);
    }

    float fov(int to, float now, float base) const {
        static constexpr float samples[] = {85,43,36,29,22,20, 20,17,14,11,8,7,
                                            85,41,32,23,14,7, 20,85, 7,72,85};
        float target = to == 2 ? 7 : to == 1 ? 20 : base;
        if (from == to)
            return target;
        int start = to == 1 ? 0 : to == 2 ? (from ? 6 : 12) : from == 1 ? 18 : 20;
        int steps = to ? 5 : from;
        float duration = to ? (from ? .065476f : .059524f)
                            : (from == 2 && fired ? .025f : .011904f);
        float elapsed = now - changed - (start < 12 ? .011904f : 0.f);
        if (elapsed >= duration)
            return target;
        if (elapsed <= 0)
            return from ? samples[start] : base;
        float pos = elapsed / duration * steps;
        int i = std::min(int(pos), steps - 1);
        float left = samples[start + i], right = samples[start + i + 1];
        return left + (right - left) * (pos - i);
    }
};

// Local presentation only. The server owns spread, shot zoom and bolt timing.
struct ScopePrediction {
    int level = 0, awaiting = 0;
    bool held = false;
    ScopeCamera camera;

    bool change(int next, float now, bool fired = false) {
        if (level == next)
            return false;
        camera = {level, now, fired && !next};
        level = next;
        return true;
    }

    bool input(Input i, float now, bool ready, int states = 3) {
        bool down = i.keys & Alternate;
        bool edge = down && !held;
        held = down;
        if (!ready || !edge || (i.keys & Reload))
            return false;
        awaiting = i.seq;
        return change((level + 1) % states, now);
    }

    bool receive(const Pawn &p, float now, bool continuous, bool fired) {
        if (!continuous || !p.sniper() || !p.hp) {
            *this = {};
            level = p.hp && p.sniper() ? p.zoom : 0;
            return false;
        }
        if (awaiting > p.seq && !fired && !p.reload && !p.draw)
            return false;
        awaiting = 0;
        return change(p.zoom, now, fired);
    }
};

struct KillFeed {
    struct Notice {
        std::string killer, victim, weapon;
        int killerTeam, victimTeam;
        bool head, local, wall;
        float added;
        bool shifted = false;
        int frame(float now) const {
            return shifted ? 12 : std::clamp(int((now - added) * 30), 0, 13);
        }
    };
    std::deque<Notice> rows;
    // SA2HUD_KillLog sprite 162. Both named tracks run for 14 frames at 30 Hz.
    struct Phase {
        float opacity = 1, scale = 1, x = 0, y = 0, white = 0;
        float backdrop = 0, top = 0, height = 0;
        float badge = 0, badgeScale = 1, badgeX = 0, badgeY = 0;
    };
    static Phase phase(const Notice &row, float now) {
        int f = row.frame(now);
        Phase p;
        if (row.local) {
            p.opacity = f < 3 ? 0 : f == 3 ? .5f : 1;
            if (f >= 5) {
                static constexpr Phase keys[] = {
                    {1, 1.08333f, -6.1f, -2.2f, 133.f / 255, 1, 17, 4},
                    {1, 1.13333f, -9.8f, -3.55f, 213.f / 255, 237.f / 256, 7.71f, 25.08f},
                    {1, 1.15f, -11, -4, 240.f / 255, 230.f / 256, 4.61f, 32.1f},
                    {1, 1.075f, -5.5f, -2.05f, 120.f / 255, 230.f / 256, 4.61f, 32.1f},
                    {1, 1, 0, 0, 0, 230.f / 256, 4.61f, 32.1f}};
                p = keys[std::min(f - 5, 4)];
            }
            if (f >= 10) {
                p.badge = f == 10 ? .75f : 1;
                p.badgeScale = f == 10 ? 1.235f : 1;
                p.badgeX = f == 10 ? -7.5f : 0;
                p.badgeY = f == 10 ? -3.5f : 0;
            }
        } else {
            static constexpr int alpha[] = {0, 0, 0, 64, 128, 199, 242, 256};
            p.opacity = alpha[std::min(f, 7)] / 256.f;
            p.badge = f < 9 ? 0 : f == 9 ? 26.f / 256 : f == 10 ? 199.f / 256 : 1;
            p.badgeX = f == 9 ? -6.95f : f == 10 ? -1.7f : 0;
        }
        return p;
    }
    float shown = 0, clock = 0;
    void rotate() {
        rows.pop_front();
        // SwapRow starts surviving entries on frame 13 or 27.
        for (auto &row : rows)
            row.shifted = true;
    }
    void add(float now, const std::string &killer, const std::string &victim, int slot, bool head,
             const Pawn *from, const Pawn *to, bool local = false, bool wall = false) {
        if (rows.size() == 5)
            rotate();
        const char *weapon = slot == 3 ? "G400" : from ? from->item(slot).name : loadout[slot].name;
        rows.push_back({killer, victim, weapon, from ? from->team : -1, to ? to->team : -1,
                        head, local, wall, now});
        clock = shown = now;
    }
    // SA2GFxHUD_KillLog.Tick rotates one row and restarts the shared timer.
    void tick(float now) {
        clock = now;
        if (!rows.empty() && now - shown > 3.f) {
            rotate();
            shown = now;
        }
    }
};

// The server counts down six seconds at 60 Hz. Use its clock so late joiners
// see the result at the same time as players who witnessed the final kill.
struct TeamAnnouncements {
    enum Cue { Silent, Cheer, Win, Defeat, Draw };
    bool cheered = false, showing = false;
    Cue update(bool blue, bool canCheer, int redScore, int blueScore, int goal, int remaining) {
        int ours = blue ? blueScore : redScore, theirs = blue ? redScore : blueScore;
        if (remaining) {
            // SA2PlayerController.GetRoundResultDelay fallback is one second.
            if (showing || remaining > 300)
                return Silent;
            showing = true;
            return ours == theirs ? Draw : ours > theirs ? Win : Defeat;
        }
        if (canCheer && !cheered && ours >= goal - 20 && ours < goal) {
            cheered = true;
            return Cheer;
        }
        return Silent;
    }
};

// SA2PlayerInput.NoInputTime is retained outside PlayerWalking. The controller
// polls once a second while walking, including jumps and falls.
struct IdleTimer {
    double elapsed = 0, poll = 0;
    int remaining = 0;
    bool prompted = false;
    enum Result { NoneYet, Speak, Leave };
    Result step(double seconds, bool walking, bool input) {
        if (!walking) {
            poll = 0;
            remaining = 0;
            return NoneYet;
        }
        elapsed = input ? 0 : elapsed + seconds;
        if (input) {
            remaining = 0;
            prompted = false;
        }
        poll += seconds;
        if (poll < 1)
            return NoneYet;
        poll = std::fmod(poll, 1.);
        double sampled = elapsed - poll;
        if (sampled > 60)
            return Leave;
        if (sampled > 50)
            remaining = int(61 - sampled);
        if (!prompted && sampled > 7 && sampled <= 8) {
            prompted = true;
            return Speak;
        }
        return NoneYet;
    }
};

// SA2Pawn.TakeFallingDamage and SA2CameraOffsetMgr.WaveFn_SlowOff.
struct LandingCamera {
    float began = -1, side = 1;
    static float slowOff(float t) {
        return t < .5f ? t : .5f - .5f * std::cos(pi * t);
    }
    float offset(float now) const {
        float age = now - began;
        if (age < 0 || age >= .2f)
            return 0;
        return (5 * pi / 180) * (age < .05f ? slowOff(age / .05f)
                                             : 1 - slowOff((age - .05f) / .15f));
    }
};

// SA2WeaponLogics.ProcessFireFOV and SA2FirstPersonCameraWork.StartZoom.
// Each shot adds to the remaining displacement and restarts a linear blend.
struct FireCamera {
    float peak = 0, began = 0;
    float offset(float now) const {
        return peak * std::clamp(1.f - (now - began) / .18f, 0.f, 1.f);
    }
    bool blur(float now) const {
        return peak > 0 && now >= began && now - began < .08f;
    }
    void fire(float now) {
        peak = std::min(3.f, offset(now) + .35f);
        began = now;
    }
};


// A render frame may fall between simulation ticks. Keep the input angles
// immediate and interpolate the camera only, including its crouch offset.
struct PredictedCamera {
    Vec previous;
    Movement step(const World &world, Pawn &self, Input input) {
        previous = self.eye();
        return world.move(self, input);
    }
    Pawn sample(const Pawn &self, float fraction) const {
        Pawn frame = self;
        Vec offset = previous - self.eye();
        if (self.hp && offset.dot(offset) <= 90 * 90)
            frame.pos = self.pos + offset * (1 - std::clamp(fraction, 0.f, 1.f));
        return frame;
    }
};

// SA2GFxHUD_Crosshair.UpdateCrosshair selects one of ten frames using
// SA2Weapon.GetDynamicPerturb. Shot feedback is acknowledged by the server.
struct Reticle {
    WeaponSpread spread;
    bool jumped = false;
    bool read(std::istream &in) {
        // Jumping and reloading set movement to 2, but weapon tuning can
        // take it higher (4 for the Dragunov). SP1 covers the whole arsenal.
        constexpr float maxMovement = [] {
            float limit = 2.f;
            for (const auto &primary : primaries) {
                const auto &s = primary.item.spread;
                limit = std::max({limit, s.standard, s.moving, s.crouched});
            }
            return limit;
        }();
        std::string extra;
        return (in >> spread.movement >> spread.firing >> spread.fired >> jumped) &&
               spread.movement >= 0 && spread.movement <= maxMovement && spread.firing >= 0 &&
               spread.firing <= 1 && !(in >> extra);
    }
    void update(const Pawn &p, int keys, Movement motion, bool takeoff) {
        jumped = motion == Movement::Falling && (jumped || takeoff);
        spread.update(p, keys, jumped || motion == Movement::Climbing);
    }
    int frame() const {
        return std::clamp(int(10 * std::max(spread.movement, spread.firing)), 0, 9);
    }
};

// Evaluate the same response curve from a fixed origin between two server
// snapshots. Sampling it more often never changes the path of another player.
inline float remoteWeight(float elapsed) {
    return std::exp(-21.f * std::max(0.f, elapsed));
}

// Carry the displayed match time through exactly the same smoothing as
// remote positions. The client reports time only, never a target or hit.
struct RemoteClock {
    int tick = -1;
    float from = 0;
    float sample(float elapsed) const {
        return tick + (from - tick) * remoteWeight(elapsed);
    }
    void receive(int next, float elapsed, bool reset) {
        from = reset || tick < 0 || next < tick || next - tick > 12 ? float(next) : sample(elapsed);
        tick = next;
    }
};

struct RemotePose {
    Vec pos;
    float yaw = 0, pitch = 0;
    void receive(const Pawn &next, const Pawn *last, float elapsed) {
        if (last && last->hp && next.hp && last->character == next.character) {
            auto pose = sample(*last, elapsed);
            Vec remaining = pose.pos - next.pos;
            if (remaining.dot(remaining) <= 90 * 90) {
                pos = pose.pos;
                yaw = pose.yaw;
                pitch = pose.pitch;
                return;
            }
        }
        pos = next.pos;
        yaw = next.yaw;
        pitch = next.pitch;
    }
    Pawn sample(const Pawn &target, float elapsed) const {
        float k = remoteWeight(elapsed);
        Pawn frame = target;
        frame.pos = target.pos + (pos - target.pos) * k;
        frame.yaw += std::remainder(yaw - target.yaw, 2 * pi) * k;
        frame.pitch += (pitch - target.pitch) * k;
        frame.draw = std::max(0.f, target.draw - elapsed);
        frame.reload = std::max(0.f, target.reload - elapsed);
        return frame;
    }
};
} // namespace sa
