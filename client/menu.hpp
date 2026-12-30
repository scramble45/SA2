#pragma once
#include "hud.hpp"
#include "net.hpp"
#include "sound.hpp"
#include <optional>
namespace sa {
struct Lobby {
    SDL_Window *window;
    Hud &ui;
    Sound &sound;
    int &mapID, &character;
    float &sensitivity;
    std::string &player, &room;
    std::string host, port, error;
    std::optional<net::Stream> lookup;
    Uint32 lookupStart = 0;
    std::vector<Pawn> roster;
    int scores[2] = {}, target = 0;
    void closeLookup() {
        if (lookup)
            net::close(lookup->fd);
        lookup.reset();
    }
    void search() {
        if (!label(player, 16) || !label(room, 40)) {
            error = "Enter a player name and room code";
            return;
        }
        switchTo(Players);
        closeLookup();
        roster.clear();
        try {
            lookup.emplace(net::dial(host, port));
            lookupStart = SDL_GetTicks();
            lookup->output = "SA2R3 " + player + "\nCQ_RoomList " + room + "\n";
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void readRoster() {
        if (!lookup)
            return;
        bool done = false;
        auto handle = [&](const std::string &s) {
            std::istringstream in(s);
            int map, n;
            std::string tag;
            in >> tag;
            if (tag == "W")
                return true;
            if (tag != "SA_RoomList" || !(in >> map) || map > int(arenas.size()))
                return false;
            done = true;
            if (map <= 0) {
                error = map < 0 ? "Room code not accepted"
                                : "No match yet. Start a new match to host this room.";
                return true;
            }
            if (!(in >> scores[0] >> scores[1] >> target >> n) || n < 1 || n > maxPlayers)
                return false;
            for (int i = 0; i < n; i++) {
                Pawn p;
                if (!(in >> p.name >> p.character >> p.kills >> p.deaths) || !label(p.name, 16) ||
                    p.character < 0 || p.character >= int(families.size()))
                    return false;
                p.team = families[p.character].team;
                roster.push_back(p);
            }
            mapID = map;
            return true;
        };
        if (!lookup->flush() || !lookup->receive(2048, handle) ||
            SDL_GetTicks() - lookupStart > 15000) {
            error = "Could not reach the server";
            roster.clear();
            done = true;
        }
        if (done)
            closeLookup();
    }
    void players() {
        readRoster();
        back("ROOM    /    " + room);
        image("room-list").draw(341, 277);
        labelAt(370, 196, 43, roster.empty() ? "TEAM DEATHMATCH" : arena(mapID).title, paper);
        if (!roster.empty()) {
            labelAt(953, 195, 45,
                    std::to_string(scores[0]) + "      /      " + std::to_string(target) +
                        "      /      " + std::to_string(scores[1]),
                    gold, .5);
        }
        for (int i = 0; i < 2; i++) {
            float px = 390 + i * 626;
            labelAt(px, 289, 32, i ? "BLUE TEAM" : "RED TEAM", i ? ui.blue : ui.red);
            labelAt(px + 450, 289, 29, "KILLS", muted, 1);
            labelAt(px + 550, 289, 29, "DEATHS", muted, 1);
            int y = 358;
            for (auto &p : roster)
                if (p.team == i) {
                    labelAt(px, y, 30, p.name);
                    labelAt(px + 214, y, 27, families[p.character].name, muted);
                    labelAt(px + 430, y, 30, std::to_string(p.kills), paper, .5);
                    labelAt(px + 508, y, 30, std::to_string(p.deaths), paper, .5);
                    y += 60;
                }
        }
        if (lookup || !error.empty())
            labelAt(960, 550, 36, lookup ? "Looking for room..." : error, gold, .5);
        if (button(380, 893, 220, 59, "REFRESH"))
            search();
        if (!roster.empty() && button(1312, 893, 252, 59, "JOIN", true))
            start();
    }
    enum Page { Room, Characters, Maps, Settings, Players, Exit } page = Room;
    bool click = false, held = false, joining = false, quit = false;
    float x = 0, y = 0, rotation = 125, scale = 1;
    int left = 0, bottom = 0, viewW = 0, viewH = 0, team = 0, field = 0, lastModel = -1, inspect = -1;
    float music = 0, effects = 0, mouse = 0;
    std::string hover, lastHover;
    std::map<std::string, Sprite> art;
    Model preview;
    static constexpr int gold = 0xffcf43, paper = 0xf3f5f7, muted = 0xa3b7ca, black = 0x151a23;
    Lobby(SDL_Window *win, Hud &u, Sound &snd, int &level, int &who, float &sens, std::string &nick,
          std::string &code, std::string server, std::string service)
        : window(win), ui(u), sound(snd), mapID(level), character(who), sensitivity(sens), player(nick),
          room(code), host(server), port(service) {
        if (character < 0)
            character = 0;
        team = families[character].team;
    }
    ~Lobby() {
        closeLookup();
        freeModel(preview);
    }
    Sprite &image(const std::string &name) {
        return art.try_emplace(name, "menu/" + name).first->second;
    }
    void labelAt(float px, float py, float size, const std::string &s, int color = paper,
                 float align = 0) {
        ui.text(px, py, size, s, color, align);
    }
    bool inside(float a, float b, float w, float h) const {
        return x >= a && x < a + w && y >= b && y < b + h;
    }
    bool press(std::string id, float a, float b, float w, float h) {
        if (!inside(a, b, w, h))
            return false;
        hover = id;
        if (!click)
            return false;
        click = false;
        sound.play("click", .48f);
        return true;
    }
    bool button(float a, float b, float w, float h, const std::string &title, bool primary = false) {
        auto hot = inside(a, b, w, h);
        std::string style = primary ? "ok" : "cancel";
        image(style + (hot ? "-over" : "")).fit(a, b, w, h);
        labelAt(a + w * .5f, b + h * .16f, h * .58f, title, primary ? 0x261e0e : paper, .5f);
        return press(title, a, b, w, h);
    }
    void setField(int f) {
        field = f;
        if (f)
            SDL_StartTextInput();
        else
            SDL_StopTextInput();
    }
    void switchTo(Page p) {
        if (p != Players)
            closeLookup();
        page = p;
        error.clear();
        setField(0);
        if (page == Settings) {
            music = sound.musicVolume;
            effects = sound.effectsVolume;
            mouse = sensitivity;
        }
    }
    void edit(int n, int a, int b, int w, const std::string &key, std::string &val) {
        labelAt(a, b + 3, 27, key, muted);
        bool on = field == n, hot = inside(a + 130, b, w - 130, 43);
        ui.rect(a + 130, b, w - 130, 43, 0x070b0f, .88f);
        ui.rect(a + 130, b + 42, w - 130, 1, on ? gold : hot ? paper : 0x667583);
        labelAt(a + 144, b + 2, val.size() > 24 ? 21 : 29,
                val + (on && (SDL_GetTicks() / 500) % 2 ? "|" : ""), on ? gold : paper);
        if (press(key, a + 130, b, w - 130, 43))
            setField(n);
    }
    void viewport() {
        int w, h, winW, winH, mx, my;
        SDL_GL_GetDrawableSize(window, &w, &h);
        SDL_GetWindowSize(window, &winW, &winH);
        held = SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK;
        scale = std::max(.01f, std::min(w / 1920.f, h / 1080.f));
        viewW = 1920 * scale;
        viewH = 1080 * scale;
        left = (w - viewW) / 2;
        bottom = (h - viewH) / 2;
        x = (mx * float(w) / std::max(1, winW) - left) / scale;
        y = (my * float(h) / std::max(1, winH) - bottom) / scale;
        glViewport(left, bottom, viewW, viewH);
        glClearColor(.018, .021, .025, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ui.begin(16.f / 9);
    }
    void hero(int center) {
        if (lastModel != character) {
            freeModel(preview);
            preview = load(families[character].prefix() + "soldier");
            lastModel = character;
        }
        glViewport(left + (center - 392) * scale, bottom + 119 * scale, 784 * scale, 814 * scale);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_TEXTURE_2D);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisable(GL_BLEND);
        View::lens(35, 784.f / 814, 1);
        GLfloat light[] = {-.6f, -.38f, .87f, 0}, white[] = {1, 1, 1, 1};
        glLightfv(GL_LIGHT0, GL_POSITION, light);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
        View::light(.84f, .87f);
        glTranslatef(330, 0, -72);
        glRotatef(rotation, 0, 0, 1);
        for (auto &part : preview)
            drawBatch(part);
        glViewport(left, bottom, viewW, viewH);
        ui.begin(16.f / 9);
        auto &f = families[character];
        labelAt(center, 850, 55, f.name, paper, .5);
        labelAt(center, 912, 28, f.team ? "BLUE TEAM    /    M4A1" : "RED TEAM    /    M4A1",
                f.team ? ui.blue : ui.red, .5);
    }
    void start() {
        if (!label(player, 16) || !label(room, 40)) {
            error = "Enter a player name and a room code";
            return;
        }
        if (!arena(mapID).installed()) {
            error = "Map files are missing";
            return;
        }
        joining = true;
        sound.play("ready", .55f);
    }
    void mainRoom() {
        image("logo").fit(40, 32, 380, 128);
        hero(460);
        if (button(286, 967, 348, 62, "CHANGE CHARACTER"))
            switchTo(Characters);
        auto &m = arena(mapID);
        image("room").draw(889, 83);
        labelAt(938, 111, 36, "TEAM DEATHMATCH", gold);
        labelAt(1792, 115, 29, host, muted, 1);
        image("banner-" + m.slug()).draw(920, 165);
        ui.rect(920, 356, 682, 78, 0x050c14, .72);
        labelAt(947, 365, 49, m.title);
        if (button(1621, 187, 169, 47, "MAPS", true))
            switchTo(Maps);
        labelAt(1705, 266, 24, "MATCH TIME", muted, .5);
        labelAt(1705, 299, 43, "10:00", paper, .5);
        labelAt(1705, 376, 26, "16 PLAYERS", muted, .5);
        labelAt(1144, 448, 28, "RED TEAM", ui.red, .5);
        labelAt(1590, 448, 28, "BLUE TEAM", ui.blue, .5);
        float row = 945 + 447 * families[character].team;
        labelAt(row, 504, 30, player);
        labelAt(row + 392, 504, 28, families[character].name, gold, 1);
        ui.rect(918, 573, 894, 256, black, .94f);
        edit(1, 964, 598, 780, "PLAYER", player);
        edit(2, 964, 660, 780, "ROOM", room);
        labelAt(966, 737, 26, "Use the same room code and map to join friends.", muted);
        labelAt(966, 774, 26, "Teams balance when players join.", muted);
        if (!error.empty())
            labelAt(946, 865, 30, error, ui.red);
        if (button(925, 967, 230, 57, "OPTIONS"))
            switchTo(Settings);
        if (button(1170, 967, 280, 57, "FIND ROOM"))
            search();
        if (button(739, 49, 119, 51, "EXIT"))
            switchTo(Exit);
        bool over = inside(1542, 943, 276, 100);
        image(over ? "play-over" : "room-start").fit(1542, 943, 276, 100);
        labelAt(1680, 961, 53, "START", black, .5);
        if (press("start", 1542, 943, 276, 100))
            start();
        if (click)
            setField(0);
    }
    void back(const std::string &title) {
        bool hot = inside(48, 53, 60, 56);
        image(hot ? "back-over" : "back").draw(48, 53);
        labelAt(133, 49, 51, title);
        if (press("back", 48, 53, 60, 56))
            switchTo(Room);
    }
    void characters() {
        hero(410);
        back("CHARACTER");
        for (int side : {0, 1}) {
            float bx = 859 + 450 * side;
            bool hot = inside(bx, 157, 440, 63);
            ui.rect(bx, 157, 440, 63, side ? 0x24527d : 0x713333, team == side ? 1 : .52);
            if (hot || team == side)
                ui.rect(bx, 217, 440, 3, gold);
            labelAt(bx + 220, 167, 34, side ? "BLUE TEAM" : "RED TEAM", paper, .5);
            if (press(side ? "blue" : "red", bx, 157, 440, 63))
                team = side;
        }
        for (int n = 0; n < 9; n++) {
            int id = n * 2 + team;
            auto &f = families[id];
            int bx = 859 + (n % 3) * 301, by = 248 + (n / 3) * 194;
            bool hot = inside(bx, by, 288, 164);
            bool available = f.installed();
            image(std::string(team ? "card-blue" : "card-red") + (hot ? "-over" : "")).draw(bx, by);
            auto &pic = image("character-" + f.key);
            float w = 132.f * pic.w / pic.h;
            pic.fit(bx + 144 - w / 2, by + 32, w, 132, available ? 1 : .45);
            labelAt(bx + 144, by + 1, 25, f.name, paper, .5);
            if (character == id)
                image("card-selected").draw(bx, by);
            if (!available)
                labelAt(bx + 144, by + 105, 24, "PREVIEW", muted, .5);
            if (available && press(f.key, bx, by, 288, 164)) {
                character = id;
                sound.play("equip", .4);
            }
        }
        labelAt(1304, 858, 27, "Drag the model to rotate", muted, .5);
        if (button(1160, 942, 288, 70, "EQUIP", true))
            switchTo(Room);
    }
    void maps() {
        back("SELECT MAP");
        for (auto &m : arenas) {
            int n = m.id - 1, bx = 127 + 335 * (n % 5), by = 171 + (n / 5) * 266;
            bool hot = inside(bx, by, 322, 242);
            bool installed = m.installed();
            ui.rect(bx - 2, by - 2, 326, 246, hot || mapID == m.id ? gold : 0x374350);
            ui.rect(bx, by, 322, 242, black);
            image("map-" + m.slug()).fit(bx, by, 322, 182, installed ? 1 : .45);
            labelAt(bx + 161, by + 194, 32, m.title, mapID == m.id ? gold : paper, .5);
            if (installed && press(m.code, bx, by, 322, 242)) {
                mapID = m.id;
                switchTo(Room);
            }
        }
        labelAt(1665, 748, 27, "EXPLORE ONLY", muted, .5);
        for (int i = 0; i < 3; i++) {
            const char *title[] = {"LOBBY", "FIRST FIVE MINUTES", "WAVE DEFENCE"};
            if (button(1465, 790 + i * 63, 408, 56, title[i]))
                inspect = i;
        }
        labelAt(960, 999, 28, "TEAM DEATHMATCH", muted, .5);
    }
    void explore() {
        const Arena scenes[] = {{14, "Lobby", "Lobby"},
                                {15, "First_5min", "First Five Minutes"},
                                {16, "WaveDefence", "Wave Defence"}};
        auto scene = scenes[inspect];
        inspect = -1;
        std::ifstream file("assets/" + scene.directory() + "camera.txt");
        Pawn cam;
        if (!(file >> cam.pos >> cam.yaw >> cam.pitch)) {
            error = "Missing scene files";
            switchTo(Room);
            return;
        }
        cam.pos.z -= 108;
        auto initial = cam;
        ui.rect(0, 0, 1920, 1080, 0, .72f);
        labelAt(960, 494, 45, "Loading " + scene.title, paper, .5);
        SDL_GL_SwapWindow(window);
        View view(scene);
        SDL_SetRelativeMouseMode(SDL_TRUE);
        Uint32 last = SDL_GetTicks();
        bool moving = true;
        while (moving && !quit) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT)
                    quit = true;
                if (e.type == SDL_KEYDOWN) {
                    if (e.key.keysym.sym == SDLK_ESCAPE)
                        moving = false;
                    if (e.key.keysym.sym == SDLK_r)
                        cam = initial;
                }
                if (e.type == SDL_MOUSEMOTION) {
                    cam.yaw += e.motion.xrel * sensitivity;
                    cam.pitch = std::clamp(cam.pitch - e.motion.yrel * sensitivity, -1.55f, 1.55f);
                }
            }
            auto now = SDL_GetTicks();
            auto *k = SDL_GetKeyboardState(nullptr);
            float speed = std::min(100u, now - last) * (k[SDL_SCANCODE_LSHIFT] ? 1.6f : .46f);
            last = now;
            cam.pos = cam.pos +
                      look(cam.yaw, cam.pitch) * (speed * (k[SDL_SCANCODE_W] - k[SDL_SCANCODE_S])) +
                      look(cam.yaw + pi * .5f) * (speed * (k[SDL_SCANCODE_D] - k[SDL_SCANCODE_A]));
            cam.pos.z += speed * (k[SDL_SCANCODE_SPACE] - k[SDL_SCANCODE_LCTRL]);
            viewport();
            view.scene(cam, 16.f / 9, 0, false);
            ui.begin(16.f / 9);
            labelAt(960, 33, 40, scene.title, paper, .5);
            labelAt(960, 995, 29,
                    "WASD   FLY       SPACE / CTRL   HEIGHT       R   RESET       ESC   BACK", paper,
                    .5);
            SDL_GL_SwapWindow(window);
            SDL_Delay(6);
        }
        SDL_SetRelativeMouseMode(SDL_FALSE);
    }
    void settings() {
        ui.rect(0, 0, 1920, 1080, 0, .46);
        image("options").draw(599, 196);
        labelAt(960, 203, 34, "OPTIONS", paper, .5);
        labelAt(689, 264, 24, "GENERAL", gold, .5);
        image("options-line-on").draw(619, 293);
        auto slider = [&](int by, const std::string &title, float &v, float a, float b) {
            labelAt(800, by, 29, title);
            if (held && inside(801, by + 32, 448, 50))
                v = a + (b - a) * std::clamp((x - 814) / 424, 0.f, 1.f);
            float amount = (v - a) / (b - a);
            labelAt(1240, by, 26, std::to_string(int(amount * 100 + .5)) + "%", gold, 1);
            ui.rect(814, by + 54, 424, 5, 0x44505b);
            ui.rect(814, by + 54, 424 * amount, 5, gold);
            ui.rect(810 + 424 * amount, by + 46, 9, 20, paper);
        };
        slider(313, "MUSIC", music, 0, 1);
        slider(432, "EFFECTS", effects, 0, 1);
        slider(551, "MOUSE SENSITIVITY", mouse, .0003, .0083);
        if (button(800, 683, 436, 51, "TOGGLE FULLSCREEN    /    F11"))
            toggle();
        if (button(627, 806, 134, 56, "RESET")) {
            music = .42;
            effects = .8;
            mouse = .0023;
        }
        if (button(997, 806, 143, 56, "APPLY", true)) {
            sound.volume(music, effects);
            sensitivity = mouse;
            switchTo(Room);
        }
        if (button(1150, 806, 143, 56, "CANCEL"))
            switchTo(Room);
    }
    void toggle() {
        SDL_SetWindowFullscreen(window, (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)
                                            ? 0
                                            : SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    void key(SDL_Keycode code) {
        if (code == SDLK_F11)
            toggle();
        if (code == SDLK_ESCAPE) {
            if (field)
                setField(0);
            else
                switchTo(page == Room ? Exit : Room);
        } else if (code == SDLK_RETURN || code == SDLK_KP_ENTER) {
            if (field)
                setField(0);
            else if (page == Exit)
                quit = true;
            else if (page == Room || (page == Players && !roster.empty()))
                start();
            else
                switchTo(Room);
        } else if (page == Room) {
            if (code == SDLK_TAB)
                setField(field == 1 ? 2 : 1);
            if (field && code == SDLK_BACKSPACE) {
                auto &s = field == 1 ? player : room;
                if (SDL_GetModState() & KMOD_CTRL)
                    s.clear();
                else if (!s.empty())
                    s.pop_back();
            }
            if (!field && code == SDLK_c)
                switchTo(Characters);
            if (!field && code == SDLK_m)
                switchTo(Maps);
            if (!field && code == SDLK_o)
                switchTo(Settings);
        }
    }
    bool run(std::string reason) {
        switchTo(Room);
        error = reason;
        SDL_SetRelativeMouseMode(SDL_FALSE);
        joining = false;
        sound.clear();
        sound.music("lobby");
        SDL_SetWindowTitle(window, "Sudden Attack 2   /   Lobby");
        while (!joining && !quit) {
            SDL_PumpEvents();
            viewport();
            hover.clear();
            click = false;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT)
                    quit = true;
                if (e.type == SDL_KEYDOWN && !e.key.repeat)
                    key(e.key.keysym.sym);
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                    int w, h, winW, winH;
                    SDL_GetWindowSize(window, &winW, &winH);
                    SDL_GL_GetDrawableSize(window, &w, &h);
                    x = (e.button.x * float(w) / std::max(1, winW) - left) / scale;
                    y = (e.button.y * float(h) / std::max(1, winH) - bottom) / scale;
                    click = true;
                }
                if (e.type == SDL_MOUSEMOTION && held && x < 790)
                    rotation += e.motion.xrel * .35f;
                if (e.type == SDL_TEXTINPUT && field) {
                    auto &s = field == 1 ? player : room;
                    std::string candidate = s + e.text.text;
                    if (label(candidate, field == 1 ? 16 : 40))
                        s = candidate;
                }
            }
            image(page == Characters ? "customize" : page == Maps ? "earth" : "lobby").draw(0, 0);
            image("vignette").draw(0, 0);
            if (page == Room)
                mainRoom();
            else if (page == Characters)
                characters();
            else if (page == Maps)
                maps();
            else if (page == Players)
                players();
            else if (page == Settings)
                settings();
            else {
                image("popup").draw(674, 362);
                labelAt(960, 470, 42, "EXIT GAME?", paper, .5);
                if (button(732, 601, 208, 56, "EXIT", true))
                    quit = true;
                if (button(981, 601, 208, 56, "CANCEL"))
                    switchTo(Room);
            }
            if (!hover.empty() && hover != lastHover)
                sound.play("over", .22f);
            lastHover = hover;
            if (inspect >= 0)
                explore();
            SDL_GL_SwapWindow(window);
            SDL_Delay(12);
        }
        setField(0);
        return !quit;
    }
};
} // namespace sa
