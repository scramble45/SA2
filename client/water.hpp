#pragma once
#include "sprite.hpp"
#include <cstring>

namespace sa {
// WA01 only names ranges of existing WH02 geometry. Keep the legacy draw
// intact when the pack is absent or a section no longer matches the export.
struct Water {
    using Vertex = LevelVertex;
    struct Section {
        uint32_t offset, count, checksum, cascade, wave, cube;
        Vec shallow, horizon, motion;
        float opacity;
    };
    static_assert(sizeof(Section) == 64);
    struct Surface {
        Section material;
        std::vector<Vertex> vertices;
    };
    std::vector<Surface> surfaces;
    std::vector<GLuint> waves, cubes;
    Program shader;
    GLint shallow, horizon, motion, opacity, cascade, elapsed, light;
    using ClientTexture = void(APIENTRY *)(GLenum);
    ClientTexture client = glProc<ClientTexture>("glClientActiveTexture");

    ~Water() {
        glDeleteTextures(waves.size(), waves.data());
        glDeleteTextures(cubes.size(), cubes.data());
    }
    void load(const std::string &path) {
        std::ifstream file("assets/water.bin", std::ios::binary);
        char magic[4];
        if (!file.read(magic, 4) || std::string(magic, 4) != "WA01")
            return;
        uint32_t count[3];
        readBytes(file, count, sizeof count);
        if (count[0] > 1024 || count[1] > 32 || count[2] > 512)
            throw std::runtime_error("Invalid water table");
        for (unsigned i = 0; i < count[0]; ++i) {
            char name[16];
            Section s{};
            readBytes(file, name, sizeof name);
            readBytes(file, &s, sizeof s);
            if (name[15] || s.wave >= count[1] || s.cube >= count[2] || s.cascade > 1 || !s.count ||
                s.count % 3 || s.count > 2000000)
                throw std::runtime_error("Invalid water section");
            if (path == std::string("assets/maps/") + name + "/")
                surfaces.push_back({s, {}});
        }
        if (surfaces.empty())
            return;
        std::sort(surfaces.begin(), surfaces.end(), [](const Surface &a, const Surface &b) {
            return a.material.offset > b.material.offset;
        });
        waves.resize(count[1]);
        cubes.resize(count[2]);
        constexpr int waveSize = 256 * 256 * 4, faceSize = 64 * 64 * 3;
        std::streamoff base = file.tellg();
        std::vector<unsigned char> buffer(waveSize);
        for (auto &part : surfaces) {
            const auto &s = part.material;
            if (!waves[s.wave]) {
                file.seekg(base + s.wave * waveSize);
                readBytes(file, buffer.data(), waveSize);
                waves[s.wave] = texture(256, 256, GL_RGBA, buffer.data());
            }
            if (cubes[s.cube])
                continue;
            file.seekg(base + waves.size() * waveSize + s.cube * faceSize * 6);
            glGenTextures(1, &cubes[s.cube]);
            glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[s.cube]);
            for (int k = 0; k < 6; ++k) {
                readBytes(file, buffer.data(), faceSize);
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, 0, GL_RGB, 64, 64, 0, GL_RGB,
                             GL_UNSIGNED_BYTE, buffer.data());
            }
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            for (GLenum mode : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
                glTexParameteri(GL_TEXTURE_CUBE_MAP, mode, GL_CLAMP_TO_EDGE);
        }
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        compile();
    }
    void capture(unsigned offset, std::vector<float> &vertices) {
        // Descending byte offsets preserve the start of each remaining range.
        for (auto &part : surfaces) {
            const auto &s = part.material;
            if (!part.vertices.empty() || s.offset < offset ||
                (s.offset - offset) % (3 * sizeof(Vertex)))
                continue;
            size_t start = (s.offset - offset) / sizeof(float);
            if (start + size_t(s.count) * 10 > vertices.size())
                continue;
            part.vertices.resize(s.count);
            std::memcpy(static_cast<void *>(part.vertices.data()), vertices.data() + start,
                        s.count * sizeof(Vertex));
            if (Vertex::checksum(part.vertices) != s.checksum) {
                part.vertices.clear();
                continue;
            }
            vertices.erase(vertices.begin() + start, vertices.begin() + start + s.count * 10);
        }
    }
    void compile() {
        shader.link(R"glsl(
#version 120
uniform sampler2D waves, atlas;
uniform samplerCube probe;
uniform vec3 shallow, horizon, motion, sun;
uniform float seconds, opacity;
uniform bool cascade;
varying vec3 eye, normal;
void main() {
    vec2 st = gl_TexCoord[0].xy * motion.xy;
    float t = seconds * motion.z;
    vec2 flow = cascade ? vec2(0., -t) : vec2(.27,-.46) * t;
    vec4 a = texture2D(waves, st + flow);
    vec4 b = texture2D(waves, st * vec2(-1.63,1.89) + flow.yx * vec2(.23,1.) + flow * 1.41);
    vec2 ripple = a.rg + b.rg - 1.;
    vec3 n = normalize(normal + vec3(ripple * (cascade ? .85 : .31), 0.));
    vec3 v = normalize(eye);
    float fresnel = pow(1. - clamp(abs(dot(n,v)), 0., 1.), 4.);
    vec3 reflection = textureCube(probe, reflect(-v,n)).rgb;
    vec3 lit = clamp(2. * texture2D(atlas,gl_TexCoord[1].xy).rgb, .15, 1.25);
    vec3 tint = sqrt(mix(shallow, horizon, fresnel));
    vec3 rgb;
    float alpha;
    if (cascade) {
        float foam = smoothstep(.43, .89, a.b * .6 + b.b * .4 + a.a * .13);
        rgb = mix(reflection, tint, .28 + .58 * foam) * mix(vec3(1.), lit, .38);
        alpha = (.23 + .55 * foam + .19 * fresnel) * opacity;
    } else {
        float foam = smoothstep(.72, .96, a.b * .6 + b.b * .4);
        float sparkle = pow(max(0.,dot(reflect(-sun,n),v)), 170.);
        vec3 water = tint * (.53 + .23 * (a.a + b.a) + .16 * ripple.y) * lit;
        rgb = mix(water, reflection, .27 + .61 * fresnel) + .24 * foam + .53 * sparkle * lit;
        alpha = mix(.72 * opacity, .97, fresnel);
    }
    gl_FragColor = vec4(rgb, alpha);
}
)glsl",
                    R"glsl(
#version 120
varying vec3 eye, normal;
void main() {
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    gl_TexCoord[1] = gl_MultiTexCoord1;
    normal = gl_Normal;
    eye = gl_ModelViewMatrixInverse[3].xyz - gl_Vertex.xyz;
}
)glsl");
        shader.UseProgram(shader.program);
        auto loc = [&](const char *name) { return shader.GetUniformLocation(shader.program, name); };
        shader.Uniform1i(loc("waves"), 0);
        shader.Uniform1i(loc("atlas"), 1);
        shader.Uniform1i(loc("probe"), 2);
        shallow = loc("shallow");
        horizon = loc("horizon");
        motion = loc("motion");
        cascade = loc("cascade");
        opacity = loc("opacity");
        elapsed = loc("seconds");
        light = loc("sun");
        shader.UseProgram(0);
    }
    void draw(GLuint atlas, Vec sun, float time) {
        if (surfaces.empty())
            return;
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        client(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        client(GL_TEXTURE0);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        shader.UseProgram(shader.program);
        shader.ActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, atlas);
        shader.Uniform1f(elapsed, time);
        shader.Uniform3f(light, sun.x, sun.y, sun.z);
        for (bool falls : {false, true}) {
            // First resolve pools against the opaque floor, then overlay spray.
            glDepthMask(!falls);
            shader.Uniform1i(cascade, falls);
            for (const auto &part : surfaces) {
                const auto &s = part.material;
                if (s.cascade != falls || part.vertices.empty())
                    continue;
                shader.ActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[s.cube]);
                shader.ActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, waves[s.wave]);
                shader.Uniform3f(shallow, s.shallow.x, s.shallow.y, s.shallow.z);
                shader.Uniform3f(horizon, s.horizon.x, s.horizon.y, s.horizon.z);
                shader.Uniform3f(motion, s.motion.x, s.motion.y, s.motion.z);
                shader.Uniform1f(opacity, s.opacity);
                const Vertex &v = part.vertices.front();
                glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &v.position);
                glNormalPointer(GL_FLOAT, sizeof(Vertex), &v.normal);
                glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), v.uv);
                client(GL_TEXTURE1);
                glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), v.uv + 2);
                client(GL_TEXTURE0);
                glDrawArrays(GL_TRIANGLES, 0, part.vertices.size());
            }
        }
        shader.UseProgram(0);
        glPopClientAttrib();
        glPopAttrib();
    }
};
} // namespace sa
