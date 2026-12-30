#pragma once
#include "sprite.hpp"

namespace sa {
// Original Cascade sprites. Geometry and curves come from tools/particles.py.
class Particles {
    using Key = std::array<float, 11>;
    struct Particle {
        int material, columns, rows, aligned, detail;
        float range;
        Vec pos, velocity, acceleration;
        float life, period, phase, rotation, spin;
        std::array<Key, 13> keys;
        Key sample(float age) const {
            const float t = std::clamp(age / life, 0.f, 1.f) * (keys.size() - 1);
            const int i = std::min(int(t), int(keys.size()) - 2);
            Key k = keys[i];
            for (size_t j = 0; j < k.size(); ++j)
                k[j] += (keys[i + 1][j] - k[j]) * (t - i);
            return k;
        }
    };
    struct Quad {
        const Particle *particle;
        Vec center;
        float age;
    };
    std::map<int, Sprite> images;
    std::map<int, std::array<GLuint, 4>> materials;
    std::vector<Particle> sprites;
    std::vector<Quad> visible;
    Program shader;
    using Coord = void(APIENTRY *)(GLenum, GLfloat, GLfloat, GLfloat, GLfloat);
    Coord attrib = nullptr;
    GLint material = -1, time = -1;

    void compile() {
        attrib = glProc<Coord>("glMultiTexCoord4f");
        shader.link(R"glsl(
#version 120
uniform sampler2D image, aux1, aux2, aux3;
uniform float clockTime;
uniform int mat;
varying vec4 uvFrame, tint, dynamicValues;
varying vec2 grid;
vec3 linear(vec3 c) { return pow(c, vec3(2.2)); }
vec2 tile(float frame, vec2 uv) {
    return (vec2(mod(frame, grid.x), floor(frame / grid.x)) + clamp(uv, .005, .995)) / grid;
}
void main() {
    vec2 uv = uvFrame.xy;
    float frame = uvFrame.z;
    vec4 p = dynamicValues;
    vec3 color = tint.rgb;
    float alpha = tint.a;
    if (mat == 109 || mat == 110) {
        // M_Fire_SubUV_01 and _02 use four independent masks with a
        // scrolling two-channel distortion and a separate emissive sample.
        vec2 base = tile(floor(frame), uv);
        vec2 st = base * vec2(4.0, 1.5);
        float dt = clockTime * p.y;
        vec2 noise = vec2(texture2D(aux1, st + dt * vec2(.4, 1.4)).b,
                          texture2D(aux1, st + dt * vec2(-.5, 1.2)).g);
        float mask = texture2D(aux2, uv).r;
        vec2 offset = pow(noise * mask, vec2(2.2)) * p.x * p.w;
        vec2 sampleUV = tile(floor(frame), uv + offset * grid);
        float v = texture2D(image, sampleUV).r;
        alpha *= pow(v, max(.01, 2.2 * p.z)) * uv.y * uv.y;
        vec2 repeatUV = base * (mat == 109 ? vec2(3., 1.) : vec2(5., 2.));
        vec3 light = linear(texture2D(aux1, repeatUV + clockTime * vec2(.5, 3.)).rgb);
        color *= ((mat == 109 ? light.b : light.g) + .1) * 1.5;
    } else if (mat == 40) {
        // The low-cost permutation of M_Fire_Flames_01 uses flare and noise masks.
        vec3 fire = linear(texture2D(image, uv * vec2(.5, 1.) + p.y +
                           clockTime * vec2(.05, .6)).rgb);
        color *= fire;
        float noise = texture2D(aux1, uv * .4 + vec2(0., clockTime * .1)).r;
        alpha *= 3. * pow(noise * texture2D(aux2, uv).r, 2.2);
    } else if (mat == 38) {
        float a = texture2D(image, uv).r * texture2D(aux1, uv).r;
        float b = texture2D(aux2, uv * 1.3 + p.x + clockTime * vec2(.2, .4)).r;
        float mask = 2. * pow(a * b, 2.2);
        color *= mask;
        alpha = pow(alpha * mask, max(.01, p.y));
    } else if (mat == 39) {
        float a = texture2D(image, uv).r;
        float b = texture2D(aux1, uv * 1.5 * p.y + p.z + clockTime * vec2(.5, .7)).g;
        float c = texture2D(aux3, uv * p.y + p.z + clockTime * vec2(.3, .5)).r;
        color *= pow(texture2D(aux2, uv + clockTime * vec2(.2, .4)).r, 2.2);
        alpha = pow(50. * alpha * pow(a * b, 2.2), max(.01, p.x)) * min(1., 5. * pow(c, 2.2));
    } else if (mat == 98) {
        vec3 a = linear(texture2D(image, uv).rgb);
        color *= a;
        alpha *= mix(a.r, texture2D(aux1, uv).a, clamp(p.x, 0., 1.));
    } else {
        vec4 a = texture2D(image, tile(floor(frame), uv));
        vec4 b = texture2D(image, tile(ceil(frame), uv));
        vec4 texel = mix(a, b, fract(frame));
        if (mat == 126) {
            float intensity = pow(texel.r, 2.2);
            color *= intensity;
            alpha *= intensity;
        } else {
            color *= linear(texel.rgb);
            alpha *= texel.a;
        }
    }
    alpha = clamp(alpha, 0., 1.);
    // Premultiplied output also supports additive materials in the same depth sort.
    // Decode emissive coverage in linear light before writing to the LDR target.
    bool hot = mat == 38 || mat == 39 || mat == 40 || mat == 109 || mat == 110 || mat == 126;
    vec3 rgb = pow(max(color, vec3(0.)), vec3(1. / 2.2)) * (hot ? pow(alpha, 1. / 2.2) : alpha);
    gl_FragColor = vec4(rgb, (mat == 39 || mat == 40) ? 0. : alpha);
}
)glsl",
                    R"glsl(
#version 120
varying vec4 uvFrame, tint, dynamicValues;
varying vec2 grid;
void main() {
    gl_Position = ftransform();
    uvFrame = gl_MultiTexCoord0;
    tint = gl_MultiTexCoord1;
    dynamicValues = gl_MultiTexCoord2;
    grid = gl_MultiTexCoord3.xy;
}
)glsl");
        shader.UseProgram(shader.program);
        auto loc = [&](const char *key) { return shader.GetUniformLocation(shader.program, key); };
        material = loc("mat");
        time = loc("clockTime");
        int n = 0;
        for (auto key : {"image", "aux1", "aux2", "aux3"})
            shader.Uniform1i(loc(key), n++);
        shader.UseProgram(0);
    }

