#pragma once
#include "actor_lights.hpp"
#include "articulation.hpp"
#include "blast_decals.hpp"
#include "blood.hpp"
#include "bullet_decals.hpp"
#include "light_volume.hpp"
#include "hit_nodes.hpp"
#include "laser.hpp"
#include "locomotion.hpp"
#include "materials.hpp"
#include "particles.hpp"
#include "optics.hpp"
#include "ragdoll.hpp"
#include "render.hpp"
#include "shared.hpp"
#include "water.hpp"
#include "weapon_fx.hpp"
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdint>
#include <map>
#include <memory>
namespace sa {
struct Batch {
    GLuint tex = 0, detail = 0, reflection = 0;
    Optics::Lens lens = Optics::None;
    bool masked = false, eye = false, metal = false, hair = false;
    std::shared_ptr<FaceProgram> shader;
    std::vector<Vertex> vertices;
    SmoothNormals smooth;
};
using Model = std::vector<Batch>;
inline Model load(const std::string &name) {
    std::ifstream in("assets/" + name + ".bin", std::ios::binary);
    Model model;
    std::ifstream materials;
    std::shared_ptr<FaceProgram> shader;
    uint32_t materialCount = 0;
    const bool character = name.size() >= 7 && name.compare(name.size() - 7, 7, "soldier") == 0;
    if (character) {
        materials.open("assets/" + name + "-materials.bin", std::ios::binary);
        if (materials) {
            uint32_t magic;
            readBytes(materials, &magic, 4);
            readBytes(materials, &materialCount, 4);
            if (magic != 0x3154414d || materialCount > 32 || !materialCount)
                throw std::runtime_error("Invalid character material file");
        }
    }
    uint32_t head[3];
    while (in.peek() != EOF) {
        readBytes(in, head, 12);
        auto [n, w, h] = head;
        if (n > 3000000 || n % 3 || !w || !h || w > 4096 || h > 4096)
            throw std::runtime_error("Invalid model " + name);
        Batch b;
        b.lens = Optics::identify(name, model.size(), n);
        std::vector<unsigned char> pixel(w * h * 3);
        readBytes(in, pixel.data(), pixel.size());
        if (model.size() < materialCount) {
            uint32_t metadata[4];
            readBytes(materials, metadata, sizeof metadata);
            auto [count, width, height, kind] = metadata;
            if (count != n || width != w || height != h || kind > 3)
                throw std::runtime_error("Character materials do not match " + name);
            if (kind == 1) {
                b.masked = true;
                std::vector<unsigned char> alpha(w * h), rgba(4 * w * h);
                readBytes(materials, alpha.data(), alpha.size());
                for (size_t i = 0; i < alpha.size(); i++) {
                    std::copy_n(pixel.data() + 3 * i, 3, rgba.data() + 4 * i);
                    rgba[4 * i + 3] = alpha[i];
                }
                pixel.swap(rgba);
            } else if (kind >= 2) {
                uint32_t size[2];
                readBytes(materials, size, sizeof size);
                if (!size[0] || !size[1] || size[0] > 4096 || size[1] > 4096)
                    throw std::runtime_error("Invalid character detail size");
                std::vector<unsigned char> data(4 * size[0] * size[1]);
                readBytes(materials, data.data(), data.size());
                b.detail = texture(size[0], size[1], GL_RGBA, data.data());
                b.eye = kind == 2;
                if (!shader)
                    shader = std::make_shared<FaceProgram>();
                b.shader = shader;
            }
        }
        b.tex = texture(w, h, b.masked ? GL_RGBA : GL_RGB, pixel.data());
        b.vertices.resize(n);
        readBytes(in, b.vertices.data(), n * 32);
        if (character)
            b.smooth.prepare(b.vertices);
        model.emplace_back(std::move(b));
    }
    if (materialCount && (model.size() != materialCount + 4 || materials.peek() != EOF))
        throw std::runtime_error("Invalid character material count");
    if (model.empty())
        throw std::runtime_error("Missing model " + name);
    if (materialCount) {
        for (const auto &family : families) {
            if (name != family.prefix() + "soldier")
                continue;
            std::ifstream hair("assets/hair/" + family.key + ".bin", std::ios::binary);
            if (!hair)
                break; // Older packs retain their diffuse cutouts.
            uint32_t header[2];
            readBytes(hair, header, sizeof header);
            if (header[0] != 0x31305248 || header[1] > materialCount)
                throw std::runtime_error("Invalid hair materials for " + name);
            for (uint32_t i = 0; i < header[1]; ++i) {
                uint32_t info[3];
                readBytes(hair, info, sizeof info);
                auto [slot, w, h] = info;
                if (slot >= materialCount || !model[slot].masked || model[slot].hair ||
                    !w || !h || w > 2048 || h > 2048)
                    throw std::runtime_error("Mismatched hair material for " + name);
                auto &batch = model[slot];
                std::vector<unsigned char> data(4 * w * h);
                readBytes(hair, data.data(), data.size());
                batch.detail = texture(w, h, GL_RGBA, data.data());
                batch.hair = true;
                batch.shader = shader;
            }
            break;
        }
    }
    return model;
}
inline void drawBatch(const Batch &b, const Vertex *v = nullptr) {
    if (!v)
        v = b.vertices.data();
    if (b.lens != Optics::None && Optics::active) {
        Optics::active->draw(b.lens, v, b.vertices.size());
        return;
    }
    glBindTexture(GL_TEXTURE_2D, b.tex);
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &v->pos);
    glNormalPointer(GL_FLOAT, sizeof(Vertex), &v->norm);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &v->u);
    auto *shader = FaceProgram::environment ? FaceProgram::environment : b.shader.get();
    if (shader)
        shader->begin(b.detail, b.eye, b.metal, b.hair, b.reflection);
    if (b.masked) {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
        // Draw solid coverage first. Edge pixels blend without preventing
        // later strands or props from drawing through their transparent area.
        constexpr float solid = .98f;
        glAlphaFunc(GL_GEQUAL, solid);
        glDrawArrays(GL_TRIANGLES, 0, b.vertices.size());

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LESS);
        glAlphaFunc(GL_LESS, solid);
        glDrawArrays(GL_TRIANGLES, 0, b.vertices.size());
        glPopAttrib();
    } else {
        glDrawArrays(GL_TRIANGLES, 0, b.vertices.size());
    }
    if (shader)
        shader->UseProgram(0);
}
// The model streams put loose Hair01 cards before their Hair00 backing.
// Preserve the skinning order but draw the fringe last, so the scalp cannot
// overwrite partially transparent strands that did not write depth.
struct CharacterDraw {
    const Batch *fringe = nullptr;
    std::vector<Vertex> strands;
    void draw(const Batch &batch, const std::vector<Vertex> &vertices) {
        if (batch.hair && !fringe) {
            fringe = &batch;
            if (&vertices != &batch.vertices)
                strands = vertices;
        } else
            drawBatch(batch, vertices.data());
    }
    void finish() {
        if (fringe)
            drawBatch(*fringe, strands.empty() ? nullptr : strands.data());
    }
};
struct Transform {
    Vec pos, angles;
    void apply() const {
        glTranslatef(pos.x, pos.y, pos.z);
        glRotatef(angles.y, 0, 0, 1);
        glRotatef(-angles.x, 0, 1, 0);
        glRotatef(angles.z, 1, 0, 0);
    }
};
struct Track {
    std::vector<Transform> samples;
    std::map<std::string, std::vector<int>> clips;
    explicit Track(std::string file, size_t rows = 506) {
        std::ifstream in("assets/" + file + ".txt");
        std::string name;
        float t;
        Transform tr;
        while (in >> name >> t >> tr.pos >> tr.angles) {
            clips[name].push_back(int(samples.size()));
            samples.push_back(tr);
        }
        if (samples.size() != rows)
            throw std::runtime_error("Missing or invalid " + file + " animation");
    }
    Transform at(int a, int b, float k) const {
        auto lerp = [k](float u, float v) { return u + std::remainder(v - u, 360.f) * k; };
        Vec x = samples[a].angles, y = samples[b].angles;
        return {samples[a].pos * (1 - k) + samples[b].pos * k,
                {lerp(x.x, y.x), lerp(x.y, y.y), lerp(x.z, y.z)}};
    }
};
// Matinee tracks are relative to the airframe's initial transform. The exported
// geometry is already in world space, including each child rotor's initial yaw.
struct Flight {
    struct Key {
        float time;
        Vec pos, angles, leave, spin, arrive, turn;
    };
    struct Rotor {
        Vec center, axis;
        float rate;
    };
    Vec pivot;
    float yaw = 0;
    Rotor rotors[2];
    std::vector<Key> keys;
    void read(std::string path) {
        std::ifstream file(path + "flight.txt");
        if (!file)
            return;
        file >> pivot >> yaw;
        for (auto &r : rotors)
            file >> r.center >> r.axis >> r.rate;
        Key k;
        while (file >> k.time >> k.pos >> k.angles >> k.leave >> k.spin >> k.arrive >> k.turn) {
            if (!keys.empty() && keys.back().time >= k.time)
                throw std::runtime_error("Invalid flight keys");
            keys.push_back(k);
        }
        if (keys.size() < 2 || keys.front().time != 0)
            throw std::runtime_error("Incomplete flight path");
    }
    Transform at(float time) const {
        time = std::fmod(std::max(time, 0.f), keys.back().time);
        auto next = std::upper_bound(keys.begin(), keys.end(), time,
                                     [](float t, const Key &k) { return t < k.time; });
        const Key &a = *std::prev(next), &b = *next;
        float dt = b.time - a.time, t = (time - a.time) / dt, u = 1 - t;
        auto curve = [&](Vec x, Vec out, Vec y, Vec in) {
            return x * (u * u * (1 + 2 * t)) + out * (dt * u * u * t) + y * (t * t * (1 + 2 * u)) -
                   in * (dt * u * t * t);
        };
        return {curve(a.pos, a.leave, b.pos, b.arrive), curve(a.angles, a.spin, b.angles, b.turn)};
    }
    void draw(GLuint base, float time) const {
        if (keys.empty())
            return;
        auto f = at(time);
        glPushMatrix();
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_LIGHTING_BIT);
        glTranslatef(pivot.x, pivot.y, pivot.z);
        glRotatef(yaw, 0, 0, 1);
        glTranslatef(f.pos.x, f.pos.y, f.pos.z);
        glRotatef(f.angles.z, 0, 0, 1);
        glRotatef(-f.angles.y, 0, 1, 0);
        glRotatef(-f.angles.x, 1, 0, 0);
        glRotatef(-yaw, 0, 0, 1);
        glTranslatef(-pivot.x, -pivot.y, -pivot.z);
        glEnable(GL_LIGHTING);
        GLfloat ambient[] = {.58f, .62f, .69f, 1}, diffuse[] = {.65f, .63f, .59f, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
        glCallList(base);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (int i = 0; i < 2; i++) {
            const auto &r = rotors[i];
            glPushMatrix();
            glTranslatef(r.center.x, r.center.y, r.center.z);
            glRotatef(std::fmod(time * r.rate, 360.f), r.axis.x, r.axis.y, r.axis.z);
            glTranslatef(-r.center.x, -r.center.y, -r.center.z);
            glCallList(base + 1 + i);
            glPopMatrix();
        }
        glPopAttrib();
        glPopMatrix();
    }
};
struct LevelView {
    BakedLight baked;
    Water water;
    Flight flight;
    Particles particles;
    LightVolume volume;
    ActorLights actorLights;
    Optics optics;
    using Select = void(APIENTRY *)(GLenum);
    Select active = (Select)SDL_GL_GetProcAddress("glActiveTexture");
    Select client = (Select)SDL_GL_GetProcAddress("glClientActiveTexture");
    Receiver receiver;
    ImpactSurfaces surfaces;
    GLuint layers = 0, atlas = 0;
    int lastMip = -1, lastLight = -1;
    std::vector<GLuint> textures;
    ~LevelView() {
        glDeleteLists(layers, parts.size());
        glDeleteTextures(1, &atlas);
        glDeleteTextures(textures.size(), textures.data());
    }
    explicit LevelView(std::string path) : volume(path), actorLights(path), optics(path) {
        if (!active || !client)
            throw std::runtime_error("OpenGL multitexture is required");
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        std::vector<unsigned char> pixels(4096 * 4096 * 3);
        std::ifstream lighting(path + "light.rgb", std::ios::binary);
        readBytes(lighting, pixels.data(), pixels.size());
        atlas = texture(4096, 4096, GL_RGB, pixels.data());
        std::ifstream in(path + "warehouse.bin", std::ios::binary);
        char magic[4];
        readBytes(in, magic, 4);
        if (std::string(magic, 4) != "WH02")
            throw std::runtime_error("Rebuild Warehouse map");
        surfaces.load(path, in);
        flight.read(path);
        water.load(path);
        particles.load(path);
        layers = glGenLists(parts.size());
        int layer = -1;
        while (in.peek() != EOF) {
            uint32_t header[4];
            readBytes(in, header, sizeof header);
            auto [pass, n, w, h] = header;
            if (pass >= parts.size() || (pass >= 4 && flight.keys.empty()) || n > 12000000 || !w ||
                !h || w > 4096 || h > 4096)
                throw std::runtime_error("Invalid Warehouse batch");
            // Texture creation must happen outside display list recording.
            pixels.resize(size_t(w) * h * 4);
            readBytes(in, pixels.data(), pixels.size());
            GLuint id = texture(w, h, GL_RGBA, pixels.data());
            std::vector<float> v(size_t(n) * 10);
            unsigned offset = unsigned(in.tellg());
            readBytes(in, v.data(), v.size() * 4);
            if (pass == 1 && n % 3 == 0)
                receiver.add(v, offset);
            if (pass == 2) {
                // Include cutout walkways, excluding decorative foliage.
                for (auto it = surfaces.sections.lower_bound(offset);
                     it != surfaces.sections.end() && it->first < offset + n * 40; ++it) {
                    auto first = (it->first - offset) / 4;
                    auto last = first + it->second.count * 10;
                    if (last > v.size())
                        throw std::runtime_error("Invalid structural section");
                    surfaces.structural.add({v.begin() + first, v.begin() + last}, it->first);
                }
            }
            textures.push_back(id);
            if (pass == 1 || pass == 3)
                water.capture(offset, v);
            if (!v.empty())
                parts[pass].push_back({id, std::move(v)});
        }
        for (auto &batches : parts) {
            layer++;
            client(GL_TEXTURE1);
            if (layer == 1 || layer == 2)
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            else
                glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            client(GL_TEXTURE0);
            glNewList(layers + layer, GL_COMPILE);
            for (auto &batch : batches) {
                float *v = batch.v.data();
                glBindTexture(GL_TEXTURE_2D, batch.id);
                glVertexPointer(3, GL_FLOAT, 40, v);
                glNormalPointer(GL_FLOAT, 40, v + 3);
                glTexCoordPointer(2, GL_FLOAT, 40, v + 6);
                if (layer == 1 || layer == 2) {
                    client(GL_TEXTURE1);
                    glTexCoordPointer(2, GL_FLOAT, 40, v + 8);
                    client(GL_TEXTURE0);
                }
                glDrawArrays(GL_TRIANGLES, 0, batch.v.size() / 10);
            }
            glEndList();
            batches.clear();
        }
    }
    struct Part {
        GLuint id;
        std::vector<float> v;
    };
    std::array<std::vector<Part>, 7> parts;
    void draw(const Environment &env, float height, float time = 0, float clock = 0) {
        if (lastMip != prefs.texture) {
            for (auto tex : textures)
                mip(tex, prefs.texture);
            lastMip = prefs.texture;
        }
        if (lastLight != prefs.lighting) {
            mip(atlas, prefs.lighting);
            lastLight = prefs.lighting;
        }
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glColor4f(1, 1, 1, 1);
        glDepthMask(GL_FALSE);
        glCallList(layers);
        glDepthMask(GL_TRUE);
        env.atmosphere(height);
        active(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, atlas);
        active(GL_TEXTURE0);
        baked.begin(clock);
        glCallList(layers + 1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, .45f);
        // Limit distant alpha-tested details independently of structural geometry.
        if (prefs.level > 0) {
            GLdouble plane[] = {0, 0, 1, prefs.level == 1 ? 14500. : prefs.level == 2 ? 8200. : 4700.};
            glPushMatrix();
            glLoadIdentity();
            glClipPlane(GL_CLIP_PLANE0, plane);
            glPopMatrix();
            glEnable(GL_CLIP_PLANE0);
        }
        glCallList(layers + 2);
        baked.UseProgram(0);
        glDisable(GL_CLIP_PLANE0);
        glDisable(GL_ALPHA_TEST);
        active(GL_TEXTURE1);
        glDisable(GL_TEXTURE_2D);
        active(GL_TEXTURE0);
        flight.draw(layers + 4, time);
        water.draw(atlas, env.sun, time);
        particles.draw(time);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glColor4f(.70f, .80f, 1, .045f * (1 - .27f * prefs.effect));
        glDepthMask(GL_FALSE);
        if (prefs.effect < 3)
            glCallList(layers + 3);
        glDepthMask(GL_TRUE);
        glColor4f(1, 1, 1, 1);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
    }
};
inline void freeModel(Model &m) {
    for (auto &b : m) {
        glDeleteTextures(1, &b.tex);
        glDeleteTextures(1, &b.detail);
        if (b.reflection)
            glDeleteTextures(1, &b.reflection);
    }
}
inline void frames(std::vector<Vec> &out, const std::string &clip, size_t total) {
    std::ifstream in("assets/" + clip + ".frames", std::ios::binary);
    out.resize(total);
    readBytes(in, out.data(), total * sizeof(Vec));
    if (in.peek() != EOF)
        throw std::runtime_error("Mismatched animation " + clip);
}
inline void modelDetail(const Model &model, int &applied) {
    if (applied == prefs.character)
        return;
    for (auto &batch : model) {
        mip(batch.tex, prefs.character);
        if (batch.detail)
            mip(batch.detail, prefs.character);
        if (batch.reflection)
            mip(batch.reflection, prefs.character);
    }
    applied = prefs.character;
}
// Signed 1/64-unit offsets, in soldier triangle order. Apply on top of either
// the stationary or moving lower body without resetting its walk cycle.
struct FirePose {
    struct Delta {
        int16_t x, y, z;
        Vec value() const { return Vec{float(x), float(y), float(z)} * (1.f / 64); }
    };
    bool checked = false;
    std::vector<Delta> data;
    std::vector<PoseBank::Matrix> sockets;
    bool hasSocket = false;
    PoseBank::Matrix motion{};

