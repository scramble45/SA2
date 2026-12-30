#pragma once
#include <SDL.h>
#include <array>
#include <string>
#include <vector>
namespace sa {
struct Sound {
    struct Voice {
        int sample = 0;
        size_t cursor = 0;
        float volume = 0;
    };
    std::array<std::vector<Sint16>, 4> samples;
    std::array<Voice, 20> voices{};
    SDL_AudioDeviceID device = 0;
    int next = 0;
    static void mix(void *user, Uint8 *data, int size) {
        auto &audio = *static_cast<Sound *>(user);
        SDL_memset(data, 0, size);
        for (auto &v : audio.voices)
            if (v.volume > 0) {
                auto &clip = audio.samples[v.sample];
                size_t n = std::min(size_t(size / 2), clip.size() - v.cursor);
                if (n)
                    SDL_MixAudioFormat(data, (Uint8 *)(clip.data() + v.cursor), AUDIO_S16, int(n * 2),
                                       int(128 * v.volume));
                v.cursor += n;
                if (v.cursor == clip.size())
                    v.volume = 0;
            }
    }
    Sound() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
            return;
        int i = 0;
        for (std::string name : {"shot", "reload", "step", "hit"}) {
            SDL_AudioSpec spec{};
            Uint8 *buf;
            Uint32 size;
            if (SDL_LoadWAV(("assets/" + name + ".wav").c_str(), &spec, &buf, &size)) {
                if (spec.freq == 44100 && spec.channels == 1 && spec.format == AUDIO_S16)
                    samples[i].assign((Sint16 *)buf, (Sint16 *)buf + size / 2);
                SDL_FreeWAV(buf);
            }
            i++;
        }
        SDL_AudioSpec s{};
        s.freq = 44100;
        s.channels = 1;
        s.format = AUDIO_S16;
        s.samples = 1024;
        s.callback = mix;
        s.userdata = this;
        device = SDL_OpenAudioDevice(nullptr, 0, &s, nullptr, 0);
        if (device)
            SDL_PauseAudioDevice(device, 0);
    }
    void play(int sample, float volume) {
        if (!device)
            return;
        SDL_LockAudioDevice(device);
        voices[next] = {sample, 0, volume};
        next = (next + 1) % voices.size();
        SDL_UnlockAudioDevice(device);
    }
    ~Sound() {
        if (device)
            SDL_CloseAudioDevice(device);
    }
};
} // namespace sa
