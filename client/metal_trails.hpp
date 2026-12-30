#pragma once
#include "fractures.hpp"

namespace sa {
struct MetalTrails {
    struct Key {
        float width;
        Vec color;
        float alpha;
    };
    struct Source {
        Vec offset;
        int hits;
        Vec damping;
        float duration, size;
    };
    struct Point {
        Vec pos;
        float time;
    };
    struct Spark {
        Fractures::Particle body;
        float duration, size, distance = 0;
        std::deque<Point> path;
        bool alive = true;

        // Emit at fixed distances along the simulated trajectory. Never
        // integrate a partial render frame into the next simulation step.
        void advance(float age, float spacing, const Receiver *level) {
            auto segment = [&](Vec from, Vec to, float start, float end, bool hit) {
                Vec delta = to - from;
                float length = delta.len();
                float d = spacing - distance;
                for (; d <= length + .0001f && length > 0; d += spacing) {
                    float k = std::min(1.f, d / length);
                    path.push_back({from + delta * k, start + (end - start) * k});
                }
                distance = std::max(0.f, length + spacing - d);
                // Keep the bend and the final impact even between regular
                // samples. A straight chord would cut the corner on rebound.
                if (hit && (path.empty() || path.back().time < end))
                    path.push_back({to, end});
            };
            if (alive && age >= body.time)
                alive = body.advance(age, level, segment);
            while (!path.empty() && age - path.front().time >= duration)
                path.pop_front();
        }
        Vec head(float age) const { return body.pos + body.travel(age - body.time); }
    };
    std::array<Key, 13> curve;
    std::array<std::vector<Source>, 8> variants;
    float spacing = 0;
    std::map<int, Sprite> sheets;
    Program shader;
    GLint clock = -1;

    MetalTrails() {
        std::ifstream in("assets/weapon-fx/metal-trails.txt");
        if (!in)
            return;
        std::string tag;
        int count;
        if (!(in >> tag >> count >> spacing) || tag != "MT01" || count != 8 || spacing != 30)
            throw std::runtime_error("Invalid metal ribbon table");
        for (auto &k : curve)
            if (!(in >> k.width >> k.color >> k.alpha) ||
                !(k.width > 0 && k.width < 10 && k.color.len() < 50 && k.alpha >= 0 && k.alpha <= 1))
                throw std::runtime_error("Invalid ribbon curve");
        for (auto &v : variants) {
            if (!(in >> count) || count < 4 || count > 6)
                throw std::runtime_error("Invalid metal spark count");
            v.resize(count);
            for (auto &s : v)
                if (!(in >> s.offset >> s.hits >> s.damping >> s.duration >> s.size) ||
                    !(s.offset.len() <= 81 && s.hits >= 1 && s.hits <= 2 && s.damping.len() < 1 &&
                      s.duration >= .5f && s.duration <= .81f && s.size >= 15 && s.size <= 20))
                    throw std::runtime_error("Invalid metal spark");
        }
        for (int id : {22558, 22559, 22560}) {
            sheets.try_emplace(id, "weapon-fx/" + std::to_string(id));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        shader.link(R"glsl(
#version 120
uniform sampler2D smoke, noiseMap, ramp;
uniform float seconds;
varying vec3 world, tint;
varying vec3 coord;
varying float axis;
void main() {
    vec3 p = (world / 300.0 + 1.0) * .8;
    vec2 pan = vec2(.05, .08) * (.3 * seconds);
    vec2 n = mix(texture2D(noiseMap, p.xz + pan).rg, texture2D(noiseMap, p.yz + pan).rg, axis);
    vec2 uv = (clamp(pow(n, vec2(2.2)), 0., .9) + .3) * (coord.xy + vec2(0., .2));
    float mask = pow(texture2D(ramp, uv).r, 2.2);
    float edge = coord.y - .5;
    float a = clamp(coord.z * mask * pow(1. - edge * edge, 10.), 0., 1.);
    vec3 color = texture2D(smoke, uv).rgb * pow(max(tint * mask, vec3(0.)), vec3(1./2.2));
    gl_FragColor = vec4(color * a, a);
}
)glsl",
                    R"glsl(
#version 120
varying vec3 world, tint;
varying vec3 coord;
varying float axis;
void main() {
    gl_Position = ftransform();
    world = gl_Vertex.xyz;
    tint = gl_Normal;
    coord = gl_MultiTexCoord0.xyz;
    axis = gl_Color.r;
}
)glsl");
        shader.UseProgram(shader.program);
        auto loc = [&](const char *s) { return shader.GetUniformLocation(shader.program, s); };
        shader.Uniform1i(loc("smoke"), 0);
        shader.Uniform1i(loc("noiseMap"), 1);
        shader.Uniform1i(loc("ramp"), 2);
        clock = loc("seconds");
        shader.UseProgram(0);
    }

    void draw(const std::vector<Spark> &sparks, float age, float now, const GLfloat *m) {
        if (sparks.empty() || age > 3.31f || prefs.effect >= 2)
            return;
        shader.UseProgram(shader.program);
        shader.Uniform1f(clock, now);
        for (int i = 2; i >= 0; --i) {
            shader.ActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, sheets.at(22558 + i).tex);
        }
        Vec view{m[2], m[6], m[10]};
        for (const auto &s : sparks) {
            int n = int(s.path.size()) + int(s.alive);
            if (n < 2)
                continue;
            auto point = [&](int i) {
                return i < int(s.path.size()) ? s.path[i] : Point{s.head(age), age};
            };
            glBegin(GL_TRIANGLE_STRIP);
            for (int i = 0; i < n; ++i) {
                Point p = point(i);
                Vec tangent = point(std::min(n - 1, i + 1)).pos - point(std::max(0, i - 1)).pos;
                Vec side = cross(view, tangent).unit();
                float f = std::clamp((age - p.time) / s.duration, 0.f, 1.f) * 12;
                int j = std::min(11, int(f));
                float k = f - j;
                const auto &a = curve[j], &b = curve[j + 1];
                Vec color = a.color * (1 - k) + b.color * k;
                float opacity = a.alpha * (1 - k) + b.alpha * k;
                float halfWidth = .5f * s.size * (a.width * (1 - k) + b.width * k);
                glNormal3f(color.x, color.y, color.z);
                glColor3f(std::abs(tangent.unit().z), 0, 0);
                for (int edge : {0, 1}) {
                    Vec pos = p.pos + side * (edge ? halfWidth : -halfWidth);
                    glTexCoord3f(float(n - 1 - i) / (n - 1), float(edge), opacity);
                    glVertex3f(pos.x, pos.y, pos.z);
                }
            }
            glEnd();
        }
        shader.UseProgram(0);
    }
};
} // namespace sa
