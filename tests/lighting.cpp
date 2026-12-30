// Render a black plane at known depths to isolate the actual GLSL scattering result.
#include "particles.hpp"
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
int main(int, char **) {
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    auto window = SDL_CreateWindow("Lighting", 0, 0, 65, 65, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    assert(window);
    auto context = SDL_GL_CreateContext(window);
    assert(context);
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
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::cout << "Height fog, depth reconstruction and local fire lighting passed\n";
    return 0;
}
