#pragma once
#include "dynamics.hpp"
#include "pose.hpp"
#include "view.hpp"
namespace sa {
struct Preview : PoseBank {
    Dynamics dynamics;
    Model body;
    static constexpr int newRifles = 13, newBlades = newRifles + std::size(primaries);
    std::array<Model, newBlades + std::size(blades) - 1> props;
    std::unique_ptr<RifleSight> reflex;
    std::unique_ptr<Optics> optics;
    std::vector<Matrix> current;
    std::vector<Vertex> output;
    int family = -1, weapon = -2;
    float began = 0;
    ~Preview() {
        freeModel(body);
        for (auto &item : props)
            freeModel(item);
    }
    void read(int id) {
        auto prefix = families.at(id).prefix();
        freeModel(body);
        body = load(prefix + "soldier");
        dynamics.load(prefix);
        std::ifstream file("assets/preview/" + prefix + "soldier.pose", std::ios::binary);
        size_t count = 0;
        for (size_t i = 0; i + 4 < body.size(); i++)
            count += body[i].vertices.size();
        readPoses(file, count, 9);
        family = id;
        weapon = -2;
    }
    void draw(int id, int slot, float seconds, float yaw) {
        if (family != id)
            read(id);
        if (weapon != slot) {
            began = seconds;
            weapon = slot;
        }
        const char *actions[] = {"idle", "rifle", "pistol", "knife", "kneel"};
        std::string name = actions[slot >= newBlades ? 3 : slot >= newRifles ? 1 : slot == 7 || slot >= 10 ? 2 : slot >= 4 ? 1 : slot + 1];
        float t = seconds - began;
        if (slot >= 0 && slot != 3) {
            auto select = name + "Select";
            float duration = clips.at(select).seconds;
            if (t < duration)
                name = select;
            else
                t -= duration;
        }
        auto &clip = clips.at(name);
        if (slot == 3) {
            float cycle = std::fmod(t, 9.f);
            t = cycle < .7f ? cycle : .7f + (cycle - .7f) * .022f;
        }
        sample(clip, std::fmod(t, clip.seconds) / clip.seconds, current);
        dynamics.update(current, seconds, yaw * pi / 180);
        CharacterDraw character;
        size_t index = 0;
        for (size_t i = 0; i + 4 < body.size(); i++) {
            auto &batch = body[i];
            output = batch.vertices;
            for (auto &v : output)
                v.pos = skin(current, index++);
            batch.smooth.apply(output);
            character.draw(batch, output);
        }
        character.finish();
        if (slot < 0)
            return;
        static const char *models[] = {"rifle", "USP45/weapon", "Gurkha/weapon", "preview/ak47",
                                       "AK47/weapon", "M16/weapon", "TRG21/weapon", "Magnum/weapon", "MP5/held", "CM901/weapon",
                                       "pistols/DesertEagle/held", "pistols/Anaconda/held", "pistols/B93R/held"};
        if (props[slot].empty())
            props[slot] = load(slot >= newBlades
                ? std::string("melee/") + blades[slot - newBlades + 1].item.name + "/weapon"
                : slot >= newRifles ? std::string("primaries/") + primaries[slot - newRifles].item.name + "/held"
                                     : models[slot]);
        if (!optics)
            optics = std::make_unique<Optics>("assets/maps/Lobby/");
        Optics::Binding binding(*optics, {});
        auto &m = current.back();
        float pose[] = {m[0], m[4], m[8],  0, m[1], m[5], m[9],  0,
                        m[2], m[6], m[10], 0, m[3], m[7], m[11], 1};
        glPushMatrix();
        glMultMatrixf(pose);
        for (auto &batch : props[slot])
            drawBatch(batch);
        if (slot == 9) {
            if (!reflex)
                reflex = std::make_unique<RifleSight>(true);
            reflex->draw(0);
        }
        if (slot == 3 && prefs.flash) {
            float burst = family >= 6 ? .270f : .198f, single = family >= 6 ? .857f : .784f;
            if ((t >= burst && t < burst + .35f && std::fmod(t - burst, .1f) < .052f) ||
                (t >= single && t < single + .004f)) {
                glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT |
                             GL_DEPTH_BUFFER_BIT);
                glDisable(GL_LIGHTING);
                glDisable(GL_TEXTURE_2D);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                glTranslatef(51.602436f, 0, 3.495456f);
                glBegin(GL_TRIANGLE_FAN);
                glColor4f(1, .98f, .85f, 1);
                glVertex3f(4, 0, 0);
                for (int j = 0; j <= 16; j++) {
                    float r = j % 2 ? 6 : 10;
                    glColor4f(1, .55f, .1f, 0);
                    glVertex3f(11, r * std::cos(j * pi / 8), r * std::sin(j * pi / 8));
                }
                glEnd();
                glPopAttrib();
            }
        }
        glPopMatrix();
    }
};
} // namespace sa