  public:
    void load(const std::string &path) {
        sprites.clear();
        materials.clear();
        images.clear();
        std::ifstream input(path + "particles.txt");
        if (!input)
            return;
        std::string magic;
        size_t layers, count;
        if (!(input >> magic >> layers >> count) || magic != "PS01" || layers > 64 || count > 20000)
            throw std::runtime_error("Invalid map particle table");
        for (size_t i = 0; i < layers; ++i) {
            int mat;
            if (!(input >> mat))
                throw std::runtime_error("Missing map particle material");
            auto &textures = materials[mat];
            for (GLuint &id : textures) {
                int ref;
                if (!(input >> ref) || ref < 0)
                    throw std::runtime_error("Invalid particle texture");
                if (!ref)
                    continue;
                auto [it, added] = images.try_emplace(ref, "particles/" + std::to_string(ref));
                id = it->second.tex;
                if (added) {
                    if (ref >= 2803 && ref <= 2849 && ref != 2823) {
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                    } else
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                }
            }
        }
        sprites.resize(count);
        for (auto &p : sprites) {
            int actor, emitter;
            if (!(input >> actor >> emitter >> p.material >> p.columns >> p.rows >> p.aligned >>
                  p.detail >> p.range >> p.pos >> p.velocity >> p.acceleration >> p.life >> p.period >>
                  p.phase >> p.rotation >> p.spin) ||
                !materials.count(p.material) || p.columns <= 0 || p.rows <= 0 || p.life <= 0 ||
                p.period <= 0)
                throw std::runtime_error("Invalid map particle placement");
            for (Key &k : p.keys)
                for (float &v : k)
                    if (!(input >> v))
                        throw std::runtime_error("Truncated map particle curve");
        }
        if (count && !shader.program)
            compile();
    }
    void draw(float seconds) {
        if (sprites.empty() || prefs.effect == 3)
            return;
        GLfloat m[16], proj[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        glGetFloatv(GL_PROJECTION_MATRIX, proj);
        auto rotate = [&](Vec p) {
            return Vec{m[0], m[1], m[2]} * p.x + Vec{m[4], m[5], m[6]} * p.y +
                   Vec{m[8], m[9], m[10]} * p.z;
        };
        visible.clear();
        for (auto &p : sprites) {
            if (p.detail + prefs.effect > 2)
                continue;
            float t = std::fmod(std::max(seconds, 0.f) + p.phase, p.period);
            if (t >= p.life)
                continue;
            Vec center = rotate(p.pos + p.velocity * t + p.acceleration * (.5f * t * t)) +
                         Vec{m[12], m[13], m[14]};
            if (center.z >= 0 || (p.range > 0 && center.dot(center) > p.range * p.range))
                continue;
            auto k = p.sample(t);
            float margin = k[0] + k[1];
            if (std::abs(center.x) > margin - center.z / proj[0] ||
                std::abs(center.y) > margin - center.z / proj[5] || k[5] <= 0)
                continue;
            visible.push_back({&p, center, t});
        }
        if (visible.empty())
            return;
        std::sort(visible.begin(), visible.end(),
                  [](const Quad &a, const Quad &b) { return a.center.z < b.center.z; });
        glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT |
                     GL_COLOR_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glPushMatrix();
        glLoadIdentity();
        shader.UseProgram(shader.program);
        shader.Uniform1f(time, seconds);
        int current = -1;
        for (auto &q : visible) {
            const Particle &p = *q.particle;
            if (current != p.material) {
                if (current >= 0)
                    glEnd();
                current = p.material;
                shader.Uniform1i(material, current);
                auto &textures = materials.at(current);
                for (int i = 3; i >= 0; --i) {
                    shader.ActiveTexture(GL_TEXTURE0 + i);
                    glBindTexture(GL_TEXTURE_2D, textures[i]);
                }
                glBegin(GL_QUADS);
            }
            Key k = p.sample(q.age);
            float r = p.rotation + q.age * p.spin;
            if (p.aligned) {
                auto v = rotate(p.velocity + p.acceleration * q.age);
                r -= std::atan2(v.x, v.y);
            }
            float c = std::cos(r), s = std::sin(r);
            attrib(GL_TEXTURE1, k[2], k[3], k[4], k[5]);
            attrib(GL_TEXTURE2, k[7], k[8], k[9], k[10]);
            attrib(GL_TEXTURE3, p.columns, p.rows, 0, 0);
            for (auto [u, v] : {Size{0, 0}, Size{0, 1}, Size{1, 1}, Size{1, 0}}) {
                float x = (u - .5f) * k[0], y = (.5f - v) * k[1];
                attrib(GL_TEXTURE0, u, v, k[6], 0);
                glVertex3f(q.center.x + x * c - y * s, q.center.y + x * s + y * c, q.center.z);
            }
        }
        glEnd();
        shader.UseProgram(0);
        glPopMatrix();
        glPopAttrib();
    }
};
} // namespace sa
