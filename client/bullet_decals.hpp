#pragma once
#include "impact.hpp"

namespace sa {
struct BulletDecals {
    struct Set {
        int first = 0, count = 0;
        float width = 0;
    };
    struct Stamp {
        const Receiver *receiver;
        Blood::Mark mark;
        bool modulate;
    };
    std::map<std::string, Set> sets;
    std::map<std::string, Set> knifeSets;
    std::deque<Sprite> textures;
    std::deque<Stamp> stamps;
    std::mt19937 random{870};
    static constexpr float life = 30;

    BulletDecals() {
        std::ifstream table("assets/weapon-fx/bullets.txt");
        if (!table)
            return;
        std::string kind;
        float width;
        while (table >> kind >> width) {
            int index = int(textures.size());
            auto &set = sets[kind];
            if (!set.count)
                set = {index, 0, width};
            if (index >= 29 || !(width > 0 && width <= 30) || set.width != width ||
                index != set.first + set.count)
                throw std::runtime_error("Invalid bullet decal table");
            ++set.count;
            textures.emplace_back("weapon-fx/bullet-" + std::to_string(index));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        }
        if (textures.size() != 29)
            throw std::runtime_error("Incomplete bullet decal table");
        std::ifstream knife("assets/weapon-fx/knife.txt");
        if (!knife)
            return;
        int index;
        while (knife >> kind >> index) {
            auto &set = knifeSets[kind];
            if (!set.count)
                set = {29 + index, 0, 24};
            if (index < 0 || index >= 7 || set.first + set.count != 29 + index)
                throw std::runtime_error("Invalid knife decal table");
            ++set.count;
        }
        for (int i = 0; i < 7; ++i) {
            textures.emplace_back("weapon-fx/knife-" + std::to_string(i));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        }
    }

    void place(const ImpactSurfaces::Face &face, Vec direction, float distance, float now,
               int swing = -1, bool left = false) {
        if (!face.receiver || !face.material || distance >= 4000)
            return;
        auto &table = swing < 0 ? sets : knifeSets;
        auto it = table.find(face.material);
        if (it == table.end())
            return;
        const auto &set = it->second;
        Vec normal = face.normal;
        Vec axis = direction * -1;
        float cosine = axis.dot(normal);
        if (cosine < .7f)
            axis = (normal + (axis - normal * cosine).unit()).unit();
        float degrees = swing == 0 ? 175 : swing == 1 ? 45 : swing == 2 ? -45 : 0;
        Blood::Projection map(face.point, axis, set.width, (left ? 180 - degrees : degrees) * pi / 180);
        if (swing >= 0)
            map.v = map.v * (set.width / 5);
        // Project along the incoming ray onto the receiver plane. Limit
        // shallow angles as in SA2WeaponAttachment.PlayImpactEffects.
        float extent = set.width * 1.1f;
        Blood::Mark mark{set.first + int(random() % set.count), now, {}};
        const auto &v = face.receiver->positions;
        for (auto &group : face.receiver->groups) {
            auto a = group.box.lo - face.point, b = group.box.hi - face.point;
            if (std::max({a.x,a.y,a.z,-b.x,-b.y,-b.z}) > extent)
                continue;
            for (size_t i = group.start; i < group.end; i += 3) {
                if (!map.covers(v[i], v[i+1], v[i+2], 15 + extent))
                    continue;
                Vec n = cross(v[i+1] - v[i], v[i+2] - v[i]).unit();
                if (std::abs(n.dot(normal)) < .95f || std::abs(n.dot(v[i] - face.point)) > 1)
                    continue;
                for (size_t j = i; j < i+3; ++j)
                    mark.add(v[j], j, map);
            }
        }
        if (!mark.points.empty())
            stamps.push_back({face.receiver, std::move(mark), swing < 0 && it->first == "Rubber"});
        while (stamps.size() > 256)
            stamps.pop_front();
    }

    void draw(float now) {
        while (!stamps.empty() && (now < stamps.front().mark.born || now - stamps.front().mark.born >= life))
            stamps.pop_front();
        if (stamps.empty())
            return;
        Blood::begin();
        glColor4f(1, 1, 1, 1);
        for (const auto &stamp : stamps) {
            if (stamp.modulate)
                glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
            else
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glBindTexture(GL_TEXTURE_2D, textures[stamp.mark.art].tex);
            glBegin(GL_TRIANGLES);
            for (auto &ink : stamp.mark.points) {
                Vec p = stamp.receiver->positions[ink.index];
                glTexCoord2f(.5f + ink.u, .5f + ink.v);
                glVertex3f(p.x, p.y, p.z);
            }
            glEnd();
        }
        glPopAttrib();
    }
};
} // namespace sa
