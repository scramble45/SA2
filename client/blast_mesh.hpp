#pragma once
#include "sprite.hpp"
#include <map>

namespace sa {
struct BlastMesh {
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

    std::map<std::string, std::array<std::vector<Particle>, 8>> chips;

    static void readParticle(std::istream &in, Particle &p) {
        if (!(in >> p.life >> p.pos >> p.velocity >> p.acceleration >> p.turns) ||
            !(p.life > 0 && p.life < 2 && p.pos.len() < 100 && p.velocity.len() < 1200 &&
              p.acceleration.len() <= 1000 && p.turns.len() <= 360))
            throw std::runtime_error("Invalid blast mesh motion");
        for (auto &key : p.keys)
            if (!(in >> key.scale >> key.tint >> key.alpha) ||
                !(key.scale.len() < 100 && key.tint.len() < 100 && std::abs(key.alpha) < 10))
                throw std::runtime_error("Invalid blast mesh curve");
    }
    void readMesh(std::istream &in, int mesh, int count) {
        auto &points = meshes[mesh];
        points.resize(count);
        for (auto &v : points)
            if (!(in >> v.pos >> v.u >> v.v) ||
                !(v.pos.len() < 200 && v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1))
                throw std::runtime_error("Invalid blast mesh vertex");
    }
    BlastMesh() {
        std::ifstream debris("assets/weapon-fx/chips.txt");
        std::string tag;
        int count, id;
        if (debris) {
            if (!(debris >> tag >> id >> count) || tag != "CH01" || id != 8 || count != 102)
                throw std::runtime_error("Invalid chip table");
            readMesh(debris, 2762, count);
            sheets.try_emplace(2909, "weapon-fx/2909");
            for (std::string surface : {"Stone", "Metal", "Wood", "StagnantWater"}) {
                if (!(debris >> tag) || tag != surface)
                    throw std::runtime_error("Invalid chip surface");
                for (auto &batch : chips[surface]) {
                    if (!(debris >> count) || count < 1 || count > 6)
                        throw std::runtime_error("Invalid chip count");
                    batch.resize(count);
                    for (auto &p : batch)
                        readParticle(debris, p);
                }
            }
        }
        std::ifstream in("assets/weapon-fx/water-mesh.txt");
        if (!in)
            return;
        if (!(in >> tag >> count) || tag != "WM01" || count != 8)
            throw std::runtime_error("Invalid splash table");
        for (int mesh : {22398, 22399}) {
            if (!(in >> id >> count) || id != mesh || count != (mesh == 22398 ? 432 : 12))
                throw std::runtime_error("Invalid splash mesh");
            readMesh(in, mesh, count);
        }
        for (int sheet : {2918, 2919, 2922})
            sheets.try_emplace(sheet, "weapon-fx/" + std::to_string(sheet));
        for (std::string surface : {"Water", "StagnantWater"})
            for (auto &layer : systems[surface]) {
                if (!(in >> tag >> layer.mesh >> layer.delay) || tag != surface ||
                    !meshes.count(layer.mesh) || !(layer.delay >= 0 && layer.delay <= .11f))
                    throw std::runtime_error("Invalid splash layer");
                for (auto &p : layer.variants)
                    readParticle(in, p);
            }
    }
    void geometry(int mesh, Vec pos, Vec turns, Vec scale) const {
        glPushMatrix();
        glTranslatef(pos.x, pos.y, pos.z);
        glRotatef(360 * turns.z, 0, 0, 1);
        glRotatef(-360 * turns.y, 0, 1, 0);
        glRotatef(-360 * turns.x, 1, 0, 0);
        glScalef(scale.x, scale.y, scale.z);
        glBegin(GL_TRIANGLES);
        for (const auto &v : meshes.at(mesh)) {
            glTexCoord2f(v.u, v.v);
            glVertex3f(v.pos.x, v.pos.y, v.pos.z);
        }
        glEnd();
        glPopMatrix();
    }
    struct Detail {
        unsigned chips = 6, spray = 7;
        float ringLife = 0;
    };
    void draw(const std::string &surface, unsigned variant, float elapsed, Vec origin, Vec normal,
              Vec right, Vec up, Program &program, GLint kind, GLint tint, GLint alpha, Detail detail) const {
        if (elapsed < 0 || elapsed >= 2 || prefs.effect >= 2)
            return;
        auto batch = chips.find(surface);
        if (detail.chips && batch != chips.end()) {
            // World-space particles launch along local X. Gravity stays vertical.
            struct Item {
                const Particle *particle;
                Vec pos;
                float depth;
            };
            std::array<Item, 6> items;
            int n = 0;
            GLfloat m[16];
            glGetFloatv(GL_MODELVIEW_MATRIX, m);
            unsigned remaining = detail.chips;
            for (const auto &p : batch->second.at(variant)) {
                if (!remaining)
                    break;
                --remaining;
                if (elapsed >= p.life)
                    continue;
                Vec q = p.pos + p.velocity * elapsed;
                Vec pos = origin + normal * q.x + right * q.y + up * q.z +
                          p.acceleration * (.5f * elapsed * elapsed);
                float depth = m[2] * pos.x + m[6] * pos.y + m[10] * pos.z;
                // Insert in back-to-front order, preserving source order on ties.
                int j = n++;
                while (j > 0 && items[j - 1].depth > depth) {
                    items[j] = items[j - 1];
                    --j;
                }
                items[j] = {&p, pos, depth};
            }
            program.Uniform1i(kind, 9);
            glBindTexture(GL_TEXTURE_2D, sheets.at(2909).tex);
            for (int i = 0; i < n; ++i) {
                const auto &p = *items[i].particle;
                Key k = p.sample(elapsed);
                program.Uniform3f(tint, k.tint.x, k.tint.y, k.tint.z);
                program.Uniform1f(alpha, k.alpha);
                geometry(2762, items[i].pos, p.turns, k.scale);
            }
        }
        auto it = systems.find(surface);
        if (it == systems.end() || elapsed >= 1.3f)
            return;
        const GLfloat basis[] = {normal.x, normal.y, normal.z, 0, right.x,  right.y,  right.z,  0,
                                 up.x,     up.y,     up.z,     0, origin.x, origin.y, origin.z, 1};
        glPushMatrix();
        glMultMatrixf(basis);
        unsigned bit = 1;
        for (const auto &layer : it->second) {
            bool enabled = detail.spray & bit;
            bit <<= 1;
            if (!enabled)
                continue;
            float age = elapsed - layer.delay;
            const auto &p = layer.variants.at(variant);
            if (layer.mesh == 22398 && detail.ringLife > 0)
                age *= p.life / detail.ringLife;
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
            geometry(layer.mesh, pos, p.turns, k.scale);
        }
        glPopMatrix();
    }
};
} // namespace sa
