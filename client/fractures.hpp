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
        bool stepOnce(const Receiver *level) {
            if ((ticks + 1) / 60.f >= life)
                return false;
            Vec step = travel(dt), point, normal;
            angle = angle + spin * dt;
            velocity = velocity + acceleration * dt;
            time = ++ticks / 60.f;
            if (level && hits && level->trace(pos, step.unit(), step.len() + .051f, point, normal)) {
                if (--hits == 0) {
                    life = 0;
                    return false;
                }
                pos = point + normal * .1f;
                velocity = product(velocity - normal * (2 * velocity.dot(normal)), damping);
                spin = product(spin, spinDamping);
            } else
                pos = pos + step;
            return true;
        }
        bool advance(float age, const Receiver *level) {
            if (age < time || age >= life)
                return false;
            while (ticks < int(age * 60))
                if (!stepOnce(level))
                    return false;
            return true;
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
