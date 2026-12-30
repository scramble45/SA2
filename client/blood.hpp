#pragma once
#include "ragdoll.hpp"
#include "sprite.hpp"
#include <deque>
#include <map>
#include <random>
namespace sa {
// Use the same opaque triangles the level draws. A mark on a collision box
// could otherwise float in front of a sloping wall or cover an open doorway.
struct Receiver {
    struct Group {
        Box box;
        size_t start, end;
        unsigned offset;
    };
    struct Contact {
        unsigned offset;
        float u, v;
    };
    std::vector<Group> groups;
    std::vector<Vec> positions;
    void add(const std::vector<float> &vertices, unsigned offset = 0) {
        for (size_t i = 0; i + 29 < vertices.size();) {
            size_t start = positions.size();
            unsigned base = offset + i * sizeof(float);
            Vec lo{vertices[i], vertices[i + 1], vertices[i + 2]}, hi = lo;
            for (int n = 0; n < 96 * 3 && i + 9 < vertices.size(); n++, i += 10) {
                Vec p{vertices[i], vertices[i + 1], vertices[i + 2]};
                positions.push_back(p);
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
            groups.push_back({{lo, hi}, start, positions.size(), base});
        }
    }
    // Moller-Trumbore, both windings. Return a normal facing the hit.
    bool trace(Vec origin, Vec dir, float range, Vec &point, Vec &normal, Contact *hit = nullptr,
               float minDistance = .05f) const {
        float best = range;
        for (auto &group : groups) {
            if (group.box.ray(origin, dir, best) >= best)
                continue;
            for (size_t i = group.start; i < group.end; i += 3) {
                auto a = positions[i], e = positions[i + 1] - a, f = positions[i + 2] - a;
                auto h = cross(dir, f), s = origin - a;
                float det = e.dot(h);
                if (std::abs(det) < .00001f)
                    continue;
                float u = s.dot(h) / det;
                if (u < 0 || u > 1)
                    continue;
                auto q = cross(s, e);
                float v = dir.dot(q) / det;
                if (v < 0 || u + v > 1)
                    continue;
                float d = f.dot(q) / det;
                if (d <= minDistance || d >= best)
                    continue;
                best = d;
                if (hit)
                    *hit = {group.offset + unsigned(i - group.start) * 40, u, v};
                point = origin + dir * d;
                normal = cross(e, f).unit() * (det < 0 ? -1.f : 1.f);
            }
        }
        return best < range;
    }
};

struct Blood {
    enum Art { Wall0, Wall1, Wall2, Wall3, Floor, BodyMark, Spray, Hit, Dot, Streak, Head, Spot };
    std::map<int, Sprite> sprites;
    GLuint textureFor(int i) {
        static const char *names[] = {"wall0", "wall1", "wall2", "wall3",  "floor", "body",
                                      "spray", "hit",   "dot",   "streak", "head",  "spot"};
        auto [it, added] = sprites.try_emplace(i, std::string("blood/") + names[i]);
        if (added) {
            // Outside a projected square the texel must be transparent.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        }
        return it->second.tex;
    }
    struct Projection {
        Vec center, normal, u, v;
        Projection(Vec point, Vec n, float side, float angle) : center(point), normal(n) {
            auto right = cross(n, std::abs(n.z) < .95f ? Vec{0, 0, 1} : Vec{0, 1, 0}).unit();
            u = (right * std::cos(angle) + cross(n, right) * std::sin(angle)) * (1 / side);
            v = cross(n, u);
        }
        bool covers(Vec a, Vec b, Vec c, float depth) const {
            auto outside = [&](Vec axis, float bound) {
                float x = axis.dot(a - center), y = axis.dot(b - center), z = axis.dot(c - center);
                return std::min({x, y, z}) > bound || std::max({x, y, z}) < -bound;
            };
            return !outside(u, .5f) && !outside(v, .5f) && !outside(normal, depth);
        }
    };
    struct Ink {
        size_t index;
        float u, v;
    };
    struct Mark {
        int art;
        float born;
        std::vector<Ink> points;
        void add(Vec p, size_t i, const Projection &map) {
            auto d = p - map.center;
            points.push_back({i, d.dot(map.u), d.dot(map.v)});
        }
    };
    struct Burst {
        int art, cell;
        float born, life, w, h, gravity;
        Vec pos, vel;
    };
    std::deque<Mark> world;
    std::map<int, std::deque<Mark>> skin;
    std::deque<Burst> particles;
    std::mt19937 rng{42};
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); }
    void splatter(const Receiver &level, Vec start, Vec dir, float time) {
        Vec center, n;
        if (!level.trace(start, dir, 280, center, n))
            return;
        bool floor = n.z > .75f;
        float side = random(100, 150);
        Projection map(center, n, side, floor ? random(0, 2 * pi) : 0);
        Mark mark{floor ? Floor : int(rng() % 4), time, {}};
        const auto &v = level.positions;
        for (auto &g : level.groups) {
            auto a = g.box.lo - center, b = g.box.hi - center;
            if (std::max({a.x, a.y, a.z, -b.x, -b.y, -b.z}) > side)
                continue;
            for (size_t i = g.start; i < g.end; i += 3) {
                if (!map.covers(v[i], v[i + 1], v[i + 2], 10))
                    continue;
                // Only attach to the receiver plane, never a neighboring face.
                if (std::abs(n.dot(v[i] - center)) > 1 || std::abs(n.dot(v[i + 1] - center)) > 1 ||
                    std::abs(n.dot(v[i + 2] - center)) > 1)
                    continue;
                for (size_t j = i; j < i + 3; j++)
                    mark.add(v[j], j, map);
            }
        }
        if (!mark.points.empty())
            world.push_back(std::move(mark));
        if (world.size() > 64)
            world.pop_front();
    }
    // Store UV and vertex indices once on the hit pose. The same indices
    // follow the skin through running, weapon switches and ragdoll motion.
    void stain(const HitEvent &e, const Pawn &victim, const std::vector<Vec> &pose, size_t count,
               float time) {
        auto local = Corpse::turn(e.point - victim.pos + Vec{0, 0, 2}, -victim.yaw) * (1 / .7f);
        auto dir = Corpse::turn(e.direction, -victim.yaw);
        float best = 75 * 75;
        Vec closest = local;
        for (size_t i = 0; i < count; i++) {
            auto d = pose[i] - local;
            float z = d.dot(dir);
            float dist = d.dot(d) - .85f * z * z;
            if (dist < best) {
                best = dist;
                closest = pose[i];
            }
        }
        Projection map(closest, dir * (-1), 64 / .7f, random(0, 2 * pi));
        Mark mark{BodyMark, time, {}};
        for (size_t i = 0; i < count; i += 3)
            if (map.covers(pose[i], pose[i + 1], pose[i + 2], 5 / .7f))
                for (size_t j = i; j < i + 3; j++)
                    mark.add(pose[j], j, map);
        auto &list = skin[e.to];
        list.push_back(std::move(mark));
        if (list.size() > 6)
            list.pop_front();
    }
    void burst(const HitEvent &e, float time) {
        auto dir =
            (e.direction * (-1) + Vec{random(-1, 1), random(-1, 1), random(-1, 1)}.unit() * .5f).unit();
        auto side = cross({0, 0, 1}, dir).unit();
        auto emit = [&](int art, float life, float w, float h, Vec speed, float gravity,
                        float delay = 0) {
            particles.push_back(
                {art, int(rng() % 4), time + delay, life, w, h, gravity, e.point, speed});
        };
        emit(Hit, .4f, 20, 25, {}, 0);
        emit(Spot, .2f, 14, 14, {}, 0);
        for (int i = 0; i < 4; i++) {
            emit(Spray, .2f, 38, 38,
                 dir * random(10, 30) + side * random(-10, 10) + Vec{0, 0, random(-10, 10)}, 0);
            emit(Dot, random(1, 2), 3, 3,
                 dir * random(70, 200) + side * random(-200, 200) + Vec{0, 0, random(100, 400)},
                 random(400, 800));
        }
        for (int i = 0; i < 6; i++)
            emit(Streak, 1.5f, 8, 25,
                 dir * random(25, 100) + side * random(-75, 75) + Vec{0, 0, random(15, 140)},
                 random(400, 500));
        if (e.head)
            for (int i = 0; i < 25; i++)
                emit(Head, i < 5 ? 1 : random(2.4f, 2.5f), 2.5f, 3,
                     {random(-20, 20), random(-20, 20), random(300, 500)}, random(800, 1200),
                     std::max(0, i - 14) * .02f);
        while (particles.size() > 768)
            particles.pop_front();
    }
    void update(float time) {
        if (!prefs.blood) {
            skin.clear();
            world.clear();
            particles.clear();
            return;
        }
        while (!world.empty() && time - world.front().born >= 5)
            world.pop_front();
        for (auto it = skin.begin(); it != skin.end();) {
            auto &list = it->second;
            while (!list.empty() && time - list.front().born >= 10)
                list.pop_front();
            if (list.empty())
                it = skin.erase(it);
            else
                ++it;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(),
                                       [&](const Burst &b) { return time - b.born >= b.life; }),
                        particles.end());
    }
    static void begin() {
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POLYGON_BIT |
                     GL_CURRENT_BIT);
        glDisable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1, -1);
    }
    void draw(const Mark &m, float time, const Vec *level,
              const std::vector<Vertex> *vertices = nullptr, size_t start = 0) {
        float t = time - m.born, life = vertices ? 10 : 5;
        float growth = 5 - 4 * std::clamp(t / (vertices ? .1f : .15f), 0.f, 1.f);
        glBindTexture(GL_TEXTURE_2D, textureFor(m.art));
        glColor4f(1, 1, 1, std::min(1.f, (1 - t / life) / .3f));
        glBegin(GL_TRIANGLES);
        for (auto &v : m.points) {
            if (vertices && (v.index < start || v.index - start >= vertices->size()))
                continue;
            Vec p = vertices ? (*vertices)[v.index - start].pos : level[v.index];
            glTexCoord2f(.5f + v.u * growth, .5f + v.v * growth);
            glVertex3f(p.x, p.y, p.z);
        }
        glEnd();
    }
    void body(int id, float time, const std::vector<Vertex> &vertices, size_t start) {
        auto it = skin.find(id);
        if (it == skin.end())
            return;
        begin();
        for (auto &mark : it->second)
            draw(mark, time, nullptr, &vertices, start);
        glPopAttrib();
    }
    void scene(const Receiver &level, const Pawn &camera, float time) {
        if (world.empty() && particles.empty())
            return;
        begin();
        for (auto &mark : world)
            draw(mark, time, level.positions.data());
        glDisable(GL_POLYGON_OFFSET_FILL);
        auto dir = look(camera.yaw, camera.pitch), right = look(camera.yaw + pi / 2),
             up = cross(dir, right);
        for (auto &b : particles) {
            float t = time - b.born;
            if (t < 0)
                continue;
            Vec p = b.pos + b.vel * t - Vec{0, 0, .5f * b.gravity * t * t};
            if ((p - camera.eye()).dot(dir) < 8)
                continue;
            Vec y = up, x = right;
            if (b.art == Streak) {
                auto v = b.vel - Vec{0, 0, b.gravity * t};
                y = (v - dir * dir.dot(v)).unit();
                x = cross(y, dir);
            }
            glBindTexture(GL_TEXTURE_2D, textureFor(b.art));
            glColor4f(1, 1, 1, std::min(1.f, 2 * (1 - t / b.life)));
            glBegin(GL_QUADS);
            for (int i : {0, 1, 3, 2}) {
                float u = i % 2, v = i / 2;
                Vec q = p + x * ((u - .5f) * b.w) + y * ((.5f - v) * b.h);
                if (b.art == Spray)
                    glTexCoord2f((b.cell % 2 + u) * .5f, (b.cell / 2 + v) * .5f);
                else
                    glTexCoord2f(u, v);
                glVertex3f(q.x, q.y, q.z);
            }
            glEnd();
        }
        glPopAttrib();
    }
};
} // namespace sa
