#pragma once
#include "lobby_chat.hpp"
#include "loadout.hpp"
#include "hud.hpp"
#include "preview.hpp"
#include "sound.hpp"
#include <optional>
namespace sa {
struct Lobby : Equipment {
    SDL_Window *window;
    Hud &ui;
    Sound &sound;
    int &mapID;
    float &sensitivity;
    std::string &player, &room;
    const Master &master;
    std::string error;
    std::optional<Connection> lookup;
    Uint32 lookupStart = 0;
    std::vector<Pawn> roster;
    struct Listing {
        int id, map, players, bots, red, blue, goal, status;
        std::string name;
    };
    std::vector<Listing> rooms;
    bool bomb = false, rotateMaps = false;
    std::vector<int> playlist;
    std::vector<int> roomRotation() const {
        if (!rotateMaps || listedID)
            return {};
        auto maps = playlist;
        if (maps.empty())
            for (const auto &m : arenas)
                if ((!bomb || m.hasSites()) && m.installed())
                    maps.push_back(m.id);
        for (int id : maps)
            if ((bomb && !arena(id).hasSites()) || !arena(id).installed())
                throw std::runtime_error("Unavailable rotation map " + arena(id).title);
        auto start = std::find(maps.begin(), maps.end(), mapID);
        if (maps.size() < 2 || start == maps.end())
            throw std::runtime_error("Rotation needs the selected map and at least one other map");
        std::rotate(maps.begin(), start, maps.end());
        return maps;
    }
    std::string mode() const { return bomb ? "BOMB MISSION" : "TEAM DEATHMATCH"; }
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
            lookup.emplace(master);
            lookupStart = refreshed;
            lookup->output = "SA2R4 " + player + "\n";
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
        labelAt(370, 203, 38, mode(), gold);
        if (button(835, 198, 290, 48, bomb ? "TEAM DEATHMATCH" : "BOMB MISSION")) {
            bomb = !bomb;
            if (bomb && !arena(mapID).hasSites())
                mapID = 4;
            rooms.clear();
            browse();
            return;
        }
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
            if (!full && !(bomb && r.status) && press("room" + std::to_string(r.id), 363, y, 1190, 59)) {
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
        if (button(1010, 893, 218, 59, "FIND ROOM"))
            search();
        if (rooms.size() > 8 && button(679, 893, 276, 59, directoryPage ? "PREVIOUS" : "NEXT"))
            directoryPage = 1 - directoryPage;
        if (button(1245, 893, 319, 59, "CREATE ROOM", true))
            switchTo(Room);
    }
    int scores[2] = {}, target = 0;
    void closeLookup() { lookup.reset(); }
    void search() {
        if (!label(player, 16) || !label(room, 40)) {
            error = "Enter a player name and room code";
            return;
        }
        switchTo(Players);
        closeLookup();
        roster.clear();
        try {
            lookup.emplace(master);
            lookupStart = SDL_GetTicks();
            lookup->output = "SA2R4 " + player + "\n";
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
            if (tag == "W") {
                if ((" " + s + " ").find(" R1 ") != std::string::npos)
                    lookup->output += "CQ_R1 0\n";
                if (bomb)
                    lookup->output += (" " + s + " ").find(" B2 ") != std::string::npos ?
                                      "CQ_Bomb1 2\n" : "CQ_Bomb1 1\n";
                lookup->output += page == Directory ? "CQ_ListRooms\n" : "CQ_RoomList " + room + "\n";
                return true;
            }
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
            roster.clear();
            if (map <= 0) {
                if (page == Home)
                    return true;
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
            if (page != Home)
                error = lookup->error.empty() ? "Could not reach the server" : lookup->error;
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
        labelAt(370, 196, 43, roster.empty() ? mode() : arena(mapID).title, paper);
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
    enum Page { Home, Room, Characters, Maps, Settings, Players, Directory, Exit } page = Room;
    bool click = false, held = false, joining = false, quit = false;
    float x = 0, y = 0, rotation = 164, scale = 1;
    int left = 0, bottom = 0, viewW = 0, viewH = 0, field = 0, inspect = -1;

    std::string hover, lastHover;
    std::map<std::string, Sprite> art;
    static constexpr int gold = 0xffcf43, paper = 0xf3f5f7, muted = 0xa3b7ca, black = 0x151a23;
    std::array<bool, families.size()> characterAvailable{};
    Lobby(SDL_Window *win, Hud &u, Sound &snd, int &level, float &sens, std::string &nick,
          std::string &code, const Master &server, const Overrides &cli, bool automated)
        : window(win), ui(u), sound(snd), mapID(level), sensitivity(sens), player(nick),
          room(code), master(server) {
        for (size_t i = 0; i < families.size(); ++i) {
            const auto &f = families[i];
            characterAvailable[i] = f.installed() && std::ifstream("assets/" + f.prefix() + "soldier.bin") &&
                                    std::ifstream("assets/preview/" + f.prefix() + "soldier.pose") &&
                                    std::ifstream("assets/inventory/portrait-" + f.key + ".rgba") &&
                                    std::ifstream("assets/menu/character-" + f.key + ".rgba");
        }
        restore(cli, automated, [&](int id) { return weaponAvailable(id); },
                [&](int id) { return characterAvailable[id]; });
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
        if (p == Home) {
            refreshed = 0;
            roster.clear();
        }
        if (p == Settings)
            optionParent = page;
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
    // The movie's layout remains centered on a wide screen, while the
    // original level runs to both display edges.
    struct Scenery {
        LevelView level{"assets/maps/Lobby/"};
        Environment env{"Lobby"};
        Pawn cam;
        Scenery() {
            std::ifstream in("assets/maps/Lobby/camera.txt");
            if (!(in >> cam.pos >> cam.yaw >> cam.pitch))
                throw std::runtime_error("Lobby camera missing");
            cam.pos.z -= 108;
        }
    };
    std::optional<Scenery> scenery;
    Preview heroModel;
    static_assert(firstPrimary + 1 == Preview::newRifles && firstBlade + 1 == Preview::newBlades);
    bool arsenal = View::arsenalInstalled();
    bool magnumAvailable = std::ifstream("assets/Magnum/weapon.frames").good() &&
                           std::ifstream("assets/inventory/weapon-magnum.rgba").good() &&
                           std::ifstream("assets/audio/magnum-shot.wav").good();
    bool trgAvailable = std::ifstream("assets/TRG21/weapon.bin").good() &&
                        std::ifstream("assets/TRG21/scope.rgba").good() &&
                        std::ifstream("assets/inventory/weapon-trg21.rgba").good() &&
                        std::ifstream("assets/audio/trg-shot.wav").good();
    bool mp5Available = std::ifstream("assets/MP5/held.bin").good() &&
                        std::ifstream("assets/MP5/weapon.bin").good() &&
                        std::ifstream("assets/audio/mp5-shot.wav").good() &&
                        std::ifstream("assets/weapon-fx/2901.rgba").good() &&
                        std::ifstream("assets/inventory/weapon-mp5.rgba").good();
    bool cmAvailable = View::cmInstalled() && std::ifstream("assets/inventory/weapon-cm901.rgba").good() &&
                       std::ifstream("assets/audio/cm901-shot.wav").good();
    bool m16Available = std::ifstream("assets/M16/weapon.bin").good() &&
                        std::ifstream("assets/inventory/weapon-m16.rgba").good();
    bool akAvailable = std::ifstream("assets/AK47/weapon.bin").good() &&
                       std::ifstream("assets/inventory/weapon-ak47.rgba").good();
    bool weaponAvailable(int id) const {
        if (id < 0 || id >= cardCount)
            return false;
        if (id >= firstPrimary)
            return arsenal;
        if (id >= firstPistol)
            return sound.extraSidearms;
        switch (id) {
        case akCard: return akAvailable;
        case m16Card: return m16Available;
        case trgCard: return trgAvailable;
        case cmCard: return cmAvailable;
        case mp5Card: return mp5Available;
        case magnumCard: return magnumAvailable;
        default: return true;
        }
    }
    Sprite &thumbnail(int id) {
        if (id >= firstPrimary && id < firstBlade) {
            std::string path = std::string("primaries/") + card(id).name + "/icon";
            return art.try_emplace(path, path).first->second;
        }
        std::string name = card(id).name;
        for (char &c : name)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return inv("weapon-" + name);
    }
    int viewed = 0, inventoryTab = 1, filter = 0, firstRow = 0, previewWeapon = -1;
    bool focusSelection = false, saveFailed = false;
    bool slots = false, description = false;
    float zoom = 1, pan = 0;
    Page returnPage = Home, optionParent = Room;
    Sprite &inv(const std::string &name) {
        return art.try_emplace("inventory/" + name, "inventory/" + name).first->second;
    }
    void road(bool inventory) {
        if (!scenery)
            scenery.emplace();
        auto &location = *scenery;
        auto &camera = location.cam;
        previewPost.beginScene();
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_LIGHTING);
        glClearColor(.12f, .19f, .25f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        View::lens(inventory ? 50 : 58, stageAspect(), 105);
        glRotatef(camera.pitch * 180 / pi, 0, 1, 0);
        glRotatef(-camera.yaw * 180 / pi, 0, 0, 1);
        auto eye = camera.eye();
        glTranslatef(-eye.x, -eye.y, -eye.z);
        location.level.draw(location.env, eye.z, SDL_GetTicks() * .001f);
        previewPost.apply(&location.env, 50, false, 0, true);
        stage();
        ui.rect(-margin, 0, 1920 + 2 * margin, 1080, 0x061324, inventory ? .57f : .31f);
        image("vignette").fit(-margin, 0, 1920 + 2 * margin, 1080);
    }
    void hero(int center) {
        bool storage = page == Characters;
        float w = 900;
        glViewport(left + (center - w * .5f) * scale, bottom, w * scale, viewH);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_NORMALIZE);
        glEnable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        View::lens(34, w / 1080, 1);
        GLfloat light[] = {-.74f, -.34f, .86f, 0}, white[] = {1, 1, 1, 1};
        glLightfv(GL_LIGHT0, GL_POSITION, light);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
        View::light(.78f, .8f, .98f, 1, 1.04f);
        float z = storage ? zoom : 1;
        float framing = storage ? 104 + 57 * (1 - 1 / z) + pan : 105;
        float distance = (storage ? 340 : 276) / z;
        float yaw = storage ? rotation : rotation + 18;
        glTranslatef(distance, 0, -framing);
        glRotatef(yaw, 0, 0, 1);
        int item = storage ? previewWeapon : primary;
        // Preview 3 is the cinematic AK prop. Show the equipped weapon in the lobby.
        heroModel.draw(storage ? viewed : character(),
                       item >= cmCard ? item + 1
                       : item == mp5Card ? 8
                       : item == magnumCard ? 7
                       : item == trgCard ? 6
                       : item == m16Card ? 5
                       : item == akCard ? 4
                                        : item,
                       SDL_GetTicks() * .001f, yaw);
        stage();
    }
    void openInventory(bool weapons, bool shop = false) {
        if (page != Characters)
            returnPage = page;
        switchTo(Characters);
        catalog = shop;
        viewed = character();
        focusSelection = true;
        inventoryTab = weapons ? 0 : 1;
        firstRow = filter = 0;
        zoom = 1;
        pan = 0;
        rotation = 173;
        slots = description = false;
        previewWeapon = weapons ? primary : -1;
    }
    bool catalog = false;
    void equip() {
        if (catalog)
            return;
        if (inventoryTab == 1 && filter <= 2 && characterAvailable[viewed] && viewed != character()) {
            // Selecting the other team's current model only changes sides. Its
            // visible model may be a temporary fallback or a CLI override.
            saveFailed = viewed == equipped[1 - team] ? !swapTeam() : !equipCharacter(viewed);
            sound.play("equip", .45f);
            return;
        }
        if (inventoryTab || !weaponAvailable(previewWeapon) ||
            previewWeapon == weapon(weaponCategory(previewWeapon)))
            return;
        saveFailed = !equipWeapon(previewWeapon);
        if (previewWeapon >= firstPrimary) {
            Pawn p;
            if (previewWeapon >= firstBlade) {
                p.weapon = Gurkha;
                p.melee = melee - firstBlade + 1;
            } else
                p.primary = primary - firstPrimary + 1;
            sound.extendedSound(p, "equip", .45f);
        } else if (previewWeapon == Gurkha)
            sound.play("knife-equip", .45f);
        else if (previewWeapon == secondary)
            sound.play(secondary >= firstPistol ? std::string(card(secondary).name) + "-equip" : secondary == magnumCard ? "magnum-equip" : "usp-equip", .45f);
        else
            sound.play(primary == cmCard ? "cm901-equip" : primary == mp5Card ? "mp5-lobby" : primary == trgCard ? "trg-equip" : primary == m16Card ? "m16-equip" : primary == akCard && sound.clips.count("ak-equip") ? "ak-equip" : "equip", .45f);
    }
    void toolbar() {
        bool storage = page == Characters;
        inv(!storage ? "toolbar" : catalog ? "toolbar-shop" : "toolbar-storage").draw(0, 0);
        const char *titles[] = {"Shop", "Inventory", "Clan battle", "Normal battle", "Clan", "Record"};
        int centers[] = {657, 764, 905, 1016, 1154, 1260};
        for (int i = 0; i < 6; i++) {
            int pos = centers[i];
            bool active = i == 0 || i == 1 || i == 3;
            bool hot = inside(pos - 50, 0, 100, 90);
            labelAt(pos, 5, 16, titles[i],
                    !active                                           ? 0x70777b
                    : hot || (storage && (catalog ? i == 0 : i == 1)) ? gold
                                                                      : paper,
                    .5);
            if (active && press(titles[i], pos - 50, 0, 100, 90)) {
                if (i == 3)
                    browse();
                else
                    openInventory(true, i == 0);
            }
        }
        int bx = storage ? 1880 : 1833;
        image("icon-options").draw(bx, 5);
        labelAt(bx + 13, 32, 14, "Options", paper, .5);
        if (press("options", bx - 10, 2, 48, 53))
            switchTo(Settings);
        if (!storage) {
            image("icon-exit").draw(1880, 5);
            labelAt(1893, 32, 14, "Exit", paper, .5);
            if (press("exit", 1872, 2, 46, 53))
                switchTo(Exit);
        }
    }
    LobbyChat chat;
    static constexpr int chatField = 3;
    float textWidth(const std::string &s, float height) const {
        float width = 0;
        for (unsigned char c : s)
            if (c >= 32 && c < 128)
                width += ui.advance[c - 32] * (height / 44);
        return width;
    }
    void chatPanel() {
        // The room movie leaves the lower left corner for the channel tabs,
        // translucent scrollback and a separate input strip.
        float top = chat.folded ? 1040 : 747;
        ui.rect(0, top, 546, 39, 0x0c121a, .94f);
        const char *tabs[] = {"ALL", "LOBBY", "SYSTEM"};
        for (int i = 0; i < 3; ++i) {
            float x = i * 103;
            bool active = i == chat.filter;
            if (active || inside(x, top, 103, 39))
                ui.rect(x, top, 102, 39, active ? 0x293339 : 0x202a34);
            labelAt(x + 51, top + 8, 19, tabs[i], active ? gold : muted, .5f);
            if (press(tabs[i], x, top, 103, 39)) {
                chat.filter = i;
                chat.scroll = 0;
                chat.folded = false;
            }
        }
        labelAt(488, top + 9, 18, chat.status, chat.users ? 0x69d8c0 : muted, 1);
        if (button(501, top, 44, 37, chat.folded ? "+" : "-")) {
            chat.folded = !chat.folded;
            setField(0);
            return;
        }
        if (chat.folded)
            return;
        ui.rect(0, 786, 546, 251, 0x020609, .68f);
        struct Row { std::string text; int color; };
        std::vector<Row> rows;
        for (const auto &entry : chat.messages) {
            bool system = entry.sender.empty();
            if (chat.filter && chat.filter != (system ? 2 : 1))
                continue;
            int color = system ? 0x52d9c0 : entry.sender == player ? gold : paper;
            auto line = system ? entry.text : entry.sender + "  >  " + entry.text;
            while (!line.empty()) {
                size_t end = 0;
                float width = 0;
                while (end < line.size() && (width += ui.advance[line[end] - 32] * (20.f / 44)) <= 515)
                    ++end;
                if (end < line.size()) {
                    auto cut = line.rfind(' ', end);
                    if (cut != std::string::npos && cut)
                        end = cut + 1;
                }
                rows.push_back({line.substr(0, end), color});
                line.erase(0, end);
            }
        }
        int limit = std::max(0, int(rows.size()) - 10);
        chat.scroll = std::clamp(chat.scroll, 0, limit);
        for (int i = 0, j = limit - chat.scroll; i < 10 && j < int(rows.size()); ++i, ++j)
            labelAt(10, 791 + 24 * i, 20, rows[j].text, rows[j].color);
        if (limit) {
            ui.rect(535, 790, 5, 242, black);
            ui.rect(535, 790 + 209 * (limit - chat.scroll) / limit, 5, 33, gold);
        }
        bool active = field == chatField;
        ui.rect(0, 1037, 546, 43, 0x10151c, .96f);
        ui.rect(0, 1037, 546, 1, active ? gold : 0x52606a);
        labelAt(10, 1046, 20, "LOBBY", gold);
        auto line = chat.draft;
        while (textWidth(line, 21) > 439)
            line.erase(0, 1);
        if (active && (SDL_GetTicks() / 500) % 2)
            line += "|";
        labelAt(87, 1045, 21, line.empty() && !active ? "Click to chat" : line, active ? paper : muted);
        if (press("chat", 0, 1037, 546, 43))
            setField(chatField);
        else if (click && active && !inside(0, 747, 546, 333))
            setField(0);
    }
    void refreshHome() {
        if (!lookup && (!refreshed || SDL_GetTicks() - refreshed >= 8000) &&
            label(player, 16) && label(room, 40)) {
            refreshed = SDL_GetTicks();
            try {
                lookup.emplace(master);
                lookupStart = refreshed;
                lookup->output = "SA2R4 " + player + "\n";
            } catch (const std::exception &) {
                roster.clear();
            }
        }
        readRoster();
    }
    void home() {
        refreshHome();
        hero(465);
        toolbar();
        if (page != Home)
            return;
        image("icon-event").draw(42, 23, .65f);
        labelAt(61, 1, 16, "Events", muted, .5);
        // Match the room movie's map banner and paired team columns.
        // Only the configured room's live roster belongs here.
        image("room").draw(889, 83);
        const auto &m = arena(mapID);
        labelAt(934, 116, 27, mode(), paper);
        labelAt(1790, 116, textWidth(room, 26) > 505 ? 17 : 26, room, gold, 1);
        image("banner-" + m.slug()).draw(920, 165);
        ui.rect(920, 363, 682, 71, 0x050c14, .65f);
        labelAt(942, 372, 44, m.title);
        labelAt(1706, 195, 21, "MATCH TIME", muted, .5);
        labelAt(1706, 227, 35, bomb ? "02:20" : "10:00", paper, .5);
        labelAt(1706, 290, 22, roster.empty() ? "16 PLAYERS" : std::to_string(roster.size()) + " / 16", paper, .5);
        if (button(1625, 359, 164, 48, "MAPS"))
            switchTo(Maps);
        labelAt(934, 445, 27, "RED", ui.red);
        labelAt(1791, 445, 27, "BLUE", ui.blue, 1);
        int positions[2]{};
        for (const auto &p : roster) {
            auto &row = positions[p.team];
            if (row == 8)
                continue;
            int x = 934 + 449 * p.team, y = 487 + row++ * 58;
            if (p.name == player)
                ui.rect(x - 10, y - 3, 431, 50, 0xffcb45, .14f);
            ui.detail("grade-00").draw(x + 5, y + 3);
            labelAt(x + 55, y + 6, 24, p.name);
            labelAt(x + 405, y + 8, 20, std::to_string(p.kills) + " / " + std::to_string(p.deaths), muted, 1);
        }
        if (roster.empty()) {
            int x = 939 + 449 * team;
            ui.detail("grade-00").draw(x, 490);
            labelAt(x + 50, 492, 25, player);
            labelAt(x + 398, 495, 20, families[character()].name, gold, 1);
        } else {
            labelAt(1250, 445, 27, std::to_string(scores[0]), ui.red, 1);
            labelAt(1465, 445, 27, std::to_string(scores[1]), ui.blue);
        }
        bool swap = inside(1341, 441, 48, 40);
        ui.detail(swap ? "room-swap-hover" : "room-swap").draw(1346, 443);
        if (press("swap", 1341, 441, 48, 40))
            saveFailed = !swapTeam();
        ui.rect(557, 933, 295, 95, 0x071019, .72f);
        labelAt(576, 944, 25, player);
        labelAt(576, 982, 21, families[character()].name, team ? ui.blue : ui.red);
        labelAt(834, 982, 21, card(primary).name, gold, 1);
        if (press("player", 557, 933, 295, 95))
            openInventory(false);
        if (!error.empty()) {
            ui.rect(924, 865, 885, 60, 0x08121a, .92f);
            labelAt(944, 879, textWidth(error, 25) > 850 ? 18 : 25, error, ui.red);
        }
        if (button(923, 965, 245, 62, "ROOM LIST"))
            browse();
        if (button(1182, 965, 245, 62, "INVENTORY"))
            openInventory(true);
        if (button(1453, 953, 358, 81, roster.empty() ? "CREATE ROOM" : "JOIN", true)) {
            if (roster.empty())
                switchTo(Room);
            else
                start();
        }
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
        if (button(558, 967, 304, 62, "CHANGE CHARACTER"))
            openInventory(false);
        auto &m = arena(mapID);
        image("room").draw(889, 83);
        labelAt(938, 111, 36, mode(), gold);
        if (button(1300, 105, 266, 47, bomb ? "TEAM DEATHMATCH" : "BOMB MISSION")) {
            bomb = !bomb;
            if (bomb && !arena(mapID).hasSites())
                mapID = 4;
            return;
        }
        labelAt(1792, 115, 29, "CREATE ROOM", muted, 1);
        image("banner-" + m.slug()).draw(920, 165);
        ui.rect(920, 356, 682, 78, 0x050c14, .72);
        labelAt(947, 365, 49, m.title);
        if (button(1621, 187, 169, 47, "MAPS", true))
            switchTo(Maps);
        labelAt(1705, 266, 24, "MATCH TIME", muted, .5);
        labelAt(1705, 299, 43, bomb ? "02:20" : "10:00", paper, .5);
        labelAt(1705, 376, 26, "16 PLAYERS", muted, .5);
        labelAt(1144, 448, 28, "RED TEAM", ui.red, .5);
        labelAt(1590, 448, 28, "BLUE TEAM", ui.blue, .5);
        float row = 945 + 447 * team;
        labelAt(row, 504, 30, player);
        labelAt(row + 392, 504, 28, families[character()].name, gold, 1);
        ui.rect(918, 573, 894, 256, black, .94f);
        edit(1, 964, 598, 780, "PLAYER", player);
        edit(2, 964, 660, 780, "ROOM", room);
        if (button(964, 720, 410, 48, rotateMaps ? "MAP ROTATION ON" : "MAP ROTATION OFF"))
            rotateMaps = !rotateMaps;
        labelAt(1400, 731, 24, rotateMaps ? (playlist.empty() ? "All available maps" : "Custom playlist")
                                           : "Repeat selected map", muted);
        labelAt(966, 774, 26, bomb ? "First to five rounds. Both teams must join to start." : "Teams balance when players join.", muted);
        if (!error.empty())
            labelAt(946, 865, 30, error, ui.red);
        if (button(925, 967, 230, 57, "OPTIONS"))
            switchTo(Settings);
        if (button(1170, 967, 280, 57, "ROOM LIST"))
            browse();
        if (button(739, 49, 119, 51, "BACK"))
            switchTo(Home);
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
            switchTo(page == Directory ? Home : Room);
    }
    void characters() {
        hero(448);
        toolbar();
        if (page != Characters)
            return;
        inv("panel").draw(806, 141);
        const char *tabs[] = {"Weapons", "Characters", "Items", "Storage"};
        for (int i = 0; i < 4; i++) {
            int px = 826 + 205 * i;
            bool hot = inside(px, 104, 202, 54);
            std::string name = i ? "tab" : "tab-first";
            if (i == inventoryTab)
                name += "-on";
            else if (hot)
                name = "tab-hover";
            inv(name).draw(px, 104);
            labelAt(px + 101, 121, 18, tabs[i], inventoryTab == i ? gold : muted, .5);
            if (press(tabs[i], px, 104, 202, 54)) {
                filter = firstRow = 0;
                inventoryTab = i;
                viewed = character();
                focusSelection = true;
                previewWeapon = i == 0 ? primary : -1;
                zoom = 1;
                pan = 0;
            }
        }
        bool backHot = inside(1672, 104, 60, 56);
        image(backHot ? "back-over" : "back").fit(1672, 104, 49, 46);
        if (press("back", 1672, 104, 60, 56)) {
            switchTo(returnPage);
            return;
        }
        const char *filters[][6] = {{"All", "Primary", "Secondary", "Melee", "Other", "Supply box"},
                                    {"All", "Red", "Blue", "Supply box"},
                                    {"All", "Reset", "Other", "Supply box"},
                                    {"All", "Cash items", "Gifts", "Rewards"}};
        for (int i = 0; i < (inventoryTab ? 4 : 6); ++i) {
            int x = 833 + 139 * i;
            if (i == filter) {
                inv("filter-on").draw(x, 159);
                inv("filter-line").draw(x, 203);
            }
            labelAt(x + 73, 173, 18, filters[inventoryTab][i], i == filter ? gold : muted, .5);
            if (press(filters[inventoryTab][i], x, 159, 139, 47)) {
                filter = i;
                firstRow = 0;
                focusSelection = true;
                if (inventoryTab == 1 && i <= 2)
                    viewed = i ? equipped[i - 1] : character();
                else if (!inventoryTab && i <= 3)
                    previewWeapon = i ? weapon(i - 1) : primary;
            }
        }
        bool people = inventoryTab == 1;
        std::vector<int> list;
        if (people) {
            for (int id : {16, 17, 10, 11, 8, 9, 2, 1, 0, 3, 4, 5, 6, 7, 12, 13, 14, 15})
                if (characterAvailable[id] && (!filter || families[id].team == filter - 1))
                    list.push_back(id);
        } else if (!inventoryTab) {
            std::vector<int> order{M4A1, akCard, m16Card, cmCard, trgCard, mp5Card};
            for (int id = firstPrimary; id < firstBlade; ++id)
                order.push_back(id);
            order.insert(order.end(), {USP45, magnumCard});
            for (int id = firstPistol; id < firstPrimary; ++id)
                order.push_back(id);
            order.push_back(Gurkha);
            for (int id = firstBlade; id < cardCount; ++id)
                order.push_back(id);
            for (int id : order)
                if (weaponAvailable(id) && (!filter || filter == weaponCategory(id) + 1))
                    list.push_back(id);
            if (std::find(list.begin(), list.end(), previewWeapon) == list.end())
                previewWeapon = list.empty() ? -1 : list.front();
        }
        if (focusSelection) {
            const auto it = std::find(list.begin(), list.end(), people ? viewed : previewWeapon);
            if (it != list.end())
                firstRow = std::max(0, int(it - list.begin()) / 3 - 2);
            focusSelection = false;
        }
        int scroll = std::max(0, (int(list.size()) + 2) / 3 - 3);
        if (scroll) {
            ui.rect(1701, 217, 7, 481, 0x10151a);
            if ((click || held) && inside(1698, 217, 16, 481)) {
                firstRow = std::clamp(int((y - 217) * (scroll + 1) / 481), 0, scroll);
                click = false;
            }
            ui.rect(1701, 217 + 380 * firstRow / scroll, 7, 100, 0xa3b7ca);
        }
        firstRow = std::clamp(firstRow, 0, scroll);
        for (int j = 0; j < 9 && j + 3 * firstRow < int(list.size()); j++) {
            int id = list[j + 3 * firstRow], x = 836 + 290 * (j % 3), y = 217 + 163 * (j / 3);
            bool hot = inside(x, y, 284, 158), chosen = people ? id == viewed : id == previewWeapon;
            if (people) {
                auto &f = families[id];
                image(std::string(f.team ? "card-blue" : "card-red") + (hot ? "-over" : ""))
                    .draw(x - 4, y - 4);
                inv("portrait-" + f.key).draw(x, y + 2);
                labelAt(x + 7, y + 7, 18, f.name + (id >= 10 ? (f.team ? " (Blue)" : " (Red)") : ""));
            } else {
                inv(hot ? "weapon-hover" : "weapon").draw(x - 4, y - 4);
                thumbnail(id).draw(x + 10, y + 17);
                labelAt(x + 7, y + 6, 20, card(id).name);
            }
            if (chosen)
                image("card-selected").draw(x - 4, y - 4);
            if (people ? equipped[families[id].team] == id
                       : id == primary || id == secondary || id == melee) {
                inv("equipped").draw(x + 183, y + 120);
                labelAt(x + 220, y + 127, 15, "Equipped", gold);
            }
            if (press("card" + std::to_string(id), x, y, 284, 158)) {
                if (people)
                    viewed = id;
                else
                    previewWeapon = id;
            }
        }
        if (list.empty())
            labelAt(1260, 424, 28, "No items", muted, .5f);
        bool canEquip = !catalog && !list.empty() &&
                        (people || (!inventoryTab && previewWeapon != primary &&
                                    previewWeapon != secondary && previewWeapon != melee && previewWeapon >= 0));
        inv(canEquip && inside(1384, 706, 165, 64) ? "use-hover" : "use")
            .draw(1384, 706, canEquip ? 1 : .5);
        labelAt(1475, 725, 20, catalog ? "Owned" : "Equip", canEquip ? paper : muted, .5);
        if (canEquip && press("equip", 1384, 706, 165, 64))
            equip();
        inv("delete").draw(1550, 706, .45);
        labelAt(1644, 725, 20, "Delete", muted, .5);
        if (!list.empty()) {
            inv("info").draw(833, 771);
            inv("info-side").draw(1447, 800);
            for (int i = 0; i < 2; i++) {
                inv(description == bool(i) ? "info-tab-on" : "info-tab").draw(1447 + i * 133, 771);
                labelAt(1512 + i * 133, 776, 17, i ? "Description" : "Stats",
                        description == bool(i) ? gold : paper, .5);
                if (press(i ? "desc" : "stats", 1447 + i * 133, 771, 130, 29))
                    description = i;
            }
            if (people) {
                auto &f = families[viewed];
                inv(f.team ? "info-blue" : "info-red").draw(833, 771);
                image("character-" + f.key).fit(969, 771, 336, 265);
                labelAt(846, 779, 21, f.name);
                labelAt(1464, 830, 21, description ? f.name : f.team ? "Blue team" : "Red team", paper);
                labelAt(1464, 865, 19, equipped[f.team] == viewed ? "Equipped" : "Available", gold);
            } else if (previewWeapon >= 0) {
                auto &item = card(previewWeapon);
                thumbnail(previewWeapon).fit(877, 780, 519, 259);
                labelAt(846, 779, 29, item.name, gold);
                if (description)
                    labelAt(1460, 830, 24, filters[0][weaponCategory(previewWeapon) + 1]);
                else {
                    labelAt(1460, 822, 21, "Damage       " + std::to_string(int(item.damage)));
                    labelAt(1460, 865, 21, "Range          " + std::to_string(int(item.reach)));
                    if (item.capacity)
                        labelAt(1460, 908, 21,
                                "Ammo          " + std::to_string(item.capacity) + " / " +
                                    std::to_string(item.reserve));
                }
            }
        }
        if (!catalog) {
            int sx = slots ? 389 : 794;
            inv(slots                      ? "slots-close"
                : inside(sx, 200, 32, 586) ? "slots-open-hover"
                                           : "slots-open")
                .draw(sx, 200);
            if (press("slots", sx, 200, 32, 586))
                slots = !slots;
            if (slots) {
                inv("slots").draw(389, 199);
                for (int i = 0; i < 10; i++) {
                    int x = 412 + 205 * (i / 5), y = 200 + 117 * (i % 5);
                    int entry = i == USP45 ? secondary : i == Gurkha ? melee : i ? -2 : primary;
                    inv(entry == previewWeapon   ? "slot-on"
                        : inside(x, y, 204, 114) ? "slot-hover"
                                                 : "slot")
                        .draw(x, y);
                    if (i < 3) {
                        thumbnail(entry).fit(x + 13, y + 13, 177, 89);
                        labelAt(x + 9, y + 8, 17, card(entry).name);
                        if (press("slot" + std::to_string(i), x, y, 204, 114)) {
                            previewWeapon = entry;
                            focusSelection = true;
                            inventoryTab = filter = firstRow = 0;
                        }
                    } else
                        inv("slot-empty").draw(x + 91, y + 35, .5f);
                }
            }
        }
        labelAt(448, 938, 27, player, paper, .5);
    }
    void maps() {
        back("SELECT MAP");
        for (auto &m : arenas) {
            int n = m.id - 1, bx = 127 + 335 * (n % 5), by = 171 + (n / 5) * 266;
            bool hot = inside(bx, by, 322, 242);
            bool installed = m.installed() && (!bomb || m.hasSites());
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
        labelAt(960, 999, 28, mode(), muted, .5);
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
            previewPost.beginScene();
            view.scene(cam, stageAspect(), 0, now * .001f);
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
        switchTo(optionParent);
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
        switchTo(optionParent);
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
            int quality = d.maxGraphics() ? 0 : d.quality + 1;
            if (cycle("QUALITY", quality, {"MAX GRAPHICS", "HIGH", "MEDIUM", "LOW", "LOWEST"})) {
                if (quality == 0)
                    d.setMaxGraphics();
                else {
                    d.preset(quality - 1);
                    d.ssaa = 0;
                }
            }
            cycle("MAX FPS", d.fps, {"120", "84", "62", "Uncapped"});
            cycle("DYNAMIC SHADOWS", d.shadow, {"ON", "OFF"});
            cycle("AMBIENT OCCLUSION", d.ao, {"ON", "OFF"});
            cycle("LIGHTING", d.lighting, levels);
            cycle("LEVEL DETAIL", d.level, levels);
            cycle("TEXTURE DETAIL", d.texture, levels);
            cycle("EFFECT DETAIL", d.effect, levels);
            cycle("CHARACTER DETAIL", d.character, {"HIGH", "MEDIUM", "LOW"});
            cycle("SUPERSAMPLING", d.ssaa, {"OFF", "4X"});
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
            int degrees = d.fieldOfView();
            slider("FIELD OF VIEW", degrees, Options::minFov, Options::maxFov);
            int actual = int(std::lround(360.f / pi * std::atan(horizontalTangent(degrees, stageAspect()))));
            labelAt(788, 312, 22, "16:9 BASE     /     CURRENT HORIZONTAL VIEW   " +
                    std::to_string(actual) + " DEG", muted);
            int bx = 790;
            for (int angle : {85, 90, 100, 110, 120}) {
                if (button(bx, 355, 91, 44, std::to_string(angle), degrees == angle))
                    degrees = angle;
                bx += 99;
            }
            d.setFieldOfView(degrees);
            labelAt(788, 441, 26, "QUICK PRESETS", gold);
            if (button(790, 488, 230, 48, "ORIGINAL     SA1"))
                d.style(0);
            if (button(1030, 488, 248, 48, "REALITY     SA2"))
                d.style(1);
            labelAt(790, 567, 23, "CHANGES RESOLUTION, FIELD OF VIEW AND SOUND STYLE", muted);
            labelAt(790, 609, 23, "SA1     1280 x 960          /          SA2     1280 x 720", paper);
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
            if (std::ifstream("assets/rifles/M4A1/sight.bin") && std::ifstream("assets/rifles/M4A1/sight.txt"))
                cycle("M4A1 SIGHT", d.m4Sight, {"STOCK", "RED DOT"});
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
            flag("FIRING EFFECT", d.fireEffect);
            if (button(789, 693, 490, 47, "EDIT CROSSHAIR"))
                category = 6;
        } else if (category == 5) {
            constexpr int pages = (ActionCount + 10) / 11;
            int plus = choice("BINDINGS   /   PROFILE " + std::to_string(d.profile + 1),
                              std::to_string(bindPage + 1) + "  /  " + std::to_string(pages));
            bindPage = (bindPage + plus + pages) % pages;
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
        bool enter = code == SDLK_RETURN || code == SDLK_KP_ENTER;
        if (field == chatField) {
            if (enter) {
                chat.send();
                setField(0);
            } else if (code == SDLK_ESCAPE) {
                chat.draft.clear();
                setField(0);
            } else if (code == SDLK_BACKSPACE && !chat.draft.empty()) {
                if (SDL_GetModState() & KMOD_CTRL)
                    chat.draft.clear();
                else
                    chat.draft.pop_back();
            }
            return;
        }
        if (enter && !field && page == Home) {
            chat.folded = false;
            setField(chatField);
            return;
        }
        if (code == SDLK_ESCAPE) {
            if (field)
                setField(0);
            else
                switchTo(page == Home         ? Exit
                         : page == Characters ? returnPage
                         : page == Maps       ? Room
                                              : Home);
        } else if (code == SDLK_RETURN || code == SDLK_KP_ENTER) {
            if (field)
                setField(0);
            else if (page == Exit)
                quit = true;
            else if (page == Characters) {
                equip();
                switchTo(returnPage);
            } else if (page == Room || (page == Players && !roster.empty()))
                start();
            else
                switchTo(Room);
        } else if (page == Room || page == Home) {
            if (code == SDLK_TAB && page == Room)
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
                openInventory(false);
            if (!field && code == SDLK_i)
                openInventory(true);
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
    bool run(std::string reason, bool returnToRoom = false) {
        switchTo(returnToRoom ? Room : Home);
        error = reason;
        SDL_SetRelativeMouseMode(SDL_FALSE);
        joining = false;
        sound.clear(Sound::Transition::Menu);
        bool roomMusic = page == Room;
        sound.menuMusic(roomMusic);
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
                if (e.type == SDL_MOUSEMOTION && held && x < 790 &&
                    (page == Room || page == Home || page == Characters) &&
                    (page == Characters || chat.folded || !inside(0, 747, 546, 333))) {
                    rotation += e.motion.xrel * .35f;
                    if (page == Characters)
                        pan = std::clamp(pan + e.motion.yrel * .16f / zoom, -125.f, 45.f);
                }
                if (e.type == SDL_MOUSEWHEEL && (page == Home || page == Room) &&
                    !chat.folded && inside(0, 747, 546, 333))
                    chat.scroll += e.wheel.y * 3;
                if (e.type == SDL_MOUSEWHEEL && page == Characters) {
                    if (x < 790) {
                        zoom = std::clamp(zoom * std::pow(1.2f, float(e.wheel.y)), .72f, 2.8f);
                        if (zoom <= 1)
                            pan = 0;
                    } else
                        firstRow = std::clamp(firstRow - e.wheel.y, 0, (cardCount + 2) / 3 - 3);
                }
                if (e.type == SDL_TEXTINPUT && field == chatField) {
                    auto candidate = chat.draft + e.text.text;
                    if (messageText(candidate))
                        chat.draft = candidate;
                } else if (e.type == SDL_TEXTINPUT && field) {
                    auto &s = field == 1 ? player : room;
                    std::string candidate = s + e.text.text;
                    if (label(candidate, field == 1 ? 16 : 40))
                        s = candidate;
                }
            }
            if ((page == Home || page == Room) && roomMusic != (page == Room)) {
                roomMusic = page == Room;
                sound.menuMusic(roomMusic);
            }
            chat.update(master, field == 1 ? chat.identity : player, SDL_GetTicks());
            if (page == Characters || page == Home || page == Room)
                road(page == Characters);
            else {
                background(image(page == Maps ? "earth" : "lobby"));
                image("vignette").fit(-margin, 0, 1920 + 2 * margin, 1080);
            }
            if (page == Home)
                home();
            else if (page == Room)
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
                    switchTo(Home);
            }
            if (page == Home || page == Room)
                chatPanel();
            if (saveFailed && (page == Home || page == Room || page == Characters))
                labelAt(448, 892, 23, "Could not save loadout", ui.red, .5f);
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
        scenery.reset();
        chat.close();
        return !quit;
    }
};
} // namespace sa
