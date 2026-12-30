#include "sound.hpp"
#include <cassert>
#include <set>
#include <iostream>
using namespace sa;

static void completeBriefings(Sound &sound) {
    for (std::string name : {"briefRed", "briefBlue", "call-Bomb-Red-Briefing-1",
                             "call-Bomb-Blue-Briefing-1"}) {
        sound.clear();
        sound.beginMatch();
        sound.scene("CrossCounter");
        const auto &start = sound.clips.at("start");
        const auto &speech = sound.clips.at(name);
        float gain = name.find("Bomb") == std::string::npos ? .52f : .65f;
        sound.playBriefing(name, gain);
        constexpr size_t delay = 2 * (44100 / 4);
        size_t end = delay + speech.size();
        std::array<float, 1024> buffer;
        for (size_t at = 0; at < end; at += buffer.size()) {
            // Reuse every effects slot repeatedly while the line plays.
            // Delay the effects so every mixed briefing sample is testable.
            if (at % (8 * buffer.size()) == 0) {
                sound.play("stepStone0", .4f, 0, 20);
                sound.play("gear0", .2f, 0, 20);
                sound.play("shot1", .6f, 0, 20);
            }
            assert(sound.briefingActive());
            Sound::mix(&sound, reinterpret_cast<Uint8 *>(buffer.data()), sizeof buffer);
            for (size_t i = 0; i < buffer.size(); ++i) {
                size_t t = at + i;
                float expected = t < start.size() ? start[t] * .45f : 0;
                if (t >= delay && t < end)
                    expected += speech[t - delay] * gain;
                assert(std::abs(buffer[i] - expected * sound.effectsVolume) < .00001f);
            }
        }
        assert(!sound.briefingActive());
    }
    for (auto transition : {Sound::Transition::Stop, Sound::Transition::Map, Sound::Transition::Menu}) {
        sound.playBriefing("briefRed", .52f);
        sound.clear(transition);
        assert(!sound.briefingActive());
    }
    sound.next = 0;
}

