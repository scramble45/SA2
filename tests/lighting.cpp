// Render a black plane at known depths to isolate the actual GLSL scattering result.
#include "particles.hpp"
#include "water.hpp"
#include "optics.hpp"
#include <cassert>
using namespace sa;

static Vec sample(int y = 32) {
    float pixel[3];
    glReadPixels(32, y, 1, 1, GL_RGB, GL_FLOAT, pixel);
    assert(glGetError() == GL_NO_ERROR);
    return {pixel[0], pixel[1], pixel[2]};
}
static void plane(Post &post, Environment &env, float eye, float distance, double nearPlane = 2) {
    constexpr double farPlane = 1000000;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-nearPlane, nearPlane, -nearPlane, nearPlane, nearPlane, farPlane);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0); // world Z points up
    glClearDepth(farPlane * (1 - nearPlane / distance) / (farPlane - nearPlane));
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    env.atmosphere(eye);
    post.apply(&env);
}
static void testOptics() {
    using O = Optics;
    assert(O::identify("TRG21/weapon", 5, 324) == O::Scope);
    assert(O::identify("TRG21/weapon", 6, 270) == O::Scope);
    assert(O::identify("TRG21/weapon", 6, 264) == O::None);
    assert(O::identify("primaries/PSG1/weapon", 4, 216) == O::PSG);
    assert(O::identify("primaries/SSG69/held", 5, 54) == O::SSG);
    assert(O::identify("primaries/WinchesterM73/weapon", 5, 270) == O::Scope);
    assert(O::identify("primaries/Dragunov/held", 4, 270) == O::Scope);
    assert(O::identify("primaries/M870/weapon", 4, 270) == O::None);
    O glass("assets/");
    O fallback("assets/missing/");
    assert(fallback.centers.empty());
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    Vertex triangle[] = {{{-1,-1,-.9f},{0,0,1},0,0}, {{3,-1,-.9f},{0,0,1},2,0},
                         {{-1,3,-.9f},{0,0,1},0,2}};
    auto pixels = [&](Optics &o, float yaw) {
        glLoadIdentity();
        glRotatef(yaw,0,1,0);
        o.camera();
        glLoadIdentity();
        glClear(GL_COLOR_BUFFER_BIT);
        o.draw(O::Scope, triangle, 3);
        std::array<unsigned char, 64*64*3> rgb{};
        glReadPixels(0,0,64,64,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
        assert(glGetError() == GL_NO_ERROR);
        return rgb;
    };
    assert(pixels(fallback, 0) != pixels(fallback, 90));
    if (!glass.centers.empty()) {
        glass.eye = glass.centers.front();
        auto initial = pixels(glass, 0);
        assert(initial != pixels(glass, 90));
        assert(initial == pixels(glass, 0));
        glass.eye = glass.centers.back();
        assert(initial != pixels(glass, 0));
    }
    for (auto optic : {O::Open, O::Reflex}) {
        glClear(GL_COLOR_BUFFER_BIT);
        glass.draw(optic, triangle, 3, 1);
        auto dot = sample();
        assert(dot.x > .85f && dot.y < .4f && dot.z < .15f);
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
}

static void testFireLights() {
    FireLights lights;
    FireLights::Light light{};
    light.center = {0, 0, -70};
    light.radius = 60;
    light.falloff = 2;
    light.color = {1, .25f, .03f};
    light.curve = {1, 0};
    for (Vec p : {Vec{-100, -100, -100}, Vec{100, -100, -100}, Vec{0, 100, -100}})
        light.triangles.push_back({p, {0, 0, 1}, {}});
    lights.lights.push_back(light);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    GLfloat m[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, m);
    glClearDepth(1);
    glEnable(GL_DEPTH_TEST);
    for (int i = 0; i < 3; ++i) {
        prefs.preset(i == 2 ? 2 : 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glColor3f(.4f, .4f, .4f);
        glBegin(GL_TRIANGLES);
        for (const auto &v : light.triangles)
            glVertex3f(v.position.x, v.position.y, v.position.z);
        // Nearer geometry occludes the selected receiver at the center.
        glVertex3f(-10, -10, -80);
        glVertex3f(10, -10, -80);
        glVertex3f(0, 10, -80);
        glEnd();
        Vec center = sample(), point = sample(39), edge = sample(6);
        lights.draw(i == 1 ? 1.f / 60 : 0, m);
        assert((sample() - center).len() == 0 && (sample(6) - edge).len() == 0);
        auto change = sample(39) - point;
        if (i == 0)
            assert(change.x > change.y && change.y > change.z && change.z >= 0);
        else
            assert(change.len() == 0);
    }
    std::istringstream old("");
    lights.load(old, "assets/");
    assert(lights.lights.empty());
    std::istringstream mismatch("FL01 1 1619 0 0 0 250 2 1 .2 .1 0 0 1 1 1 4 3 0");
    lights.load(mismatch, "assets/maps/Mansion/");
    assert(lights.lights.empty());
}
static void testReflections(Water &water, GLuint atlas) {
    // An eye-level colored panel can only affect the pool by reflection.
    // Camera faces +Y at Z=0. Pixel (32,24) sees the plane at Y=81, then
    // its reflected ray reaches the center of the panel around Y=160.
    water.surfaces.resize(1);
    auto &pool = water.surfaces.front();
    pool.material.cascade = 0;
    pool.material.opacity = .9f;
    pool.vertices.clear();
    for (Vec pos : {Vec{-200, 20, -20}, Vec{200, 20, -20}, Vec{200, 200, -20},
                    Vec{-200, 20, -20}, Vec{200, 200, -20}, Vec{-200, 200, -20}})
        pool.vertices.push_back({pos, {0, 0, 1}, {}});
    auto &wave = water.waves[pool.material.wave];
    glDeleteTextures(1, &wave);
    unsigned char flat[] = {128, 128, 0, 128};
    wave = texture(1, 1, GL_RGBA, flat);

    Post post;
    prefs.preset(0);
    post.beginScene();
    assert(post.capturing);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-2, 2, -2, 2, 2, 1000000);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);
    auto panel = [&](float distance, bool red, bool writesDepth = true) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDepthMask(writesDepth);
        glColor3f(red, !red, 0);
        glBegin(GL_QUADS);
        glVertex3f(-80, distance, -distance * .09f);
        glVertex3f(80, distance, -distance * .09f);
        glVertex3f(80, distance, distance * .06f);
        glVertex3f(-80, distance, distance * .06f);
        glEnd();
        glDepthMask(GL_TRUE);
        assert(sample(24).len() == 0 && sample().len() > .9f);
        water.draw(atlas, {0, 0, 1}, 0);
        GLint active;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &active);
        assert(GLuint(active) == post.target);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &active);
        assert(GLuint(active) == post.target);
        return sample(24);
    };
    assert(water.poolInView());
    glPushMatrix();
    glRotatef(180, 0, 0, 1);
    assert(!water.poolInView());
    glPopMatrix();
    prefs.effect = 1;
    auto base = panel(160, true);
    assert(!water.scene.fbo);
    prefs.effect = 0;
    auto red = panel(160, true), green = panel(160, false);
    assert(water.scene.width == 65 && water.scene.height == 65);
    assert(red.x > green.x + .2f && green.y > red.y + .2f && std::abs(red.z - green.z) < .001f);
    // A foreground silhouette, sky without depth writes and a ray above
    // the panel must all retain the authored cubemap.
    for (Vec miss : {panel(40, true), panel(160, false, false), panel(360, false)})
        assert((miss - base).len() < .001f);
    // Letterboxed and resized views preserve both the origin and scissor state.
    glViewport(3, 4, 59, 57);
    glEnable(GL_SCISSOR_TEST);
    glScissor(3, 4, 59, 57);
    red = panel(160, true);
    green = panel(160, false);
    assert(water.scene.width == 59 && water.scene.height == 57);
    assert(red.x > green.x + .2f && green.y > red.y + .2f && glIsEnabled(GL_SCISSOR_TEST));
    glDisable(GL_SCISSOR_TEST);
    post.apply(nullptr);
    glColor3f(1, 1, 1);
}
static void testWater() {
    Water empty;
    empty.load("assets/maps/Salvatore/");
    assert(empty.surfaces.empty() && !empty.shader.program);
    for (auto [map, count] : std::map<std::string, size_t>{{"Mansion", 7},
                                                           {"StormVill", 3},
                                                           {"NigerDelta", 5},
                                                           {"CastleTown", 7},
                                                           {"First_5min", 1},
                                                           {"Waterfall", 9},
                                                           {"MGarden", 1}}) {
        std::string path = "assets/maps/" + map + "/";
        Water water;
        water.load(path);
        assert(water.surfaces.size() == count);
        std::ifstream geometry(path + "warehouse.bin", std::ios::binary);
        auto &parts = water.surfaces;
        // Pass contiguous sections together, just as in a mixed WH02 draw batch.
        for (size_t i = 0; i < count;) {
            size_t j = i;
            const auto &last = parts[i].material;
            while (j + 1 < count && parts[j + 1].material.offset + 40 * parts[j + 1].material.count ==
                                        parts[j].material.offset)
                ++j;
            unsigned offset = parts[j].material.offset;
            std::vector<float> data((last.offset - offset) / 4 + last.count * 10);
            if (!i) {
                // Wrong map version must retain the original mesh in the regular pass.
                water.capture(offset, data);
                assert(data.size() == (last.offset - offset) / 4 + last.count * 10);
            }
            readBytes(geometry.seekg(offset), data.data(), data.size() * 4);
            water.capture(offset, data);
            assert(data.empty());
            i = j + 1;
        }
        for (auto &part : parts)
            assert(part.vertices.size() == part.material.count);
        if (map != "Mansion")
            continue;
        // View the pool by the stepping stones. The water must be translucent,
        // animate over time and be occluded by nearer geometry.
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(-128, 128, -128, 128, 2, 1000);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(-4330, 2140, -280);
        unsigned char pixel[] = {128, 128, 128, 255};
        GLuint atlas = texture(1, 1, GL_RGBA, pixel);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        auto draw = [&](float seconds, float backdrop, double depth) {
            glClearDepth(depth);
            glClearColor(backdrop, backdrop, backdrop, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            water.draw(atlas, {0, 0, 1}, seconds);
            GLint unit, program;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            assert(unit == GL_TEXTURE0 && !program && !glIsEnabled(GL_BLEND));
            std::array<unsigned char, 65 * 65 * 4> frame;
            glReadPixels(0, 0, 65, 65, GL_RGBA, GL_UNSIGNED_BYTE, frame.data());
            assert(glGetError() == GL_NO_ERROR);
            return frame;
        };
        auto first = draw(0, 0, 1);
        assert(sample().len() > .1f);
        auto animated = draw(1.5f, 0, 1);
        assert(animated != first && draw(0, 0, 1) == first);
        assert(draw(0, 1, 1) != first);
        draw(0, 0, 0);
        assert(sample().len() == 0);
        glClearDepth(1);
        testReflections(water, atlas);
        glDeleteTextures(1, &atlas);
    }
}
static void testHighlights() {
    Post post;
    BakedLight shader;
    Environment env("Duo");
    prefs.preset(0);
    env.kind = 0;
    env.bloom = env.blur = env.sharpen = 0;
    env.tone = 1;
    glViewport(3, 5, 58, 54);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-1, 1, -1, 1, 1, 100);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0, 0, -3);
    env.atmosphere(0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearDepth(1);
    post.beginScene();
    assert(post.capturing && post.w == 58 && post.h == 54);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    GLuint textures[2];
    glGenTextures(2, textures);
    const unsigned char data[2][4] = {{255, 170, 68, 255}, {192, 192, 192, 255}};
    for (int i : {1, 0}) {
        shader.ActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data[i]);
    }
    shader.UseProgram(shader.program);
    glRectf(-1, -1, 1, 1);
    shader.UseProgram(0);
    glDeleteTextures(2, textures);
    auto hdr = sample();
    assert(hdr.x > 1.5f && hdr.y > 1 && std::abs(hdr.z - .402f) < .002f);
    post.apply(&env);
    GLint rect[4], target;
    glGetIntegerv(GL_VIEWPORT, rect);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    assert(!target && rect[0] == 3 && rect[1] == 5 && rect[2] == 58 && rect[3] == 54);
    auto filmic = [](float x) {
        float linear = std::pow(x, 2.2f);
        return 1.035f * linear / (linear + .187f);
    };
    auto ldr = sample();
    assert(std::abs(ldr.x - filmic(hdr.x)) < .005f && std::abs(ldr.y - filmic(hdr.y)) < .005f);
    assert(std::abs(ldr.z - hdr.z) < .005f);
    post.apply(nullptr, 65);
    assert(sample().z > ldr.z);
    glViewport(0, 0, 65, 65);
    prefs.preset(3);
    post.beginScene();
    assert(!post.capturing);
    prefs.preset(0);
    post.beginScene();
    assert(post.capturing && post.w == 65 && post.h == 65);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    post.apply(&env);
    post.supported = false;
    post.beginScene();
    assert(!post.capturing);
    post.apply(&env);
    assert(!post.floating && glGetError() == GL_NO_ERROR);
}
int main(int, char **) {
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    auto window = SDL_CreateWindow("Lighting", 0, 0, 65, 65, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    assert(window);
    auto context = SDL_GL_CreateContext(window);
    assert(context);
    {
        Canvas canvas;
        prefs.mode = 1;
        prefs.ssaa = 1;
        assert(!Canvas::canDouble(4096, 2160, 16384));
        assert(!Canvas::canDouble(3440, 1440, 4096));
        assert(Canvas::canDouble(3440, 1440, 8192));
        canvas.begin(window);
        assert(canvas.scaled && canvas.w == 130 && canvas.h == 130);
        glClearColor(.25f, .5f, .75f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        canvas.finish();
        assert((sample() - Vec{.25f, .5f, .75f}).len() < .01f);
        glClearColor(0, 0, 0, 0);
        prefs.ssaa = 0;
        canvas.begin(window);
        assert(!canvas.scaled);
    }
    {
        Post post;
        prefs.preset(3);
        Environment warehouse("WareHouse");
        plane(post, warehouse, 1200, 1900);
        assert(sample().len() == 0);
        plane(post, warehouse, 1200, 5000);
        auto center = sample();
        float scatter = 1 - std::pow(1 - warehouse.density, 3000.f);
        auto expected = warehouse.fog * std::pow(.1f * scatter, 1 / 2.2f);
        assert((center - expected).len() < .008f);
        assert(sample(60).len() < center.len() * .5f);
        plane(post, warehouse, 1900, 5000);
        assert(sample().len() == 0 && sample(4).len() > .1f);
        plane(post, warehouse, 1200, 1000000);
        assert(sample().len() == 0); // sky with no depth writes
        Environment lobby("Lobby");
        plane(post, lobby, 1253, 4100);
        auto reference = sample();
        plane(post, lobby, 1253, 4100, 105);
        assert((sample() - reference).len() < .006f);
        Environment mist("Mansion");
        mist.litFog = mist.oppositeFog = {1, 1, 1};
        plane(post, mist, mist.height, 800);
        assert(sample().len() == 0);
        plane(post, mist, mist.height, 10000);
        assert(sample(4).x > sample().x && sample().x > sample(60).x);
        plane(post, mist, mist.height, 300000);
        assert(std::abs(sample().x - std::pow(mist.opacity, 1 / 2.2f)) < .006f);
        mist.litFog = {1, 0, 0};
        mist.oppositeFog = {0, 0, 1};
        mist.sun = {0, 1, 0};
        for (int preset = 0; preset < 4; ++preset) {
            prefs.preset(preset);
            plane(post, mist, mist.height, 10000);
            assert(sample().x > .1f && sample().x > sample().z);
        }
        mist.sun = {0, -1, 0};
        plane(post, mist, mist.height, 10000);
        assert(sample().z > sample().x);
        testFireLights();
        testWater();
        testHighlights();
        testOptics();
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::cout << "Height fog, depth reconstruction, animated water, reflections and local fire lighting passed\n";
    return 0;
}
