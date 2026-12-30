#pragma once
#include "sprite.hpp"

namespace sa {
// Geometry and slot order verified against the weapon PSKs. An unknown
// replacement mesh keeps its regular material instead of tinting the rifle.
struct Optics : Program {
    enum Lens { None, Scope, PSG, SSG, Reflex, Open };
    static Lens identify(const std::string &name, size_t index, size_t count) {
        struct Slots {
            const char *base;
            size_t inside, outside, innerCount, outerCount;
            Lens type;
        };
        static constexpr Slots slots[] = {{"TRG21", 5, 6, 324, 270, Scope},
                                          {"primaries/Dragunov", 4, 5, 270, 270, Scope},
                                          {"primaries/WinchesterM73", 4, 5, 270, 270, Scope},
                                          {"primaries/SSG69", 4, 5, 486, 54, SSG},
                                          {"primaries/PSG1", 6, 4, 1512, 216, PSG}};
        for (auto s : slots)
            if (((index == s.inside && count == s.innerCount) ||
                 (index == s.outside && count == s.outerCount)) &&
                (name == std::string(s.base) + "/weapon" || name == std::string(s.base) + "/held"))
                return s.type;
        return None;
    }
    inline static thread_local Optics *active = nullptr;
    struct Binding {
        Optics *previous = active;
        Binding(Optics &optics, Vec position) {
            active = &optics;
            active->eye = position;
        }
        Binding(const Binding &) = delete;
        ~Binding() { active = previous; }
    };
    std::vector<Vec> centers;
    std::vector<GLuint> probes;
    GLuint surface = 0;
    std::array<Vec, 3> axes{{{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}};
    Vec eye{};
    GLint type, aim, blend, axis[3];
    explicit Optics(const std::string &path) {
        std::ifstream f(path + "optic-probes.bin", std::ios::binary);
        std::ifstream material("assets/optic-glass.bin", std::ios::binary);
        if (f && material)
            load(f, material);
        link(R"glsl(
#version 120
uniform sampler2D surface;
uniform samplerCube nearCube, farCube;
uniform vec3 axisX, axisY, axisZ;
uniform float blend, aim;
uniform bool installed;
uniform int type;
varying vec3 ray, normal;
varying vec2 uv;
void main() {
    bool sight = type >= 4, openSight = type == 5;
    vec3 v = normalize(-ray), n = normalize(normal);
    vec2 radial = 2. * uv - 1.;
    float r = length(radial);
    vec4 mask = installed ? texture2D(surface, uv) :
        vec4(.5 + .155 * radial, 1. - smoothstep(.45, 1., r), smoothstep(.65, 1., r));
    vec3 dp1 = dFdx(ray), dp2 = dFdy(ray);
    vec2 st1 = dFdx(uv), st2 = dFdy(uv);
    vec3 t = cross(dp2, n) * st1.x + cross(n, dp1) * st2.x;
    vec3 b = cross(dp2, n) * st1.y + cross(n, dp1) * st2.y;
    float len2 = max(dot(t,t), dot(b,b));
    // Suppress block compression steps in the shallow Lens_N gradient.
    vec2 xy = mix(mask.rg * 2. - 1., radial * .31, .62);
    // The inner glass combines two samples of Lens_N with strengths 1 and 3.
    vec3 slope = (t * xy.x + b * xy.y) * inversesqrt(max(1e-20, len2));
    vec3 curved = normalize(n + slope * (sight ? .65 : 2.));
    vec3 d = reflect(-v, curved);
    vec3 world = vec3(dot(axisX,d), dot(axisY,d), dot(axisZ,d));
    vec3 env = installed ? mix(textureCube(nearCube, world).rgb,
                               textureCube(farCube, world).rgb, blend)
                         : mix(vec3(.09,.08,.07), vec3(.77,.86,.93), smoothstep(-.18,.3,world.z));
    float fresnel = pow(1. - abs(dot(n,v)), 3.);
    if (!sight) {
        // Both shells share the same glass response. Only the frontmost
        // surface wins depth, even when a weapon reverses the shell order.
        float outer = type == 2 ? .05 : type == 3 ? .25 : .20;
        vec3 inner = vec3(.814,.826,.758) * .10;
        vec3 coating = vec3(.172,.697,.618);
        vec3 spec = pow(env,vec3(1.32)) * sqrt(inner + outer * coating * .45);
        spec *= mix(.46,1.,smoothstep(-.55,.16,world.z));
        vec3 glass = vec3(.047,.046,.044) + mask.b * vec3(.02,.022,.015);
        glass += spec * (1. - .48 * mask.a);
        glass += vec3(.10,.12,.14) * (mask.a * .5 + fresnel);
        gl_FragColor = vec4(glass, 1.);
        return;
    }
    // Only the viewer-facing surface carries the reticle. Its position
    // is angular, so neither optical distortion nor sway bends the aim ray.
    float sampling = max(.00001, fwidth(ray.x / max(.01,-ray.z)));
    if (dot(n,v) <= 0.) discard;
    float angle = length(ray.xy) / max(.01,-ray.z);
    float radius = openSight ? max(.00088,1.08*sampling) : max(.00062,.76*sampling);
    float core = 1. - smoothstep(radius-.5*sampling,radius+.5*sampling,angle);
    float halo = exp(-angle * angle / (radius * radius * 5.));
    float energy = clamp((aim-.7)*5.,0.,1.) * min(1.,core+.24*halo);
    vec3 film = openSight ? vec3(.144,.162,.117) : vec3(.17,.38,.43);
    vec3 coating = film * .45 + env * (openSight ? .72 : .65);
    float opacity = mix(.20,.03,aim) + (.12 + .10 * fresnel) * mask.a;
    vec3 red = vec3(1.,.06+.15*core,.035);
    gl_FragColor = vec4(mix(coating,red,smoothstep(0.,.08,energy)),max(opacity,energy));
}
)glsl",
             R"glsl(
#version 120
varying vec3 ray, normal;
varying vec2 uv;
void main() {
    uv = gl_MultiTexCoord0.xy;
    normal = gl_NormalMatrix * gl_Normal;
    ray = (gl_ModelViewMatrix * gl_Vertex).xyz;
    gl_Position = ftransform();
}
)glsl");
        auto loc = [&](const char *name) { return GetUniformLocation(program, name); };
        type = loc("type");
        aim = loc("aim");
        blend = loc("blend");
        axis[0] = loc("axisX");
        axis[1] = loc("axisY");
        axis[2] = loc("axisZ");
        UseProgram(program);
        Uniform1i(loc("installed"), !probes.empty());
        Uniform1i(loc("surface"), 0);
        Uniform1i(loc("nearCube"), 1);
        Uniform1i(loc("farCube"), 2);
        UseProgram(0);
    }
    ~Optics() {
        glDeleteTextures(probes.size(), probes.data());
        glDeleteTextures(1, &surface);
    }
    void load(std::istream &f, std::istream &material) {
        uint32_t header[3];
        readBytes(material, header, sizeof header);
        if (header[0] != 0x314c474f || header[1] != 256 || header[2] != 256)
            throw std::runtime_error("Invalid lens normal map");
        std::vector<unsigned char> mask(256 * 256 * 4);
        readBytes(material, mask.data(), mask.size());
        readBytes(f, header, sizeof header);
        if (header[0] != 0x3143504f || !header[1] || header[1] > 256 || header[2] != 64)
            throw std::runtime_error("Invalid reflection probes");
        centers.resize(header[1]);
        constexpr size_t face = 64 * 64 * 3;
        std::vector<unsigned char> pixels(centers.size() * 6 * face);
        for (size_t i = 0; i < centers.size(); ++i) {
            readBytes(f, &centers[i], sizeof(Vec));
            if (!(centers[i].len() < 1e6f))
                throw std::runtime_error("Invalid probe position");
            readBytes(f, pixels.data() + i * 6 * face, 6 * face);
        }
        if (f.peek() != EOF || material.peek() != EOF)
            throw std::runtime_error("Unexpected optical data");
        surface = texture(256, 256, GL_RGBA, mask.data());
        for (GLenum mode : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D, mode, GL_CLAMP_TO_EDGE);
        probes.resize(centers.size());
        glGenTextures(probes.size(), probes.data());
        for (size_t i = 0; i < probes.size(); ++i) {
            glBindTexture(GL_TEXTURE_CUBE_MAP, probes[i]);
            for (int k = 0; k < 6; ++k)
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, 0, GL_RGB, 64, 64, 0, GL_RGB,
                             GL_UNSIGNED_BYTE, pixels.data() + (i * 6 + k) * face);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            for (GLenum mode : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
                glTexParameteri(GL_TEXTURE_CUBE_MAP, mode, GL_CLAMP_TO_EDGE);
        }
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }
    void camera() {
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        for (int i = 0; i < 3; ++i)
            axes[i] = {m[4 * i], m[4 * i + 1], m[4 * i + 2]};
    }
    void draw(Lens lens, const Vertex *v, size_t count, float amount = 0) {
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT);
        glDisable(GL_ALPHA_TEST);
        if (lens >= Reflex) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        } else
            glDisable(GL_BLEND);
        UseProgram(program);
        Uniform1i(type, lens);
        Uniform1f(aim, amount);
        for (int i = 0; i < 3; ++i)
            Uniform3f(axis[i], axes[i].x, axes[i].y, axes[i].z);
        if (!probes.empty()) {
            size_t a = 0, b = 0;
            float first = 1e20f, second = 1e20f, third = 1e20f;
            for (size_t i = 0; i < centers.size(); ++i) {
                Vec offset = centers[i] - eye;
                float d = offset.dot(offset);
                if (d < first) {
                    b = a;
                    third = second;
                    second = first;
                    a = i;
                    first = d;
                } else if (d < second) {
                    b = i;
                    third = second;
                    second = d;
                } else
                    third = std::min(third, d);
            }
            // Fade the second probe to zero where two candidate neighbors
            // trade places. Keep coincident captures in stable package order.
            float wa = second * (1 - first / std::max(.001f, third));
            float wb = first * (1 - second / std::max(.001f, third));
            Uniform1f(blend, wb / std::max(.001f, wa + wb));
            ActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_CUBE_MAP, probes[b]);
            ActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_CUBE_MAP, probes[a]);
            ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, surface);
        }
        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &v->pos);
        glNormalPointer(GL_FLOAT, sizeof(Vertex), &v->norm);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &v->u);
        glDrawArrays(GL_TRIANGLES, 0, count);
        UseProgram(0);
        glPopAttrib();
    }
};
} // namespace sa
