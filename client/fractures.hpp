#pragma once
#include "blood.hpp"

namespace sa {
// Cosmetic G400 fragments. Keep simulation independent of display refresh.
struct Fractures {
    struct Particle {
        float life = 0, time = 0;
        int hits = 0, ticks = 0;
        Vec pos, velocity, acceleration, spin, scale, damping, spinDamping, angle;
        std::array<Vec, 13> colors;
        static Vec product(Vec a, Vec b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
        Vec travel(float t) const { return velocity * t + acceleration * (.5f * t * t); }
        struct Segment {
            float end = 0;
            Vec point, normal;
            bool contact = false;
        } next;

        // Predict to a fixed tick boundary once, even when several render
        // frames fall within it. Only consume the segment at its actual end.
        void predict(float boundary, const Receiver *level) {
            float end = std::min(boundary, life);
            if (level && hits && acceleration.z < 0 && velocity.z > 0) {
                // A shard can cross a thin ceiling and return within a tick.
                float apex = time - velocity.z / acceleration.z;
                if (apex > time + .000001f && apex < end)
                    end = apex;
            }
            Vec step = travel(end - time);
            next = {end, pos + step, {}, false};
            if (!level || !hits)
                return;
            float length = step.len();
            Vec point, normal;
            if (length <= .000001f || !level->trace(pos, step * (1 / length), length + .00001f,
                                                     point, normal, nullptr, 0))
                return;
            // The swept chord gives the contacted plane. Solve the ballistic
            // time on that plane so gravity and spin change at impact.
            float lo = 0, hi = end - time;
            float gap = (pos - point).dot(normal);
            for (int i = 0; i < 18; ++i) {
                float t = .5f * (lo + hi);
                if (gap + travel(t).dot(normal) > 0)
                    lo = t;
                else
                    hi = t;
            }
            Vec impact = pos + travel(hi);
            next = {std::min(end, time + hi), impact - normal * (impact - point).dot(normal), normal, true};
        }
        template <class Callback>
        bool advance(float age, const Receiver *level, Callback emit) {
            if (age < time || time >= life)
                return false;
            while (time < age) {
                float boundary = (ticks + 1) / 60.f;
                if (next.end <= time)
                    predict(boundary, level);
                if (next.end > age)
                    break;
                emit(pos, next.point, time, next.end, next.contact);
                float elapsed = next.end - time;
                pos = next.point;
                angle = angle + spin * elapsed;
                velocity = velocity + acceleration * elapsed;
                time = next.end;
                if (time >= boundary)
                    ++ticks;
                if (time >= life)
                    return false;
                if (next.contact) {
                    if (--hits == 0) {
                        life = time;
                        return false;
                    }
                    Vec n = next.normal;
                    pos = pos + n * .001f;
                    velocity = product(velocity - n * (2 * velocity.dot(n)), damping);
                    spin = product(spin, spinDamping);
                }
            }
            return true;
        }
        bool advance(float age, const Receiver *level) {
            return age < life && advance(age, level, [](Vec, Vec, float, float, bool) {});
        }
    };
    struct Set {
        int mesh;
        std::array<std::vector<Particle>, 8> variants;
    };
    std::map<int, std::vector<Vertex>> geometry;
    std::map<int, Sprite> textures;
    std::map<std::string, Set> sets;

    Fractures() {
        std::ifstream in("assets/weapon-fx/fractures.txt");
        if (!in)
            return;
        std::string tag;
        int n, id;
        if (!(in >> tag >> n) || tag != "FR01" || n != 8)
            throw std::runtime_error("Invalid fracture table");
        for (int mesh : {22397, 22400}) {
            if (!(in >> id >> n) || id != mesh || n != (mesh == 22397 ? 114 : 72))
                throw std::runtime_error("Invalid fragment geometry");
            auto &vertices = geometry[mesh];
            vertices.resize(n);
            for (auto &v : vertices)
                if (!(in >> v.pos >> v.norm >> v.u >> v.v) || !(v.pos.len() < 100))
                    throw std::runtime_error("Invalid fragment vertex");
            textures.try_emplace(mesh, mesh == 22397 ? "weapon-fx/22508" : "weapon-fx/22509");
        }
        for (std::string surface : {"Stone", "Wood", "Clay", "StagnantWater"}) {
            auto &set = sets[surface];
            if (!(in >> tag >> set.mesh) || tag != surface || !geometry.count(set.mesh))
                throw std::runtime_error("Invalid fragment surface");
            for (auto &variant : set.variants) {
                if (!(in >> n) || n < 5 || n > 7)
                    throw std::runtime_error("Invalid fracture count");
                variant.resize(n);
                for (auto &p : variant) {
                    if (!(in >> p.life >> p.hits >> p.pos >> p.velocity >> p.acceleration >> p.spin >>
                          p.scale >> p.damping >> p.spinDamping) ||
                        !(p.life > 0 && p.life < 8) || p.hits < 0 || p.hits > 2)
                        throw std::runtime_error("Invalid fracture dynamics");
                    for (auto &c : p.colors)
                        if (!(in >> c) || !(c.len() < 100))
                            throw std::runtime_error("Invalid fracture color");
                }
            }
        }
    }

    std::vector<Particle> spawn(const std::string &surface, unsigned variant, Vec origin, Vec normal,
                                Vec right, Vec up) const {
        auto it = sets.find(surface);
        if (it == sets.end() || prefs.effect >= 2)
            return {};
        auto particles = it->second.variants.at(variant);
        auto rotate = [&](Vec v) { return normal * v.x + right * v.y + up * v.z; };
        for (auto &p : particles) {
            p.pos = origin + rotate(p.pos);
            p.velocity = rotate(p.velocity);
            // Acceleration is in world space even on vertical receivers.
        }
        return particles;
    }

    void draw(std::vector<Particle> &particles, const std::string &surface, float age,
              const Receiver *level, Program &program, GLint kind, GLint tint) const {
        if (particles.empty())
            return;
        int mesh = sets.at(surface).mesh;
        glBindTexture(GL_TEXTURE_2D, textures.at(mesh).tex);
        program.Uniform1i(kind, mesh == 22397 ? 5 : 6);
        for (auto &p : particles) {
            if (!p.advance(age, level))
                continue;
            float t = age - p.time, key = age / p.life * 12;
            int i = std::min(11, int(key));
            Vec c = p.colors[i] * (1 - (key - i)) + p.colors[i + 1] * (key - i);
            program.Uniform3f(tint, c.x, c.y, c.z);
            Vec pos = p.pos + p.travel(t), a = (p.angle + p.spin * t) * 360;
            glPushMatrix();
            glTranslatef(pos.x, pos.y, pos.z);
            glRotatef(a.z, 0, 0, 1);
            glRotatef(a.y, 0, 1, 0);
            glRotatef(a.x, 1, 0, 0);
            glScalef(p.scale.x, p.scale.y, p.scale.z);
            glBegin(GL_TRIANGLES);
            for (const auto &v : geometry.at(mesh)) {
                glNormal3f(v.norm.x, v.norm.y, v.norm.z);
                glTexCoord2f(v.u, v.v);
                glVertex3f(v.pos.x, v.pos.y, v.pos.z);
            }
            glEnd();
            glPopMatrix();
        }
    }
};
} // namespace sa
