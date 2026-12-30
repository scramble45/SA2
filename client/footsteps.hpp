#pragma once
#include "locomotion.hpp"

namespace sa {
// SA2Pawn.UpdateSA1Bob advances on the local input clock. Never replay sounds
// during reconciliation. One cycle takes 40 running ticks or 60 walking ticks.
struct LocalSteps {
    int phase = 0, decay = 0;
    bool jumping = false;
    int tick(const Pawn &p, int keys, Movement motion, bool takeoff) {
        jumping = motion == Movement::Falling && (takeoff || jumping);
        if (jumping)
            return -1;
        bool moving = p.vel.dot(p.vel) > 0 || (keys & (Forward | Back | Left | Right));
        if (moving)
            decay = 6;
        else if (!decay || --decay == 0) {
            phase = 0;
            return -1;
        }
        int before = phase;
        phase += keys & Walk ? 2 : 3;
        if (phase > 120)
            phase -= 120;
        if (p.duck || (keys & (Duck | Walk)))
            return -1;
        // The first half of SwayPhase sets WasLeftFootstep=false (FootDown 1).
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
