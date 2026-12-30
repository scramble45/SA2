#pragma once
#include "light_volume.hpp"
#include "ragdoll.hpp"
#include "sprite.hpp"

namespace sa {
// The original diffuse UV set also addresses the normal and specular maps.
struct FaceProgram : Program {
    // Scoped to a sampled mesh draw on the render thread.
    inline static thread_local FaceProgram *environment = nullptr;
    GLint metalLoc, reflectionLoc, eyeLoc, hairLoc, detailLoc, muzzleLoc, sunLoc, coeffLoc, axesLoc;
    PFNGLUNIFORM3FVPROC Uniform3fv = glProc<PFNGLUNIFORM3FVPROC>("glUniform3fv");
    FaceProgram() {
        link(R"glsl(
#version 120
uniform sampler2D baseMap, detailMap, reflectionMap;
uniform bool eye, hair, detailed, muzzle, volume, metal, coloredMetal;
uniform vec3 sh[9], axes[3], sun;
vec3 indirect(vec3 n) {
    vec3 w = vec3(dot(n,axes[0]), dot(n,axes[1]), dot(n,axes[2]));
    return sh[0] + sh[1]*w.x + sh[2]*w.y + sh[3]*w.z
         + sh[4]*w.x*w.x + sh[5]*w.y*w.y + sh[6]*w.x*w.y
         + sh[7]*w.y*w.z + sh[8]*w.z*w.x;
}
varying vec3 point, normal;
varying vec2 uv;
void main() {
    vec4 material = detailed ? texture2D(detailMap, uv) : vec4(0.);
    vec4 texel = texture2D(baseMap, uv);
    vec3 base = texel.rgb;
    vec3 n = normalize(normal);
    // Rebuild the tangent frame from the current deformed surface. Preserve
    // handedness on mirrored UV islands.
    vec3 dp1 = dFdx(point), dp2 = dFdy(point);
    vec2 st1 = dFdx(uv), st2 = dFdy(uv);
    vec3 t = cross(dp2, n) * st1.x + cross(n, dp1) * st2.x;
    vec3 b = cross(dp2, n) * st1.y + cross(n, dp1) * st2.y;
    float len2 = max(dot(t,t), dot(b,b));
    if (detailed && len2 > 1e-20) {
        vec2 xy = material.rg * 2.0 - 1.0;
        n = normalize(n + (t * xy.x + b * xy.y) * inversesqrt(len2) * (eye ? 0.28 : 0.65));
    }
    vec3 v = normalize(-point);
    vec3 strand = vec3(0.);
    if (hair) {
        // Preserve coverage on back-facing cards. The blue channel encodes
        // the tilt of each lock from the V axis of the original diffuse map.
        if (dot(n, v) < 0.) n = -n;
        vec3 direction = cross(n, t - b * (material.b * 2. - 1.));
        strand = direction * inversesqrt(max(dot(direction, direction), 1e-22));
    }
    vec3 light = gl_LightModel.ambient.rgb * 0.92;
    vec3 highlight = vec3(0.);
    float glint = 0.;
    for (int i = 0; i < 3; ++i) {
        int slot = i == 0 ? 0 : i + 5;
        vec3 direct = gl_LightSource[slot].diffuse.rgb;
        vec3 l = normalize(gl_LightSource[slot].position.xyz);
        float facing = max(0.0, dot(n, normalize(l + v)));
        light += direct * (0.12 + 0.39 * max(0.0, dot(l, n)));
        if (hair) {
            // A narrow, near-white reflection and a wider, tinted secondary
            // lobe run across the fibres as the head turns under the light.
            float tangent = dot(strand, normalize(l + v));
            float across = clamp(1. - tangent * tangent, 0., 1.);
            float primary = pow(across, 42.);
            float secondary = pow(across, 9.);
            highlight += direct * facing * (.34 * primary + .48 * secondary * base);
        } else {
            highlight += direct * pow(facing, metal ? mix(18., 110., material.b) : 22.0);
        }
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
    if (volume) {
        vec3 linear = max(indirect(n), vec3(0.));
        linear += sun * max(0., dot(n, normalize(gl_LightSource[0].position.xyz)));
        light = pow(linear + flash, vec3(1./2.2));
        if (muzzle) {
            vec3 ray = gl_LightSource[1].position.xyz - point;
            float d2 = dot(ray, ray);
            float cosine = max(dot(n, ray), 0.) * inversesqrt(max(d2, .00001));
            light += gl_LightSource[1].diffuse.rgb * cosine /
                     (1. + gl_LightSource[1].quadraticAttenuation * d2);
        }
    } else if (flash.r > 0.) {
        // Combine in linear space, then match the fixed-function diffuse
        // ceiling on the adjacent neck, arms and hair.
        vec3 combined = pow(pow(light, vec3(2.2)) + flash, vec3(1./2.2));
        light = max(light, min(combined, vec3(1.)));
    }
    vec3 result = base * light;
    if (metal) {
        // Broad reflection from overhead illumination and a grazing rim.
        float rim = pow(1. - clamp(dot(n, v), 0., 1.), 4.);
        vec3 reflection = reflect(-v, n);
        float sky = smoothstep(-.4, .85, reflection.y);
        vec3 fill = clamp(light, vec3(.18), vec3(1.25));
        vec3 sheen = vec3(.82, .9, 1.) * (.08 + .26 * sky + .45 * rim);
        if (coloredMetal) {
            // Evolution uses coloured specular reflectance on the metal
            // trim. Keep the environment reflection under grazing light.
            vec3 reflectance = texture2D(reflectionMap, uv).rgb;
            vec3 environment = (.16 + .32 * sky + .45 * rim) * sqrt(fill);
            result += reflectance * (environment + .62 * highlight);
        } else {
            result += material.a * (sheen * fill + .62 * highlight);
        }
    } else if (hair) {
        float rim = pow(1. - clamp(dot(n, v), 0., 1.), 3.);
        vec3 edge = vec3(.78, .88, 1.) * min(light, vec3(1.)) * (.18 * rim);
        result += material.a * (highlight + edge);
    } else if (eye) {
        result += vec3((0.45 + 0.55 * material.a) * glint);
    } else {
        result += highlight * material.a * 0.17;
    }
    gl_FragColor = vec4(result, texel.a);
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
        Uniform1i(GetUniformLocation(program, "reflectionMap"), 2);
        metalLoc = GetUniformLocation(program, "metal");
        reflectionLoc = GetUniformLocation(program, "coloredMetal");
        eyeLoc = GetUniformLocation(program, "eye");
        hairLoc = GetUniformLocation(program, "hair");
        detailLoc = GetUniformLocation(program, "detailed");
        muzzleLoc = GetUniformLocation(program, "muzzle");
        sunLoc = GetUniformLocation(program, "sun");
        coeffLoc = GetUniformLocation(program, "sh[0]");
        axesLoc = GetUniformLocation(program, "axes[0]");
        UseProgram(0);
    }
    void setVolume(const LightVolume::Lighting &sample, const std::array<Vec, 3> &axes) {
        static_assert(sizeof(Vec) == 3 * sizeof(float));
        UseProgram(program);
        Uniform1i(GetUniformLocation(program, "volume"), 1);
        Uniform3fv(coeffLoc, 9, &sample.indirect.c[0].x);
        Uniform3fv(axesLoc, 3, &axes[0].x);
        Uniform3fv(sunLoc, 1, &sample.sunlight.x);
        UseProgram(0);
    }
    void begin(GLuint texture, bool eyes, bool metal = false, bool hair = false, GLuint reflection = 0) {
        UseProgram(program);
        Uniform1i(metalLoc, metal && texture);
        if (metal) {
            Uniform1i(reflectionLoc, reflection != 0);
            if (reflection) {
                ActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, reflection);
                ActiveTexture(GL_TEXTURE0);
            }
        }
        Uniform1i(eyeLoc, eyes);
        Uniform1i(hairLoc, hair && texture);
        Uniform1i(detailLoc, texture != 0);
        Uniform1i(muzzleLoc, glIsEnabled(GL_LIGHT1));
        if (!texture)
            return;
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
