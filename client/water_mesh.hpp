#pragma once
#include "sprite.hpp"
#include <map>

namespace sa {
struct WaterMesh {
    struct Point {
        Vec pos;
        float u, v;
    };
    struct Key {
        Vec scale, tint;
        float alpha;
    };
    struct Particle {
        float life;
        Vec pos, velocity, acceleration, turns;
        std::array<Key, 13> keys;
        Key sample(float age) const {
            float t = age * 12 / life;
            int i = std::clamp(int(t), 0, 11);
            float k = std::clamp(t - i, 0.f, 1.f);
            const auto &a = keys[i], &b = keys[i + 1];
            return {a.scale * (1 - k) + b.scale * k, a.tint * (1 - k) + b.tint * k,
                    a.alpha * (1 - k) + b.alpha * k};
        }
    };
    struct Layer {
        int mesh;
        float delay;
        std::array<Particle, 8> variants;
    };
    std::map<int, std::vector<Point>> meshes;
    std::map<int, Sprite> sheets;
    std::map<std::string, std::array<Layer, 3>> systems;

    WaterMesh() {
        std::ifstream in("assets/weapon-fx/water-mesh.txt");
        if (!in)
            return;
        std::string tag;
        int count, id;
        if (!(in >> tag >> count) || tag != "WM01" || count != 8)
            throw std::runtime_error("Invalid splash table");
        for (int mesh : {22398, 22399}) {
            if (!(in >> id >> count) || id != mesh || count != (mesh == 22398 ? 432 : 12))
                throw std::runtime_error("Invalid splash mesh");
            auto &points = meshes[mesh];
            points.resize(count);
            for (auto &v : points)
                if (!(in >> v.pos >> v.u >> v.v) ||
                    !(v.pos.len() < 200 && v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1))
                    throw std::runtime_error("Invalid splash vertex");
        }
        for (int sheet : {2918, 2919, 2922})
            sheets.try_emplace(sheet, "weapon-fx/" + std::to_string(sheet));
        for (std::string surface : {"Water", "StagnantWater"})
            for (auto &layer : systems[surface]) {
                if (!(in >> tag >> layer.mesh >> layer.delay) || tag != surface ||
                    !meshes.count(layer.mesh) || !(layer.delay >= 0 && layer.delay <= .11f))
                    throw std::runtime_error("Invalid splash layer");
                for (auto &p : layer.variants) {
                    if (!(in >> p.life >> p.pos >> p.velocity >> p.acceleration >> p.turns) ||
                        !(p.life > 0 && p.life < 2 && p.pos.len() < 100 && p.velocity.len() < 500 &&
                          p.acceleration.len() < 1000 && p.turns.len() < 2))
                        throw std::runtime_error("Invalid splash motion");
                    for (auto &key : p.keys)
                        if (!(in >> key.scale >> key.tint >> key.alpha) ||
                            !(key.scale.len() < 100 && key.tint.len() < 100 &&
                              std::abs(key.alpha) < 10))
                            throw std::runtime_error("Invalid splash curve");
                }
            }
    }
    void draw(const std::string &surface, unsigned variant, float elapsed, Vec origin, Vec normal,
              Vec right, Vec up, Program &program, GLint kind, GLint tint, GLint alpha) const {
        auto it = systems.find(surface);
        if (it == systems.end() || elapsed >= 1.3f || prefs.effect >= 2)
            return;
        const GLfloat basis[] = {normal.x, normal.y, normal.z, 0, right.x,  right.y,  right.z,  0,
                                 up.x,     up.y,     up.z,     0, origin.x, origin.y, origin.z, 1};
        glPushMatrix();
        glMultMatrixf(basis);
        for (const auto &layer : it->second) {
            float age = elapsed - layer.delay;
            const auto &p = layer.variants.at(variant);
            if (age < 0 || age >= p.life)
                continue;
            Key k = p.sample(age);
            if (k.alpha <= 0)
                continue;
            bool ring = layer.mesh == 22398;
            program.Uniform1i(kind, ring ? 7 : 8);
            program.Uniform3f(tint, k.tint.x, k.tint.y, k.tint.z);
            program.Uniform1f(alpha, k.alpha);
            if (ring) {
                program.ActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, sheets.at(2919).tex);
                program.ActiveTexture(GL_TEXTURE0);
            }
            glBindTexture(GL_TEXTURE_2D, sheets.at(ring ? 2918 : 2922).tex);
            Vec pos = p.pos + p.velocity * age + p.acceleration * (.5f * age * age);
            glPushMatrix();
            glTranslatef(pos.x, pos.y, pos.z);
            glRotatef(360 * p.turns.z, 0, 0, 1);
            glRotatef(-360 * p.turns.y, 0, 1, 0);
            glRotatef(-360 * p.turns.x, 1, 0, 0);
            glScalef(k.scale.x, k.scale.y, k.scale.z);
            glBegin(GL_TRIANGLES);
            for (const auto &v : meshes.at(layer.mesh)) {
                glTexCoord2f(v.u, v.v);
                glVertex3f(v.pos.x, v.pos.y, v.pos.z);
            }
            glEnd();
            glPopMatrix();
        }
        glPopMatrix();
    }
};
} // namespace sa
