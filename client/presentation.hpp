#pragma once
#include "shared.hpp"

namespace sa {
// A render frame may fall between simulation ticks. Keep the input angles
// immediate and interpolate the camera only, including its crouch offset.
struct PredictedCamera {
    Vec previous;
    void step(const World &world, Pawn &self, Input input) {
        previous = self.eye();
        world.move(self, input);
    }
    Pawn sample(const Pawn &self, float fraction) const {
        Pawn frame = self;
        Vec offset = previous - self.eye();
        if (self.hp && offset.dot(offset) <= 90 * 90)
            frame.pos = self.pos + offset * (1 - std::clamp(fraction, 0.f, 1.f));
        return frame;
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
