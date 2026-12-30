#pragma once
#include "locomotion.hpp"

namespace sa {
// SA2Pawn.UpdateSA1Bob advances on the local input clock. Never replay sounds
// during reconciliation. One cycle takes 40 running ticks or 60 walking ticks.
struct LocalSteps {
    int phase = 0;
    float amplitude = 0, duration = 0;
    bool jumping = false, active = false;
    // X is the shared vertical view offset, Y/Z are relative weapon offsets.
    Vec previous, current;

    static float slow(bool on, float t) {
        t = std::clamp(t, 0.f, 1.f);
        return (on == (t < .5f)) ? .5f * (1 - std::cos(pi * t)) : t;
    }
    Vec sample(float fraction, bool fullBob) const {
        Vec offset = previous + (current - previous) * std::clamp(fraction, 0.f, 1.f);
        if (!fullBob)
            offset.x *= .1f;
        return offset;
    }
    int tick(const Pawn &p, int keys, Movement motion, bool takeoff) {
        previous = current;
        jumping = motion == Movement::Falling && (takeoff || jumping);
        if (jumping)
            return -1;
        int before = phase;
        if (amplitude == 0)
            phase = 0;
        else {
            phase += keys & Walk ? 2 : 3;
            if (phase > 120)
                phase -= 120;
        }
        bool moving = p.vel.dot(p.vel) > 0 || (keys & (Forward | Back | Left | Right));
        if (moving != active) {
            active = moving;
            duration = moving ? amplitude : 1 - amplitude;
        } else
            duration = std::min(1.f, duration + 1.f / 6);
        amplitude = moving ? slow(true, duration) : 1 - slow(false, duration);

        // SA2Pawn.WalkBob folds the phase into [pi, 2*pi]. The eye and gun
        // share 60% of that dip, so only the extra weapon sway is drawn in
        // the independent first-person projection.
        float angle = phase * (2 * pi / 120);
        float amp = 10 * amplitude;
        current = {-.27f * amp * std::abs(std::sin(angle)),
                   .078f * amp * std::sin(angle - pi / 3),
                   .03f * amp * std::sin(2 * angle)};
        if (!phase || p.duck || (keys & (Duck | Walk)))
            return -1;
        if (!before || phase < before)
            return 1;
        return before <= 60 && phase > 60 ? 0 : -1;
    }
};

struct FootContacts {
    struct Event {
        float phase;
        int foot;
    };
    std::vector<Event> tracks[2][6][3][8];
    bool installed = false;
    explicit FootContacts(const std::string &path = "assets/movement/contacts.txt") {
        std::ifstream in(path);
        if (!in)
            return;
        for (int i = 0; i < 200; ++i) {
            unsigned female, weapon, mode, direction;
            Event event;
            if (!(in >> female >> weapon >> mode >> direction >> event.phase >> event.foot) ||
                female >= 2 || weapon >= 6 || mode >= 3 || direction >= 8 ||
                !(event.phase > 0 && event.phase < 1) || unsigned(event.foot) > 1)
                throw std::runtime_error("Invalid movement contact");
            auto &track = tracks[female][weapon][mode][direction];
            if (track.size() >= 2 || (!track.empty() && track.back().phase >= event.phase))
                throw std::runtime_error("Unordered movement contacts");
            track.push_back(event);
        }
        if (!(in >> std::ws).eof())
            throw std::runtime_error("Unexpected movement contacts");
        installed = true;
    }
    template<class Play> void crossed(bool female, Locomotion::StrideSpan span, Play play) const {
        if (!(span.end > span.begin && span.end <= span.begin + 2))
            return;
        const auto &track = tracks[female][span.weapon][span.mode][span.heading];
        for (int cycle = 0; cycle <= span.end; ++cycle)
            for (auto event : track)
                if (event.phase + cycle > span.begin && event.phase + cycle <= span.end)
                    play(event.foot);
    }
};
} // namespace sa
