#pragma once
#include "shared.hpp"
#include <deque>

namespace sa {
struct KillFeed {
    struct Notice {
        std::string killer, victim, weapon;
        int killerTeam, victimTeam;
        bool head;
    };
    std::deque<Notice> rows;
    float shown = 0;
    void add(float now, const std::string &killer, const std::string &victim, int slot, bool head,
             const Pawn *from, const Pawn *to) {
        if (rows.size() == 5)
            rows.pop_front();
        const char *weapon = slot == 3 ? "G400" : from ? from->item(slot).name : loadout[slot].name;
        rows.push_back({killer, victim, weapon, from ? from->team : -1, to ? to->team : -1, head});
        shown = now;
    }
    // SA2GFxHUD_KillLog.Tick rotates one row and restarts the shared timer.
    void tick(float now) {
        if (!rows.empty() && now - shown > 3.f) {
            rows.pop_front();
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
        std::string extra;
        return (in >> spread.movement >> spread.firing >> spread.fired >> jumped) &&
               spread.movement >= 0 && spread.movement <= 2 && spread.firing >= 0 &&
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
        float k = std::exp(-21.f * std::max(0.f, elapsed));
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
