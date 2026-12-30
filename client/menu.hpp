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
    struct Listing {
        int id, map, players, bots, red, blue, goal, status;
        std::string name;
    };
    std::vector<Listing> rooms;
    int listedID = 0, directoryPage = 0;
    Uint32 refreshed = 0;
    void browse() {
        if (!label(player, 16)) {
            error = "Enter a player name";
            return;
        }
        if (page != Directory) {
            rooms.clear();
            directoryPage = 0;
        }
        closeLookup();
        switchTo(Directory);
        refreshed = SDL_GetTicks();
        try {
            lookup.emplace(net::dial(host, port));
            lookupStart = refreshed;
            lookup->output = "SA2R4 " + player + "\nCQ_ListRooms\n";
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void directory() {
        if (!lookup && SDL_GetTicks() - refreshed >= 8000)
            browse();
        readRoster();
        back("NORMAL BATTLE");
        image("room-list").draw(341, 277);
        labelAt(370, 203, 38, "TEAM DEATHMATCH", gold);
        labelAt(1538, 209, 26, std::to_string(rooms.size()) + " ROOMS", paper, 1);
        for (auto [x, title] : std::initializer_list<std::pair<int, const char *>>{
                 {375, "ROOM"}, {842, "MAP"}, {1080, "PLAYERS"}, {1235, "SCORE"}, {1380, "STATUS"}})
            labelAt(x, 291, 27, title, muted);
        if (directoryPage * 8 >= int(rooms.size()))
            directoryPage = 0;
        for (int i = directoryPage * 8; i < std::min(int(rooms.size()), directoryPage * 8 + 8); i++) {
            const auto &r = rooms[i];
            int y = 349 + 62 * (i % 8);
            bool full = r.players >= maxPlayers;
            ui.rect(363, y, 1190, 59, inside(363, y, 1190, 59) ? 0x495361 : 0x131b23, .94f);
            labelAt(375, y + 14, r.name.size() > 25 ? 18 : 26, r.name, paper);
            labelAt(842, y + 14, 25, arena(r.map).title);
            labelAt(1080, y + 14, 25, std::to_string(r.players) + " / 16", paper);
            if (r.bots)
                labelAt(1157, y + 18, 19, "+" + std::to_string(r.bots) + " AI", muted);
            labelAt(1235, y + 14, 25, std::to_string(r.red) + "  :  " + std::to_string(r.blue));
            labelAt(1380, y + 14, 24,
                    full            ? "FULL"
                    : r.status == 2 ? "RESULTS"
                    : r.status      ? "PLAYING"
                                    : "WAITING",
                    full ? muted : gold);
            if (!full && press("room" + std::to_string(r.id), 363, y, 1190, 59)) {
                room = r.name;
                mapID = r.map;
                listedID = r.id;
                start();
            }
        }
        if (rooms.empty() || !error.empty())
            labelAt(960, 558, 31,
                    !error.empty() ? error
                    : lookup       ? "CONNECTING..."
                                   : "NO MATCHES YET",
                    gold, .5f);
        if (button(380, 893, 220, 59, "REFRESH"))
            browse();
        if (rooms.size() > 8 && button(783, 893, 276, 59, directoryPage ? "PREVIOUS" : "NEXT"))
            directoryPage = 1 - directoryPage;
        if (button(1245, 893, 319, 59, "CREATE ROOM", true))
            switchTo(Room);
    }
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
            lookup->output = "SA2R4 " + player + "\nCQ_RoomList " + room + "\n";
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
            if (page == Directory) {
                if (tag != "SA_ListRooms" || !(in >> n) || n < -1 || n > 16)
                    return false;
                std::vector<Listing> fresh;
                for (int i = 0; i < n; i++) {
                    Listing r;
                    if (!(in >> r.id >> r.name >> r.map >> r.players >> r.bots >> r.red >> r.blue >>
                          r.goal >> r.status) ||
                        !label(r.name, 40) || r.id < 1 || r.map < 1 || r.map > int(arenas.size()) ||
                        r.players < 1 || r.players > maxPlayers || r.bots < 0 ||
                        r.bots > maxPlayers - r.players || r.status < 0 || r.status > 2)
                        return false;
                    fresh.push_back(r);
                }
                if (n < 0)
                    error = "PRIVATE SERVER   /   ENTER THE ROOM NAME IN CREATE ROOM";
                rooms.swap(fresh);
                done = true;
                refreshed = SDL_GetTicks();
                return true;
            }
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
    enum Page { Room, Characters, Maps, Settings, Players, Directory, Exit } page = Room;
    bool click = false, held = false, joining = false, quit = false;
    float x = 0, y = 0, rotation = 125, scale = 1;
    int left = 0, bottom = 0, viewW = 0, viewH = 0, team = 0, field = 0, lastModel = -1, inspect = -1;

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
        if (p != Players && p != Directory)
            closeLookup();
        page = p;
        if (p != Players)
            listedID = 0;
        error.clear();
        setField(0);
        if (page == Settings)
            optionsStart();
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
    // Keep all Scaleform hit rectangles in the original centered 1920x1080
    // coordinate system. The background and 3D scene fill any extra width.
    int canvasWidth = 1920;
    float margin = 0;
    float stageAspect() const { return float(canvasWidth) / std::max(1, viewH); }
    void stage() {
        glViewport(0, bottom, canvasWidth, viewH);
        ui.begin(stageAspect());
        glTranslatef(margin, 0, 0);
    }
    void background(Sprite &image) {
        float w = 1920 + 2 * margin, h = w * image.h / image.w;
        image.fit(-margin, (1080 - h) / 2, w, h);
    }
    void viewport(bool clear = true) {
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
        canvasWidth = w;
        margin = (1080 * stageAspect() - 1920) / 2;
        glClearColor(.018, .021, .025, 1);
        if (clear)
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        stage();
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
        stage();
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
        labelAt(966, 737, 26, "Choose a room name or browse the match list.", muted);
        labelAt(966, 774, 26, "Teams balance when players join.", muted);
        if (!error.empty())
            labelAt(946, 865, 30, error, ui.red);
        if (button(925, 967, 230, 57, "OPTIONS"))
            switchTo(Settings);
        if (button(1170, 967, 280, 57, "ROOM LIST"))
            browse();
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
        ui.rect(-margin, 0, 1920 + 2 * margin, 1080, 0, .72f);
        labelAt(960, 494, 45, "Loading " + scene.title, paper, .5);
        SDL_GL_SwapWindow(window);
        View view(scene);
        SDL_SetRelativeMouseMode(SDL_TRUE);
        Uint32 last = SDL_GetTicks();
        bool moving = true;
        while (moving && !quit) {
            auto frame = SDL_GetPerformanceCounter();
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
            view.scene(cam, stageAspect(), 0);
            previewPost.apply(&view.env);
            stage();
            labelAt(960, 33, 40, scene.title, paper, .5);
            labelAt(960, 995, 29,
                    "WASD   FLY       SPACE / CTRL   HEIGHT       R   RESET       ESC   BACK", paper,
                    .5);
            SDL_GL_SwapWindow(window);
            pace(frame);
        }
        SDL_SetRelativeMouseMode(SDL_FALSE);
    }
    Options draft;
    std::vector<Size> sizes;
    Post previewPost;
    int category = 3, binding = -1, bindPage = 0;
    bool confirming = false;
    Uint32 promptStart = 0;
    void optionsStart() {
        draft = prefs;
        sizes = resolutions(window);
        binding = -1;
        confirming = false;
    }
    void discard() {
        if (confirming)
            displayMode(window, prefs);
        confirming = false;
        sound.adjust(prefs);
        switchTo(Room);
    }
    void apply() {
        if (!confirming && draft.differentDisplay(prefs)) {
            if (!displayMode(window, draft)) {
                displayMode(window, prefs);
                error = "DISPLAY MODE UNAVAILABLE";
                return;
            }
            promptStart = SDL_GetTicks();
            confirming = true;
            return;
        }
        if (!draft.write()) {
            error = "COULD NOT SAVE SETTINGS";
            if (confirming)
                displayMode(window, prefs);
            confirming = false;
            return;
        }
        prefs = draft;
        sound.adjust(prefs);
        sensitivity = prefs.input().speed();
        confirming = false;
        switchTo(Room);
    }
    void toggle() {
        Options next = prefs;
        next.mode = prefs.mode == 1 ? 0 : 1;
        if (displayMode(window, next))
            prefs = next;
        else
            displayMode(window, prefs);
    }
    void pointer(const SDL_MouseButtonEvent &button) {
        int w, h, winW, winH;
        SDL_GetWindowSize(window, &winW, &winH);
        SDL_GL_GetDrawableSize(window, &w, &h);
        x = (button.x * float(w) / std::max(1, winW) - left) / scale;
        y = (button.y * float(h) / std::max(1, winH) - bottom) / scale;
        click = true;
    }
    void optionsEvent(const SDL_Event &e) {
        int key = Controls::event(e);
        if (!key)
            return;
        if (binding >= 0) {
            if (key == SDL_SCANCODE_ESCAPE)
                binding = -1;
            else if (Controls::allowed(key)) {
                if (key >= scrollUp && binding <= Leap && binding != Turn && binding != ToggleWalk)
                    return;
                draft.input().bind(binding, key == SDL_SCANCODE_BACKSPACE ? 0 : key);
                binding = -1;
            }
            return;
        }
        if (key == SDL_SCANCODE_ESCAPE)
            discard();
        else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)
            apply();
        else if (key == mouseKey + 1)
            pointer(e.button);
        else if (!confirming && key == SDL_SCANCODE_TAB)
            category = (category + 1) % 7;
    }
    void settings() {
        ui.rect(-margin, 0, 1920 + 2 * margin, 1080, 0, .46);
        if (confirming) {
            auto elapsed = SDL_GetTicks() - promptStart;
            if (elapsed >= 15000) {
                discard();
                return;
            }
            image("popup").draw(674, 362);
            labelAt(960, 455, 36, "KEEP DISPLAY SETTINGS?", paper, .5);
            labelAt(960, 514, 28, "REVERTING IN " + std::to_string(15 - elapsed / 1000) + " SECONDS",
                    gold, .5);
            if (button(732, 601, 208, 56, "KEEP", true))
                apply();
            if (button(981, 601, 208, 56, "REVERT"))
                discard();
            return;
        }
        image("options").draw(599, 196);
        labelAt(960, 203, 34, "OPTIONS", paper, .5);
        const char *sections[] = {"HANDLING", "CONTROL", "GAMEPLAY", "GRAPHICS",
                                  "SOUND",    "KEYS",    "CROSSHAIR"};
        for (int i = 0; i < 7; ++i) {
            float top = 260 + i * 45;
            bool hot = inside(619, top, 138, 40);
            if (press(sections[i], 619, top, 138, 40))
                category = i;
            if (hot || category == i)
                ui.rect(619, top, 138, 39, 0x29323b, .77);
            labelAt(688, top + 5, 24, sections[i], i == category ? gold : hot ? paper : muted, .5f);
            image(i == category ? "options-line-on" : "options-line").fit(619, top + 38, 138, 3);
        }
        int row = 0;
        auto line = [&](std::string name) {
            float y = 260 + row++ * 42;
            if (inside(775, y, 515, 40))
                ui.rect(775, y, 515, 40, 0x222932, .77);
            labelAt(787, y + 6, 24, name);
            ui.rect(779, y + 40, 511, 1, 0x36434e, .6);
            return y;
        };
        auto choice = [&](std::string name, std::string value) {
            float y = line(name);
            int change = 0;
            for (int dir : {-1, 1}) {
                int px = dir < 0 ? 1032 : 1251;
                bool hot = inside(px, y + 3, 36, 34);
                ui.rect(px, y + 3, 36, 34, hot ? gold : 0x252d35);
                labelAt(px + 18, y + 3, 27, dir < 0 ? "<" : ">", hot ? black : paper, .5);
                if (press(name + std::to_string(dir), px, y + 3, 36, 34))
                    change = dir;
            }
            if (press(name, 1068, y, 183, 40))
                change = 1;
            labelAt(1160, y + 6, value.size() > 13 ? 20 : 24, value, gold, .5);
            return change;
        };
        auto cycle = [&](const char *name, int &v, std::initializer_list<const char *> values) {
            int step = choice(name, values.begin()[v]);
            int n = values.size();
            v = (v + step + n) % n;
            return step;
        };
        auto flag = [&](const char *name, int &v) { cycle(name, v, {"OFF", "ON"}); };
        auto slider = [&](const char *name, int &v, int lo, int hi) {
            float by = line(name);
            if ((held || click) && inside(1022, by, 212, 40)) {
                v = lo + int((hi - lo) * std::clamp((x - 1033) / 190, 0.f, 1.f) + .5f);
                click = false;
            }
            float amount = float(v - lo) / (hi - lo);
            ui.rect(1033, by + 18, 190, 4, 0x3c4855);
            ui.rect(1033, by + 18, 190 * amount, 4, gold);
            ui.rect(1030 + 190 * amount, by + 11, 6, 18, paper);
            labelAt(1277, by + 6, 24, std::to_string(v), gold, 1);
        };
        auto &d = draft;
        auto &control = d.input();
        if (category == 3) {
            int step = choice("RESOLUTION", std::to_string(d.width) + " x " + std::to_string(d.height));
            if (step) {
                int at = std::find(sizes.begin(), sizes.end(), Size{d.width, d.height}) - sizes.begin();
                auto size = sizes[(at + step + sizes.size()) % sizes.size()];
                d.width = size.first;
                d.height = size.second;
                error.clear();
            }
            cycle("SCREEN MODE", d.mode, {"BORDERLESS", "WINDOWED", "FULLSCREEN"});
            slider("BRIGHTNESS", d.brightness, 0, 100);
            auto levels = {"HIGH", "MEDIUM", "LOW", "LOWEST"};
            if (cycle("QUALITY", d.quality, levels))
                d.preset(d.quality);
            cycle("MAX FPS", d.fps, {"120", "84", "62"});
            cycle("DYNAMIC SHADOWS", d.shadow, {"ON", "OFF"});
            cycle("AMBIENT OCCLUSION", d.ao, {"ON", "OFF"});
            cycle("LIGHTING", d.lighting, levels);
            cycle("LEVEL DETAIL", d.level, levels);
            cycle("TEXTURE DETAIL", d.texture, levels);
            cycle("EFFECT DETAIL", d.effect, levels);
            cycle("CHARACTER DETAIL", d.character, {"HIGH", "MEDIUM", "LOW"});
        } else if (category == 4) {
            slider("MASTER", d.master, 0, 100);
            flag("BACKGROUND MUSIC", d.bgm);
            slider("MUSIC VOLUME", d.music, 0, 100);
            flag("EFFECTS", d.sfx);
            slider("EFFECTS VOLUME", d.effects, 0, 100);
            for (auto [name, field] :
                 std::initializer_list<std::pair<const char *, int *>>{{"WEAPON SOUNDS", &d.gunStyle},
                                                                       {"HIT SOUNDS", &d.hitStyle},
                                                                       {"FOOTSTEPS", &d.footStyle},
                                                                       {"KILL VOICES", &d.killStyle}})
                cycle(name, *field, {"SA2", "SA1"});
            if (button(790, 693, 230, 48, "TEST WEAPON"))
                sound.play(d.gunStyle ? "sa1-shot" : "shot1");
            if (button(1030, 693, 248, 48, "TEST VOICE"))
                sound.play(d.killStyle ? "sa1-Headshot" : "Headshot");
        } else if (category == 0) {
            cycle("FIELD OF VIEW", d.fov, {"SA1   85", "SA2   90"});
            labelAt(788, 380, 26, "QUICK PRESETS", gold);
            if (button(790, 433, 230, 48, "ORIGINAL     SA1"))
                d.style(0);
            if (button(1030, 433, 248, 48, "REALITY     SA2"))
                d.style(1);
            labelAt(790, 515, 23, "CHANGES RESOLUTION, FIELD OF VIEW AND SOUND STYLE", muted);
            labelAt(790, 557, 23, "SA1     1280 x 960          /          SA2     1280 x 720", paper);
        } else if (category == 1) {
            cycle("CONTROL PROFILE", d.profile, {"1", "2"});
            auto &c = d.input();
            slider("MOUSE SENSITIVITY", c.sensitivity, 1, 100);
            flag("INVERT Y", c.invert);
            flag("ACCELERATION", c.acceleration);
            cycle("PRECISION AIM", c.hold, {"CLICK", "HOLD"});
            flag("HIT MARKER", d.hitMarker);
            flag("FOOTSTEP BOOST", d.boost);
            slider("AMPLIFICATION", d.amplification, 1, 10);
            if (button(789, 673, 490, 47, "EDIT KEY BINDINGS"))
                category = 5;
        } else if (category == 2) {
            cycle("TEAMMATES", d.labels, {"OFF", "NAME", "ICON", "NAME   K / D"});
            flag("BLOOD", d.blood);
            flag("HP AND AMMO", d.health);
            cycle("WEAPON HAND", d.hand, {"RIGHT", "LEFT"});
            flag("MUZZLE FLASH", d.flash);
            flag("EJECT SHELLS", d.shell);
            flag("RELOAD PROGRESS", d.reloadBar);
            flag("DEATH EFFECT", d.death);
            flag("2D PORTRAIT", d.portrait);
            if (button(789, 693, 490, 47, "EDIT CROSSHAIR"))
                category = 6;
        } else if (category == 5) {
            int plus = choice("BINDINGS   /   PROFILE " + std::to_string(d.profile + 1),
                              std::to_string(bindPage + 1) + "  /  3");
            bindPage = (bindPage + plus + 3) % 3;
            for (int i = bindPage * 11; i < std::min(int(ActionCount), bindPage * 11 + 11); ++i) {
                auto name = defaults[i].label;
                float by = line(name);
                ui.rect(1030, by + 3, 257, 34, inside(1030, by, 257, 40) ? 0x394753 : 0x222831);
                labelAt(1158, by + 5, 23,
                        binding == i ? "PRESS A KEY" : Controls::name(control.keys[i]), gold, .5);
                if (press(name, 1030, by, 257, 40))
                    binding = i;
            }
            if (binding >= 0)
                labelAt(689, 645, 19, "BACKSPACE", gold, .5);
            if (binding >= 0)
                labelAt(689, 672, 19, "TO CLEAR", gold, .5);
        } else {
            cycle("TYPE", d.crosshair, {"A", "B", "C", "D"});
            flag("ENEMY COLOR", d.autoColor);
            flag("CUSTOM", d.custom);
            cycle("COLOR", d.tint, {"GREEN", "WHITE", "CYAN", "YELLOW", "PINK"});
            slider("GAP", d.gap, 0, 20);
            slider("LENGTH", d.length, 1, 24);
            ui.rect(788, 550, 491, 184, 0x242f39);
            ui.cross(1033, 642, d, false);
            labelAt(1033, 690, 22, "PREVIEW", muted, .5);
        }
        if (!error.empty())
            labelAt(1031, 765, 20, error, gold, .5);
        sound.adjust(d);
        if (button(627, 806, 134, 56, "RESET"))
            draft = Options{};
        if (button(997, 806, 143, 56, "APPLY", true))
            apply();
        if (button(1150, 806, 143, 56, "CANCEL"))
            discard();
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
            if (!field && code == SDLK_b)
                browse();
            if (!field && code == SDLK_c)
                switchTo(Characters);
            if (!field && code == SDLK_m)
                switchTo(Maps);
            if (!field && code == SDLK_o)
                switchTo(Settings);
        }
    }
    void overlay() {
        bool clicked = click;
        float px = x, py = y;
        viewport(false);
        if (clicked) {
            x = px;
            y = py;
        }
        settings();
        previewPost.apply(nullptr, page == Settings ? draft.brightness : prefs.brightness);
        click = false;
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
            auto frame = SDL_GetPerformanceCounter();
            SDL_PumpEvents();
            viewport();
            hover.clear();
            click = false;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT)
                    quit = true;
                if (page == Settings) {
                    optionsEvent(e);
                    continue;
                }
                if (e.type == SDL_KEYDOWN && !e.key.repeat)
                    key(e.key.keysym.sym);
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT)
                    pointer(e.button);
                if (e.type == SDL_MOUSEMOTION && held && x < 790)
                    rotation += e.motion.xrel * .35f;
                if (e.type == SDL_TEXTINPUT && field) {
                    auto &s = field == 1 ? player : room;
                    std::string candidate = s + e.text.text;
                    if (label(candidate, field == 1 ? 16 : 40))
                        s = candidate;
                }
            }
            background(image(page == Characters ? "customize" : page == Maps ? "earth" : "lobby"));
            image("vignette").fit(-margin, 0, 1920 + 2 * margin, 1080);
            if (page == Room)
                mainRoom();
            else if (page == Characters)
                characters();
            else if (page == Maps)
                maps();
            else if (page == Directory)
                directory();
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
            previewPost.apply(nullptr, page == Settings ? draft.brightness : prefs.brightness);
            SDL_GL_SwapWindow(window);
            pace(frame);
        }
        setField(0);
        return !quit;
    }
};
} // namespace sa
