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
inline Model load(const std::string &name, bool pose = false) {
    std::ifstream in("assets/" + name + ".bin", std::ios::binary);
    Model model;
    uint32_t head[3];
    while (in.peek() != EOF) {
        readBytes(in, head, 12);
        auto [n, w, h] = head;
        if (n > 3000000 || n % 3 || !w || !h || w > 4096 || h > 4096)
            throw std::runtime_error("Invalid model " + name);
        Batch b;
        if (pose)
            in.seekg(w * h * 3, std::ios::cur);
        else {
            std::vector<unsigned char> pixel(w * h * 3);
            readBytes(in, pixel.data(), pixel.size());
            b.tex = texture(w, h, GL_RGB, pixel.data());
        }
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
struct View {
    Model gun = load("rifle"), arms = load("arms"), soldier = load("soldier"),
          left = load("soldier-left", true), right = load("soldier-right", true);
    Track motion{"motion"}, magazine{"magazine"};
    std::vector<Vec> hands;
    size_t count = 0;
    GLuint mapList = 0;
    View() {
        for (auto &b : arms)
            count += b.vertices.size();
        hands.resize(count * motion.samples.size());
        std::ifstream in("assets/arms.frames", std::ios::binary);
        readBytes(in, hands.data(), hands.size() * sizeof(Vec));
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        auto map = load("warehouse");
        mapList = glGenLists(1);
        glNewList(mapList, GL_COMPILE);
        for (auto &b : map)
            drawBatch(b);
        glEndList();
    }
    static void lens(float fov, float aspect, float nearPlane) {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float side = nearPlane * std::tan(fov * pi / 360);
        glFrustum(-side, side, -side / aspect, side / aspect, nearPlane, 15000);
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
        GLfloat white[] = {1, 1, 1, 1}, dir[] = {-.45f, .32f, 1, 0}, fog[] = {.64, .71, .79, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, 800);
        glFogf(GL_FOG_END, 7200);
        glFogfv(GL_FOG_COLOR, fog);
        lens(aim ? 61 : 90, aspect, 2);
        glRotatef((p.pitch + kick) * 180 / pi, 0, 1, 0);
        glRotatef(-p.yaw * 180 / pi, 0, 0, 1);
        Vec eye = p.eye();
        glTranslatef(-eye.x, -eye.y, -eye.z);
        glLightfv(GL_LIGHT0, GL_POSITION, dir);
        light(.78f, .66f, 1, .99f, .97f);
        glCallList(mapList);
    }
    void actor(const Pawn &p, float time) {
        glPushMatrix();
        glTranslatef(p.pos.x, p.pos.y, p.pos.z);
        glRotatef(p.yaw * 180 / pi, 0, 0, 1);
        float scale = p.height() / 178.f;
        glScalef(.72f, .72f, scale);
        light(.97f, .70f, p.team ? .80f : 1, p.team ? .95f : .72f, p.team ? 1 : .64f);
        float walk = std::sin(time * 13) * std::min(1.f, std::hypot(p.vel.x, p.vel.y) / 240);
        std::vector<Vertex> temp;
        for (size_t i = 0; i < soldier.size(); i++) {
            auto &b = soldier[i];
            if (i >= soldier.size() - 4 || std::abs(walk) < .05f) {
                drawBatch(b);
                continue;
            }
            auto &pose = (walk > 0 ? right : left)[i].vertices;
            temp = b.vertices;
            for (size_t j = 0; j < temp.size(); j++)
                temp[j].pos = temp[j].pos + (pose[j].pos - temp[j].pos) * std::abs(walk);
            drawBatch(b, temp.data());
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
        auto &clip = motion.clips[p.reload > 0 ? "reload" : shotAge < .23 ? "fire" : "idle"];
        float t = p.reload > 0    ? 1 - p.reload / reloadTime
                  : shotAge < .23 ? shotAge / .23f
                                  : std::fmod(time, 8.f) / 8;
        float frame = std::clamp(t, 0.f, 1.f) * (clip.size() - 1);
        int a = clip[int(frame)], b = clip[std::min(clip.size() - 1, size_t(frame) + 1)];
        float k = frame - int(frame);
        float sway = p.ground ? std::min(1.f, std::hypot(p.vel.x, p.vel.y) / 330) : 0;
        glTranslatef(0, (aim ? -5.f : 0.f) + sway * .35f * std::cos(time * 8),
                     (aim ? 3.f : 0.f) + sway * .36f * std::sin(time * 16));
        motion.at(a, b, k).apply();
        size_t j = 0;
        for (auto &batch : arms) {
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
