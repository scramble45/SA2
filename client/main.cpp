#include "hud.hpp"
#include "menu.hpp"
#include "net.hpp"
#include <deque>
using namespace sa;
struct Game {
    World world;
    View view;
    Post post;
    Hud &hud;
    Sound &sound;
    std::map<int, float> footsteps;
    std::map<int, int> feet;
    int streak = 0, selected = 0, previous = 1, killWeapon = 0;
    float wheel = -1;
    void choose(int slot) {
        if (selected == slot)
            return;
        previous = selected;
        selected = slot;
    }
    float lastKill = -20;
    bool newRound = true;

    net::Stream stream;
    std::map<int, Pawn> pawns;
    std::map<int, Vec> shown;
    std::deque<Input> pending;
    Pawn self;
    int id = 0, tick = 0, a = 0, b = 0, goal = 0, end = 0, seq = 0;
    float yaw = 0, pitch = 0, clock = 0, shot = -10, hurt = -10, hit = -10, killTime = -10,
          started = -1, updated = 0;
    std::string kill;
    std::string typed;
    bool typing = false;
    std::deque<std::pair<float, std::string>> messages;
    void chat(bool open) {
        typing = open;
        typed.clear();
        if (open)
            SDL_StartTextInput();
        else
            SDL_StopTextInput();
    }
    int captain = 0;
    bool inBattle = false;
    Game(Hud &ui, Sound &audio, const std::string &host, const std::string &port,
         const std::string &room, const std::string &name, int character)
        : world("assets/" + ui.level.directory() + "warehouse.txt"), view(ui.level), hud(ui),
          sound(audio), stream(net::dial(host, port)) {
        stream.output = "SA2R4 " + name + "\nCQ_CreateRoom " + room + " " +
                        std::to_string(ui.level.id) + " " + std::to_string(character) + "\n";
    }
    ~Game() {
        if (typing)
            chat(false);
        stream.output += "CQ_LeaveRoom\n";
        stream.flush();
        net::close(stream.fd);
    }
    bool message(const std::string &line) {
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "SN_Chat") {
            std::string speaker, msg;
            in >> speaker;
            std::getline(in >> std::ws, msg);
            if (!label(speaker, 16) || !messageText(msg))
                return false;
            messages.emplace_back(clock, speaker + "   >   " + msg);
            if (messages.size() > 5)
                messages.pop_front();
            return true;
        }
        if (kind == "W")
            return id == 0 && bool(in >> id) && id > 0;
        if (kind == "SA_CreateRoom") {
            int number, code, map;
            if (!(in >> number >> code >> map) || code < 0)
                return false;
            if (map != hud.level.id)
                throw std::runtime_error("Room is on " + arena(map).title +
                                         ". Select this map to join.");
            if (number <= 0)
                return false;
            stream.output += "CQ_JoinRoom " + std::to_string(number) + "\n";
            return true;
        }
        if (kind == "SA_JoinRoom") {
            int number, code, battle;
            if (!(in >> number >> code >> captain >> battle) || code < 0)
                return false;
            if (!battle)
                stream.output += captain == id ? "CQ_StartBattle\n" : "CQ_ChangePlayerState Ready\n";
            return true;
        }
        if (kind == "SN_StartBattle") {
            int battle;
            if (!(in >> captain >> battle))
                return false;
            stream.output += "CQ_ReadyBattleSuccess " + std::to_string(battle) + "\n";
            return true;
        }
        if (kind == "SA_ReadyBattleSuccess") {
            int code;
            if (!(in >> code) || code < 0)
                return false;
            inBattle = true;
            return true;
        }
        if (kind == "SN_EndBattleBegin") {
            stream.output += "CQ_EndBattle\n";
            return true;
        }
        if (kind == "SN_EndBattle") {
            inBattle = false;
            pending.clear();
            newRound = true;
            stream.output += "CQ_RoomCurrent\n";
            return true;
        }
        if (kind == "SN_RoomCurrent") {
            int battle;
            if (!(in >> captain >> battle))
                return false;
            if (!inBattle && !battle)
                stream.output += captain == id ? "CQ_StartBattle\n" : "CQ_ChangePlayerState Ready\n";
            return true;
        }
        if (kind == "SA_StartBattleFail") {
            int code;
            if (!(in >> code))
                return false;
            if (code == -2)
                stream.output += "CQ_RoomCurrent\n";
            return true;
        }
        if (kind == "SN_LeaveRoomPlayer" && !inBattle)
            stream.output += "CQ_RoomCurrent\n";
        if (kind.rfind("SN_", 0) == 0 || kind.rfind("SA_", 0) == 0)
            return true;
        if (kind == "K") {
            std::string killer, victim;
            int head, victimID;
            Vec direction;
            if (!(in >> killer >> victim >> head >> killWeapon >> victimID >> direction) ||
                !std::isfinite(direction.len()) || direction.len() > 1.01f || killWeapon < 0 ||
                killWeapon > 2 || !label(killer, 16) || !label(victim, 16))
                return false;
            view.impacts[victimID] = {direction, bool(head)};
            kill = killer + "   " + (head ? "HEADSHOT" : loadout[killWeapon].name) + "   " + victim;
            killTime = clock;
            if (self.name == killer) {
                streak = clock - lastKill < 5 ? streak + 1 : 1;
                lastKill = clock;
                if (head)
                    sound.play("Headshot");
                else if (streak >= 2)
                    sound.play(std::to_string(std::min(streak, 5)) + "Kill");
                else if (!a && !b)
                    sound.play("FirstBlood");
            }

            std::cout << kill << std::endl;
            return true;
        }
        int beforeEnd = end, beforeTime = 600 - tick / 60;
        int n;
        if (kind != "S" || !(in >> tick >> a >> b >> goal >> end >> n) || n < 1 || n > maxPlayers)
            return false;
        std::map<int, Pawn> state;
        for (int i = 0; i < n; i++) {
            Pawn p;
            if (!(in >> p) || !label(p.name, 16) || p.team < 0 || p.team > 1 ||
                !std::isfinite(p.dead) || p.dead > 10.1f || p.dead < 0 || !std::isfinite(p.vel.len()) ||
                p.vel.len() > 5000 || !std::isfinite(p.yaw) || !std::isfinite(p.pitch) ||
                !std::isfinite(p.pos.len()) || p.pos.len() > 100000 || p.character < 0 ||
                p.character >= int(families.size()) || families[p.character].team != p.team ||
                p.weapon < 0 || p.weapon > 2 || !std::isfinite(p.draw) || p.draw < 0 || p.draw > 1.2f ||
                !std::isfinite(p.reload) || p.reload < 0 || p.reload > reloadTime || p.hp < 0 ||
                p.hp > 100)
                return false;
            if (pawns.count(p.id)) {
                auto &old = pawns.at(p.id);
                auto [gain, pan] =
                    p.id == id ? Sound::Space{1.f, 0.f} : Sound::spatial(self, p.eye(), 40, 1250);
                if (p.weapon != old.weapon) {
                    if (p.id == id) {
                        shot = -10;
                        std::cout << "Equipped " << loadout[p.weapon].name << std::endl;
                    }
                    if (p.draw > 0)
                        sound.play(p.weapon == Gurkha  ? "knife-equip"
                                   : p.weapon == USP45 ? "usp-equip"
                                                       : "equip",
                                   gain * .65f, pan);
                }
                if (p.shots > old.shots) {
                    sound.shot(self, p, world);
                    if (p.id == id)
                        shot = clock;
                }
                if (p.reload > 0 && (old.reload <= 0 || old.weapon != p.weapon)) {
                    const char *cue = p.weapon == USP45
                                          ? (p.emptyReload ? "usp-empty-reload" : "usp-reload")
                                          : (p.emptyReload ? "reload" : "tactical");
                    sound.play(cue, .65f * gain, pan);
                }
                if (old.hp > 0 && !p.hp)
                    sound.play(sound.variant("fall"), .65f * gain, pan, .38f);
                if (p.hp && old.hp) {
                    if (old.ground && !p.ground && p.vel.z > 150)
                        sound.play(sound.variant(p.character >= 6 ? "femaleJump" : "jump"), .42f * gain,
                                   pan);
                    if (!old.ground && p.ground && old.vel.z < -140)
                        sound.foot(p.pos, feet[p.id]++, gain, pan);
                    auto delta = p.pos - old.pos;
                    float dist = std::hypot(delta.x, delta.y);
                    if (p.ground && !p.duck && dist < 85) {
                        auto &progress = footsteps[p.id];
                        progress += dist;
                        if (progress >= 104) {
                            progress = std::fmod(progress, 104.f);
                            sound.foot(p.pos, feet[p.id]++, gain * (dist < 12 ? .33f : 1.f), pan);
                        }
                    }
                }
                if (p.id == id) {
                    if (p.hp < old.hp) {
                        hurt = clock;
                        sound.play(sound.variant("hurt"), .52f);
                        sound.play(sound.variant(p.character >= 6 ? "femalePain" : "pain"), .4f);
                    }
                    if (p.hits > old.hits) {
                        hit = clock;
                        if (p.weapon == Gurkha)
                            sound.play("knife-hit" + std::to_string(1 + sound.rng() % 4));
                    }
                }
            }
            state[p.id] = p;
        }
        if (!state.count(id))
            return false;
        bool spawn = newRound || (!self.hp && state[id].hp);
        self = state[id];
        if (!beforeEnd && end) {
            sound.clear();
            sound.music(a == b ? "draw" : ((b > a) == bool(self.team) ? "win" : "lose"), false);
        }
        int remain = 600 - tick / 60;
        if (remain > 0 && remain <= 3 && remain != beforeTime)
            sound.play("count" + std::to_string(remain));
        if (spawn) {
            if (newRound) {
                sound.scene(hud.level.code);
                if (tick < 120)
                    sound.play(self.team ? "briefBlue" : "briefRed", .52f, 0, .25f);
                newRound = false;
            }
            sound.play("equip", .6f);
            selected = M4A1;
            previous = USP45;
            shot = -10;
            lastKill = -20;
            if (started >= 0)
                std::cout << "Spawned " << self.name << " at " << self.pos << std::endl;
            yaw = self.yaw;
            pitch = self.pitch;
            pending.clear();
        }
        if (started < 0) {
            started = clock;
            std::cout << "Joined " << hud.level.title << " as " << self.name << " on team " << self.team
                      << " playing " << families[self.character].name << std::endl;
        }
        updated = clock;
        while (!pending.empty() && pending.front().seq <= self.seq)
            pending.pop_front();
        if (!end)
            for (auto i : pending)
                world.move(self, i);
        for (auto it = view.corpses.begin(); it != view.corpses.end();)
            if (!state.count(it->first) || state.at(it->first).hp || state.at(it->first).dead < 5)
                it = view.corpses.erase(it);
            else
                ++it;
        for (auto it = view.impacts.begin(); it != view.impacts.end();)
            if (!state.count(it->first) || state.at(it->first).hp)
                it = view.impacts.erase(it);
            else
                ++it;
        pawns.swap(state);
        return true;
    }
    void input(int keys) {
        Input i{++seq, keys, yaw, pitch};
        std::ostringstream out;
        out << "I " << seq << ' ' << keys << ' ' << yaw << ' ' << pitch << "\n";
        stream.output += out.str();
        pending.push_back(i);
        if (pending.size() > 120)
            pending.pop_front();
        if (!end)
            world.move(self, i);
    }
    void render(float ratio, float delta, bool tab, bool aim, bool paused) {
        if (started < 0) {
            hud.loadingScreen(ratio);
            return;
        }
        sound.update(self, clock);
        self.yaw = yaw;
        self.pitch = pitch;
        float age = clock - shot;
        Pawn camera = self;
        if (!self.hp) {
            auto dir = look(self.yaw, -.43f);
            auto target = self.pos + Vec{0, 0, 40};
            float back = std::max(0.f, world.trace(target, dir * -1, 186) - 6);
            camera.pos = target - dir * back - Vec{0, 0, camera.height() - 20};
            camera.pitch = -.43f;
        }
        view.scene(camera, ratio, self.weapon == Gurkha ? 0 : std::max(0.f, .12f - age) * .12f, aim);
        for (auto &[pid, p] : pawns)
            if (!p.hp && p.dead >= 5) {
                view.fallen(p, world, delta, clock);
            } else if (pid != id && p.hp) {
                auto &xyz = shown[pid];
                auto diff = p.pos - xyz;
                xyz = diff.len() > 90 ? p.pos : xyz + diff * std::min(1.f, delta * 21);
                Pawn f = p;
                f.pos = xyz;
                view.shadow(world, xyz, 40);
                view.actor(f, clock);
            }
        post.apply(&view.env);
        Pawn gunner = self;
        gunner.reload = std::max(0.f, self.reload - (clock - updated));
        gunner.draw = std::max(0.f, self.draw - (clock - updated));
        view.weapon(gunner, ratio, clock, age, aim);
        hud.begin(ratio);
        hud.draw(self, pawns, tick, a, b, goal, end, tab, .65f - (clock - hurt) * 2,
                 .2f - (clock - hit), clock - killTime < 4 ? kill : "", paused, killWeapon);
        if (!paused && !tab) {
            float y = 790;
            for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
                if (clock - it->first > 10 && !typing)
                    break;
                hud.text(25, y, 24, it->second, hud.white);
                y -= 31;
            }
            if (typing) {
                hud.rect(16, 829, std::min(hud.width - 32, 1470.f), 43, hud.dark, .8f);
                hud.text(25, 833, 25, "ROOM   >   " + typed + "|", hud.yellow);
            }
        }
    }
};
void capture(const std::string &path, int w, int h) {
    std::vector<char> rgb(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    for (int i = h - 1; i >= 0; i--)
        out.write(rgb.data() + i * w * 3, w * 3);
}
int main(int argc, char **argv) try {
    net::init();
    std::string host = "127.0.0.1", port = "7450", room = "local", name = "Player", screen;
    prefs.read();
    int width = prefs.width, height = prefs.height;
    bool maximum = false, manual = false;
    float seconds = 0, sensitivity = prefs.input().speed();
    int mapId = 1, character = -1;
    bool demo = false, quick = false;
    for (int i = 1; i < argc; i++) {
        std::string opt = argv[i];
        if (opt == "--max-graphics") {
            maximum = true;
            continue;
        }
        if (opt == "--width" || opt == "--height")
            manual = true;
        if (opt == "--quick") {
            quick = true;
            continue;
        }
        if (opt == "--demo") {
            demo = true;
            continue;
        }
        if (i + 1 >= argc)
            throw std::runtime_error("Missing value: " + opt);
        std::string val = argv[++i];
        if (opt == "--map") {
            mapId = 0;
            for (auto &m : arenas)
                if (val == m.code || val == m.slug() || val == std::to_string(m.id))
                    mapId = m.id;
            if (!mapId)
                throw std::runtime_error("Unknown map " + val);
        } else if (opt == "--character") {
            for (size_t k = 0; k < families.size(); k++)
                if (val == families[k].key)
                    character = k;
            if (character < 0)
                throw std::runtime_error("Unknown character " + val);
        } else if (opt == "--host")
            host = val;
        else if (opt == "--port")
            port = val;
        else if (opt == "--room")
            room = val;
        else if (opt == "--name")
            name = val;
        else if (opt == "--width")
            width = std::stoi(val);
        else if (opt == "--height")
            height = std::stoi(val);
        else if (opt == "--capture")
            screen = val;
        else if (opt == "--seconds")
            seconds = std::stof(val);
        else if (opt == "--sensitivity")
            sensitivity = std::stof(val);
        else
            throw std::runtime_error("Unknown option " + opt);
    }
    if (!label(room, 40) || !label(name, 16))
        throw std::runtime_error("Use letters, digits, _ or - for name (16) and room (40)");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER))
        throw std::runtime_error(SDL_GetError());
    if (manual) {
        if (width < 800 || height < 500 || width > 8192 || height > 8192)
            throw std::runtime_error("Window size out of range");
        prefs.width = width;
        prefs.height = height;
        prefs.mode = 1;
    }
    if (maximum) {
        prefs.preset(0);
        prefs.fps = 0;
        SDL_DisplayMode desktop{};
        if (!manual && !SDL_GetDesktopDisplayMode(0, &desktop)) {
            width = prefs.width = desktop.w;
            height = prefs.height = desktop.h;
            prefs.mode = 0;
        }
    }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    auto win = SDL_CreateWindow("SA2  /  Warehouse", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!win || !SDL_GL_CreateContext(win))
        throw std::runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(win, 800, 500);
    if (!displayMode(win, prefs)) {
        prefs.mode = 1;
        prefs.width = 1280;
        prefs.height = 720;
        displayMode(win, prefs);
    }
    std::cout << "Graphics " << prefs.width << "x" << prefs.height << " mode " << prefs.mode
              << " quality " << prefs.quality << " fps " << prefs.cap() << std::endl;
    SDL_GL_SetSwapInterval(0);
    glClearColor(.05, .06, .07, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(win);
    std::cout << "Renderer " << glGetString(GL_RENDERER) << std::endl;
    {
        Canvas canvas;
        Sound audio;
        Hud labels;
        Lobby lobby(win, labels, audio, mapId, character, sensitivity, name, room, host, port);
        std::string error;
        bool direct = quick || demo || seconds > 0;
        bool quit = false;
        while (!quit && (direct || lobby.run(error)))
            try {
                error.clear();
                auto &level = arena(mapId);
                SDL_SetWindowTitle(win, ("Sudden Attack 2   /   " + level.title).c_str());
                SDL_GL_GetDrawableSize(win, &width, &height);
                glViewport(0, 0, width, height);
                audio.music();
                audio.play("start", .45f);
                Hud ui(level);
                ui.loadingScreen(float(width) / height);
                SDL_GL_SwapWindow(win);
                Game g(ui, audio, host, port, room, name, character);
                SDL_SetRelativeMouseMode(demo ? SDL_FALSE : SDL_TRUE);
                bool playing = true, paused = false, press = false, waitRelease = true;
                auto menu = [&](bool open) {
                    if (g.typing)
                        g.chat(false);
                    paused = open;
                    press = false;
                    waitRelease = true;
                    SDL_SetRelativeMouseMode(open || demo ? SDL_FALSE : SDL_TRUE);
                };
                Uint64 start = SDL_GetPerformanceCounter();
                float last = 0, accum = 0;
                while (playing) {
                    Uint64 before = SDL_GetPerformanceCounter();
                    g.clock = float(before - start) / SDL_GetPerformanceFrequency();
                    float delta = std::min(.1f, g.clock - last);
                    last = g.clock;
                    SDL_Event ev;
                    while (SDL_PollEvent(&ev)) {
                        if (ev.type == SDL_QUIT) {
                            playing = false;
                            quit = true;
                        }
                        if (!paused && ev.type == SDL_KEYDOWN && !ev.key.repeat &&
                            ev.key.keysym.sym == SDLK_RETURN) {
                            if (g.typing && messageText(g.typed))
                                g.stream.output += "CQ_Chat " + g.typed + "\n";
                            g.chat(!g.typing);
                            press = false;
                            waitRelease = true;
                            continue;
                        }
                        if (g.typing) {
                            if (ev.type == SDL_TEXTINPUT && messageText(g.typed + ev.text.text))
                                g.typed += ev.text.text;
                            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_BACKSPACE &&
                                !g.typed.empty())
                                g.typed.pop_back();
                            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE)
                                g.chat(false);
                            if (ev.type != SDL_WINDOWEVENT)
                                continue;
                        }
                        if (!paused && ev.type == SDL_MOUSEWHEEL && g.clock - g.wheel > .05f &&
                            ev.wheel.y) {
                            g.choose((g.selected + (ev.wheel.y > 0 ? 2 : 1)) % 3);
                            g.wheel = g.clock;
                        }
                        if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                            auto key = ev.key.keysym.sym;
                            if (!paused && key >= SDLK_1 && key <= SDLK_3)
                                g.choose(key - SDLK_1);
                            if (!paused && key == SDLK_q)
                                g.choose(g.previous);
                            if (ev.key.keysym.sym == SDLK_q && paused)
                                playing = false;
                            if (ev.key.keysym.sym == SDLK_F11) {
                                lobby.toggle();
                            }
                            if (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_p)
                                menu(!paused);
                        }
                        if (ev.type == SDL_WINDOWEVENT &&
                            ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !demo) {
                            menu(true);
                        }
                        if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                            if (paused) {
                                menu(false);
                            } else if (!waitRelease)
                                press = true;
                        }
                        if (ev.type == SDL_MOUSEMOTION && !paused && !demo) {
                            float s =
                                sensitivity *
                                ((SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) ? .68f : 1);
                            g.yaw = std::remainder(g.yaw + ev.motion.xrel * s, 2 * pi);
                            g.pitch = std::clamp(g.pitch - ev.motion.yrel * s, -1.52f, 1.52f);
                        }
                    }
                    if (!g.stream.receive(8192, [&](auto line) { return g.message(line); }) ||
                        g.clock - g.updated > 15)
                        throw std::runtime_error("Server connection closed or timed out");
                    const auto *k = SDL_GetKeyboardState(nullptr);
                    auto mouse = SDL_GetMouseState(nullptr, nullptr);
                    if (!(mouse & SDL_BUTTON_LMASK))
                        waitRelease = false;
                    bool aim =
                        !paused && !g.typing && g.self.weapon != Gurkha && (mouse & SDL_BUTTON_RMASK);
                    float age = g.started < 0 ? 0 : g.clock - g.started;
                    if (g.started >= 0 && g.inBattle)
                        accum += delta;
                    while (accum >= dt) {
                        accum -= dt;
                        int keys = 0;
                        if (!paused && !g.typing) {
                            keys = k[SDL_SCANCODE_W] * Forward + k[SDL_SCANCODE_S] * Back +
                                   k[SDL_SCANCODE_A] * Left + k[SDL_SCANCODE_D] * Right +
                                   k[SDL_SCANCODE_SPACE] * Jump + k[SDL_SCANCODE_LCTRL] * Duck +
                                   k[SDL_SCANCODE_LSHIFT] * Walk + k[SDL_SCANCODE_R] * Reload +
                                   int(press || (!waitRelease && (mouse & SDL_BUTTON_LMASK))) * Fire;
                            press = false;
                        }
                        if (demo)
                            keys = age < .7                 ? Forward
                                   : age > 1 && age < 1.6   ? Fire
                                   : age > 1.9 && age < 2.1 ? Reload
                                                            : 0;
                        if (!paused && !g.typing) {
                            keys |= (g.selected + 1) << 9;
                            if (mouse & SDL_BUTTON_RMASK)
                                keys |= Alternate;
                        }
                        g.input(keys);
                    }
                    if (!g.stream.flush())
                        throw std::runtime_error("Lost connection");
                    SDL_GL_GetDrawableSize(win, &width, &height);
                    canvas.begin(win);
                    g.render(canvas.aspect(), delta, k[SDL_SCANCODE_TAB], aim, paused);
                    g.post.apply(nullptr, prefs.brightness);
                    canvas.finish();
                    if (seconds > 0 && age >= seconds) {
                        if (!screen.empty())
                            capture(screen, width, height);
                        std::cout << "Final snapshot " << g.tick << " players " << g.pawns.size()
                                  << " ammo " << g.self.ammo << " shots " << g.self.shots << " hp "
                                  << g.self.hp << std::endl;
                        playing = false;
                    }
                    SDL_GL_SwapWindow(win);
                    pace(before);
                }
                if (direct)
                    break;
            } catch (const std::exception &e) {
                if (direct)
                    throw;
                error = e.what();
                std::cerr << error << std::endl;
            }
    }
    SDL_Quit();
    return 0;
} catch (const std::exception &e) {
    std::cerr << "SA2: " << e.what() << std::endl;
    return 1;
}