int main() {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    SDL_Init(SDL_INIT_TIMER);
    {
        Sound sound;
        assert(sound.device);
        SDL_PauseAudioDevice(sound.device, 1);
        completeBriefings(sound);
        {
            sound.music("lobby");
            sound.beginMatch();
            const auto &start = sound.clips.at("start");
            const auto &music = sound.clips.at("lobby");
            std::vector<float> out(start.size());
            auto mix = [&](size_t from, size_t to) {
                Sound::mix(&sound, reinterpret_cast<Uint8 *>(out.data() + from), (to - from) * sizeof(float));
            };
            mix(0, 2048);
            for (int i = 0; i < 100; ++i)
                sound.play("equip");
            sound.scene("WareHouse");
            assert(sound.startCue.cursor == 2048 && sound.voices[0].cursor == 2048);
            mix(2048, out.size());
            for (size_t i = 0; i < out.size(); ++i) {
                float fade = 1 - float(i & ~size_t(1)) / out.size();
                float expected = start[i] * .45f * sound.effectsVolume + music[i] * .72f * sound.musicVolume * fade;
                assert(std::abs(out[i] - expected) < .00001f);
            }
            assert(!sound.startCue.sample && !sound.voices[0].sample);
            sound.beginMatch();
            sound.clear();
            assert(!sound.startCue.sample);
            sound.music("win", false);
            sound.clear(Sound::Transition::Menu);
            sound.menuMusic(false);
            sound.menuMusic(true);
            assert(sound.voices[0].sample == &sound.clips.at("win"));
            sound.voices[0].cursor = sound.voices[0].sample->size() - 2;
            mix(0, 8);
            assert(sound.voices[0].sample == &sound.clips.at("room") && sound.voices[0].cursor == 6);
            sound.menuMusic(true);
            assert(sound.voices[0].cursor == 6);
            sound.menuMusic(false);
            assert(sound.voices[0].sample == &music);
            sound.clear();
            sound.next = 0;
        }
        for (auto [level, prefix] : std::map<std::string, std::string>{
                 {"CastleTown", "ladderMetal"}, {"MGarden", "ladderWood"}, {"NigerDelta", "ladderDelta"}}) {
            bool mixed = level == "NigerDelta";
            std::set<const Sound::Sample *> played;
            for (int i = 0; i < (mixed ? 8 : 2); ++i) {
                auto start = sound.next;
                sound.rung(level, 1, .2f);
                assert(sound.next - start == (mixed ? 3 : 1));
                for (; start < sound.next; ++start)
                    played.insert(sound.voices[1 + start % (sound.voices.size() - 1)].sample);
            }
            assert(played.size() == (mixed ? 24 : 2));
            for (auto &[name, clip] : sound.clips)
                if (name.find(prefix) == 0)
                    assert(played.count(&clip));
        }
        sound.clear();
        for (auto [prefix, count] : std::map<std::string, int>{
                 {"pain", 5}, {"femalePain", 9}, {"jump", 3}, {"femaleJump", 4},
                 {"call-M-Dead-", 12}, {"call-F-Dead-", 8}, {"call-M-Z_1-", 5}}) {
            for (int cycle = 0; cycle < 3; ++cycle) {
                std::set<std::string> heard;
                for (int i = 0; i < count; ++i)
                    heard.insert(sound.voiceVariant(prefix));
                for (int i = 1; i <= count; ++i)
                    assert(heard.count(prefix + std::to_string(i)));
            }
        }
        for (std::string team : {"TDM-Red-", "TDM-Blue-"}) {
            for (std::string result : {"Win", "Defeat", "Draw", "Cheer"}) {
                std::set<const Sound::Sample *> played;
                int total = result == "Win" || result == "Defeat" ? 3 : 1;
                for (int i = 0; i < total; ++i) {
                    auto slot = 1 + sound.next % (sound.voices.size() - 1);
                    assert(sound.call(team + result));
                    played.insert(sound.voices[slot].sample);
                }
                for (int i = 1; i <= total; ++i)
                    assert(played.count(&sound.clips.at("call-" + team + result + "-" + std::to_string(i))));
            }
        }
        for (std::string team : {"Bomb-Red-", "Bomb-Blue-"}) {
            for (std::string event : {"Briefing", "MatchPoint", "C4Planted"})
                assert(sound.call(team + event));
            for (std::string event : {"Briefing_2", "Win", "Defeat", "FinalWin", "FinalDefeat"}) {
                std::set<const Sound::Sample *> heard;
                for (int i = 0; i < 3; ++i) {
                    auto slot = 1 + sound.next % (sound.voices.size() - 1);
                    assert(sound.call(team + event));
                    heard.insert(sound.voices[slot].sample);
                }
                assert(heard.size() == 3);
            }
        }
        assert(sound.call("Bomb-Beep") && sound.call("Bomb-Defused"));
        Pawn ear;
        Pawn source;
        source.pos.y = 500;
        auto channel = 1 + sound.next % (sound.voices.size() - 1);
        sound.defuse(7, ear, &source);
        auto &voice = sound.voices[channel];
        assert(voice.sample == &sound.clips.at("call-Bomb-Uninstall-1") && voice.right > voice.left);
        sound.defuse(8, ear, nullptr);
        assert(voice.sample);
        sound.defuse(7, ear, nullptr);
        assert(!voice.sample);
        source.pos.y = 2400;
        sound.defuse(7, ear, &source);
        assert(!voice.sample);
        std::set<const Sound::Sample *> flybys;
        for (int i = 0; i < 19; ++i) {
            sound.clear();
            auto slot = 1 + sound.next % (sound.voices.size() - 1);
            sound.flyby(ear, {0, i % 2 ? -80.f : 80.f, -44});
            auto &v = sound.voices[slot];
            assert(v.sample && v.pitch >= .95f && v.pitch <= 1.05f);
            assert((v.left > v.right) == bool(i % 2));
            flybys.insert(v.sample);
            std::array<float, 1024> block;
            Sound::mix(&sound, (Uint8 *)block.data(), sizeof block);
            assert(v.cursor == 2 * size_t(512 * v.pitch));
            for (int j = 0; j < 300 && v.sample; ++j)
                Sound::mix(&sound, (Uint8 *)block.data(), sizeof block);
            assert(!v.sample);
        }
        assert(flybys.size() == 19);
        assert(!sound.call("M-Unknown"));
        for (int family : {0, 6}) {
            Pawn announcer;
            announcer.character = family;
            auto checkAward = [&](KillAwards::Index event, std::string name) {
                auto slot = 1 + sound.next % (sound.voices.size() - 1);
                sound.killAward(announcer, event);
                assert(sound.voices[slot].sample == &sound.clips.at(name));
            };
            using A = KillAwards;
            std::string bank = "call-" + Sound::voice(announcer);
            std::string classic = family ? "sa1-female-" : "sa1-";
            // SA2PawnKillVoice English groups 1 and 3 share four cues across styles.
            for (int style : {0, 1}) {
                prefs.killStyle = style;
                auto combo = [&](A::Index event, std::string cue, bool alternate = false) {
                    checkAward(event, style ? classic + cue + (alternate ? "-alt" : "")
                                            : bank + cue + (alternate ? "-2" : "-1"));
                };
                combo(A::Head, "Headshot");
                combo(A::Knife, "Knifeshot");
                combo(A::Double, "2Kill");
                combo(A::Multi, "3Kill");
                combo(A::Ultra, "4Kill");
                combo(A::Great, "5Kill");
                combo(A::Unbelievable, "6Kill");
                combo(A::Fantastic, "6Kill", true);
                combo(A::GodSend, "7Kill");
                combo(A::Crazy, "7Kill", true);
                combo(A::Laugh, "8Kill");
                checkAward(A::First, bank + "FirstBlood-1");
                checkAward(A::Revenge, bank + "Revenge-1");
                checkAward(A::ComeBack, bank + "ComeBack-1");
                checkAward(A::FlashZoom, bank + "FlashZoom-1");
            }
            prefs.killStyle = 0;
        }
        for (std::string voice : {"M-", "F-"}) {
            for (char group : std::string("ZXCV"))
                for (int i = 1; i <= 6; i++)
                    assert(sound.call(voice + group + "_" + std::to_string(i)));
            for (auto event :
                 {"Stay", "Dead", "FallDamage", "Revenge", "Grenade", "Flash", "Smoke", "Knifeshot", "Headshot", "8Kill"})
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
        World world("assets/warehouse.txt");
        world.boxes.clear();
        auto reset = [&] {
            sound.clear();
            sound.next = 0;
        };
        for (unsigned id = 1; id <= std::size(primaries); ++id) {
            Pawn shooter, observer;
            shooter.primary = id;
            observer.id = 19;
            observer.pos.y = 500;
            std::string key = std::string(shooter.item().name) + "-";
            auto checkCue = [&](const char *action, const char *effect) {
                reset();
                sound.extendedSound(shooter, action);
                assert(sound.next == 1 && sound.voices[1].sample == &sound.clips.at(key + effect));
            };
            checkCue("equip", "equip");
            if (shooter.actionType() != FireAction::Launcher)
                checkCue("dry", "dry");
            checkCue("reload", "reload");
            shooter.emptyReload = true;
            checkCue("reload", "empty-reload");
            if (shooter.pump()) {
                shooter.shell = Pawn::Open;
                checkCue("reload", "prereload");
                shooter.shell = Pawn::Close;
                checkCue("reload", "postreload");
            }
            for (bool legacy : {false, true}) {
                prefs.gunStyle = legacy;
                reset();
                sound.shot(shooter, shooter, world, 0, true);
                assert(sound.next == 1);
                auto sample = sound.voices[1].sample;
                if (legacy && sound.clips.count(key + "sa1-shot"))
                    assert(sample == &sound.clips.at(key + "sa1-shot"));
                else
                    assert(sample == &sound.clips.at(key + "shot") || sample == &sound.clips.at(key + "shot2"));
                reset();
                sound.shot(observer, shooter, world, 0, true);
                bool classic = legacy && sound.clips.count(key + "sa1-near");
                assert(sound.voices[1].sample == &sound.clips.at(key + (classic ? "sa1-near" : "near")));
                if (!classic && sound.clips.count(key + "far"))
                    assert(sound.voices[2].sample == &sound.clips.at(key + "far"));
            }
        }
        for (unsigned id = 1; id < std::size(blades); ++id) {
            Pawn attacker;
            attacker.weapon = Gurkha;
            attacker.melee = id;
            std::string key = std::string(attacker.item().name) + "-";
            reset();
            sound.extendedSound(attacker, "equip");
            assert(sound.voices[1].sample == &sound.clips.at(key + "equip"));
            for (bool heavy : {false, true}) {
                attacker.heavy = heavy;
                for (bool legacy : {false, true}) {
                    prefs.gunStyle = legacy;
                    reset();
                    sound.shot(attacker, attacker, world, 0, true);
                    assert(sound.next == 1);
                    auto prefix = key + (legacy ? "sa1-" : "") + (heavy ? "stab" : "slash");
                    bool matched = false;
                    for (auto &[name, clip] : sound.clips)
                        matched |= name.find(prefix) == 0 && sound.voices[1].sample == &clip;
                    assert(matched);
                }
            }
        }
        for (bool legacy : {false, true}) {
            prefs.gunStyle = legacy;
            for (int slot : {M4A1, USP45}) {
                reset();
                p.weapon = slot;
                p.ak47 = slot == M4A1;
                sound.queueShot(p, p, 60, 1);
                sound.queueShot(p, p, 69, 1);
                sound.flushShots(world);
                assert(sound.next == 2);
                assert(sound.voices[1].cursor == 2 * int(44100 * (9 * dt)));
                assert(sound.voices[2].cursor == 0);
                reset();
                sound.queueShot(p, p, 90, 2);
                sound.flushShots(world);
                assert(sound.next == 2);
                assert(sound.voices[1].cursor == 2 * size_t(44100 * p.item().interval));
                assert(sound.voices[2].cursor == 0);
                std::array<float, 512> mixed;
                Sound::mix(&sound, (Uint8 *)mixed.data(), sizeof mixed);
                assert(sound.voices[2].cursor == mixed.size());
            }
        }
        reset();
        prefs.gunStyle = false;
        Pawn other = p;
        other.id = 17;
        other.pos.y = 500;
        sound.queueShot(p, other, 60, 1);
        sound.queueShot(p, other, 66, 1);
        sound.flushShots(world);
        assert(sound.next == 4);
        assert(sound.voices[2].delay == int(44100 * (.15f - 6 * dt)));
        assert(sound.voices[4].delay == int(44100 * .15f));
        assert(sound.voices[1].right > sound.voices[1].left);
        reset();
        other.magnum = true;
        sound.queueShot(other, other, 60, 1);
        sound.flushShots(world);
        assert(sound.voices[1].sample == &sound.clips.at("magnum-shot"));
        reset();
        sound.queueShot(p, other, 60, 1);
        sound.flushShots(world);
        assert(sound.voices[1].sample == &sound.clips.at("magnum-near"));
        assert(sound.voices[2].sample == &sound.clips.at("magnum-far"));
        other.magnum = false;
        other.weapon = M4A1;
        other.mp5 = true;
        for (bool legacy : {false, true}) {
            prefs.gunStyle = legacy;
            reset();
            sound.queueShot(other, other, 60, 1);
            sound.flushShots(world);
            assert(sound.voices[1].sample == &sound.clips.at(legacy ? "sa1-mp5-shot" : "mp5-shot"));
            reset();
            sound.queueShot(p, other, 60, 1);
            sound.flushShots(world);
            assert(sound.voices[1].sample == &sound.clips.at(legacy ? "sa1-mp5-near" : "mp5-near"));
            if (!legacy)
                assert(sound.voices[2].sample == &sound.clips.at("mp5-far"));
        }
        prefs.gunStyle = false;
        other.mp5 = false;
        reset();
        // A wall at 7700 is within AK range, beyond the M4 and pistol.
        world.boxes.push_back({{7700, -10, -100}, {7710, 10, 200}});
        Pawn listener = p;
        listener.pos.x = 7600;
        listener.id = 18;
        other.pos = {};
        other.weapon = M4A1;
        other.ak47 = false;
        sound.queueShot(listener, other, 90, 1);
        sound.flushShots(world);
        auto reports = sound.next;
        other.ak47 = true;
        sound.queueShot(listener, other, 100, 1);
        sound.flushShots(world);
        assert(sound.next == 2 * reports + 1);
        assert(sound.voices[sound.next].delay == int(44100 * (7700.f / 34000)));
        reset();
        sound.queueShot(listener, other, 100, 1);
        sound.flushShots(world, true);
        assert(sound.next == reports);
        reset();
        for (std::string material : {"Water", "Stone", "Metal", "Wood", "Snow", "Clay", "Fabric",
                                     "Glass", "Ice", "Rubber", "Plastic", "StagnantWater"}) {
            sound.bulletImpact(p, p.eye() + Vec{0, 100, 0}, material.c_str(), 340);
            auto &v = sound.voices[sound.next];
            assert(v.right > v.left && v.delay == 441);
            bool matched = false;
            for (auto &[name, clip] : sound.clips)
                if (v.sample == &clip)
                    matched = name.find("call-Bullet-" + material + "-") == 0;
            assert(matched);
            sound.bulletImpact(p, p.eye() + Vec{0, 100, 0}, material.c_str(), 48, true);
            auto &scratch = sound.voices[sound.next];
            assert(scratch.right > scratch.left && scratch.delay == 0);
            auto type = material == "Water" ? "StagnantWater" : material;
            matched = false;
            for (auto &[name, clip] : sound.clips)
                if (scratch.sample == &clip)
                    matched = name.find("call-Knife-" + type + "-") == 0;
            assert(matched);
        }
        sound.bulletImpact(p, p.eye() + Vec{0, 350, 0}, "Metal", 0);
        sound.bulletImpact(p, p.eye(), "Through", 0);
        assert(sound.next == 24);
        reset();
        sound.play("shot1", 1, 0, -100);
        assert(sound.next == 0);
        sound.queueShot(p, other, 80, 1);
        sound.clear();
        sound.flushShots(world);
        assert(sound.next == 0);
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
