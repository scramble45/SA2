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
    explicit Environment(std::string name) {
        std::ifstream data("assets/environment.txt");
        std::string map;
        while (data >> map >> kind >> start >> density >> height >> falloff >> opacity >> fog >>
               bloom >> threshold >> tint >> focus >> radius >> blur >> tone >> contrast >> sharpen >>
               sun)
            if (name == map)
                return;
        throw std::runtime_error("Missing lighting for " + name);
    }
    void atmosphere(float z) const {
        if (!kind) {
            glDisable(GL_FOG);
            return;
        }
        glEnable(GL_FOG);
        GLfloat color[] = {fog.x, fog.y, fog.z, 1};
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogfv(GL_FOG_COLOR, color);
        float d = kind == 1 ? density
                            : density * .001f *
                                  std::exp(std::clamp(falloff * (height - z) * .001f, -2.f, 2.f));
        // Exponential height fog never reaches a solid wall. Match its half
        // distance with fixed-function exponential fog including the clear near range.
        if (kind == 2 && d > 0) {
            float half = start + 1.f / (d * std::max(.001f, opacity));
            glFogi(GL_FOG_MODE, GL_EXP);
            glFogf(GL_FOG_DENSITY, .693147f / half);
            return;
        }
        glFogf(GL_FOG_START, start);
        glFogf(GL_FOG_END, start + std::clamp(1 / std::max(.000001f, d * opacity), 1900.f, 45000.f));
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
                        std::min(limit, bias == 0   ? 8.f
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
        scaled = prefs.mode == 0 && (targetW != screenW || targetH != screenH);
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
struct Post : Program {
    GLuint color = 0, depth = 0;
    int w = 0, h = 0;
    Post() {
        link(R"glsl(
#version 120
uniform sampler2D scene, depth;
uniform vec3 pixel, glow, lens, grade;
uniform float gammaPower, ao, threshold;
float zAt(vec2 uv){ return 2.0/max(0.000002,1.0-texture2D(depth,uv).r); }
void main(){
    vec2 uv=gl_TexCoord[0].xy;
    vec3 rgb=texture2D(scene,uv).rgb;
    if(gammaPower>0.0){
        gl_FragColor=vec4(pow(rgb,vec3(gammaPower)),1.0);
        return;
    }
    float z=zAt(uv);
    float occ=0.0;
    vec3 neighbors=vec3(0.0);
    float radius=clamp(12.0*pixel.z/z,1.0,15.0);
    float coc=smoothstep(lens.x,lens.x+1800.0,z)*lens.y;
    for(int i=0;i<8;i++){
        float theta=float(i)*0.78539816;
        vec2 dir=vec2(cos(theta),sin(theta))*pixel.xy;
        if(ao>0.0 && z<7000.0){
            float dz=z-zAt(uv+dir*radius);
            occ+=smoothstep(1.5,9.0,dz)*(1.0-smoothstep(15.0,75.0,dz));
        }
        neighbors+=texture2D(scene,uv+dir*(1.0+3.0*coc)).rgb;
    }
    neighbors*=0.125;
    vec3 detail=rgb-neighbors;
    rgb=mix(rgb,neighbors,coc)+detail*grade.y*(1.0-coc);
    rgb*=1.0-ao*occ*0.049;
    rgb+=glow*max(neighbors-vec3(threshold),vec3(0.0))*0.21;
    rgb=rgb*(1.0+(grade.x-1.0)*(1.0-rgb));
    gl_FragColor=vec4(rgb,1.0);
}
)glsl");
        glGenTextures(1, &color);
        glGenTextures(1, &depth);
    }
    ~Post() {
        glDeleteTextures(1, &color);
        glDeleteTextures(1, &depth);
    }
    void apply(const Environment *env, int brightness = 50) {
        if (!env && brightness == 50)
            return;
        if (env && prefs.ao && prefs.effect >= 2 && prefs.lighting >= 2)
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
        for (int i = 1; i >= 0; --i) {
            ActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, i ? depth : color);
            if (rect[2] != w || rect[3] != h) {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_DEPTH_COMPONENT24 : GL_RGB8, rect[2], rect[3], 0,
                             i ? GL_DEPTH_COMPONENT : GL_RGB, GL_UNSIGNED_INT, nullptr);
            }
            if (!i || env)
                glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rect[0], rect[1], rect[2], rect[3]);
        }
        w = rect[2];
        h = rect[3];
        UseProgram(program);
        auto loc = [&](const char *key) { return GetUniformLocation(program, key); };
        Uniform1i(loc("scene"), 0);
        Uniform1i(loc("depth"), 1);
        Uniform1f(loc("gammaPower"), env ? 0 : 2.f / (1 + brightness * .02f));
        if (env) {
            float effects = prefs.effect == 0 ? 1 : prefs.effect == 1 ? .55f : 0;
            Vec glow = env->tint * (effects * env->bloom);
            Uniform3f(loc("pixel"), 1.f / w, 1.f / h, w * .5f);
            Uniform3f(loc("glow"), glow.x, glow.y, glow.z);
            Uniform3f(loc("lens"), env->focus + env->radius, effects * env->blur, 0);
            Uniform3f(loc("grade"), prefs.lighting < 2 ? env->tone : 1, effects * env->sharpen, 0);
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
