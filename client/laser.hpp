#pragma once
#include "sprite.hpp"
namespace sa {
// P_WP_LaserSight_01 is a short foreground Beam2, with three sheets and
// a scrolling unlit material. It never raycasts or places a dot in the world.
struct LaserSight : Program {
    // Defaults for the first CM901 packs, which only contain the housing map.
    Vec origin{26.73387f, -1.98326f, 8.5091f};
    float length = 80, width = 1.1f;
    Vec color{2.48368f, .23880f, .20463f};
    float alpha = .284794f;
    GLuint textures[2]{};
    GLint scroll;
    explicit LaserSight(std::istream &in) {
        std::vector<unsigned char> data;
        if (in && in.peek() != EOF) {
            char tag[4];
            float values[9];
            readBytes(in, tag, sizeof tag);
            readBytes(in, values, sizeof values);
            origin = {values[0], values[1], values[2]};
            length = values[3];
            width = values[4];
            color = {values[5], values[6], values[7]};
            alpha = values[8];
            if (std::string(tag, 4) != "LS01" || !(origin.len() < 100 && length > 0 && length < 200 &&
                width > 0 && width < 5 && color.len() < 10 && alpha >= 0 && alpha <= 1))
                throw std::runtime_error("Invalid laser sight material");
            data.resize(2 * 65536);
            readBytes(in, data.data(), data.size());
        }
        link(R"glsl(
#version 120
uniform sampler2D beamMask, noise;
uniform bool mapped;
uniform vec3 radiance;
uniform float scroll;
varying vec2 uv, local;
void main() {
    float mask = mapped ? texture2D(beamMask, uv).r :
                 .94 * exp(-9. * uv.x * uv.x - 19. * pow(abs(uv.y - .5), 2.));
    float intensity = mapped ? texture2D(noise, local / 30. + vec2(-scroll, scroll)).r : .62;
    gl_FragColor = vec4(radiance * intensity * mask, 1.);
}
)glsl", R"glsl(
#version 120
uniform float radius;
varying vec2 uv, local;
void main() {
    vec4 p = gl_Vertex;
    uv = gl_MultiTexCoord0.xy;
    // One camera-facing strip and two rotated around the local X axis.
    vec2 view = gl_ModelViewMatrixInverse[3].yz - p.yz;
    view /= max(length(view), .0001);
    vec2 axis = vec2(-view.y, view.x) * gl_MultiTexCoord0.z + view * gl_MultiTexCoord0.w;
    p.yz += axis * radius * (uv.y * 2. - 1.);
    local = p.xy;
    gl_Position = gl_ModelViewProjectionMatrix * p;
}
)glsl");
        UseProgram(program);
        Uniform1i(GetUniformLocation(program, "mapped"), !data.empty());
        Uniform1i(GetUniformLocation(program, "beamMask"), 0);
        Uniform1i(GetUniformLocation(program, "noise"), 1);
        Uniform1f(GetUniformLocation(program, "radius"), width * .5f);
        auto rgb = color * (2 * alpha);
        Uniform3f(GetUniformLocation(program, "radiance"), rgb.x, rgb.y, rgb.z);
        scroll = GetUniformLocation(program, "scroll");
        UseProgram(0);
        if (!data.empty()) {
            textures[0] = texture(512, 128, GL_LUMINANCE, data.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            textures[1] = texture(256, 256, GL_LUMINANCE, data.data() + 65536);
        }
    }
    ~LaserSight() { glDeleteTextures(2, textures); }
    void draw() const {
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT);
        glDisable(GL_CULL_FACE);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        ActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, textures[1]);
        ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, textures[0]);
        UseProgram(program);
        Uniform1f(scroll, (SDL_GetTicks() % 100000) * .00001f);
        glBegin(GL_QUADS);
        for (int sheet = 0; sheet < 3; ++sheet) {
            float angle = sheet * pi / 3;
            auto vertex = [&](float u, float v) {
                glTexCoord4f(u, v, std::cos(angle), std::sin(angle));
                glVertex3f(origin.x + u * length, origin.y, origin.z);
            };
            vertex(0, 0);
            vertex(1, 0);
            vertex(1, 1);
            vertex(0, 1);
        }
        glEnd();
        UseProgram(0);
        glPopAttrib();
    }
};
} // namespace sa
