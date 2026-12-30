#pragma once
#include "dynamics.hpp"
#include "view.hpp"
namespace sa {
struct Preview {
    using Matrix = std::array<float, 12>;
    struct Clip {
        int count;
        float seconds;
        std::vector<Matrix> rows;
    };
    Dynamics dynamics;
    std::map<std::string, Clip> clips;
    Model body;
    std::array<Model, 4> props;
    std::vector<Rig::Skin> vertices;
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
        uint32_t h[4];
        readBytes(file, h, sizeof h);
        size_t count = 0;
        for (size_t i = 0; i + 4 < body.size(); i++)
            count += body[i].vertices.size();
        if (h[0] != 0x31455350 || h[1] != count || h[2] < 2 || h[2] > 257 || h[3] != 9)
            throw std::runtime_error("Invalid preview pose " + prefix);
        vertices.resize(count);
        current.resize(h[2]);
        readBytes(file, vertices.data(), count * sizeof(Rig::Skin));
        for (auto &v : vertices)
            for (auto j : v.joint)
                if (j >= h[2] - 1)
                    throw std::runtime_error("Invalid preview bone");
        clips.clear();
        for (unsigned i = 0; i < h[3]; i++) {
            char name[17] = {};
            readBytes(file, name, 16);
            auto &clip = clips[name];
            readBytes(file, &clip.count, 4);
            readBytes(file, &clip.seconds, 4);
            if (clip.count < 2 || clip.count > 1600 || !(clip.seconds > 0 && clip.seconds < 90))
                throw std::runtime_error("Invalid preview clip");
            clip.rows.resize(size_t(clip.count) * h[2]);
            readBytes(file, clip.rows.data(), clip.rows.size() * sizeof(Matrix));
        }
        family = id;
        weapon = -2;
    }
    static Vec transform(const Matrix &m, Vec p) {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3],
                m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
                m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
    }
    void draw(int id, int slot, float seconds, float yaw) {
        if (family != id)
            read(id);
        if (weapon != slot) {
            began = seconds;
            weapon = slot;
        }
        const char *actions[] = {"idle", "rifle", "pistol", "knife", "kneel"};
        std::string name = actions[slot + 1];
        float t = seconds - began;
        if (slot >= 0 && slot < 3) {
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
        float frame = std::fmod(t, clip.seconds) / clip.seconds * (clip.count - 1);
        int a = std::min(clip.count - 2, int(frame));
        float k = frame - a;
        size_t n = current.size();
        for (size_t i = 0; i < n; i++) {
            auto &first = clip.rows[a * n + i], &last = clip.rows[(a + 1) * n + i];
            for (int j = 0; j < 12; j++)
                current[i][j] = first[j] * (1 - k) + last[j] * k;
        }
        dynamics.update(current, seconds, yaw * pi / 180);
        size_t index = 0;
        for (size_t i = 0; i + 4 < body.size(); i++) {
            auto &batch = body[i];
            output = batch.vertices;
            for (auto &v : output) {
                auto &binding = vertices[index++];
                v.pos = {};
                for (int j = 0; j < 4 && binding.weight[j] > 0; j++)
                    v.pos =
                        v.pos + transform(current[binding.joint[j]], binding.rest) * binding.weight[j];
            }
            for (size_t j = 0; j < output.size(); j += 3) {
                Vec normal =
                    cross(output[j + 1].pos - output[j].pos, output[j + 2].pos - output[j].pos).unit();
                output[j].norm = output[j + 1].norm = output[j + 2].norm = normal;
            }
            drawBatch(batch, output.data());
        }
        if (slot < 0)
            return;
        static const char *models[] = {"rifle", "USP45/weapon", "Gurkha/weapon", "preview/ak47"};
        if (props[slot].empty())
            props[slot] = load(models[slot]);
        auto &m = current.back();
        float pose[] = {m[0], m[4], m[8],  0, m[1], m[5], m[9],  0,
                        m[2], m[6], m[10], 0, m[3], m[7], m[11], 1};
        glPushMatrix();
        glMultMatrixf(pose);
        for (auto &batch : props[slot])
            drawBatch(batch);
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
