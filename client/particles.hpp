#pragma once
#include "sprite.hpp"
#include <cstdint>

namespace sa {
// Reuse the exact WH02 triangle positions and the existing opaque depth buffer.
// A stale or missing section is skipped instead of lighting a different mesh.
struct FireLights {
    struct Vertex {
        Vec position, normal;
        float uv[4];
    };
    static_assert(sizeof(Vertex) == 40);
    struct Light {
        Vec center, color;
        float radius, falloff, range;
        int detail;
        std::vector<float> curve;
        std::vector<Vertex> triangles;
        float sample(float seconds) const {
            float t = std::fmod(std::max(0.f, seconds) * 60, float(curve.size()));
            size_t i = size_t(t);
            return curve[i] + (curve[(i + 1) % curve.size()] - curve[i]) * (t - i);
        }
    };
    std::vector<Light> lights;
    Program shader;
    using ClientTexture = void(APIENTRY *)(GLenum);
    ClientTexture client = glProc<ClientTexture>("glClientActiveTexture");
    static uint32_t checksum(const std::vector<Vertex> &data) {
        // Adler-32 over the original packed section, including normals and UVs.
        uint32_t a = 1, b = 0;
        auto bytes = reinterpret_cast<const unsigned char *>(data.data());
        for (size_t i = 0; i < data.size() * sizeof(Vertex); ++i) {
            a = (a + bytes[i]) % 65521;
            b = (b + a) % 65521;
        }
        return (b << 16) | a;
    }
    void load(std::istream &in, const std::string &path) {
        lights.clear();
        std::string magic;
        size_t count;
        if (!(in >> magic >> count) || magic != "FL01" || count > 64)
            return;
        std::ifstream geometry(path + "warehouse.bin", std::ios::binary | std::ios::ate);
        std::streamoff length = geometry.tellg();
        char id[4];
        if (!geometry.seekg(0).read(id, sizeof id) || std::string(id, 4) != "WH02")
            return;
        std::vector<Vertex> buffer;
        for (size_t i = 0; i < count; ++i) {
            Light l;
            size_t sections, keys;
            int actor;
            if (!(in >> actor >> l.center >> l.radius >> l.falloff >> l.color >> l.detail >> l.range >>
                  sections >> keys) ||
                !keys || keys > 3600 || sections > 4096 || !(l.radius > 0 && l.falloff > 0))
                throw std::runtime_error("Invalid fire light");
            l.curve.resize(keys);
            for (float &x : l.curve)
                if (!(in >> x) || !(x >= 0 && x <= 1))
                    throw std::runtime_error("Invalid fire light function");
            for (size_t j = 0; j < sections; ++j) {
                std::streamoff offset;
                size_t n;
                uint32_t sum;
                if (!(in >> offset >> n >> sum) || n > 12000000 || n % 3)
                    throw std::runtime_error("Invalid fire light range");
                std::streamoff bytes = n * sizeof(Vertex);
                if (offset < 4 || offset > length - bytes)
                    continue;
                buffer.resize(n);
                if (geometry.seekg(offset).read(reinterpret_cast<char *>(buffer.data()), bytes) &&
                    checksum(buffer) == sum)
                    l.triangles.insert(l.triangles.end(), buffer.begin(), buffer.end());
            }
            if (!l.triangles.empty())
                lights.push_back(std::move(l));
        }
    }
    void draw(float seconds, const GLfloat *m) {
        if (lights.empty() || prefs.lighting >= 2 || prefs.effect >= 2)
            return;
        if (!shader.program)
            shader.link(R"glsl(
#version 120
uniform vec3 intensity, center;
uniform float falloff, invRadius;
void main() {
    vec3 toLight = (center - gl_TexCoord[0].xyz) * invRadius;
    vec3 normal = gl_TexCoord[1].xyz;
    float d2 = dot(toLight,toLight);
    if (d2 >= 1.) discard;
    float facing = max(0., dot(normalize(normal), toLight) * inversesqrt(max(d2, .000001)));
    float power = facing * pow(1. - d2, falloff);
    // Scale the already shaded diffuse pixel in the same gamma convention as the atlas.
    vec3 boost = pow(vec3(1.) + intensity * power, vec3(1. / 2.2)) - vec3(1.);
    gl_FragColor = vec4(boost, 0.);
}
)glsl");
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_DST_COLOR, GL_ONE);
        glEnableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        // Replay with the same fixed-function vertex transform as the level.
        // A separate vertex shader can round depth differently, breaking GL_EQUAL.
        client(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        client(GL_TEXTURE0);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        shader.UseProgram(shader.program);
        auto loc = [&](const char *key) { return shader.GetUniformLocation(shader.program, key); };
        for (const Light &l : lights) {
            Vec p = l.center;
            Vec view = Vec{m[0], m[1], m[2]} * p.x + Vec{m[4], m[5], m[6]} * p.y +
                       Vec{m[8], m[9], m[10]} * p.z + Vec{m[12], m[13], m[14]};
            if (view.z >= l.radius || l.detail + prefs.effect > 2 ||
                (l.range > 0 && view.dot(view) > l.range * l.range))
                continue;
            Vec c = l.color * l.sample(seconds);
            shader.Uniform3f(loc("center"), p.x, p.y, p.z);
            shader.Uniform3f(loc("intensity"), c.x, c.y, c.z);
            shader.Uniform1f(loc("invRadius"), 1 / l.radius);
            shader.Uniform1f(loc("falloff"), l.falloff);
            glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &l.triangles.front().position);
            glTexCoordPointer(3, GL_FLOAT, sizeof(Vertex), &l.triangles.front().position);
            client(GL_TEXTURE1);
            glTexCoordPointer(3, GL_FLOAT, sizeof(Vertex), &l.triangles.front().normal);
            client(GL_TEXTURE0);
            glDrawArrays(GL_TRIANGLES, 0, l.triangles.size());
        }
        shader.UseProgram(0);
        glPopClientAttrib();
        glPopAttrib();
    }
};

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
    FireLights fireLights;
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
        fireLights.lights.clear();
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
        fireLights.load(input, path);
    }
    void draw(float seconds) {
        if (sprites.empty() || prefs.effect == 3)
            return;
        GLfloat m[16], proj[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        glGetFloatv(GL_PROJECTION_MATRIX, proj);
        fireLights.draw(seconds, m);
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
