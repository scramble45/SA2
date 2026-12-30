#pragma once
#include "ragdoll.hpp"
#include "sprite.hpp"

namespace sa {
// The original diffuse UV set also addresses the normal and specular maps.
struct FaceProgram : Program {
    FaceProgram() {
        link(R"glsl(
#version 120
uniform sampler2D baseMap, detailMap;
uniform bool eye;
varying vec3 point, normal;
varying vec2 uv;
void main() {
    vec4 material = texture2D(detailMap, uv);
    vec3 base = texture2D(baseMap, uv).rgb;
    vec3 n = normalize(normal);
    // Rebuild the tangent frame from the current deformed surface. Preserve
    // handedness on mirrored UV islands.
    vec3 dp1 = dFdx(point), dp2 = dFdy(point);
    vec2 st1 = dFdx(uv), st2 = dFdy(uv);
    vec3 t = cross(dp2, n) * st1.x + cross(n, dp1) * st2.x;
    vec3 b = cross(dp2, n) * st1.y + cross(n, dp1) * st2.y;
    float len2 = max(dot(t,t), dot(b,b));
    if (len2 > 1e-20) {
        vec2 xy = material.rg * 2.0 - 1.0;
        n = normalize(n + (t * xy.x + b * xy.y) * inversesqrt(len2) * (eye ? 0.28 : 0.65));
    }
    vec3 v = normalize(-point);
    vec3 light = gl_LightModel.ambient.rgb * 0.92;
    vec3 highlight = vec3(0.);
    float glint = 0.;
    for (int i = 0; i < 3; ++i) {
        int slot = i == 0 ? 0 : i + 5;
        vec3 direct = gl_LightSource[slot].diffuse.rgb;
        vec3 l = normalize(gl_LightSource[slot].position.xyz);
        float facing = max(0.0, dot(n, normalize(l + v)));
        light += direct * (0.12 + 0.39 * max(0.0, dot(l, n)));
        highlight += direct * pow(facing, 22.0);
        glint = max(glint, min(1., length(direct) * 2.) * pow(facing, 140.0));
    }
    vec3 flash = vec3(0.);
    for (int i = 2; i < 6; ++i) {
        vec3 energy = gl_LightSource[i].diffuse.rgb;
        if (energy.r > 0.) {
            vec3 ray = gl_LightSource[i].position.xyz - point;
            float facingLight = max(dot(n, ray), 0.) * inversesqrt(max(dot(ray, ray), .00001));
            flash += (pow(energy + vec3(1.), vec3(2.2)) - vec3(1.)) * facingLight;
        }
    }
    if (flash.r > 0.) {
        // Combine in linear space, then match the fixed-function diffuse
        // ceiling on the adjacent neck, arms and hair.
        vec3 combined = pow(pow(light, vec3(2.2)) + flash, vec3(1./2.2));
        light = max(light, min(combined, vec3(1.)));
    }
    vec3 result = base * light;
    if (eye) {
        result += vec3((0.45 + 0.55 * material.a) * glint);
    } else {
        result += highlight * material.a * 0.17;
    }
    gl_FragColor = vec4(result, 1.0);
}
)glsl",
             R"glsl(
#version 120
varying vec3 point, normal;
varying vec2 uv;
void main() {
    gl_Position = ftransform();
    point = (gl_ModelViewMatrix * gl_Vertex).xyz;
    normal = gl_NormalMatrix * gl_Normal;
    uv = gl_MultiTexCoord0.xy;
}
)glsl");
        UseProgram(program);
        Uniform1i(GetUniformLocation(program, "baseMap"), 0);
        Uniform1i(GetUniformLocation(program, "detailMap"), 1);
        UseProgram(0);
    }
    void begin(GLuint texture, bool eyes) {
        UseProgram(program);
        Uniform1i(GetUniformLocation(program, "eye"), eyes);
        ActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texture);
        ActiveTexture(GL_TEXTURE0);
    }
};

// Join only corners that shared both position and smooth normal in the original
// mesh. UV seams stay smooth while explicitly split hard edges remain sharp.
struct SmoothNormals {
    std::vector<unsigned> group;
    std::vector<Vec> sums;
    void prepare(const std::vector<Vertex> &vertices) {
        std::map<std::array<float, 6>, unsigned> indices;
        group.reserve(vertices.size());
        for (auto &v : vertices) {
            std::array<float, 6> key = {v.pos.x, v.pos.y, v.pos.z, v.norm.x, v.norm.y, v.norm.z};
            group.push_back(indices.try_emplace(key, indices.size()).first->second);
        }
        sums.resize(indices.size());
    }
    void apply(std::vector<Vertex> &vertices) {
        std::fill(sums.begin(), sums.end(), Vec{});
        for (size_t i = 0; i < vertices.size(); i += 3) {
            auto n =
                cross(vertices[i + 1].pos - vertices[i].pos, vertices[i + 2].pos - vertices[i].pos);
            for (size_t j = i; j < i + 3; j++)
                sums[group[j]] = sums[group[j]] + n;
        }
        for (auto &n : sums)
            n = n.unit();
        for (size_t j = 0; j < vertices.size(); j++)
            vertices[j].norm = sums[group[j]];
    }
};
} // namespace sa
