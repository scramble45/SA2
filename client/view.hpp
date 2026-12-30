#pragma once
#include "shared.hpp"
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdint>
#include <map>
namespace sa {
inline void readBytes(std::istream &in, void *data, size_t n) {
    if (!in.read((char *)data, n))
        throw std::runtime_error("Truncated game data, rebuild assets");
}
inline GLuint texture(int w, int h, GLenum fmt, const void *data) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    using Gen = void(APIENTRY *)(GLenum);
    static auto generate = (Gen)SDL_GL_GetProcAddress("glGenerateMipmap");
    if (generate)
        generate(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    generate ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}
struct Vertex {
    Vec pos, norm;
    float u, v;
};
static_assert(sizeof(Vertex) == 32);
struct Batch {
    GLuint tex = 0;
    std::vector<Vertex> vertices;
};
using Model = std::vector<Batch>;
inline Model load(const std::string &name) {
    std::ifstream in("assets/" + name + ".bin", std::ios::binary);
    Model model;
    uint32_t head[3];
    while (in.peek() != EOF) {
        readBytes(in, head, 12);
        auto [n, w, h] = head;
        if (n > 3000000 || n % 3 || !w || !h || w > 4096 || h > 4096)
            throw std::runtime_error("Invalid model " + name);
        Batch b;
        std::vector<unsigned char> pixel(w * h * 3);
        readBytes(in, pixel.data(), pixel.size());
        b.tex = texture(w, h, GL_RGB, pixel.data());
        b.vertices.resize(n);
        readBytes(in, b.vertices.data(), n * 32);
        model.emplace_back(std::move(b));
    }
    if (model.empty())
        throw std::runtime_error("Missing model " + name);
    return model;
}
inline void drawBatch(const Batch &b, const Vertex *v = nullptr) {
    if (!v)
        v = b.vertices.data();
    glBindTexture(GL_TEXTURE_2D, b.tex);
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &v->pos);
    glNormalPointer(GL_FLOAT, sizeof(Vertex), &v->norm);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &v->u);
    glDrawArrays(GL_TRIANGLES, 0, b.vertices.size());
}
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
    explicit Track(std::string file) {
        std::ifstream in("assets/" + file + ".txt");
        std::string name;
        float t;
        Transform tr;
        while (in >> name >> t >> tr.pos >> tr.angles) {
            clips[name].push_back(int(samples.size()));
            samples.push_back(tr);
        }
        if (samples.size() != 362)
            throw std::runtime_error("Missing or invalid " + file + " animation");
    }
    Transform at(int a, int b, float k) const {
        auto lerp = [k](float u, float v) { return u + std::remainder(v - u, 360.f) * k; };
        Vec x = samples[a].angles, y = samples[b].angles;
        return {samples[a].pos * (1 - k) + samples[b].pos * k,
                {lerp(x.x, y.x), lerp(x.y, y.y), lerp(x.z, y.z)}};
    }
};
struct LevelView {
    using Select = void(APIENTRY *)(GLenum);
    Select active = (Select)SDL_GL_GetProcAddress("glActiveTexture");
    Select client = (Select)SDL_GL_GetProcAddress("glClientActiveTexture");
    GLuint layers = 0, atlas = 0;
    std::vector<GLuint> textures;
    ~LevelView() {
        glDeleteLists(layers, 4);
        glDeleteTextures(1, &atlas);
        glDeleteTextures(textures.size(), textures.data());
    }
    explicit LevelView(std::string path) {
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
        layers = glGenLists(4);
        int layer = -1;
        while (in.peek() != EOF) {
            uint32_t header[4];
            readBytes(in, header, sizeof header);
            auto [pass, n, w, h] = header;
            if (pass > 3 || n > 12000000 || !w || !h || w > 4096 || h > 4096)
                throw std::runtime_error("Invalid Warehouse batch");
            // Texture creation must happen outside display list recording.
            pixels.resize(size_t(w) * h * 4);
            readBytes(in, pixels.data(), pixels.size());
            GLuint id = texture(w, h, GL_RGBA, pixels.data());
            std::vector<float> v(size_t(n) * 10);
            readBytes(in, v.data(), v.size() * 4);
            textures.push_back(id);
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
    std::array<std::vector<Part>, 4> parts;
    void draw() {
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glColor4f(1, 1, 1, 1);
        glDepthMask(GL_FALSE);
        glCallList(layers);
        glDepthMask(GL_TRUE);
        glEnable(GL_FOG);
        active(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, atlas);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 2);
        active(GL_TEXTURE0);
        glCallList(layers + 1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, .45f);
        glCallList(layers + 2);
        glDisable(GL_ALPHA_TEST);
        active(GL_TEXTURE1);
        glDisable(GL_TEXTURE_2D);
        active(GL_TEXTURE0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glColor4f(.70f, .80f, 1, .045f);
        glDepthMask(GL_FALSE);
        glCallList(layers + 3);
        glDepthMask(GL_TRUE);
        glColor4f(1, 1, 1, 1);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
    }
};
inline void freeModel(Model &m) {
    for (auto &b : m)
        glDeleteTextures(1, &b.tex);
}
inline void frames(std::vector<Vec> &out, const std::string &clip, size_t total) {
    std::ifstream in("assets/" + clip + ".frames", std::ios::binary);
    out.resize(total);
    readBytes(in, out.data(), total * sizeof(Vec));
    if (in.peek() != EOF)
        throw std::runtime_error("Mismatched animation " + clip);
}
struct Body {
    Model soldier;
    std::vector<Vec> walk, crouch, fall;
    size_t bodyCount = 0;
    explicit Body(const std::string &prefix) : soldier(load(prefix + "soldier")) {
        for (auto &b : soldier)
            bodyCount += b.vertices.size();
        frames(walk, prefix + "soldier", bodyCount * 20);
        frames(crouch, prefix + "soldier-crouch", bodyCount * 31);
        frames(fall, prefix + "soldier-death", bodyCount * 10);
    }
    ~Body() { freeModel(soldier); }
};
struct Hands {
    Model arms;
    std::vector<Vec> hands;
    size_t count = 0;
    explicit Hands(const std::string &prefix) : arms(load(prefix + "arms")) {
        for (auto &b : arms)
            count += b.vertices.size();
        frames(hands, prefix + "arms", count * 362);
    }
    ~Hands() { freeModel(arms); }
};
struct View {
    LevelView level;
    Model gun = load("rifle");
    Track motion{"motion"}, magazine{"magazine"};
    std::map<int, Body> bodies;
    std::map<int, Hands> sleeves;
    explicit View(const Arena &map) : level("assets/" + map.directory()) {}
    ~View() { freeModel(gun); }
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
        if (family >= 2 && !std::ifstream("assets/" + f.prefix() + "arms.frames"))
            return arms(f.team);
        return sleeves.try_emplace(family, f.prefix()).first->second;
    }
    static void lens(float fov, float aspect, float nearPlane) {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float side = nearPlane * std::tan(fov * pi / 360);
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
    void scene(const Pawn &p, float aspect, float kick, bool aim) {
        glClearColor(.69, .79, .87, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_NORMALIZE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        GLfloat white[] = {1, 1, 1, 1}, dir[] = {-.446f, .568f, .692f, 0},
                fog[] = {.631f, .678f, .78f, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, 2000);
        glFogf(GL_FOG_END, 8667);
        glFogfv(GL_FOG_COLOR, fog);
        lens(aim ? 61 : 90, aspect, 2);
        glRotatef((p.pitch + kick) * 180 / pi, 0, 1, 0);
        glRotatef(-p.yaw * 180 / pi, 0, 0, 1);
        Vec eye = p.eye();
        glTranslatef(-eye.x, -eye.y, -eye.z);
        glLightfv(GL_LIGHT0, GL_POSITION, dir);
        level.draw();
    }
    void actor(const Pawn &p, float time) {
        glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, p.pos.z);
        glRotatef(p.yaw * 180 / pi, 0, 0, 1);
        // The pawn origin is 64 above the floor. Its mesh component translates -66.
        glTranslatef(0, 0, -2);
        glScalef(.7f, .7f, .7f);
        auto &model = body(p.character);
        auto &soldier = model.soldier;
        light(.92f, .73f);
        bool moving = std::hypot(p.vel.x, p.vel.y) > 5;
        const auto &clip = !p.hp ? model.fall : p.duck ? model.crouch : model.walk;
        float frame = 0;
        if (!p.hp)
            frame = std::clamp((10.f - p.dead) * 6, 0.f, 9.f);
        else if (moving)
            frame = p.duck ? 1 + std::fmod(time * 30, 29.f) : std::fmod(time * 30, 19.f);
        size_t a = size_t(frame) * model.bodyCount;
        size_t b = std::min(a + model.bodyCount, clip.size() - model.bodyCount);
        float k = frame - int(frame);
        // The rifle occupies the last four batches and is released in D_Head_B.
        size_t batches = soldier.size() - (p.hp ? 0 : 4);
        std::vector<Vertex> temp;
        for (size_t i = 0; i < batches; i++) {
            auto &part = soldier[i];
            if (p.hp && !moving && !p.duck) {
                drawBatch(part);
                continue;
            }
            temp = part.vertices;
            for (auto &vertex : temp)
                vertex.pos = clip[a++] * (1 - k) + clip[b++] * k;
            drawBatch(part, temp.data());
        }
        glPopMatrix();
    }
    void weapon(const Pawn &p, float aspect, float time, float shotAge, bool aim) {
        glDisable(GL_FOG);
        if (!p.hp)
            return;
        glClear(GL_DEPTH_BUFFER_BIT);
        lens(aim ? 66 : 75, aspect, .5f);
        GLfloat direction[] = {-.4f, -.54f, 1, 0};
        glLightfv(GL_LIGHT0, GL_POSITION, direction);
        light(.91f, .75f);
        auto &clip = motion.clips[p.reload > 0 ? "reload" : shotAge < interval ? "fire" : "idle"];
        float t = p.reload > 0         ? 1 - p.reload / reloadTime
                  : shotAge < interval ? shotAge / interval
                                       : std::fmod(time, 8.f) / 8;
        float frame = std::clamp(t, 0.f, 1.f) * (clip.size() - 1);
        int a = clip[int(frame)], b = clip[std::min(clip.size() - 1, size_t(frame) + 1)];
        float k = frame - int(frame);
        float sway = p.ground ? std::min(1.f, std::hypot(p.vel.x, p.vel.y) / 330) : 0;
        glTranslatef(0, (aim ? -5.f : 0.f) + sway * .35f * std::cos(time * 8),
                     (aim ? 3.f : 0.f) + sway * .36f * std::sin(time * 16));
        motion.at(a, b, k).apply();
        auto &team = arms(p.character);
        auto &hands = team.hands;
        size_t count = team.count;
        size_t j = 0;
        for (auto &batch : team.arms) {
            for (auto &v : batch.vertices) {
                v.pos = hands[count * a + j] * (1 - k) + hands[count * b + j] * k;
                j++;
            }
            drawBatch(batch);
        }
        for (size_t i = 0; i + 1 < gun.size(); i++)
            drawBatch(gun[i]);
        glPushMatrix();
        magazine.at(a, b, k).apply();
        drawBatch(gun.back());
        glPopMatrix();
        if (shotAge < .045f) {
            glDisable(GL_LIGHTING);
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glTranslatef(49, 0, 5.66f);
            glRotatef(123 * p.shots, 1, 0, 0);
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(1, 1, .72, 1);
            glVertex3f(0, 0, 0);
            for (int i = 0; i <= 16; i++) {
                float r = i % 2 ? 2 : 7;
                glColor4f(1, .32, .04, 0);
                glVertex3f(r, r * std::cos(i * pi / 8), r * std::sin(i * pi / 8));
            }
            glEnd();
        }
    }
};
} // namespace sa
