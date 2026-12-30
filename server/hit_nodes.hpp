#pragma once
#include "../client/locomotion.hpp"

namespace sa {
// Authored damage settings and movement clips are shared across all rooms.
struct HitSkeleton {
    struct Node {
        std::string name;
        unsigned bone;
        Vec bind;
        float radius, factor;
        int location;
        float priority;
    };
    std::array<Node, 23> nodes;
    Locomotion motion;
    struct Pose {
        Locomotion::State history;
        std::array<Vec, 23> centers{};
        bool ready = false;
    };
    void load(const std::string &path) {
        motion.loadSkeleton(path);
        std::ifstream file(path + ".nodes");
        for (auto &n : nodes)
            if (!(file >> n.name >> n.bone >> n.bind >> n.radius >> n.factor >> n.location >>
                  n.priority) ||
                n.bone >= motion.bones - 1 || !(n.bind.len() < 1000) ||
                !(n.radius > 0 && n.radius < 30 && n.factor > 0 && n.factor <= 3 && n.priority > 0 &&
                  n.priority <= 1) ||
                n.location < 1 || n.location > 4)
                throw std::runtime_error("Invalid damage node in " + path);
        std::string extra;
        if (file >> extra)
            throw std::runtime_error("Unexpected damage node in " + path);
    }
    void sample(Pose &pose, const Pawn &p, float time, const World &world, int stage = -1,
                float elapsed = 0) {
        motion.evaluate(pose.history, p, time, &world, stage, elapsed);
        Vec forward = look(p.yaw), right{-forward.y, forward.x, 0};
        for (size_t i = 0; i < nodes.size(); i++) {
            auto &n = nodes[i];
            Vec v = PoseBank::transform(motion.current[n.bone], n.bind) * .7f;
            pose.centers[i] = forward * v.x + right * v.y + Vec{0, 0, v.z - 2};
        }
        pose.ready = true;
    }
    // Rank overlapping damage spheres by authored priority, without allowing
    // a more distant group to override the first contact.
    const Node *trace(const Pose &pose, Vec origin, Vec dir, float &distance) const {
        const Node *chosen = nullptr;
        float first = distance, end = 0;
        std::array<float, 23> entry;
        for (size_t i = 0; i < nodes.size(); ++i) {
            Vec d = pose.centers[i] - origin;
            float along = d.dot(dir), radius = nodes[i].radius;
            float square = radius * radius - (d - dir * along).dot(d - dir * along);
            entry[i] = distance;
            if (square < 0)
                continue;
            float half = std::sqrt(square);
            if (along + half < 0)
                continue;
            entry[i] = std::max(0.f, along - half);
            if (entry[i] < first) {
                first = entry[i];
                end = along + half;
            }
        }
        if (first >= distance)
            return nullptr;
        float selected = distance;
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (entry[i] >= distance || entry[i] > end)
                continue;
            if (!chosen || nodes[i].priority > chosen->priority ||
                (nodes[i].priority == chosen->priority && entry[i] < selected)) {
                chosen = &nodes[i];
                selected = entry[i];
            }
        }
        distance = first;
        return chosen;
    }
};
struct HitTables {
    HitSkeleton male, female;
    bool enabled = false;
    void load(const std::string &assets) {
        std::string dir = assets + "/hit-nodes/";
        if (!std::ifstream(dir + "Male.nodes") && !std::ifstream(dir + "Female.nodes"))
            return;
        male.load(dir + "Male");
        female.load(dir + "Female");
        enabled = true;
    }
    HitSkeleton &forPawn(const Pawn &p) { return p.character >= 6 ? female : male; }
};
} // namespace sa
