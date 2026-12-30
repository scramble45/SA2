#include "options.hpp"
#include <cassert>
using namespace sa;
int main() {
    SDL_setenv("SA2_SETTINGS", "build/test-settings.ini", 1);
    Options initial;
    assert(initial.width == 1280 && initial.height == 720 && initial.mode == 1 && initial.cap() == 62);
    int table[][7] = {
        {0, 0, 0, 0, 0, 0, 0}, {0, 1, 1, 1, 1, 1, 1}, {1, 1, 2, 2, 2, 2, 1}, {1, 1, 3, 3, 3, 3, 2}};
    for (int i = 0; i < 4; ++i) {
        Options o;
        o.preset(i);
        int actual[] = {o.shadow, o.ao, o.lighting, o.level, o.texture, o.effect, o.character};
        assert(std::equal(actual, actual + 7, table[i]));
    }
    Options saved;
    saved.style(0);
    saved.profile = 1;
    saved.input().bind(Refill, SDL_SCANCODE_W);
    saved.input().invert = 1;
    saved.brightness = 74;
    saved.preset(3);
    assert(saved.write());
    Options restored;
    restored.read();
    assert(restored.input().invert && restored.profiles[0].invert == 0);
    assert(restored.input().keys[MoveForward] == 0 && restored.input().keys[Refill] == SDL_SCANCODE_W);
    assert(restored.height == 960 && restored.brightness == 74 && restored.character == 2 &&
           restored.lighting == 3);
    std::ofstream(Options::path())
        << "width=-1\nmode=3\nfps=20\nbrightness=600\nprofile=-30\nprofile0.bind0=41\n";
    Options bad;
    bad.read();
    assert(bad.input().keys[0] == 0 && bad.cap() == 62 && bad.brightness == 50 &&
           !bad.differentDisplay(initial));
    std::cout << "Graphic presets, control profiles, persistence and invalid preferences passed\n";
}
