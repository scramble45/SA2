#include "sound.hpp"
#include <cassert>
#include <iostream>
using namespace sa;
int main() {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    SDL_Init(SDL_INIT_TIMER);
    {
        Sound sound;
        assert(sound.device);
        SDL_PauseAudioDevice(sound.device, 1);
        for (std::string voice : {"M-", "F-"}) {
            for (char group : std::string("ZXCV"))
                for (int i = 1; i <= 6; i++)
                    assert(sound.call(voice + group + "_" + std::to_string(i)));
            for (auto event :
                 {"Revenge", "Grenade", "Flash", "Smoke", "Knifeshot", "Headshot", "8Kill"})
                assert(sound.call(voice + event));
        }
        sound.clear();
        for (auto &key : {"lobby", "room", "win", "lose", "draw", "shot1", "shot2", "reload"}) {
            sound.music(key);
            std::array<float, 8192> frame;
            double power = 0, diff = 0;
            for (int i = 0; i < 20; ++i) {
                Sound::mix(&sound, (Uint8 *)frame.data(), sizeof frame);
                for (size_t j = 0; j < frame.size(); j += 2) {
                    power += std::abs(frame[j]);
                    diff += std::abs(frame[j] - frame[j + 1]);
                }
            }
            assert(power > 1);
            std::cout << key << " energy " << power << " stereo difference " << diff << '\n';
        }
        Pawn p;
        assert(sound.spatial(p, {0, 500, 108}, 0, 1000).pan > .99);
        assert(sound.spatial(p, {0, -500, 108}, 0, 1000).pan < -.99);
        assert(sound.spatial(p, {0, 1500, 108}, 0, 1000).gain == 0);
        sound.scene("WareHouse");
        assert(sound.ambience.size() == 16);
        sound.update(p, 3);
        sound.volume(0, 0);
        std::array<float, 1024> mute;
        Sound::mix(&sound, (Uint8 *)mute.data(), sizeof mute);
        for (float value : mute)
            assert(value == 0);
    }
    SDL_Quit();
}
