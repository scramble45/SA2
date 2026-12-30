// Render a black plane at known depths to isolate the actual GLSL scattering result.
#include "render.hpp"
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
int main() {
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
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::cout << "Height fog and depth reconstruction passed\n";
}
