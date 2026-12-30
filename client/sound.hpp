#pragma once
#include "options.hpp"
#include "awards.hpp"
#include <SDL.h>
#include <map>
#include <random>
namespace sa {
struct Sound {
    using Sample = std::vector<float>;
    struct Voice {
        const Sample *sample = nullptr;
        size_t cursor = 0;
        float left = 0, right = 0;
        int delay = 0;
        bool loop = false;
        float pitch = 1, fraction = 0;
        int defuser = 0;
    };
    struct Space {
        float gain, pan;
    };
    struct Source {
        Vec origin;
        float inner = 0, outer = 0, gain = 0, delay = 0, next = 0;
        std::vector<std::string> waves;
    };
    struct ShotEvent {
        Pawn listener, shooter;
        int tick, count;
    };
    std::map<int, std::vector<ShotEvent>> pendingShots;
    std::map<int, Source> ambience;
    std::map<std::string, Sample> clips;
    std::array<Voice, 64> voices{};
    // Keep the start cue out of the rotating effects pool. Its cursor also
    // drives the lobby fade, independent of loading time and frame rate.
    Voice startCue;
    // The spoken briefing overlaps the start cue and can outlast several
    // complete rotations of the effects pool in a busy match.
    Voice briefing;
    const Sample *afterResult = nullptr;
    SDL_AudioDeviceID device = 0;
    size_t next = 0;
    std::mt19937 rng{2016};
    float musicVolume = .42f, effectsVolume = .8f;
    static void mix(void *user, Uint8 *data, int size) {
        auto &audio = *static_cast<Sound *>(user);
        auto *output = reinterpret_cast<float *>(data);
        int frames = size / 8;
        SDL_memset(data, 0, size);
        auto mixVoice = [&](Voice &v) {
            if (!v.sample)
                return;
            const bool music = &v == &audio.voices[0];
            float gain = music ? audio.musicVolume : audio.effectsVolume;
            int skip = std::min(frames, v.delay);
            v.delay -= skip;
            for (int j = skip; j < frames; ++j) {
                float level = gain;
                if (music && audio.startCue.sample) {
                    size_t at = audio.startCue.cursor + 2 * size_t(j);
                    if (at >= audio.startCue.sample->size()) {
                        v = {};
                        break;
                    }
                    level *= 1 - float(at) / audio.startCue.sample->size();
                }
                if (v.pitch == 1) {
                    output[j * 2] += (*v.sample)[v.cursor++] * v.left * level;
                    output[j * 2 + 1] += (*v.sample)[v.cursor++] * v.right * level;
                } else {
                    const float *frame = v.sample->data() + v.cursor;
                    const float *next = v.cursor + 2 < v.sample->size() ? frame + 2 : frame;
                    output[j * 2] += (frame[0] + (next[0] - frame[0]) * v.fraction) * v.left * level;
                    output[j * 2 + 1] += (frame[1] + (next[1] - frame[1]) * v.fraction) * v.right * level;
                    v.fraction += v.pitch;
                    int advance = int(v.fraction);
                    v.cursor += 2 * advance;
                    v.fraction -= advance;
                }
                if (v.cursor >= v.sample->size()) {
                    if (music && audio.afterResult) {
                        v = {audio.afterResult, 0, .72f, .72f, 0, true};
                        audio.afterResult = nullptr;
                    }
                    if (!v.loop) {
                        if (&v == &audio.startCue)
                            audio.voices[0] = {};
                        v = {};
                        break;
                    }
                    v.cursor = 0;
                }
            }
        };
        // Mix music before advancing the start cue's fade cursor.
        for (auto &v : audio.voices)
            mixVoice(v);
        mixVoice(audio.startCue);
        mixVoice(audio.briefing);
        for (int i = 0; i < frames * 2; ++i)
            output[i] = std::clamp(output[i], -1.f, 1.f);
    }
    void load(const std::string &name, const std::string &path = {}) {
        if (clips.count(name))
            return;
        SDL_AudioSpec spec{};
        Uint8 *buf;
        Uint32 bytes;
        if (!SDL_LoadWAV((path.empty() ? "assets/audio/" + name + ".wav" : path).c_str(), &spec, &buf, &bytes))
            throw std::runtime_error("Missing sound " + name);
        if (spec.freq != 44100 || spec.channels != 2 || spec.format != AUDIO_S16 || bytes % 4 ||
            !bytes) {
            SDL_FreeWAV(buf);
            throw std::runtime_error("Invalid sound " + name);
        }
        auto &clip = clips[name];
        clip.resize(bytes / 2);
        auto *src = reinterpret_cast<Sint16 *>(buf);
        for (size_t i = 0; i < clip.size(); i++)
            clip[i] = src[i] / 32768.f;
        SDL_FreeWAV(buf);
    }
    struct Surface {
        float x, y, x1, y1, z;
        std::string type;
    };
    std::vector<Surface> surfaces;
    void readBank(std::string name) {
        std::ifstream bank("assets/audio/" + name + ".txt");
        if (!bank)
            throw std::runtime_error("Missing audio bank " + name);
        std::string key, source, wave;
        while (bank >> key >> source >> wave)
            load(key);
    }
    bool extraSidearms = false;
    bool pistolBank() {
        for (const auto &spec : extraPistols) {
            std::string name = spec.name, folder = "assets/pistols/" + name + "/";
            for (auto file : {"motion.txt", "weapon.bin", "held.bin", "joints.bin", "hands.frames", "joints.frames"})
                if (!std::ifstream(folder + file))
                    return false;
            for (auto effect : {"shot", "dry", "near", "far", "equip", "reload", "empty-reload"}) {
                auto path = folder + effect + ".wav";
                if (!std::ifstream(path))
                    return false;
                load(name + "-" + effect, path);
            }
        }
        for (auto icon : {"deserteagle", "anaconda", "b93r"})
            if (!std::ifstream(std::string("assets/inventory/weapon-") + icon + ".rgba"))
                return false;
        return true;
    }
    void extendedBank() {
        auto add = [&](const std::string &folder, const std::string &name, const char *effect) {
            auto path = "assets/" + folder + "/" + name + "/" + effect + ".wav";
            if (std::ifstream(path))
                load(name + "-" + effect, path);
        };
        for (const auto &spec : primaries)
            for (auto cue : {"shot", "shot2", "near", "far", "sa1-shot", "sa1-near", "dry", "equip",
                             "reload", "empty-reload", "prereload", "postreload"})
                add("primaries", spec.item.name, cue);
        for (size_t i = 1; i < std::size(blades); ++i)
            for (auto cue : {"equip", "slash1", "slash2", "slash3", "stab1", "stab2", "sa1-slash", "sa1-stab"})
                add("melee", blades[i].item.name, cue);
    }
    void extendedSound(const Pawn &p, std::string cue, float gain = .65f, float pan = 0) {
        if (cue == "reload") {
            if (p.pump() && p.shell != Pawn::Insert)
                cue = p.shell == Pawn::Open ? "prereload" : "postreload";
            else if (p.emptyReload)
                cue = "empty-reload";
        }
        auto key = std::string(p.item().name) + "-" + cue;
        if (clips.count(key))
            play(key, gain, pan);
    }
    Sound() {
        extraSidearms = pistolBank();
        extendedBank();
        for (auto name : {"clips", "surfaces", "loadout", "legacy"})
            readBank(name);
        if (std::ifstream("assets/audio/callouts.txt"))
            readBank("callouts");
        if (std::ifstream("assets/audio/bomb.txt"))
            readBank("bomb");
        if (std::ifstream("assets/audio/precision.txt"))
            readBank("precision");
        if (!clips.count("lobby"))
            throw std::runtime_error("Rebuild audio with tools/sfx.py");
        SDL_AudioSpec s{};
        s.freq = 44100;
        s.channels = 2;
        s.format = AUDIO_F32;
        s.samples = 512;
        s.callback = mix;
        s.userdata = this;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
            device = SDL_OpenAudioDevice(nullptr, 0, &s, nullptr, 0);
        if (device)
            SDL_PauseAudioDevice(device, 0);
        else
            std::cerr << "Audio disabled: " << SDL_GetError() << std::endl;
    }
    ~Sound() {
        if (device)
            SDL_CloseAudioDevice(device);
    }
    void volume(float music, float effects) {
        if (device)
            SDL_LockAudioDevice(device);
        musicVolume = std::clamp(music, 0.f, 1.f);
        effectsVolume = std::clamp(effects, 0.f, 1.f);
        if (device)
            SDL_UnlockAudioDevice(device);
    }
    void adjust(const Options &o) {
        float music = o.master * o.music * o.bgm * .0001f, fx = o.master * o.effects * o.sfx * .0001f;
        if (musicVolume != music || effectsVolume != fx)
            volume(music, fx);
    }
    std::string oldHit(std::string sound) { return "sa1-" + sound + std::to_string(1 + rng() % 2); }
    void beginMatch() {
        if (!device)
            return;
        const auto &sample = clips.at("start");
        SDL_LockAudioDevice(device);
        afterResult = nullptr;
        startCue = {&sample, 0, .45f, .45f};
        SDL_UnlockAudioDevice(device);
    }
    void playBriefing(const std::string &name, float gain) {
        if (!device || name.empty())
            return;
        const auto &sample = clips.at(name);
        SDL_LockAudioDevice(device);
        briefing = {&sample, 0, gain, gain, 44100 / 4};
        SDL_UnlockAudioDevice(device);
    }
    bool briefingActive() const {
        if (!device)
            return false;
        SDL_LockAudioDevice(device);
        bool active = briefing.sample != nullptr;
        SDL_UnlockAudioDevice(device);
        return active;
    }
    void menuMusic(bool room) {
        if (!device)
            return;
        const auto *clip = &clips.at(room ? "room" : "lobby");
        SDL_LockAudioDevice(device);
        Voice &track = voices[0];
        if (track.sample && !track.loop)
            afterResult = clip;
        else if (track.sample != clip)
            track = {clip, 0, .72f, .72f, 0, true};
        SDL_UnlockAudioDevice(device);
    }
    void music(const std::string &name = "", bool loop = true) {
        if (!device)
            return;
        auto *clip = name.empty() ? nullptr : &clips.at(name);
        SDL_LockAudioDevice(device);
        afterResult = nullptr;
        voices[0] = {clip, 0, .72f, .72f, 0, loop};
        SDL_UnlockAudioDevice(device);
    }
    void play(const std::string &name, float gain = .6f, float pan = 0, float delay = 0,
              float pitch = 1, int defuser = 0) {
        if (!device || gain <= .0001f)
            return;
        pan = std::clamp(pan, -1.f, 1.f);
        // Negative delay starts a late sound inside its stereo waveform.
        const auto &sample = clips.at(name);
        int frames = int(44100 * delay);
        size_t cursor = 2 * size_t(std::max(0, -frames));
        if (cursor >= sample.size())
            return;
        Voice v{&sample, cursor, gain * std::sqrt(1 - std::max(0.f, pan)),
                gain * std::sqrt(1 + std::min(0.f, pan)), std::max(0, frames), false, pitch};
        SDL_LockAudioDevice(device);
        v.defuser = defuser;
        voices[1 + next++ % (voices.size() - 1)] = v;
        SDL_UnlockAudioDevice(device);
    }
    void defuse(int actor, const Pawn &listener, const Pawn *source) {
        if (!device || actor <= 0)
            return;
        SDL_LockAudioDevice(device);
        for (auto &v : voices)
            if (v.defuser == actor)
                v = {};
        SDL_UnlockAudioDevice(device);
        if (source && clips.count("call-Bomb-Uninstall-1")) {
            auto [gain, pan] = spatial(listener, source->pos + Vec{0, 0, source->height() * .5f}, 100, 2300);
            play("call-Bomb-Uninstall-1", .65f * gain, pan, 0, 1, actor);
        }
    }
    enum class Transition { Stop, Map, Menu };
    void clear(Transition transition = Transition::Stop) {
        if (device)
            SDL_LockAudioDevice(device);
        std::fill(voices.begin() + 1, voices.end(), Voice{});
        briefing = {};
        if (transition != Transition::Map)
            startCue = {};
        if (transition == Transition::Stop || (!startCue.sample && voices[0].loop))
            voices[0] = {};
        afterResult = nullptr;
        if (device)
            SDL_UnlockAudioDevice(device);
        ambience.clear();
        pendingShots.clear();
    }
    static Space spatial(const Pawn &p, Vec point, float inner, float outer) {
        Vec d = point - p.eye();
        if (outer <= 0)
            return {1, 0};
        float dist = d.len();
        float gain = std::clamp((outer - dist) / std::max(1.f, outer - inner), 0.f, 1.f);
        return {gain, d.dot(look(p.yaw + pi * .5f)) / std::max(inner, dist + .01f)};
    }
    void scene(const std::string &name) {
        clear(Transition::Map);
        surfaces.clear();
        std::ifstream geom("assets/audio/" + name + ".surfaces");
        Surface f;
        while (geom >> f.x >> f.y >> f.x1 >> f.y1 >> f.z >> f.type)
            surfaces.push_back(f);
        std::ifstream in("assets/audio/" + name + ".txt");
        int i;
        while (in >> i) {
            auto &s = ambience[i];
            std::string clip;
            if (!(in >> s.origin >> s.inner >> s.outer >> s.gain >> s.delay >> clip))
                throw std::runtime_error("Invalid ambience for " + name);
            load(clip);
            s.waves.push_back(clip);
            s.next = s.delay;
        }
    }
    void update(const Pawn &p, float clock) {
        for (auto &[id, s] : ambience) {
            if (clock < s.next)
                continue;
            auto [level, pan] = spatial(p, s.origin, s.inner, s.outer);
            if (level <= .001f) {
                s.next = clock + .2f;
                continue;
            }
            const auto &clip = s.waves[rng() % s.waves.size()];
            play(clip, level * s.gain * .27f, pan);
            s.next = clock + clips.at(clip).size() / 88200.f + s.delay;
        }
    }
    // The common voice banks use equal weights and inherit Engine.SoundNodeRandom's
    // bRandomizeWithoutReplacement. Keep a separate pool per cue across speakers.
    std::map<std::string, std::vector<unsigned>> voicePools;
    std::string voiceVariant(const std::string &prefix) {
        auto &pool = voicePools[prefix];
        if (pool.empty()) {
            for (unsigned i = 1; clips.count(prefix + std::to_string(i)); ++i)
                pool.push_back(i);
            if (pool.empty())
                return {};
            std::shuffle(pool.begin(), pool.end(), rng);
        }
        auto i = pool.back();
        pool.pop_back();
        return prefix + std::to_string(i);
    }
    std::string variant(const std::string &key) {
        return key + std::to_string(1 + rng() % 3);
    }
    std::string surface(Vec point) const {
        std::string type = "Stone";
        float closest = 24.001f;
        for (auto &s : surfaces)
            if (point.x >= s.x && point.x < s.x1 && point.y >= s.y && point.y < s.y1 &&
                std::abs(s.z - point.z) < closest) {
                closest = std::abs(s.z - point.z);
                type = s.type;
            }
        return type;
    }
    static std::string grenadeSurface(std::string type) {
        if (type == "Clay")
            return "dust";
        if (type == "Water" || type == "StagnantWater" || type == "StagWater")
            return "stagntwater";
        for (auto &c : type)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return type;
    }
    void rung(const std::string &map, float gain, float pan) {
        if (prefs.boost)
            gain *= 1 + prefs.amplification * .14f;
        auto layer = [&](const std::string &prefix) {
            auto name = voiceVariant(prefix);
            if (!name.empty())
                play(name, .42f * gain, pan);
        };
        if (map == "NigerDelta") {
            for (auto prefix : {"ladderDeltaA", "ladderDeltaB", "ladderDeltaC"})
                layer(prefix);
        } else
            layer(map == "MGarden" ? "ladderWood" : "ladderMetal");
    }
    void foot(Vec point, int step, float gain = 1, float pan = 0) {
        if (prefs.boost)
            gain *= 1 + prefs.amplification * .14f;
        std::string type = surface(point);
        if (type == "Water" || type == "StagnantWater")
            type = "StagWater";
        if (prefs.footStyle) {
            if (type == "StagWater")
                type = "Water";
            if (!clips.count("sa1-step" + type + "0"))
                type = "Stone";
            play("sa1-step" + type + std::to_string(step % 2), gain * .52f, pan);
            return;
        }
        auto n = std::to_string((step % 2) + 2 * (rng() % 2));
        play("step" + type + n, gain * .42f, pan);
        play("cloth" + n, gain * .19f, pan);
        play("gear" + n, gain * .12f, pan);
    }
    bool call(const std::string &event, float gain = .65f, float pan = 0, float delay = 0) {
        std::string prefix = "call-" + event + "-";
        // Six and seven kills each have two independent cues, not a random node.
        if ((event.rfind("M-", 0) == 0 || event.rfind("F-", 0) == 0 ||
             event.rfind("TDM-", 0) == 0 || event.rfind("Bomb-", 0) == 0) &&
            event.substr(2) != "6Kill" && event.substr(2) != "7Kill") {
            auto name = voiceVariant(prefix);
            if (name.empty())
                return false;
            play(name, gain, pan, delay);
            return true;
        }
        unsigned n = 0;
        while (clips.count(prefix + std::to_string(n + 1)))
            ++n;
        if (!n)
            return false;
        play(prefix + std::to_string(1 + rng() % n), gain, pan, delay);
        return true;
    }
    void killAward(const Pawn &p, KillAwards::Index index) {
        using A = KillAwards;
        if (index == A::None)
            return;
        static constexpr const char *names[] = {
            "", "Headshot", "Knifeshot", "2Kill", "3Kill", "4Kill", "5Kill", "6Kill",
            "6Kill", "7Kill", "7Kill", "8Kill", "FirstBlood", "Revenge", "FlashZoom", "ComeBack"};
        bool alternate = index == A::Fantastic || index == A::Crazy;
        std::string name = names[index];
        if (prefs.killStyle && index <= A::Laugh) {
            std::string key = (p.character >= 6 ? "sa1-female-" : "sa1-") + name +
                              (alternate ? "-alt" : "");
            if (clips.count(key)) {
                play(key);
                return;
            }
        }
        std::string key = "call-" + voice(p) + name + (alternate ? "-2" : "-1");
        if (clips.count(key))
            play(key, .65f);
        else if (clips.count(name))
            play(name);
    }
    static std::string voice(const Pawn &p) { return p.character >= 6 ? "F-" : "M-"; }
    void flyby(const Pawn &listener, Vec offset) {
        auto name = voiceVariant("call-Flyby-");
        if (name.empty())
            return;
        auto [gain, pan] = spatial(listener, listener.eye() + offset, 150, 300);
        float volume = std::uniform_real_distribution<float>(.95f, 1.2f)(rng);
        float pitch = std::uniform_real_distribution<float>(.95f, 1.05f)(rng);
        play(name, .55f * gain * volume, pan, 0, pitch);
    }
    void queueShot(const Pawn &listener, const Pawn &p, int tick, int count) {
        if (!device || count <= 0)
            return;
        auto &events = pendingShots[p.id];
        if (events.size() >= 10)
            events.erase(events.begin());
        events.push_back({listener, p, tick, p.weapon == Gurkha ? 1 : std::min(10, count)});
    }
    // Drain once after receiving the frame's snapshots. The latest report stays
    // immediate while earlier shots retain their elapsed tails and delayed echoes.
    void flushShots(const World &world, bool serverImpacts = false) {
        for (auto &[id, events] : pendingShots) {
            for (const auto &event : events) {
                float age = std::max(0.f, (float(events.back().tick) - event.tick) * dt);
                for (int i = event.count - 1; i >= 0; --i) {
                    float elapsed = age + i * event.shooter.item().interval;
                    if (elapsed < 1)
                        shot(event.listener, event.shooter, world, elapsed, serverImpacts);
                }
            }
        }
        pendingShots.clear();
    }
    void bulletImpact(const Pawn &listener, Vec point, const char *material, float distance, bool knife = false) {
        auto [gain, pan] = spatial(listener, point, 120, 350);
        if (gain <= 0)
            return;
        std::string type = material ? material : surface(point);
        if (type == "Through")
            return;
        if (type == "StagWater" || (knife && type == "Water"))
            type = "StagnantWater";
        auto clip = voiceVariant((knife ? "call-Knife-" : "call-Bullet-") + type + "-");
        if (!clip.empty())
            play(clip, .35f * gain, pan, knife ? 0 : distance / 34000.f);
    }
    void shot(const Pawn &listener, const Pawn &p, const World &world, float age, bool serverImpacts) {
        if (p.weapon == Gurkha) {
            if (p.melee) {
                std::string key = std::string(p.item().name) + "-";
                std::string move = p.heavy ? "stab" : "slash";
                if (prefs.gunStyle) {
                    // The remote Tiger Stripe uses the standard attachment's classic swings.
                    key = p.melee == 2 && p.id != listener.id ? "sa1-knife-" : key + "sa1-";
                    key += move;
                } else {
                    key += move;
                    key += clips.count(key + "2") ? std::to_string(1 + rng() % (p.heavy ? 2 : 3)) : "1";
                }
                if (clips.count(key)) {
                    auto [gain, pan] = spatial(listener, p.eye(), prefs.gunStyle ? 100 : 60, prefs.gunStyle ? 128 : 1000);
                    play(key, gain * .72f, pan, -age);
                    return;
                }
            }
            if (prefs.gunStyle) {
                auto [gain, pan] = spatial(listener, p.eye(), 100, 128);
                play(p.heavy ? "sa1-knife-stab" : "sa1-knife-slash", gain * .72f, pan, -age);
                return;
            }
            auto [gain, pan] = spatial(listener, p.eye(), 60, 1000);
            play(p.heavy ? "knife-stab" + std::to_string(1 + rng() % 2) : variant("knife-slash"),
                 .72f * gain, pan, -age);
            return;
        }
        bool pistol = p.weapon == USP45;
        bool mp5 = p.mp5 && !pistol && clips.count("mp5-shot");
        bool cm = p.cm901 && !pistol && clips.count("cm901-shot");
        bool m16 = p.m16 && !pistol && clips.count("m16-shot");
        bool ak = p.ak47 && !pistol && clips.count("ak-shot1");
        if (!pistol && p.primary) {
            std::string base = std::string(p.item().name) + "-";
            bool local = listener.id == p.id;
            auto [gain, pan] = spatial(listener, p.eye(), 100, 2000);
            std::string classic = base + (local ? "sa1-shot" : "sa1-near");
            if (prefs.gunStyle && clips.count(classic))
                play(classic, gain * (local ? .74f : .57f), pan, -age);
            else if (local && clips.count(base + "shot"))
                play(base + (clips.count(base + "shot2") && rng() % 2 ? "shot2" : "shot"), .57f, 0, -age);
            else if (!local && clips.count(base + "near")) {
                bool distant = clips.count(base + "far");
                play(base + "near", .58f * gain * (distant ? gain : 1), pan, -age);
                if (distant)
                    play(base + "far", .4f * gain * (1 - gain), pan, .15f - age);
            }
            if (p.actionType() == FireAction::Launcher)
                return;
        } else if (pistol && (p.pistol != Pistol::Standard || (p.magnum && clips.count("magnum-shot")))) {
            std::string key = p.magnum ? "magnum" : p.item().name;
            if (listener.id == p.id)
                play(key + "-shot", .57f, 0, -age);
            else {
                auto [gain, pan] = spatial(listener, p.eye(), 100, 2000);
                play(key + "-near", .58f * gain * gain, pan, -age);
                play(key + "-far", .4f * gain * (1 - gain), pan, .15f - age);
            }
        } else if (p.sniper() && clips.count("trg-shot")) {
            if (listener.id == p.id) {
                play("trg-shot", .57f, 0, -age);
                play("trg-bolt", .65f, 0, -age);
            } else {
                auto [gain, pan] = spatial(listener, p.eye(), 100, 2000);
                play("trg-near", .58f * gain * gain, pan, -age);
                play("trg-far", .4f * gain * (1 - gain), pan, .15f - age);
            }
        } else if (prefs.gunStyle) {
            bool local = listener.id == p.id;
            auto [gain, pan] = spatial(listener, p.eye(), 100, 2000);
            play(std::string(pistol ? "sa1-usp-" : mp5 ? "sa1-mp5-" : cm && clips.count("sa1-cm901-shot") ? "sa1-cm901-" : "sa1-") + (local ? "shot" : "near"),
                 gain * (local && !pistol ? .74f : .57f), pan, -age);
        } else if (listener.id == p.id)
            play(pistol      ? "usp-shot"
                 : mp5       ? "mp5-shot"
                 : cm        ? "cm901-shot"
                 : m16       ? "m16-shot"
                 : ak        ? (rng() % 2 ? "ak-shot1" : "ak-shot2")
                 : rng() % 2 ? "shot1"
                             : "shot2",
                 .57f, 0, -age);
        else {
            auto [gain, pan] = spatial(listener, p.eye(), 100, 2000);
            play(pistol ? "usp-near" : mp5 ? "mp5-near" : cm ? "cm901-near" : m16 ? "m16-near" : ak ? variant("ak-near") : "near", .58f * gain * gain, pan, -age);
            play(pistol ? "usp-far" : mp5 ? "mp5-far" : cm ? "cm901-far" : m16 ? "m16-far" : ak ? "ak-far" : "far", .4f * gain * (1 - gain), pan, .15f - age);
        }
        if (serverImpacts)
            return;
        auto dir = look(p.yaw, p.pitch);
        float dist = world.trace(p.eye(), dir, p.item().reach);
        if (dist < p.item().reach) {
            auto [gain, pan] = spatial(listener, p.eye() + dir * dist, 50, 900);
            play(variant("impact"), .17f * gain, pan, dist / 34000 - age);
        }
    }
};
} // namespace sa