    size_t a = 0, b = 0;
    float mix = 0, weight = 0;
    void sample(const Pawn &p, float age, size_t stride, const std::string &base) {
        weight = 0;
        int keys = p.weapon == M4A1 ? 5 : 11;
        float t = age * 30;
        if (!p.hp || p.draw > 0 || t < 0 || t >= keys)
            return;
        if (!checked) {
            std::ifstream in("assets/firing/" + std::string(p.weapon == USP45 ? (p.magnum ? "Magnum" : "USP45") : "M4A1") + "/" + base +
                                 "soldier.frames",
                             std::ios::binary | std::ios::ate);
            auto size = stride * 2 * keys;
            if (in && size_t(in.tellg()) == size * sizeof(Delta)) {
                in.seekg(0);
                data.resize(size);
                readBytes(in, data.data(), size * sizeof(Delta));
            }
            {
                const char *bank = p.weapon == M4A1 ? "M4A1/" : "USP45/";
                std::ifstream file(std::string("assets/firing/") + bank + base + "soldier.socket",
                                   std::ios::binary | std::ios::ate);
                size_t bytes = 2 * keys * sizeof(PoseBank::Matrix);
                if (file && size_t(file.tellg()) == bytes) {
                    sockets.resize(2 * keys);
                    file.seekg(0);
                    readBytes(file, sockets.data(), bytes);
                    hasSocket = true;
                    for (const auto &key : sockets)
                        for (float value : key)
                            if (!std::isfinite(value))
                                hasSocket = false;
                }
            }
            checked = true;
        }
        if (data.empty())
            return;
        weight = std::min(1.f, keys - t);
        mix = t - int(t);
        a = (p.duck * keys + int(t)) * stride;
        b = (p.duck * keys + std::min(int(t) + 1, keys - 1)) * stride;
        if (hasSocket) {
            motion = PoseBank::interpolate(sockets[a / stride], sockets[b / stride], mix);
            if (weight < 1) {
                constexpr PoseBank::Matrix rest{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
                motion = PoseBank::interpolate(rest, motion, weight);
            }
        }
    }
    // The immutable deltas belong to the character model. Snapshot the
    // cursor before another actor sharing that model can advance it.
    struct Sample {
        const Delta *first = nullptr, *second = nullptr;
        float mix = 0, weight = 0;
        Vec at(size_t i) const {
            return (first[i].value() * (1 - mix) + second[i].value() * mix) * weight;
        }
    };
    Sample snapshot() const { return {data.data() + a, data.data() + b, mix, weight}; }
    Vec next() {
        Vec value = snapshot().at(0);
        ++a;
        ++b;
        return value;
    }
};
// SA2GFxHUD_Crosshair and CustomAim both pick from the camera before
// filtering by team. A nearer teammate therefore obscures a hostile name.
struct AimPick {
    Vec eye, direction;
    int team;
    float distance = 1000000;
    int enemy = 0;
    void consider(const Pawn &p, const HitGeometry *geometry, const PoseBank::Matrices &pose) {
        if (!p.hp)
            return;
        float d = distance;
        if (geometry) {
            HitGeometry::Centers centers;
            geometry->place(centers, p, pose);
            geometry->trace(centers, eye - p.pos, direction, d);
        } else {
            // Older data and baked melee strikes lack bone matrices.
            Box box{p.pos - Vec{18, 18, 0}, p.pos + Vec{18, 18, p.height()}};
            d = box.ray(eye, direction, d);
        }
        if (d < distance) {
            distance = d;
            enemy = p.team == team ? 0 : p.id;
        }
    }
    int visible(const World &world) const {
        return enemy && world.trace(eye, direction, distance) >= distance ? enemy : 0;
    }
};
struct Body {
    HitGeometry hitGeometry;
    bool checkedNodes = false, hasNodes = false;
    void pick(AimPick &aim, const Pawn &p, bool animated) {
        if (animated && !checkedNodes) {
            auto path = "assets/movement/" + base + "soldier";
            hasNodes = std::ifstream(path + ".nodes").good();
            if (hasNodes)
                hitGeometry.loadNodes(path, movement.bones);
            checkedNodes = true;
        }
        aim.consider(p, animated && hasNodes ? &hitGeometry : nullptr, movement.current);
    }
    FirePose fire[2], revolverFire;
    Locomotion movement;
    int detail = -1;
    Rig rig;
    PhysicsAsset physics;
    Model soldier;
    std::string base;
    std::array<std::vector<Vec>, 4> weapons;
    std::vector<Vec> walk, crouch, fall, strikes;
    size_t bodyCount = 0, bodyOnlyCount = 0;
    explicit Body(const std::string &prefix) : soldier(load(prefix + "soldier")), base(prefix) {
        if (soldier.size() <= 4)
            throw std::runtime_error("Missing weapon or body batches");
        for (size_t i = 0; i < soldier.size(); ++i) {
            bodyCount += soldier[i].vertices.size();
            if (i + 4 < soldier.size())
                bodyOnlyCount = bodyCount;
        }
        physics.load(prefix, bodyOnlyCount);
        frames(walk, prefix + "soldier", bodyCount * 20);
        frames(crouch, prefix + "soldier-crouch", bodyCount * 31);
        frames(fall, prefix + "soldier-death", bodyCount * 10);
    }
    ~Body() { freeModel(soldier); }
};
struct Hands {
    int detail = -1;
    Model arms;
    std::array<std::vector<Vec>, 4> hands;
    size_t count = 0;
    std::string prefix;
    explicit Hands(const std::string &prefix) : arms(load(prefix + "arms")), prefix(prefix) {
        for (auto &b : arms)
            count += b.vertices.size();
    }
    const std::vector<Vec> &poses(int slot) {
        // Current rifles share skeletal sleeve bindings. Only legacy M4A1
        // data and the two sidearms need per-vertex frame streams.
        static constexpr int samples[] = {506, 175, 164, 146};
        static constexpr const char *folders[] = {"", "USP45/", "Gurkha/", "Magnum/"};
        auto &data = hands.at(slot);
        if (data.empty())
            frames(data, folders[slot] + prefix + "arms", count * samples[slot]);
        return data;
    }
    ~Hands() { freeModel(arms); }
};
// First-person assembly. The two magazine bones follow different paths during
// reload. Each sleeve keeps its own PSK point order and bind-space offsets.
// Collimated reticle. Only fragments of the rear lens can emit the dot,
// and opaque geometry nearer to the camera still wins the depth test.
struct ReflexGlass {
    void draw(const Batch &glass, float amount, bool open = false) {
        if (Optics::active)
            Optics::active->draw(open ? Optics::Open : Optics::Reflex, glass.vertices.data(),
                                 glass.vertices.size(), amount);
    }
};

struct RifleSight {
    ReflexGlass glass;
    std::unique_ptr<LaserSight> laser;
    Model parts;
    Vec eye;
    int detail = -1;
    // The CM901 has the folded upper built in. The M4 replaces its
    // receiver with the flip rail when the optional sight is mounted.
    bool open;
    explicit RifleSight(bool cm901 = false) : open(cm901) {
        std::string dir = open ? "CM901/" : "rifles/M4A1/";
        std::ifstream in("assets/" + dir + "sight.txt");
        if (!(in >> eye) || !std::isfinite(eye.len()) || eye.len() > 100)
            throw std::runtime_error("Invalid rifle eye socket");
        parts = load(dir + "sight");
        if (open ? parts.size() != 3 || parts[1].vertices.size() != 54
                 : parts.size() != 5 || parts[4].vertices.size() != 486)
            throw std::runtime_error("Invalid rifle sight geometry");
        std::ifstream materials("assets/" + dir + "metal.bin", std::ios::binary);
        if (materials) {
            auto shader = std::make_shared<FaceProgram>();
            for (int index : {0, open ? 2 : 3}) {
                if (open && index == 2 && materials.peek() == EOF)
                    break; // Older CM901 packs contain only the reflex material.
                uint32_t size[2];
                readBytes(materials, size, sizeof size);
                auto [w, h] = size;
                if (!w || !h || w > 2048 || h > 2048)
                    throw std::runtime_error("Invalid rifle material dimensions");
                std::vector<unsigned char> data(w * h * 4);
                readBytes(materials, data.data(), data.size());
                parts[index].detail = texture(w, h, GL_RGBA, data.data());
                parts[index].metal = true;
                parts[index].shader = shader;
            }
        }
        if (open)
            laser = std::make_unique<LaserSight>(materials);
        if (open && materials && materials.peek() != EOF) {
            char tag[4];
            readBytes(materials, tag, sizeof tag);
            if (std::string(tag, 4) != "CS01")
                throw std::runtime_error("Invalid sight reflection maps");
            for (int index : {0, 2}) {
                unsigned size = index == 0 ? 512 : 256;
                std::vector<unsigned char> data(size * size * 3);
                readBytes(materials, data.data(), data.size());
                parts[index].reflection = texture(size, size, GL_RGB, data.data());
            }
        }
    }
    ~RifleSight() { freeModel(parts); }
    void draw(float amount, bool firstPerson = false, Vec handle = {}) {
        modelDetail(parts, detail);
        drawBatch(parts[0]);
        if (open) {
            drawBatch(parts[2]);
            if (!firstPerson)
                glass.draw(parts[1], 0, true);
            // SA2WeapParts hides the flare as soon as zoom starts.
            if (firstPerson && amount == 0)
                laser->draw();
            return;
        }
        if (amount < .75f)
            drawBatch(parts[1]);
        glPushMatrix();
        glTranslatef(handle.x, handle.y, handle.z);
        drawBatch(parts[2]);
        glPopMatrix();
        drawBatch(parts[3]);
        glass.draw(parts[4], firstPerson ? amount : 0.f);
    }
};

struct RiggedWeapon {
    struct Matrix {
        float m[3][4];
        Vec transform(Vec v, float w = 1) const {
            auto row = [&](int i) {
                return v.x * m[i][0] + v.y * m[i][1] + v.z * m[i][2] + w * m[i][3];
            };
            return {row(0), row(1), row(2)};
        }
    };
    struct Weight {
        uint32_t point, bone;
        float amount;
        Vec local;
    };
    static_assert(sizeof(Weight) == 24 && sizeof(Matrix) == 48);
    template <class T> static void read(std::istream &in, std::vector<T> &out, size_t count) {
        out.resize(count);
        readBytes(in, out.data(), count * sizeof(T));
    }
    struct Sleeve {
        std::vector<Weight> weights;
        std::vector<uint32_t> indices;
        std::vector<Vec> points;
        explicit Sleeve(int family, size_t vertices) {
            std::ifstream in("assets/AK47/" + families.at(family).key + ".rig", std::ios::binary);
            uint32_t header[3];
            readBytes(in, header, sizeof header);
            if (!header[0] || header[0] > 100000 || header[1] > 500000 || header[2] != vertices)
                throw std::runtime_error("Wrong sleeve rig");
            points.resize(header[0]);
            read(in, weights, header[1]);
            read(in, indices, vertices);
            for (auto &w : weights)
                if (w.point >= points.size() || w.bone >= 89 || !(w.amount >= 0 && w.amount <= 1))
                    throw std::runtime_error("Invalid sleeve weight");
            for (auto id : indices)
                if (id >= points.size())
                    throw std::runtime_error("Invalid sleeve point");
        }
    };
    Track motion;
    int jointCount;
    std::vector<Matrix> hand, joint;
    std::vector<unsigned char> bone;
    std::map<int, Sleeve> sleeves;
    Model gun;
    int detail = -1;
    explicit RiggedWeapon(const std::string &folder, int frames, int bones, int vertices,
                          const std::string &mesh = {}, const std::string &animation = {})
        : motion((animation.empty() ? folder : animation) + "/motion", frames), jointCount(bones) {
        std::string path = "assets/" + (animation.empty() ? folder : animation) + "/";
        std::ifstream hands(path + "hands.frames", std::ios::binary);
        std::ifstream joints(path + "joints.frames", std::ios::binary);
        std::ifstream ids("assets/" + folder + "/joints.bin", std::ios::binary);
        read(hands, hand, frames * 89);
        read(joints, joint, frames * bones);
        read(ids, bone, vertices);
        for (auto id : bone)
            if (id >= bones)
                throw std::runtime_error("Invalid " + folder + " joint");
        gun = load(mesh.empty() ? folder + "/weapon" : mesh);
        size_t n = 0;
        for (auto &batch : gun)
            n += batch.vertices.size();
        if (n != bone.size()) {
            freeModel(gun);
            throw std::runtime_error("Wrong " + folder + " geometry");
        }
    }
    ~RiggedWeapon() { freeModel(gun); }
    // The flip rail shares the stock charging handle. Joint 3 only translates
    // across all 566 M4A1 frames, including the pull during selection.
    Vec handleOffset(size_t a, size_t b, float k) const {
        return joint.at(a * jointCount + 3).transform({}) * (1 - k) +
               joint.at(b * jointCount + 3).transform({}) * k;
    }
    void draw(Hands &arms, int family, const std::string &action, float phase, const WeaponFX &fx,
              const Pawn &p, float age, bool visible = true, RifleSight *optic = nullptr, float aim = 0) {
        auto &clip = motion.clips.at(action);
        float f = std::clamp(phase, 0.f, 1.f) * (clip.size() - 1);
        size_t a = clip.at(size_t(f)), b = clip.at(std::min(size_t(f) + 1, clip.size() - 1));
        float k = prefs.character == 2 ? 0 : f - int(f);
        auto pose = motion.at(a, b, k);
        if (optic && aim > 0) {
            float t = aim * aim * (3 - 2 * aim);
            pose.pos = pose.pos * (1 - t) + optic->eye * t + Vec{-1.8f, -2.5f, 3} * (aim * (1 - aim));
            pose.angles = pose.angles * (1 - aim);
        }
        pose.apply();
        bool lit = fx.illuminate(p, age);
        modelDetail(gun, detail);
        modelDetail(arms.arms, arms.detail);
        auto &rig = sleeves.try_emplace(family, family, arms.count).first->second;
        std::fill(rig.points.begin(), rig.points.end(), Vec{});
        for (auto &w : rig.weights) {
            Vec x = hand[a * 89 + w.bone].transform(w.local);
            Vec y = hand[b * 89 + w.bone].transform(w.local);
            rig.points[w.point] = rig.points[w.point] + (x * (1 - k) + y * k) * w.amount;
        }
        size_t index = 0;
        for (auto &batch : arms.arms) {
            auto copy = batch.vertices;
            if (batch.smooth.group.empty())
                batch.smooth.prepare(batch.vertices);
            for (auto &v : copy)
                v.pos = rig.points[rig.indices[index++]];
            batch.smooth.apply(copy);
            drawBatch(batch, copy.data());
        }
        if (!visible) {
            if (lit)
                glDisable(GL_LIGHT1);
            return;
        }
        index = 0;
        for (auto &batch : gun) {
            if (optic && !index) {
                optic->draw(aim, true, handleOffset(a, b, k));
                if (!optic->open) {
                    index += batch.vertices.size();
                    continue;
                }
            }
            auto copy = batch.vertices;
            for (auto &v : copy) {
                int id = bone[index++];
                if (id == 1)
                    continue;
                auto &x = joint[a * jointCount + id], &y = joint[b * jointCount + id];
                v.pos = x.transform(v.pos) * (1 - k) + y.transform(v.pos) * k;
                v.norm = (x.transform(v.norm, 0) * (1 - k) + y.transform(v.norm, 0) * k).unit();
            }
            drawBatch(batch, copy.data());
        }
        if (lit)
            glDisable(GL_LIGHT1);
    }
};
struct View {
    std::unique_ptr<RiggedWeapon> ak, m16, mp5, cm, trg, m4, grenade;
    bool fullAK = std::ifstream("assets/rifles/AK47/motion.txt").good();
    std::unique_ptr<RifleSight> sight, reflex;
    static bool cmInstalled() {
        for (auto file : {"weapon.bin", "motion.txt", "hands.frames", "joints.frames", "joints.bin",
                          "sight.txt", "sight.bin", "metal.bin"})
            if (!std::ifstream(std::string("assets/CM901/") + file))
                return false;
        return true;
    }
    // WX1 is negotiated as a complete bank, so every peer can render
    // another player's selection, including mid-match joins.
    static bool arsenalInstalled() {
        auto valid = [](const std::string &dir) {
            for (auto file : {"weapon.bin", "motion.txt", "hands.frames", "joints.frames", "joints.bin", "equip.wav"})
                if (!std::ifstream(dir + file))
                    return false;
            return true;
        };
        for (auto &gun : primaries) {
            auto d = std::string("assets/primaries/") + gun.item.name + "/";
            if (!valid(d) || !std::ifstream(d + "held.bin") || !std::ifstream(d + "icon.rgba") ||
                !std::ifstream(d + "shot.wav"))
                return false;
        }
        for (size_t i = 1; i < std::size(blades); ++i)
            if (!valid(std::string("assets/melee/") + blades[i].item.name + "/"))
                return false;
        return std::ifstream("assets/primaries/RPG7/projectile.bin").good() &&
               std::ifstream("assets/TRG21/scope.rgba").good();
    }
    bool hasWX = arsenalInstalled();
    bool hasCM = cmInstalled();
    RifleSight *optic(const Pawn &p) {
        auto &bank = p.cm901 ? reflex : sight;
        if (!bank)
            bank = std::make_unique<RifleSight>(p.cm901);
        return bank.get();
    }
    bool hasSight = std::ifstream("assets/rifles/M4A1/sight.bin").good() &&
                    std::ifstream("assets/rifles/M4A1/sight.txt").good();
    bool fullM4 = std::ifstream("assets/rifles/M4A1/motion.txt").good();
    bool hasTRG = std::ifstream("assets/TRG21/weapon.bin").good() &&
                  std::ifstream("assets/TRG21/scope.rgba").good() &&
                  std::ifstream("assets/audio/trg-shot.wav").good();
    std::array<Model, 3> sidearms;
    std::array<int, 3> sideDetail{-1, -1, -1};
    RiggedWeapon &pistolRig(const Pawn &p) {
        auto &bank = signalRigs[p.item().name];
        if (!bank) {
            struct Rig { int frames, joints, vertices; };
            static constexpr Rig rigs[] = {{436,12,16383}, {356,17,20853}, {446,10,24921}};
            auto r = rigs[unsigned(p.pistol) - 1];
            bank = std::make_unique<RiggedWeapon>(std::string("pistols/") + p.item().name,
                                                  r.frames, r.joints, r.vertices);
        }
        return *bank;
    }
    Model mp5Held;
    struct PrimaryAttachment {
        Model model;
        int detail = -1;
    };
    std::array<PrimaryAttachment, std::size(primaries)> primaryHeld;
    int mp5Detail = -1;
    bool hasMP5 = std::ifstream("assets/MP5/weapon.bin").good() &&
                  std::ifstream("assets/MP5/held.bin").good() &&
                  std::ifstream("assets/weapon-fx/2901.rgba").good();
    bool hasM16 = std::ifstream("assets/M16/weapon.bin").good();
    struct RigSize { int frames, joints, vertices; };
    RiggedWeapon &extraRig(const Tuning &t, const std::string &folder, RigSize size) {
        auto &rig = signalRigs[t.name];
        if (!rig)
            rig = std::make_unique<RiggedWeapon>(folder + t.name, size.frames, size.joints, size.vertices);
        return *rig;
    }
    RiggedWeapon &meleeRig(const Pawn &p) {
        static constexpr RigSize sizes[] = {{298,2,8952}, {305,2,13680}, {321,2,5058}};
        static_assert(std::size(sizes) + 1 == std::size(blades));
        return extraRig(p.item(Gurkha), "melee/", sizes[p.melee - 1]);
    }
    RiggedWeapon &rifleRig(const Pawn &p) {
        if (p.primary) {
            static constexpr RigSize sizes[] = {
                {729,7,34071}, {814,9,50163}, {701,6,25746}, {594,6,32172}, {794,20,44220},
                {606,11,30087}, {746,6,29859}, {814,8,32298}, {814,10,34935}, {760,8,29988},
                {836,6,25749}};
            static_assert(std::size(sizes) == std::size(primaries));
            return extraRig(p.item(M4A1), "primaries/", sizes[p.primary - 1]);
        }
        if (p.cm901 && hasCM) {
            if (!cm)
                cm = std::make_unique<RiggedWeapon>("CM901", 566, 8, 30003);
            return *cm;
        }
        if (p.trg && hasTRG) {
            if (!trg)
                trg = std::make_unique<RiggedWeapon>("TRG21", 599, 10, 31218);
            return *trg;
        }
        if (p.mp5 && hasMP5) {
            if (!mp5)
                mp5 = std::make_unique<RiggedWeapon>("MP5", 522, 10, 29925);
            return *mp5;
        }
        if (!p.ak47 && !p.m16) {
            if (!m4)
                m4 = std::make_unique<RiggedWeapon>("rifles/M4A1", 566, 20, 30786, "rifle");
            return *m4;
        }
        if (p.m16) {
            if (!m16)
                m16 = std::make_unique<RiggedWeapon>("M16", 559, 5, 29721);
            return *m16;
        }
        if (!ak && fullAK)
            ak = std::make_unique<RiggedWeapon>("rifles/AK47", 524, 13, 30669, "AK47/weapon");
        if (!ak)
            ak = std::make_unique<RiggedWeapon>("AK47", 173, 13, 30669);
        return *ak;
    }
    bool hasG400 = std::ifstream("assets/G400/weapon.bin").good();
    bool hasAK = std::ifstream("assets/AK47/weapon.bin").good();
    LevelView level;
    WeaponFX weaponFX;
    BlastDecals blastDecals;
    BulletDecals bulletDecals;
    Blood blood;
    void wound(const HitEvent &hit, const Pawn &victim, float time, bool local) {
        if (!prefs.blood || !hit.located())
            return;
        auto &model = body(victim.character);
        blood.stain(hit, victim, victim.duck ? model.crouch : model.walk, model.bodyOnlyCount, time);
        if (!local || hit.lethal)
            blood.burst(hit, time);
        blood.splatter(level.receiver, hit.point, hit.direction, time);
        if (hit.lethal)
            blood.splatter(level.receiver, victim.pos + Vec{0, 0, 50}, {0, 0, -1}, time);
    }
    Environment env;
    bool lobbyPreview;
    std::array<int, 4> detail = {-1, -1, -1, -1};
    Model revolver;
    std::optional<Track> revolverTrack;
    std::vector<Vec> cylinder;
    Model &magnumModel() {
        if (revolver.empty())
            revolver = load("Magnum/weapon");
        return revolver;
    }
    Model gun = load("rifle"), pistol = load("USP45/weapon"), knife = load("Gurkha/weapon");
    std::vector<Vec> slide;
    Track usp{"USP45/motion", 175}, kukri{"Gurkha/motion", 164};
    Track motion{"motion"}, magazine{"magazine"};
    std::map<int, Body> bodies;
    std::map<int, Hands> sleeves;
    explicit View(const Arena &map)
        : level("assets/" + map.directory()), env(map.code), lobbyPreview(map.code == "Lobby") {
        size_t total = 0;
        for (auto &b : pistol)
            total += b.vertices.size();
        frames(slide, "USP45/weapon", total * 175);
    }
    ~View() {
        freeModel(gun);
        freeModel(pistol);
        freeModel(revolver);
        freeModel(plantedModel);
        freeModel(rocket);
        freeModel(mp5Held);
        for (auto &held : primaryHeld)
            freeModel(held.model);
        for (auto &mesh : sidearms)
            freeModel(mesh);
        freeModel(knife);
    }
    Body &body(int family) {
        auto it = bodies.find(family);
        if (it != bodies.end())
            return it->second;
        const auto &f = families.at(family);
        if (!f.installed())
            return body(f.team);
        return bodies.try_emplace(family, f.prefix()).first->second;
    }
    Hands &arms(int family) {
        auto it = sleeves.find(family);
        if (it != sleeves.end())
            return it->second;
        const auto &f = families.at(family);
        if (family >= 2 && !std::ifstream("assets/" + f.prefix() + "arms.bin"))
            return arms(f.team);
        return sleeves.try_emplace(family, f.prefix()).first->second;
    }
    static void lens(float fov, float aspect, float nearPlane) {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float side = nearPlane * horizontalTangent(fov, aspect);
        glFrustum(-side, side, -side / aspect, side / aspect, nearPlane, 1000000);
        glMatrixMode(GL_MODELVIEW);
        // UE uses +X forward, +Y right and +Z up.
        float axes[] = {0, 0, -1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1};
        glLoadMatrixf(axes);
    }
    static void light(float ambient, float diffuse, float r = 1, float g = 1, float b = 1) {
        GLfloat k[] = {ambient * r, ambient * g, ambient * b, 1},
                d[] = {diffuse * r, diffuse * g, diffuse * b, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, k);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, d);
    }
    // The sun and muzzle flash use lights 0 and 1. Reserve four more
    // for the strongest blasts while drawing this mesh, including its face shader.
    struct ActorFlashes {
        int count = 0;
        ActorFlashes(const BakedLight &light, Vec at, const Pawn *firstPerson = nullptr) {
            if (light.flashes.empty())
                return;
            struct Candidate {
                Vec delta, color;
            };
            std::array<Candidate, BakedLight::maxFlashes> nearby;
            size_t size = 0;
            for (const auto &f : light.flashes) {
                Vec delta = f.center - at;
                float radius = f.radius(light.sampleTime);
                float falloff = 1 - delta.dot(delta) / (radius * radius);
                if (falloff > 0)
                    nearby[size++] = {delta, f.color(light.sampleTime) * (falloff * falloff)};
            }
            std::sort(nearby.begin(), nearby.begin() + size,
                      [](const Candidate &a, const Candidate &b) { return a.color.x > b.color.x; });
            for (size_t i = 0; i < size && count < 4; ++i) {
                // UDKBase export 325 disables shadow casting on explosion lights.
                Vec d = nearby[i].delta;
                Vec center = at + d;
                if (firstPerson) {
                    Vec f = look(firstPerson->yaw, firstPerson->pitch);
                    Vec r = look(firstPerson->yaw + pi * .5f);
                    center = {d.dot(f), d.dot(r), d.dot(cross(f, r))};
                    if (prefs.hand)
                        center.y = -center.y;
                }
                if (!count)
                    glPushAttrib(GL_LIGHTING_BIT);
                GLenum slot = GL_LIGHT2 + count++;
                // The mesh pipeline modulates gamma-encoded diffuse textures.
                Vec c = nearby[i].color;
                auto boost = [](float x) { return std::pow(1.f + x, 1.f / 2.2f) - 1.f; };
                GLfloat color[] = {boost(c.x), boost(c.y), boost(c.z), 1};
                GLfloat pos[] = {center.x, center.y, center.z, 1};
                glEnable(slot);
                glLightfv(slot, GL_POSITION, pos);
                glLightfv(slot, GL_DIFFUSE, color);
            }
        }
        ActorFlashes(const ActorFlashes &) = delete;
        ActorFlashes &operator=(const ActorFlashes &) = delete;
        ~ActorFlashes() {
            if (count)
                glPopAttrib();
        }
    };
    FaceProgram volumeProgram;
    struct ActorLighting {
        FaceProgram *previous = FaceProgram::environment;
        Optics::Binding optics;
        ActorLighting(View &view, Vec pos, const Pawn *firstPerson = nullptr, bool pawn = true, int id = 0)
            : optics(view.level.optics, pos) {
            glPushAttrib(GL_LIGHTING_BIT);
            FaceProgram::environment = nullptr;
            view.actorLight(pos, firstPerson, pawn, firstPerson ? firstPerson->id : id);
        }
        ActorLighting(const ActorLighting &) = delete;
        ~ActorLighting() {
            FaceProgram::environment = previous;
            glPopAttrib();
        }
    };
    void actorLight(Vec pos, const Pawn *firstPerson, bool pawn, int id) {
        Vec sun = env.sun.len() > .1f ? env.sun : Vec{-.446f, .568f, .692f};
        auto sample = level.volume.at(pos, sun, pawn);
        Vec key = sun;
        if (sample.sampled) {
            auto a = sample.ambient;
            GLfloat fill[] = {a.x, a.y, a.z, 1};
            glLightModelfv(GL_LIGHT_MODEL_AMBIENT, fill);
            auto localAxis = [&](Vec axis) {
                if (!firstPerson)
                    return axis;
                Vec f = look(firstPerson->yaw, firstPerson->pitch);
                Vec r = look(firstPerson->yaw + pi * .5f);
                return Vec{axis.dot(f), axis.dot(r) * (prefs.hand ? -1.f : 1.f), axis.dot(cross(f, r))};
            };
            if (prefs.lighting < 2) {
                if (pawn)
                    level.actorLights.apply(sample.indirect, id, firstPerson != nullptr, pos,
                        [&](Vec start, Vec dir, float range) {
                            Vec hit, normal;
                            return level.receiver.trace(start, dir, range, hit, normal);
                        });
                // Capture the camera basis before applying model, pose or socket transforms.
                GLfloat m[16];
                glGetFloatv(GL_MODELVIEW_MATRIX, m);
                auto eyeAxis = [&](Vec world) {
                    auto [x, y, z] = localAxis(world);
                    return Vec{m[0]*x + m[4]*y + m[8]*z, m[1]*x + m[5]*y + m[9]*z,
                               m[2]*x + m[6]*y + m[10]*z};
                };
                volumeProgram.setVolume(sample, {eyeAxis({1,0,0}), eyeAxis({0,1,0}), eyeAxis({0,0,1})});
                FaceProgram::environment = &volumeProgram;
            }
            constexpr GLenum slots[] = {GL_LIGHT0, GL_LIGHT6, GL_LIGHT7};
            for (int i = 0; i < 3; ++i) {
                auto [d, axis] = sample.lights[i];
                axis = localAxis(axis);
                GLfloat color[] = {d.x, d.y, d.z, 1}, dir[] = {axis.x, axis.y, axis.z, 0};
                glEnable(slots[i]);
                glLightfv(slots[i], GL_DIFFUSE, color);
                glLightfv(slots[i], GL_POSITION, dir);
            }
            return;
        } else if (firstPerson) {
            key = {-.4f, -.54f, 1};
            light(.91f, .75f);
        } else
            light(.92f, .73f);
        GLfloat dir[] = {key.x, key.y, key.z, 0};
        glLightfv(GL_LIGHT0, GL_POSITION, dir);
    }
    void explosion(Vec origin, const std::string &surface, float now, unsigned seed, float distance = 0) {
        Vec n = blastDecals.explode(level.receiver, origin, surface, now);
        weaponFX.explode(origin, now, seed, surface, n, distance);
        if (prefs.lighting < 2 && prefs.effect < 2 && prefs.flash) {
            Vec hit, normal;
            float offset = 200;
            if (level.receiver.trace(origin, n, offset, hit, normal))
                offset = (hit - origin).len() * .5f;
            level.baked.flash(origin + n * offset, now);
        }
    }
    void scene(const Pawn &p, float aspect, float kick, float time = 0, float clock = 0,
               float widening = 0, float roll = 0) {
        level.actorLights.begin(clock);
        glClearColor(.69, .79, .87, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_NORMALIZE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        Vec sun = env.sun.len() > .1f ? env.sun : Vec{-.446f, .568f, .692f};
        GLfloat white[] = {1, 1, 1, 1}, dir[] = {sun.x, sun.y, sun.z, 0};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
        // The main camera starts behind the unconverted ParkingBooth02 glass.
        // Keep the authored camera and ease the near plane back while flying away.
        float nearPlane = 2;
        if (lobbyPreview) {
            float distance = (p.eye() - Vec{-2463.153f, -548.694f, 1253.05f}).len();
            nearPlane = std::max(2.f, 105 - distance);
        }
        lens(prefs.fieldOfView() + widening, aspect, nearPlane);
        glRotatef(roll * 180 / pi, 1, 0, 0);
        glRotatef((p.pitch + kick) * 180 / pi, 0, 1, 0);
        glRotatef(-p.yaw * 180 / pi, 0, 0, 1);
        level.optics.camera();
        Vec eye = p.eye();
        glTranslatef(-eye.x, -eye.y, -eye.z);
        glLightfv(GL_LIGHT0, GL_POSITION, dir);
        level.draw(env, eye.z, time, clock);
    }
    std::map<int, FallenBody> corpses;
    struct LivePose : PhysicalPose {
        FirePose::Sample recoil;
    };
    std::map<int, LivePose> livePoses;
    std::map<int, Impact> impacts;
    void shadow(const World &world, Vec point, float radius) {
        if (prefs.shadow)
            return;
        auto start = point + Vec{0, 0, 16};
        float distance = world.trace(start, {0, 0, -1}, 165);
        if (distance >= 165)
            return;
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glPushMatrix();
        glTranslatef(point.x, point.y, start.z - distance + .65f);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(.04f, .02f, .08f, .52f * (1 - distance / 165));
        glVertex3f(0, 0, 0);
        glColor4f(.04f, .02f, .08f, 0);
        for (int i = 0; i <= 24; i++) {
            float x = std::cos(i * pi / 12), y = std::sin(i * pi / 12);
            glVertex3f((x - env.sun.x * .4f) * radius, (y - env.sun.y * .4f) * radius, 0);
        }
        glEnd();
        glPopMatrix();
        glPopAttrib();
    }
    // The local and spectated character still need a body pose when the
    // first-person camera hides the third-person draw.
    void hiddenActor(const Pawn &p, float time, const World &world, int stage, float elapsed) {
        auto &m = body(p.character);
        if (m.movement.sample(p, time, m.base, m.bodyOnlyCount, &world, stage, elapsed)) {
            auto &pose = livePoses[p.id];
            pose.record(m.movement, p, time);
            pose.recoil = {};
        } else
            livePoses.erase(p.id);
    }
    void fallen(const Pawn &p, const World &world, float delta, float time) {
        auto &m = body(p.character);
        modelDetail(m.soldier, m.detail);
        m.rig.load(m.base, m.bodyOnlyCount);
        const auto &rig = m.rig;
        const auto &impact = impacts[p.id];
        int frame = 0;
        if (!corpses.count(p.id) && p.ground && !p.duck && impact.head) {
            frame = int(std::clamp((10 - p.dead) * 6, 0.f, 9.f));
            Vec local = rig.pose(frame)[3] - Vec{rig.centers[0].x, rig.centers[0].y, 0};
            Vec head = p.pos + Corpse::turn(local, p.yaw) * .7f;
            Vec from = p.eye();
            float dist = (head - from).len();
            auto hip = rig.pose(frame)[0] - rig.centers[0];
            hip.z = 0;
            Vec support = p.pos + Corpse::turn(hip, p.yaw) * .7f + Vec{0, 0, 8};
            if (frame < 9 && world.trace(from, (head - from).unit(), dist + 6) >= dist + 5 &&
                world.trace(support, {0, 0, -1}, 24) < 24) {
                actor(p, time);
                return;
            }
        }
        auto [it, born] = corpses.try_emplace(p.id);
        auto &corpse = it->second;
        if (born) {
            bool supported = p.ground || world.trace(p.pos + Vec{0, 0, 1}, {0, 0, -1}, 9.01f) <= 9;
            auto last = livePoses.find(p.id);
            const auto *live = !frame && last != livePoses.end() && last->second.fresh(p, time)
                                   ? &last->second : nullptr;
            if (!m.physics.parts.empty() && (!m.movement.prepare(m.base, m.bodyOnlyCount) ||
                                             m.movement.bones != m.physics.owner.size() + 1))
                throw std::runtime_error("Mismatched character physics " + m.base);
            corpse.begin(m.physics, rig, world, p, impact, supported, frame, live);
            if (live && corpse.physical && live->recoil.first) {
                corpse.kick.resize(m.bodyOnlyCount);
                for (size_t j = 0; j < m.bodyOnlyCount; ++j)
                    corpse.kick[j] = live->recoil.at(j);
            } else if (live && !corpse.physical) {
                corpse.liveVertices.resize(m.bodyOnlyCount);
                for (size_t j = 0; j < m.bodyOnlyCount; ++j) {
                    Vec v = m.movement.skin(live->matrices, j);
                    corpse.liveVertices[j] = live->recoil.first ? v + live->recoil.at(j) : v;
                }
            }
            livePoses.erase(p.id);
            // The first frame can straddle death or the last animation key.
            delta = std::clamp(autoRespawnDelay - p.dead - frame / 6.f, 0.f, delta);
        }
        corpse.advance(rig, world, delta);
        for (int j : {0, 2, 11, 15})
            shadow(world, corpse.pos[j], j < 3 ? 30 : 18);
        ActorLighting lighting(*this, corpse.pos[1], nullptr, true, p.id);
        ActorFlashes flashes(level.baked, corpse.pos[1]);
        CharacterDraw skin;
        size_t j = 0;
        std::vector<Vertex> temp;
        for (size_t i = 0; i + 4 < m.soldier.size(); ++i) {
            auto &batch = m.soldier[i];
            temp = batch.vertices;
            for (auto &v : temp) {
                if (corpse.physical)
                    v.pos = corpse.vertex(m.movement, j);
                else {
                    Vec rest = corpse.fromLive ? corpse.liveVertices[j] : m.fall[corpse.frame * m.bodyCount + j];
                    v.pos = corpse.skin(rig.vertices[j], rest);
                }
                ++j;
            }
            batch.smooth.apply(temp);
            skin.draw(batch, temp);
            blood.body(p.id, time, temp, j - temp.size());
        }
        skin.finish();
    }
    // Irregular samples keep both fast swing contacts from the original clips.
    static float knifeFrame(bool heavy, bool crouch, float age) {
        constexpr int slash[] = {0,  2,  4,  6,  8,  10, 11, 14, 16, 18,
                                 21, 22, 25, 27, 29, 31, 33, 35, 37, 39};
        constexpr int stab[] = {0, 2, 4, 6, 8, 10, 13, 14, 17, 19, 21, 23, 25, 27, 29, 31};
        auto keys = heavy ? stab : slash;
        int count = heavy ? 16 : 20;
        float f =
            std::clamp(age / (heavy ? 1.08f : loadout[Gurkha].interval), 0.f, 1.f) * keys[count - 1];
        int i = 1;
        while (i < count - 1 && keys[i] < f)
            ++i;
        return (heavy ? 40 : 0) + (crouch ? count : 0) + i - 1 +
               (f - keys[i - 1]) / (keys[i] - keys[i - 1]);
    }
    RiggedWeapon &g400() {
        if (!grenade)
            grenade = std::make_unique<RiggedWeapon>("G400", 374, 9, 6834);
        return *grenade;
    }
    Model plantedModel;
    std::vector<unsigned char> digits;
    bool checkedModel = false;
    int lastDisplay = -1;
    void planted(Vec pos, Vec x, Vec y, Vec z, int timer) {
        if (!checkedModel) {
            checkedModel = true;
            std::ifstream sheet("assets/C4/digits.rgb", std::ios::binary);
            digits.resize(32 * 256 * 3);
            if (sheet.read(reinterpret_cast<char *>(digits.data()), digits.size()) &&
                std::ifstream("assets/C4/planted.bin").good()) {
                plantedModel = load("C4/planted");
                if (plantedModel.size() != 4)
                    throw std::runtime_error("Unexpected C4 material slots");
                glBindTexture(GL_TEXTURE_2D, plantedModel.back().tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            }
        }
        if (plantedModel.empty())
            return;
        ActorLighting lighting(*this, pos, nullptr, false);
        ActorFlashes flashes(level.baked, pos);
        glPushMatrix();
        float matrix[] = {x.x,x.y,x.z,0, y.x,y.y,y.z,0, z.x,z.y,z.z,0, pos.x,pos.y,pos.z,1};
        glMultMatrixf(matrix);
        for (int i = 0; i < 3; ++i)
            drawBatch(plantedModel[i]);
        glDisable(GL_LIGHTING);
        glPushAttrib(GL_CURRENT_BIT);
        glColor3f(1, 1, 1);
        // SA2WeapC4_Proj updates six decimal places on material slot 3.
        if (timer != lastDisplay) {
            lastDisplay = timer;
            glBindTexture(GL_TEXTURE_2D, plantedModel.back().tex);
            for (int offset : {224, 192, 128, 96, 32, 0}) {
                int row = ((timer % 10) * 256 + 5) / 10;
                glTexSubImage2D(GL_TEXTURE_2D, 0, offset, 66, 32, 26, GL_RGB, GL_UNSIGNED_BYTE,
                                digits.data() + row * 32 * 3);
                timer /= 10;
            }
        }
        drawBatch(plantedModel.back());
        glPopAttrib();
        glPopMatrix();
    }
    Model rocket;
    void missile(Vec pos, Vec vel) {
        if (rocket.empty())
            rocket = load("primaries/RPG7/projectile");
        ActorLighting lighting(*this, pos, nullptr, false);
        glPushMatrix();
        glTranslatef(pos.x, pos.y, pos.z);
        glRotatef(std::atan2(vel.y, vel.x) * 180 / pi, 0, 0, 1);
        glRotatef(-std::atan2(vel.z, std::hypot(vel.x, vel.y)) * 180 / pi, 0, 1, 0);
        for (auto &batch : rocket)
            drawBatch(batch);
        glPopMatrix();
    }
    void projectile(Vec pos, float age, float speed) {
        if (!hasG400 || (age >= .025f && age < .1f))
            return;
        auto &g = g400();
        ActorLighting lighting(*this, pos, nullptr, false);
        ActorFlashes flashes(level.baked, pos);
        modelDetail(g.gun, g.detail);
        glPushMatrix();
        glTranslatef(pos.x, pos.y, pos.z);
        glRotatef(age * speed * .1f, 0, 1, 0);
        glTranslatef(0, 0, -4);
        for (auto &batch : g.gun)
            drawBatch(batch);
        glPopMatrix();
    }
    void actor(const Pawn &p, float time, float shotAge = 100, const World *world = nullptr,
               int grenadeStage = -1, bool inHand = true, float grenadeElapsed = 0,
               AimPick *aim = nullptr, Locomotion::StrideSpan *span = nullptr) {
        if (grenadeStage >= 0)
            shotAge = 100;
        Vec center = p.pos + Vec{0, 0, p.height() * .55f};
        ActorLighting lighting(*this, center, nullptr, true, p.id);
        ActorFlashes flashes(level.baked, center);
        glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, p.pos.z);
        glRotatef(p.yaw * 180 / pi, 0, 0, 1);
        // The pawn origin is 64 above the floor. Its mesh component translates -66.
        glTranslatef(0, 0, -2);
        glScalef(.7f, .7f, .7f);
        auto &model = body(p.character);
        if (!p.hp)
            glTranslatef(-model.rig.centers[0].x, -model.rig.centers[0].y, 0);
        auto &soldier = model.soldier;
        modelDetail(soldier, model.detail);
        bool moving = std::hypot(p.vel.x, p.vel.y) > 5;
        bool strike = p.hp && p.weapon == Gurkha && p.draw <= 0 && shotAge >= 0 &&
                      shotAge < p.strikeDuration();
        bool animated = p.hp && (!strike || p.melee) &&
                        model.movement.sample(p, time, model.base, model.bodyOnlyCount, world,
                                              grenadeStage, grenadeElapsed, span);
        bool blade = animated && p.weapon == Gurkha && p.melee && grenadeStage < 0;
        if (blade && strike)
            model.movement.applyMelee(p.melee, p.heavy, p.duck, shotAge / p.strikeDuration());
        if (aim)
            model.pick(*aim, p, animated);
        // Legacy poses include the assembled rifle. Skeletal poses carry a
        // separate weapon on the same socket for all three slots.
        bool swap = p.hp && (animated || p.weapon != M4A1);
        bool throwing = animated && grenadeStage >= 0 && hasG400;
        bool custom = !throwing && animated && p.weapon == M4A1 &&
                      (p.primary || (p.cm901 && hasCM) || (p.mp5 && hasMP5) || (p.ak47 && hasAK) ||
                       (p.m16 && hasM16) || (p.trg && hasTRG));
        auto *primary = custom && p.primary ? &primaryHeld.at(p.primary - 1) : nullptr;
        if (primary && primary->model.empty())
            primary->model = load(std::string("primaries/") + p.item().name + "/held");
        bool mag = p.weapon == USP45 && p.magnum;
        int meshSlot = mag ? 3 : p.weapon;
        bool extra = animated && !throwing && p.weapon == USP45 && p.pistol != Pistol::Standard;
        auto index = extra ? unsigned(p.pistol) - 1 : 0;
        if (extra && sidearms[index].empty())
            sidearms[index] = load(std::string("pistols/") + p.item().name + "/held");
        if (custom && p.mp5 && mp5Held.empty())
            mp5Held = load("MP5/held");
        Model &attachment = throwing            ? g400().gun
                            : blade             ? meleeRig(p).gun
                            : primary           ? primary->model
                            : custom && p.mp5   ? mp5Held
                            : custom            ? rifleRig(p).gun
                            : p.weapon == M4A1  ? gun
                            : extra             ? sidearms[index]
                            : mag               ? magnumModel()
                            : p.weapon == USP45 ? pistol
                                                : knife;
        size_t batches = soldier.size() - ((!p.hp || swap) ? 4 : 0);
        size_t stride = model.bodyCount;
        if (swap) {
            modelDetail(attachment, throwing ? grenade->detail
                                    : blade ? meleeRig(p).detail
                                    : primary ? primary->detail
                                    : extra ? sideDetail[index]
                                    : custom && p.mp5 ? mp5Detail
                                    : custom ? rifleRig(p).detail
                                             : detail[meshSlot]);
            stride = model.bodyOnlyCount;
            for (const auto &batch : attachment)
                stride += batch.vertices.size();
            // Existing rifle recoil offsets follow the original M4A1 topology.
            if (custom || throwing)
                stride = model.bodyCount;
            // Shared PT recoil deltas have the stock USP45 vertex order.
            if (extra) {
                stride = model.bodyOnlyCount;
                for (auto &part : pistol)
                    stride += part.vertices.size();
            }
            if (p.weapon == M4A1 && stride != model.bodyCount)
                throw std::runtime_error("Rifle attachment does not match firing poses");
        }
        const auto *poses = !p.hp ? &model.fall : p.duck ? &model.crouch : &model.walk;
        float frame = 0;
        if (strike && !animated) {
            if (model.strikes.empty())
                frames(model.strikes, "secondary/" + model.base + "soldier", stride * 72);
            poses = &model.strikes;
            frame = knifeFrame(p.heavy, p.duck, shotAge);
        } else if (!animated && swap) {
            auto &track = model.weapons[meshSlot];
            if (track.empty())
                frames(track, std::string(p.weapon == Gurkha ? "Gurkha" : mag ? "Magnum" : "USP45") +
                                  "/" + model.base + "soldier", stride * 52);
            poses = &track;
            frame = p.duck ? 21 : 0;
            if (moving)
                frame += 1 + std::fmod(time * 30, p.duck ? 29.f : 19.f);
        } else if (!p.hp)
            frame = std::clamp((10.f - p.dead) * 6, 0.f, 9.f);
        else if (!animated && moving)
            frame = p.duck ? 1 + std::fmod(time * 30, 29.f) : std::fmod(time * 30, 19.f);
        size_t a = size_t(frame) * stride;
        size_t b = animated ? 0 : std::min(a + stride, poses->size() - stride);
        float k = prefs.character == 2 ? 0 : frame - int(frame);
        auto *fire = p.weapon == Gurkha ? nullptr : mag ? &model.revolverFire : &model.fire[p.weapon];
        bool rifleKick = fire && !(animated && ((p.sniper() && model.movement.hasSniper()) ||
                                               (p.movementGroup() == 4 && model.movement.hasSMG())));
        if (rifleKick)
            fire->sample(p, shotAge, stride, model.base);
        bool firing = rifleKick && fire->weight > 0;
        bool standing = !swap && p.hp && !moving && !p.duck;
        bool flash = p.hp && fire && !p.draw && prefs.flash && shotAge >= 0 && shotAge < .055f;
        Vec muzzle{-10000, 0, 0};
        bool burst = animated && fire && weaponFX.installed() && shotAge >= 0 &&
                     shotAge < WeaponFX::lifetime(p);
        bool socketKick = animated && firing && fire->hasSocket;
        PoseBank::Matrix weaponPose{};
        if (animated) {
            auto &pose = livePoses[p.id];
            pose.record(model.movement, p, time);
            pose.recoil = firing ? fire->snapshot() : FirePose::Sample{};
            weaponPose = model.movement.current.back();
            if (socketKick)
                weaponPose = Locomotion::recoil(weaponPose, fire->motion);
        } else
            livePoses.erase(p.id);
        Vec barrelKick{};
        float nearest = 1.e9f;
        CharacterDraw skin;
        std::vector<Vertex> temp;
        size_t offset = 0;
        for (size_t i = 0; i < batches + (swap && (!throwing || inHand) ? attachment.size() : 0); i++) {
            auto &part = i < batches ? soldier[i] : attachment[i - batches];
            if (standing && !firing) {
                skin.draw(part, part.vertices);
            } else {
                temp = part.vertices;
                size_t index = offset;
                for (auto &vertex : temp) {
                    if (animated) {
                        if (i >= batches) {
                            vertex.pos = PoseBank::transform(weaponPose, vertex.pos);
                            vertex.norm = PoseBank::transform(weaponPose, vertex.norm, 0);
                        } else {
                            vertex.pos = model.movement.position(index, vertex.pos);
                        }
                        ++index;
                    } else if (!standing)
                        vertex.pos = (*poses)[a++] * (1 - k) + (*poses)[b++] * k;
                    if (firing && (i < batches || !socketKick)) {
                        // Older asset packs lack the socket track. Never index
                        // the old attachment offsets using the AK vertex order.
                        if ((custom || extra) && i == batches && index == offset + 1)
                            barrelKick = fire->next();
                        Vec kick = (custom || extra) && i >= batches ? barrelKick : fire->next();
                        vertex.pos = vertex.pos + kick;
                        if (burst && !custom && !extra && i >= batches) {
                            auto local = part.vertices[index - offset - 1].pos;
                            auto d = local - weaponFX.socket(p.weapon, false, p.ak47, p.m16, p.trg, mag, p.mp5,
                                                             p.pistol, p.cm901, p.primary);
                            if (d.dot(d) < nearest) {
                                nearest = d.dot(d);
                                barrelKick = kick;
                            }
                        }
                    }
                }
                if (part.shader || (animated && i < batches))
                    part.smooth.apply(temp);
                if (i == batches && animated && !throwing && p.weapon == M4A1 &&
                    ((p.baseRifle() && p.sight && hasSight) || (p.cm901 && hasCM))) {
                    const auto &m = weaponPose;
                    GLfloat matrix[] = {m[0], m[4], m[8], 0, m[1], m[5], m[9], 0,
                                        m[2], m[6], m[10], 0, m[3], m[7], m[11], 1};
                    glPushMatrix();
                    glMultMatrixf(matrix);
                    optic(p)->draw(p.sight == 2 ? 1 : 0);
                    glPopMatrix();
                    if (p.cm901)
                        drawBatch(part, temp.data());
                } else
                    skin.draw(part, temp);
            }
            const auto &vertices = standing && !firing ? part.vertices : temp;
            if (i + 4 < soldier.size())
                blood.body(p.id, time, vertices, offset);
            else if (flash)
                for (auto &vertex : vertices)
                    if (vertex.pos.x > muzzle.x)
                        muzzle = vertex.pos;
            offset += part.vertices.size();
        }
        skin.finish();
        if (burst) {
            const auto &m = weaponPose;
            GLfloat matrix[] = {m[0], m[4], m[8],  0, m[1], m[5], m[9],  0,
                                m[2], m[6], m[10], 0, m[3], m[7], m[11], 1};
            glTranslatef(barrelKick.x, barrelKick.y, barrelKick.z);
            glMultMatrixf(matrix);
            weaponFX.draw(p, time, shotAge, false);
        } else if (flash) {
            glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT);
            glTranslatef(muzzle.x, muzzle.y, muzzle.z);
            glDepthMask(GL_FALSE);
            muzzleFlash(p.shots);
            glPopAttrib();
        }
        glPopMatrix();
    }
    std::map<std::string, std::unique_ptr<RiggedWeapon>> signalRigs;
    bool handSignal(const Pawn &p, int grenadeStage) {
        bool throwing = grenadeStage >= 0;
        if (p.signalClip < 0 || p.signalClip >= 60 || p.signalClip / 10 != p.movementGroup(throwing) ||
            (throwing && grenadeStage != 1) || p.draw > 0 || p.reload > 0 || p.signalAge >= 1.5f)
            return false;
        // The first-person clips share the weapon rig, except for the bind-pose
        // pistol and knife meshes that normally use baked vertex animation.
        struct Rig { int frames, bones, vertices; const char *folder, *mesh; };
        static const std::map<std::string, Rig> rigs = {
            {"M4A1", {205, 20, 30786, "rifles/M4A1", "rifle"}},
            {"AK47", {205, 13, 30669, "rifles/AK47", "AK47/weapon"}},
            {"CM901", {210, 8, 30003, "CM901", ""}},
            {"MP5", {205, 10, 29925, "MP5", ""}},
            {"M16", {205, 5, 29721, "M16", ""}},
            {"TRG21", {215, 10, 31218, "TRG21", ""}},
            {"G400", {210, 9, 6834, "G400", ""}},
            {"USP45", {215, 10, 16482, "signals/USP45", ""}},
            {"Magnum", {225, 19, 26328, "signals/Magnum", ""}},
            {"Gurkha", {215, 2, 5922, "signals/Gurkha", ""}},
        };
        std::string key = throwing ? "G400" : p.item().name;
        if (!throwing && p.weapon == USP45 && p.pistol != Pistol::Standard)
            pistolRig(p);
        if (!throwing && p.extended())
            p.weapon == Gurkha ? meleeRig(p) : rifleRig(p);
        auto &bank = signalRigs[key];
        if (!bank) {
            auto folder = "signals/" + key;
            if (!std::ifstream("assets/" + folder + "/motion.txt"))
                return false;
            const auto &r = rigs.at(key);
            bank = std::make_unique<RiggedWeapon>(r.folder, r.frames, r.bones, r.vertices, r.mesh, folder);
        }
        static constexpr const char *names[] = {"go", "bk", "no", "ok", "hold"};
        auto name = names[p.signalClip % 10 / 2];
        float seconds = (bank->motion.clips.at(name).size() - 1) / 30.f;
        if (p.signalAge >= seconds)
            return false;
        bank->draw(arms(p.character), p.character, name, p.signalAge / seconds, weaponFX, p, 100,
                   true, p.cm901 && !throwing && p.weapon == M4A1 ? optic(p) : nullptr);
        return true;
    }
    void weapon(const Pawn &p, float aspect, float time, float shotAge,
                int grenadeStage = -1, float elapsed = 0, Vec bob = {}, bool equipped = false, float aim = 0) {
        glDisable(GL_FOG);
        if (!p.hp)
            return;
        glClear(GL_DEPTH_BUFFER_BIT);
        float pulse = std::sin(pi * std::clamp(shotAge / .10805f, 0.f, 1.f));
        float fov = p.cm901 ? 22 - 4.1f * pulse : 20 - 1.8f * pulse;
        lens(75 + aim * (fov - 75), aspect, .5f);
        bob = bob * (1 - aim * .925f);
        glTranslatef(0, bob.y, bob.z);
        if (prefs.hand)
            glScalef(1, -1, 1);
        bool mag = p.weapon == USP45 && p.magnum;
        int meshSlot = mag ? 3 : p.weapon;
        Model &held = mag ? magnumModel() : p.weapon == M4A1 ? gun : p.weapon == USP45 ? pistol : knife;
        modelDetail(held, detail[meshSlot]);
        ActorLighting lighting(*this, p.eye(), &p);
        ActorFlashes flashes(level.baked, p.eye(), &p);
        if (handSignal(p, grenadeStage))
            return;
        if (hasG400 && grenadeStage >= 0 && grenadeStage < 5) {
            static constexpr const char *names[] = {"select", "idle", "pull", "held", "throw"};
            static constexpr float duration[] = {.5146f, 10.f, .612f, .012f, .625f};
            float phase = elapsed / duration[grenadeStage];
            if (grenadeStage == 1)
                phase = std::fmod(phase, 1.f);
            g400().draw(arms(p.character), p.character, names[grenadeStage], phase, weaponFX, p, 100,
                        grenadeStage != 4 || elapsed < .15f);
            return;
        }
        const auto &spec = p.item();
        if (p.weapon == Gurkha && p.melee) {
            auto &rig = meleeRig(p);
            float duration = p.strikeDuration();
            const char *action = "idle";
            float phase = std::fmod(time, 28.f / 3) / (28.f / 3);
            if (p.draw > 0) {
                action = "select";
                phase = 1 - p.draw / spec.swap;
            } else if (shotAge < duration) {
                action = p.heavy ? "fire2" : "fire";
                phase = shotAge / duration;
            } else if (shotAge < duration + .1f && rig.motion.clips.count("postfire")) {
                action = "postfire";
                phase = (shotAge - duration) / .1f;
            }
            rig.draw(arms(p.character), p.character, action, phase, weaponFX, p, shotAge);
            return;
        }
        if (p.weapon == USP45 && p.pistol != Pistol::Standard) {
            auto &rig = pistolRig(p);
            float recovery = p.pistol == Pistol::B93R ? 1.116f : .624f;
            const char *action = "idle";
            float phase = std::fmod(time, 10.f) / 10.f;
            if (p.draw > 0) {
                action = "select";
                phase = 1 - p.draw / spec.swap;
            } else if (p.reload > 0) {
                action = p.emptyReload || p.pistol == Pistol::Anaconda ? "reload" : "reload1";
                phase = 1 - p.reload / p.reloadDuration();
            } else if (shotAge < spec.interval) {
                action = "fire";
                phase = shotAge / spec.interval;
            } else if (shotAge < spec.interval + recovery) {
                action = "postfire";
                phase = (shotAge - spec.interval) / recovery;
            }
            rig.draw(arms(p.character), p.character, action, phase, weaponFX, p, shotAge);
            if (weaponFX.installed())
                weaponFX.draw(p, time, shotAge, true);
            return;
        }
        if ((!p.baseRifle() || fullM4) && p.weapon == M4A1) {
            const char *action = p.draw > 0                ? "select"
                                 : p.reload > 0            ? (p.shell == Pawn::Open ? "prereload" :
                                    p.shell == Pawn::Close ? "postreload" : p.emptyReload ? "reload" : "reload1")
                                 : shotAge < spec.interval ? "fire"
                                                           : "idle";
            float phase = p.draw > 0                ? 1 - p.draw / spec.swap
                          : p.reload > 0            ? 1 - p.reload / p.reloadDuration()
                          : shotAge < spec.interval ? shotAge / spec.interval
                                                    : p.trg ? std::fmod(time, 10.f) / 10.f : std::fmod(time, 8.f) / 8.f;
            // FireAutomaticPostFire is interruptible by firing, drawing and reloading.
            float recovery = shotAge - spec.interval;
            float duration = p.cm901 ? 1.506f : p.trg ? .98f : p.mp5 ? 1.32f : p.m16 ? 1.02f : p.ak47 ? 1.319f : 1.524f;
            if (p.primary) {
                static constexpr float post[] = {1.32f,1.02f,1.488f,0,.78f,0,1.0198f,1.524f,.816f,.813333f,0};
                duration = post[p.primary - 1];
            }
            auto &rig = rifleRig(p);
            if (!p.draw && !p.reload && recovery >= 0 && recovery < duration &&
                rig.motion.clips.count("postfire")) {
                action = "postfire";
                phase = recovery / duration;
            }
            if (aim > 0) {
                action = "idle";
                phase = 0;
            }
            rig.draw(arms(p.character), p.character, action, phase, weaponFX, p, shotAge,
                     true, equipped || p.cm901 ? optic(p) : nullptr, aim);
            if (weaponFX.installed())
                weaponFX.draw(p, time, shotAge, true, aim);
            // The reticle is reflected by the lens in front of the camera.
            // Composite it over the flash while respecting the housing depth.
            if (p.cm901)
                reflex->glass.draw(reflex->parts[1], aim, true);
            return;
        }
        if (mag && !revolverTrack) {
            size_t total = 0;
            for (const auto &batch : held)
                total += batch.vertices.size();
            frames(cylinder, "Magnum/weapon", total * 146);
            revolverTrack.emplace("Magnum/motion", 146);
        }
        auto &track = mag ? *revolverTrack : p.weapon == USP45 ? usp : p.weapon == Gurkha ? kukri : motion;
        float idle = mag ? 10.f : p.weapon == M4A1 ? 8.f : p.weapon == USP45 ? 10.666667f : 28.f;
        float fireLength = mag ? .828f : p.weapon == USP45 ? .624f : p.heavy ? 1.08f : spec.interval;
        std::string action = "idle";
        float t = std::fmod(time, idle) / idle;
        if (p.draw > 0) {
            action = "select";
            t = 1 - p.draw / spec.swap;
        } else if (p.reload > 0) {
            action = mag || p.emptyReload ? "reload" : "reload1";
            t = 1 - p.reload / spec.reload;
        } else if (shotAge < fireLength) {
            action = p.heavy ? "fire2" : "fire";
            t = shotAge / fireLength;
        }
        auto &clip = track.clips.at(action);
        if (mag && action == "fire") {
            // Six prefire intervals and nineteen recovery intervals share one key.
            t = shotAge < spec.interval ? 6.f * shotAge / spec.interval / 25.f
                                       : (6.f + 19.f * (shotAge - spec.interval) / .624f) / 25.f;
        }
        float frame = std::clamp(t, 0.f, 1.f) * (clip.size() - 1);
        int a = clip[int(frame)], b = clip[std::min(clip.size() - 1, size_t(frame) + 1)];
        float k = prefs.character == 2 ? 0 : frame - int(frame);
        track.at(a, b, k).apply();
        bool lit = weaponFX.illuminate(p, shotAge);
        auto &team = arms(p.character);
        modelDetail(team.arms, team.detail);
        const auto &hands = team.poses(meshSlot);
        size_t count = team.count;
        size_t j = 0;
        for (auto &batch : team.arms) {
            for (auto &v : batch.vertices) {
                v.pos = hands[count * a + j] * (1 - k) + hands[count * b + j] * k;
                j++;
            }
            drawBatch(batch);
        }
        if (p.weapon == Gurkha) {
            for (auto &b : knife)
                drawBatch(b);
            return;
        }
        if (p.weapon == USP45) {
            const auto &parts = mag ? cylinder : slide;
            size_t base = parts.size() / (mag ? 146 : 175), vertex = 0;
            for (auto &batch : held) {
                auto copy = batch.vertices;
                for (auto &v : copy) {
                    v.pos = parts[base * a + vertex] * (1 - k) + parts[base * b + vertex] * k;
                    ++vertex;
                }
                drawBatch(batch, copy.data());
            }
        } else {
            for (size_t i = 0; i + 1 < gun.size(); i++)
                drawBatch(gun[i]);
            glPushMatrix();
            magazine.at(a, b, k).apply();
            drawBatch(gun.back());
            glPopMatrix();
        }
        if (lit)
            glDisable(GL_LIGHT1);
        if (weaponFX.installed()) {
            weaponFX.draw(p, time, shotAge, true);
            return;
        }
        if (!mag && prefs.shell && shotAge >= 0 && shotAge < .34f && !p.draw) {
            glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_LIGHTING);
            glPushMatrix();
            glTranslatef(p.weapon == USP45 ? 1.f : 4.f, 1 + shotAge * 75,
                         4 + shotAge * (64 - shotAge * 410));
            glRotatef(shotAge * 1640, 1, .4f, .8f);
            glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= 8; ++i) {
                float y = .43f * std::cos(i * pi / 4), z = .43f * std::sin(i * pi / 4);
                glColor3f(.8f + z * .4f, .61f + z * .6f, .19f);
                glVertex3f(0, y, z);
                glVertex3f(p.weapon == USP45 ? 1.45f : 3.1f, y, z);
            }
            glEnd();
            glPopMatrix();
            glPopAttrib();
        }
        if (prefs.flash && shotAge < .045f && !p.draw) {
            if (p.weapon == USP45)
                glTranslatef(mag ? 33.00848f : 12.6383f, 0, mag ? 7.75f : 4.75138f);
            else
                glTranslatef(49, 0, 5.66f);
            muzzleFlash(p.shots);
        }
    }
    static void muzzleFlash(int shots) {
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glRotatef(123 * shots, 1, 0, 0);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1, 1, .72, 1);
        glVertex3f(0, 0, 0);
        for (int i = 0; i <= 16; i++) {
            float r = i % 2 ? 2 : 8 - prefs.effect;
            glColor4f(1, .32, .04, 0);
            glVertex3f(r, r * std::cos(i * pi / 8), r * std::sin(i * pi / 8));
        }
        glEnd();
    }
};
} // namespace sa
