#pragma once
#include "options.hpp"
#include <SDL_opengl.h>
namespace sa {
constexpr float referenceAspect = 16.f / 9;
// FOV is authored horizontally for 16:9. Wider displays reveal the sides,
// preserving vertical scale and the screen-space alignment of world labels.
inline float horizontalTangent(float degrees, float aspect) {
    return std::tan(degrees * pi / 360) * std::max(1.f, aspect / referenceAspect);
}
struct Environment {
    int kind = 0;
    float start, density, height, falloff, opacity;
    Vec fog;
    float bloom, threshold;
    Vec tint;
    float focus, radius, blur, tone, contrast, sharpen;
    Vec sun;
    Vec litFog, oppositeFog;
    float terminator = 1, extinction = 1.e8f;
    // Keep the geometry pass's exact lens and orientation through the actor pass.
    struct Camera {
        Vec up, light;
        float z, tanX, tanY, depthScale, depthBias;
    };
    mutable Camera camera{};
    explicit Environment(std::string name) {
        std::ifstream data("assets/environment.txt");
        std::string map;
        while (data >> map >> kind >> start >> density >> height >> falloff >> opacity >> fog >>
               bloom >> threshold >> tint >> focus >> radius >> blur >> tone >> contrast >> sharpen >>
               sun)
            if (name == map)
                break;
        if (!data || map != name)
            throw std::runtime_error("Missing lighting for " + name);

        // environment.txt carries one FColor. These fields complete the original
        // fog components without changing that file. See tests/test_fog_source.py.
        static constexpr struct {
            const char *map;
            unsigned otherRGB;
            float brightness, otherBrightness, angle;
        } supplements[] = {
            {"3Supply", 0x9ab7f5, 1.3f, 1.7f, 45},   {"ASupply", 0xb0b3bb, 1, 1, 45},
            {"CastleTown", 0xf1f8ff, 3, 5, 30},      {"CrossCounter", 0x000000, 6, 0, 0},
            {"Duo", 0xf5f0d3, 4, 1.3f, 120},         {"First_5min", 0x2d465b, 1.2f, .3f, 155},
            {"Lobby", 0x000000, .4f, 0, 0},          {"MGarden", 0xefc99b, 2.5f, 2, 30},
            {"Mansion", 0x91e6ff, .75f, 1, 45},      {"NigerDelta", 0xd38f5f, 1, 1, 140},
            {"RadarSite", 0x9ab7f5, 2, 2, 70},       {"Salvatore", 0x6b604e, .3f, 1.2f, 145},
            {"StormVill", 0x000000, .7f, 0, 0},      {"WareHouse", 0x000000, .1f, 0, 0},
            {"Waterfall", 0x9ab7f5, 1.5f, 1.7f, 45}, {"WaveDefence", 0xd1b9b1, 8, 6, 90},
        };
        auto linear = [](Vec v) {
            return Vec{std::pow(v.x, 2.2f), std::pow(v.y, 2.2f), std::pow(v.z, 2.2f)};
        };
        litFog = oppositeFog = linear(fog);
        for (const auto &s : supplements) {
            if (name != s.map)
                continue;
            oppositeFog = linear(fog) * s.brightness;
            if (kind == 2) {
                unsigned c = s.otherRGB;
                Vec other = {float(c >> 16), float((c >> 8) & 255), float(c & 255)};
                litFog = linear(other * (1.f / 255)) * s.otherBrightness;
                // Only Salvatore stores the sun-facing color in environment.txt.
                if (name == "Salvatore")
                    std::swap(litFog, oppositeFog);
                // Equal contributions at LightTerminatorAngle.
                terminator = std::log(.5f) / std::log(.5f + .499f * std::cos(s.angle * pi / 180));
            } else if (name == "StormVill")
                extinction = 1.e6f;
            break;
        }
    }
    void atmosphere(float z) const {
        glDisable(GL_FOG);
        GLfloat view[16], projection[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, view);
        glGetFloatv(GL_PROJECTION_MATRIX, projection);
        auto direction = [&](Vec v) {
            return Vec{view[0], view[1], view[2]} * v.x + Vec{view[4], view[5], view[6]} * v.y +
                   Vec{view[8], view[9], view[10]} * v.z;
        };
        const Vec up{0, 0, 1};
        camera = {direction(up),
                  direction(sun.len() > .1f ? sun : up),
                  z,
                  1 / projection[0],
                  1 / projection[5],
                  -.5f * projection[14],
                  -.5f * (1 + projection[10])};
    }
};
inline void mip(GLuint tex, int bias) {
    glBindTexture(GL_TEXTURE_2D, tex);
    GLint width = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, bias, GL_TEXTURE_WIDTH, &width);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, width ? bias : 0);
    static bool filtering = SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic");
    if (filtering) {
        GLfloat limit = 1;
        glGetFloatv(0x84ff, &limit);
        glTexParameterf(GL_TEXTURE_2D, 0x84fe,
                        std::min(limit, bias == 0   ? 16.f
                                        : bias == 1 ? 2.f
                                                    : 1.f));
    }
}
template <class T> T glProc(const char *name) {
    auto proc = SDL_GL_GetProcAddress(name);
    if (!proc)
        throw std::runtime_error(std::string("Missing OpenGL function ") + name);
    return reinterpret_cast<T>(proc);
}
#define GLFUNC(type, name) PFNGL##type##PROC name = glProc<PFNGL##type##PROC>("gl" #name)
// Borderless mode uses a desktop-sized window and an independently selected render size.
struct Canvas {
    GLFUNC(GENFRAMEBUFFERS, GenFramebuffers);
    GLFUNC(DELETEFRAMEBUFFERS, DeleteFramebuffers);
    GLFUNC(BINDFRAMEBUFFER, BindFramebuffer);
    GLFUNC(FRAMEBUFFERTEXTURE2D, FramebufferTexture2D);
    GLFUNC(BLITFRAMEBUFFER, BlitFramebuffer);
    GLFUNC(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus);
    GLuint fbo = 0, color = 0, depth = 0;
    int w = 0, h = 0, screenW = 0, screenH = 0;
    bool scaled = false;
    GLint textureLimit = 0;
    static bool canDouble(int width, int height, int limit) {
        return width <= limit / 2 && height <= limit / 2 && 4LL * width * height <= 3840LL * 2160 * 4;
    }
    ~Canvas() {
        if (fbo)
            DeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &color);
        glDeleteTextures(1, &depth);
    }
    void begin(SDL_Window *win) {
        SDL_GL_GetDrawableSize(win, &screenW, &screenH);
        screenW = std::max(screenW, 1);
        screenH = std::max(screenH, 1);
        // Borderless is displayed at the desktop aspect, even when a lower
        // render resolution was selected. Fit its pixel budget without stretching.
        int targetW = prefs.width, targetH = prefs.height;
        if (screenW * targetH > screenH * targetW)
            targetH = std::max(1, int(std::lround(float(targetW) * screenH / screenW)));
        else
            targetW = std::max(1, int(std::lround(float(targetH) * screenW / screenH)));
        if (prefs.mode != 0) {
            targetW = screenW;
            targetH = screenH;
        }
        if (!textureLimit) {
            GLint viewportLimit[2];
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &textureLimit);
            glGetIntegerv(GL_MAX_VIEWPORT_DIMS, viewportLimit);
            textureLimit = std::min({textureLimit, viewportLimit[0], viewportLimit[1]});
        }
        // A 2:1 linear resolve averages a complete 2x2 footprint, including
        // the first-person weapon and transparent geometry.
        if (prefs.ssaa && canDouble(targetW, targetH, textureLimit)) {
            targetW *= 2;
            targetH *= 2;
        }
        scaled = targetW != screenW || targetH != screenH;
        if (!scaled) {
            glViewport(0, 0, screenW, screenH);
            return;
        }
        if (!fbo)
            GenFramebuffers(1, &fbo);
        BindFramebuffer(GL_FRAMEBUFFER, fbo);
        if (targetW != w || targetH != h) {
            w = targetW;
            h = targetH;
            auto attach = [&](GLuint &id, GLenum which, GLenum format, GLenum external) {
                if (!id)
                    glGenTextures(1, &id);
                glBindTexture(GL_TEXTURE_2D, id);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, external, GL_UNSIGNED_INT, nullptr);
                FramebufferTexture2D(GL_FRAMEBUFFER, which, GL_TEXTURE_2D, id, 0);
            };
            attach(color, GL_COLOR_ATTACHMENT0, GL_RGBA8, GL_RGBA);
            attach(depth, GL_DEPTH_ATTACHMENT, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT);
            if (CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                throw std::runtime_error("Could not allocate the selected render size");
        }
        glViewport(0, 0, w, h);
    }
    float aspect() const { return scaled ? float(w) / h : float(screenW) / screenH; }
    void finish() {
        if (!scaled)
            return;
        BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        BlitFramebuffer(0, 0, w, h, 0, 0, screenW, screenH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        BindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, screenW, screenH);
    }
};
struct Program {
    GLFUNC(CREATESHADER, CreateShader);
    GLFUNC(SHADERSOURCE, ShaderSource);
    GLFUNC(COMPILESHADER, CompileShader);
    GLFUNC(GETSHADERIV, GetShaderiv);
    GLFUNC(GETSHADERINFOLOG, GetShaderInfoLog);
    GLFUNC(CREATEPROGRAM, CreateProgram);
    GLFUNC(ATTACHSHADER, AttachShader);
    GLFUNC(LINKPROGRAM, LinkProgram);
    GLFUNC(GETPROGRAMIV, GetProgramiv);
    GLFUNC(USEPROGRAM, UseProgram);
    GLFUNC(DELETESHADER, DeleteShader);
    GLFUNC(DELETEPROGRAM, DeleteProgram);
    GLFUNC(GETUNIFORMLOCATION, GetUniformLocation);
    GLFUNC(UNIFORM1I, Uniform1i);
    GLFUNC(UNIFORM1F, Uniform1f);
    GLFUNC(UNIFORM3F, Uniform3f);
    GLFUNC(ACTIVETEXTURE, ActiveTexture);
    GLuint program = 0;
    Program() = default;
    Program(const Program &) = delete;
    Program &operator=(const Program &) = delete;
    ~Program() {
        if (program)
            DeleteProgram(program);
    }
    void attach(GLenum type, const char *source) {
        GLuint shader = CreateShader(type);
        ShaderSource(shader, 1, &source, nullptr);
        CompileShader(shader);
        GLint ok = 0;
        GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024] = {};
            GetShaderInfoLog(shader, 1023, nullptr, log);
            DeleteShader(shader);
            throw std::runtime_error(log);
        }
        AttachShader(program, shader);
        DeleteShader(shader);
    }
    void link(const char *fragment, const char *vertex = nullptr) {
        program = CreateProgram();
        if (vertex)
            attach(GL_VERTEX_SHADER, vertex);
        attach(GL_FRAGMENT_SHADER, fragment);
        LinkProgram(program);
        GLint ok = 0;
        GetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok)
            throw std::runtime_error("Could not link scene shader");
    }
};
// Fixed-function GL_COMBINE clips each texture stage to 1 even on a float
// target. Keep the second UV set and cutout alpha, but let the full product
// of the diffuse and baked light reach the post-process pass.
struct BakedLight : Program {
    // SA2Weapon_G400 export 35. Colors in the source are stored as BGRA.
    struct Flash {
        Vec center;
        float start;
        float radius(float now) const { return 800 - 200 * phase(now); }
        float phase(float now) const { return std::clamp((now - start) / .2f, 0.f, 1.f); }
        Vec color(float now) const {
            float t = phase(now);
            return Vec{1, 1, 1 - t * 29 / 255} * (8 - 4 * t);
        }
    };
    std::vector<Flash> flashes;
    float sampleTime = 0;
    GLint count;
    struct Locations {
        GLint pos, color, invRadius;
    };
    static constexpr size_t maxFlashes = 16;
    std::array<Locations, maxFlashes> locations;
    void flash(Vec center, float now) {
        if (flashes.size() >= locations.size())
            flashes.erase(flashes.begin());
        flashes.push_back({center, now});
    }
    void begin(float now) {
        sampleTime = now;
        UseProgram(program);
        flashes.erase(
            std::remove_if(flashes.begin(), flashes.end(),
                           [now](const Flash &f) { return now < f.start || now - f.start >= .2f; }),
            flashes.end());
        Uniform1i(count, int(flashes.size()));
        for (size_t i = 0; i < flashes.size(); ++i) {
            const auto &f = flashes[i];
            auto pos = f.center, color = f.color(now);
            Uniform3f(locations[i].pos, pos.x, pos.y, pos.z);
            Uniform3f(locations[i].color, color.x, color.y, color.z);
            Uniform1f(locations[i].invRadius, 1 / f.radius(now));
        }
    }
    BakedLight() {
        link(R"glsl(
#version 120
uniform sampler2D diffuseMap, lightMap;
uniform int flashCount;
uniform vec3 flashCenter[16], flashColor[16];
uniform float invRadius[16];
varying vec3 worldPos, worldNormal;
void main() {
    vec4 base = texture2D(diffuseMap, gl_TexCoord[0].xy);
    vec3 light = texture2D(lightMap, gl_TexCoord[1].xy).rgb;
    vec3 rgb = 2.0 * base.rgb * light;
    if (flashCount > 0) {
        vec3 normal = normalize(worldNormal);
        vec3 irradiance = vec3(0.);
        for (int i = 0; i < flashCount; i++) {
            vec3 d = (flashCenter[i] - worldPos) * invRadius[i];
            float r2 = dot(d,d);
            float lambert = max(dot(normal,d),0.) * inversesqrt(max(r2,.000001));
            float falloff = max(1. - r2,0.);
            irradiance += flashColor[i] * (lambert * falloff * falloff);
        }
        rgb = pow(pow(rgb,vec3(2.2)) + pow(base.rgb,vec3(2.2)) * irradiance,vec3(1./2.2));
    }
    gl_FragColor = vec4(rgb, base.a);
}
)glsl",
             R"glsl(
#version 120
varying vec3 worldPos, worldNormal;
void main() {
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    gl_TexCoord[1] = gl_MultiTexCoord1;
    worldPos = gl_Vertex.xyz;
    worldNormal = gl_Normal;
}
)glsl");
        UseProgram(program);
        count = GetUniformLocation(program, "flashCount");
        for (size_t i = 0; i < locations.size(); ++i) {
            auto loc = [&](std::string name) {
                return GetUniformLocation(program, (name + "[" + std::to_string(i) + "]").c_str());
            };
            locations[i] = {loc("flashCenter"), loc("flashColor"), loc("invRadius")};
        }
        Uniform1i(GetUniformLocation(program, "diffuseMap"), 0);
        Uniform1i(GetUniformLocation(program, "lightMap"), 1);
        UseProgram(0);
    }
};
struct Post : Program {
    GLFUNC(GENFRAMEBUFFERS, GenFramebuffers);
    GLFUNC(DELETEFRAMEBUFFERS, DeleteFramebuffers);
    GLFUNC(BINDFRAMEBUFFER, BindFramebuffer);
    GLFUNC(FRAMEBUFFERTEXTURE2D, FramebufferTexture2D);
    GLFUNC(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus);
    GLuint color = 0, depth = 0, target = 0;
    GLint destination = 0, viewport[4]{};
    int w = 0, h = 0;
    bool capturing = false, floating = false;
    bool supported = SDL_GL_ExtensionSupported("GL_ARB_texture_float") == SDL_TRUE;
    Post() {
        link(R"glsl(
#version 120
uniform sampler2D scene, depth;
uniform vec3 pixel, glow, lens, grade;
uniform float gammaPower, ao, threshold, backdrop;
uniform vec3 projection, camera, up, sun;
uniform vec3 fogLayer, fogLimits, litFog, oppositeFog;
uniform bool fogOnly, hdr;
float viewDepth(float d) {
    return projection.x / max(1e-7, (1.0 - d) + projection.y);
}
// GlobalShaderCache-PC-D3D-SM3.bin, FOneLayerFogPixelShader and
// TExponentialHeightFogPixelShader. Clear depth is the already painted sky.
vec3 atmosphere(vec3 rgb, vec2 uv, float d, float z) {
    if (projection.z == 0.0 || d >= 1.0 || fogLayer.y <= 0.0)
        return rgb;
    vec3 ray = vec3((uv * 2.0 - 1.0) * camera.xy, -1.0);
    float dz = z * dot(ray, up);
    float amount;
    vec3 scatter = oppositeFog;
    if (projection.z == 1.0) {
        // Fraction of the sight line inside the layer below the height plane.
        float slope = abs(dz) < .001 ? .001 : dz;
        float crossing = clamp(camera.z / slope, 0.0, 1.0);
        float inside = slope > 0.0 ? crossing : 1.0 - crossing;
        float path = max(z - fogLayer.x, 0.0) * inside;
        amount = path >= fogLimits.z ? 1.0 : 1.0 - exp2(-fogLayer.y * path);
    } else {
        float distanceToPoint = z * length(ray);
        float path = max(distanceToPoint - fogLayer.x, 0.0);
        float h = max(-100.0, fogLayer.z * dz);
        // Limit of (1 - 2^-h)/h for a horizontal ray. Avoid cancellation.
        float average = abs(h) < .001 ? .69314718 - .24022651 * h : (1.0 - exp2(-h)) / h;
        amount = min(fogLimits.x, 1.0 - exp2(-fogLayer.y * path * average));
        float facing = .5 + .499 * dot(normalize(ray), sun);
        scatter = mix(oppositeFog, litFog, pow(facing, fogLimits.y));
    }
    if (amount <= 0.0)
        return rgb;
    vec3 linear = pow(max(rgb, vec3(0.0)), vec3(2.2));
    return pow(mix(linear, scatter, amount), vec3(1.0 / 2.2));
}
// The existing textures and fire sprites use display gamma. Recover linear
// intensity for the UE3 filmic curve, keeping the darker portion unmodified.
vec3 toneMap(vec3 color) {
    vec3 c = max(color, vec3(0.0));
    vec3 light = pow(c, vec3(2.2)) * grade.x;
    vec3 filmic = 1.035 * light / (light + vec3(0.187));
    vec3 low = c * (1.0 + (grade.x - 1.0) * (1.0 - c));
    return mix(low, filmic, smoothstep(vec3(0.45), vec3(0.84), c));
}
void main(){
    vec2 uv=gl_TexCoord[0].xy;
    vec3 rgb=texture2D(scene,uv).rgb;
    if(gammaPower>0.0){
        gl_FragColor=vec4(pow(rgb,vec3(gammaPower)),1.0);
        return;
    }
    float d=texture2D(depth,uv).r;
    float z=viewDepth(d);
    if (fogOnly) {
        gl_FragColor=vec4(atmosphere(rgb,uv,d,z),1.0);
        return;
    }
    // The lobby character and text are drawn later, in focus. Sample a
    // disk in screen pixels so the bokeh stays circular on ultrawide.
    if (backdrop > 0.0) {
        vec3 disk = rgb;
        float sampledDepth = d;
        vec2 ray = vec2(1., 0.);
        for (int i = 1; i <= 24; ++i) {
            ray = mat2(-.737369, .67549, -.67549, -.737369) * ray;
            vec2 offset = pixel.xy * ray * sqrt(float(i) / 24.) * backdrop;
            disk += texture2D(scene, uv + offset).rgb;
            if (i <= 8)
                sampledDepth += texture2D(depth, uv + offset * 1.7).r;
        }
        sampledDepth /= 9.;
        rgb = atmosphere(disk / 25.,uv,sampledDepth,viewDepth(sampledDepth));
        rgb += glow * max(rgb - vec3(threshold),vec3(0.0)) * .35;
        gl_FragColor = vec4(hdr ? toneMap(rgb) : rgb, 1.);
        return;
    }
    // Centered first-person radial blur before weapon and HUD compositing.
    if (lens.z > 0.0) {
        vec2 ray = uv - vec2(.5);
        vec2 screen = ray * vec2(pixel.y / pixel.x, 1.0);
        float falloff = min(1.0, length(screen) * 2.0);
        vec2 stepUV = ray * (.01 * lens.z * falloff);
        vec3 streak = rgb;
        for (int tap = 1; tap < 6; ++tap)
            streak += texture2D(scene, uv - float(tap) * stepUV).rgb;
        rgb = mix(rgb, streak / 6.0, .6);
    }
    float occ=0.0;
    vec3 neighbors=vec3(0.0);
    float radius=clamp(12.0*pixel.z/z,1.0,15.0);
    // Keep distant targets legible through the optic, including on ultrawide.
    float field = length((uv - vec2(.5)) * vec2(pixel.y / pixel.x, 1.0));
    float focusMask = 1.0 - grade.z * (1.0 - smoothstep(.27, .43, field));
    float coc=smoothstep(lens.x,lens.x+1800.0,z)*lens.y*focusMask;
    for(int i=0;i<8;i++){
        float theta=float(i)*0.78539816;
        vec2 dir=vec2(cos(theta),sin(theta))*pixel.xy;
        if(ao>0.0 && z<7000.0){
            float dz=z-viewDepth(texture2D(depth,uv+dir*radius).r);
            occ+=smoothstep(1.5,9.0,dz)*(1.0-smoothstep(15.0,75.0,dz));
        }
        neighbors+=texture2D(scene,uv+dir*(1.0+3.0*coc)).rgb;
    }
    neighbors*=0.125;
    vec3 detail=rgb-neighbors;
    // Limit sharpening near high contrast edges to prevent bright outlines.
    rgb=mix(rgb,neighbors,coc)+clamp(detail,vec3(-.12),vec3(.12))*grade.y*(1.0-coc);
    rgb*=1.0-ao*occ*0.049;
    rgb=atmosphere(rgb,uv,d,z);
    rgb+=glow*max(neighbors-vec3(threshold),vec3(0.0))*0.21;
    rgb=hdr ? toneMap(rgb) : rgb*(1.0+(grade.x-1.0)*(1.0-rgb));
    gl_FragColor=vec4(rgb,1.0);
}
)glsl");
        glGenTextures(1, &color);
        glGenTextures(1, &depth);
    }
    ~Post() {
        if (target)
            DeleteFramebuffers(1, &target);
        glDeleteTextures(1, &color);
        glDeleteTextures(1, &depth);
    }
    void allocate(int width, int height, bool useFloat) {
        if (width == w && height == h && floating == useFloat)
            return;
        w = width;
        h = height;
        floating = useFloat;
        GLint previous;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        for (auto id : {color, depth}) {
            glBindTexture(GL_TEXTURE_2D, id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            if (id == depth)
                glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT,
                             GL_UNSIGNED_INT, nullptr);
            else
                glTexImage2D(GL_TEXTURE_2D, 0, useFloat ? GL_RGBA16F : GL_RGB8, w, h, 0, GL_RGBA,
                             useFloat ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
        }
        glBindTexture(GL_TEXTURE_2D, previous);
    }
    // Render straight into the post-process textures. The output may itself
    // be a scaled borderless framebuffer or a letterboxed menu viewport.
    void beginScene() {
        if (prefs.lighting >= 2 || !supported)
            return;
        glGetIntegerv(GL_VIEWPORT, viewport);
        if (viewport[2] <= 0 || viewport[3] <= 0)
            return;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &destination);
        bool resize = !target || !floating || w != viewport[2] || h != viewport[3];
        if (!target)
            GenFramebuffers(1, &target);
        BindFramebuffer(GL_FRAMEBUFFER, target);
        if (resize) {
            allocate(viewport[2], viewport[3], true);
            FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
            FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
            if (CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                supported = false;
                BindFramebuffer(GL_FRAMEBUFFER, destination);
                return;
            }
        }
        glViewport(0, 0, w, h);
        capturing = true;
    }
    void apply(const Environment *env, int brightness = 50, bool firing = false, float ads = 0, bool lobby = false) {
        const bool hdr = capturing;
        if (hdr) {
            BindFramebuffer(GL_FRAMEBUFFER, destination);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            capturing = false;
        }
        if (!env && brightness == 50)
            return;
        bool fogOnly = prefs.ao && prefs.effect >= 2 && prefs.lighting >= 2;
        if (env && !env->kind && fogOnly)
            return;
        GLint rect[4];
        glGetIntegerv(GL_VIEWPORT, rect);
        if (rect[2] <= 0 || rect[3] <= 0)
            return;
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        if (!hdr)
            allocate(rect[2], rect[3], !env && floating);
        for (int i = 1; i >= 0; --i) {
            ActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, i ? depth : color);
            if (!hdr && (!i || env))
                glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rect[0], rect[1], rect[2], rect[3]);
        }
        UseProgram(program);
        auto loc = [&](const char *key) { return GetUniformLocation(program, key); };
        Uniform1i(loc("scene"), 0);
        Uniform1i(loc("depth"), 1);
        Uniform1i(loc("hdr"), hdr);
        Uniform1f(loc("gammaPower"), env ? 0 : 2.f / (1 + brightness * .02f));
        if (env) {
            const auto &cam = env->camera;
            float k = env->falloff * .001f, height = env->height - cam.z;
            float density =
                env->kind == 2 ? env->density * .001f * std::exp2(std::clamp(k * height, -100.f, 100.f))
                               : -std::log1p(-env->density) / std::log(2.f);
            Uniform1i(loc("fogOnly"), fogOnly);
            Uniform3f(loc("projection"), cam.depthScale, cam.depthBias, env->kind);
            Uniform3f(loc("camera"), cam.tanX, cam.tanY, height);
            Uniform3f(loc("up"), cam.up.x, cam.up.y, cam.up.z);
            Uniform3f(loc("sun"), cam.light.x, cam.light.y, cam.light.z);
            Uniform3f(loc("fogLayer"), env->start, density, k);
            Uniform3f(loc("fogLimits"), env->opacity, env->terminator, env->extinction);
            Uniform3f(loc("litFog"), env->litFog.x, env->litFog.y, env->litFog.z);
            Uniform3f(loc("oppositeFog"), env->oppositeFog.x, env->oppositeFog.y, env->oppositeFog.z);
            float effects = prefs.effect == 0 ? 1 : prefs.effect == 1 ? .55f : 0;
            float radius = prefs.effect == 0 ? 13.f : prefs.effect == 1 ? 10.f : 0.f;
            Uniform1f(loc("backdrop"), lobby ? radius * (h / 1080.f) : 0.f);
            Vec glow = env->tint * (effects * env->bloom);
            Uniform3f(loc("pixel"), 1.f / w, 1.f / h, w * .5f / cam.tanX);
            Uniform3f(loc("glow"), glow.x, glow.y, glow.z);
            Uniform3f(loc("lens"), env->focus + env->radius, effects * env->blur,
                      firing && prefs.effect < 2 ? .7f : 0.f);
            Uniform3f(loc("grade"), prefs.lighting < 2 ? env->tone : 1, effects * env->sharpen, ads);
            Uniform1f(loc("threshold"), env->threshold * .75f);
            Uniform1f(loc("ao"), prefs.ao ? 0 : 1);
        }
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glBegin(GL_QUADS);
        for (auto v : {Size{0, 0}, Size{1, 0}, Size{1, 1}, Size{0, 1}}) {
            glTexCoord2f(v.first, v.second);
            glVertex2f(2 * v.first - 1, 2 * v.second - 1);
        }
        glEnd();
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        UseProgram(0);
        glPopAttrib();
    }
};
#undef GLFUNC
} // namespace sa
