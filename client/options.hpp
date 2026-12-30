#pragma once
#include "shared.hpp"
#include <SDL.h>
#include <map>

namespace sa {
enum Action {
    MoveForward,
    MoveBack,
    MoveLeft,
    MoveRight,
    LookUp,
    LookDown,
    LookLeft,
    LookRight,
    Turn,
    Crouch,
    Slow,
    ToggleWalk,
    Leap,
    Shoot,
    Special,
    Refill,
    Primary,
    SelectPistol,
    Melee,
    Last,
    Prev,
    Next,
    Chat,
    Score,
    SensDown,
    SensUp,
    Accel,
    HitInfo,
    Boost,
    BoostDown,
    BoostUp,
    Replace,
    Use,
    GrenadeKey,
    ActionCount
};
constexpr int mouseKey = SDL_NUM_SCANCODES, scrollUp = mouseKey + 6, scrollDown = scrollUp + 1;
struct Binding {
    const char *label;
    int key;
};
inline constexpr Binding defaults[ActionCount] = {{"FORWARD", SDL_SCANCODE_W},
                                                  {"BACK", SDL_SCANCODE_S},
                                                  {"LEFT", SDL_SCANCODE_A},
                                                  {"RIGHT", SDL_SCANCODE_D},
                                                  {"LOOK UP", SDL_SCANCODE_UP},
                                                  {"LOOK DOWN", SDL_SCANCODE_DOWN},
                                                  {"LOOK LEFT", SDL_SCANCODE_LEFT},
                                                  {"LOOK RIGHT", SDL_SCANCODE_RIGHT},
                                                  {"TURN AROUND", 0},
                                                  {"CROUCH", SDL_SCANCODE_LCTRL},
                                                  {"WALK", SDL_SCANCODE_LSHIFT},
                                                  {"TOGGLE WALK", SDL_SCANCODE_CAPSLOCK},
                                                  {"JUMP", SDL_SCANCODE_SPACE},
                                                  {"FIRE", mouseKey + 1},
                                                  {"SPECIAL FUNCTION 1", mouseKey + 3},
                                                  {"RELOAD", SDL_SCANCODE_R},
                                                  {"PRIMARY", SDL_SCANCODE_1},
                                                  {"PISTOL", SDL_SCANCODE_2},
                                                  {"MELEE", SDL_SCANCODE_3},
                                                  {"LAST WEAPON", SDL_SCANCODE_Q},
                                                  {"PREVIOUS WEAPON", scrollUp},
                                                  {"NEXT WEAPON", scrollDown},
                                                  {"CHAT", SDL_SCANCODE_RETURN},
                                                  {"SCOREBOARD", SDL_SCANCODE_TAB},
                                                  {"SENSITIVITY -", SDL_SCANCODE_MINUS},
                                                  {"SENSITIVITY +", SDL_SCANCODE_EQUALS},
                                                  {"MOUSE ACCELERATION", 0},
                                                  {"HIT MARKER", 0},
                                                  {"FOOTSTEP BOOST", 0},
                                                  {"BOOST -", 0},
                                                  {"BOOST +", 0},
                                                  {"REPLACE WEAPON", SDL_SCANCODE_N},
                                                  {"USE", SDL_SCANCODE_E},
                                                  {"GRENADE", SDL_SCANCODE_4}};
struct Controls {
    int sensitivity = 26, invert = 0, acceleration = 0, hold = 1;
    std::array<int, ActionCount> keys{};
    Controls() {
        for (int i = 0; i < ActionCount; i++)
            keys[i] = defaults[i].key;
    }
    float speed() const { return .0003f + (sensitivity - 1) * .00008f; }
    void bind(int action, int key) {
        if (key)
            for (auto &k : keys)
                if (k == key)
                    k = 0;
        keys[action] = key;
    }
    static bool allowed(int key) {
        return key >= 0 && key <= scrollDown && key != mouseKey && key != SDL_SCANCODE_ESCAPE &&
               !(key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F12);
    }
    static int event(const SDL_Event &ev) {
        if (ev.type == SDL_KEYDOWN && !ev.key.repeat)
            return ev.key.keysym.scancode;
        if (ev.type == SDL_MOUSEBUTTONDOWN)
            return mouseKey + ev.button.button;
        if (ev.type == SDL_MOUSEWHEEL && ev.wheel.y)
            return ev.wheel.y > 0 ? scrollUp : scrollDown;
        return 0;
    }
    bool down(Action a) const {
        int k = keys[a];
        if (k > mouseKey && k < scrollUp)
            return SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(k - mouseKey);
        return k > 0 && k < mouseKey && SDL_GetKeyboardState(nullptr)[k];
    }
    static std::string name(int k) {
        if (!k)
            return "UNBOUND";
        if (k == scrollUp)
            return "WHEEL UP";
        if (k == scrollDown)
            return "WHEEL DOWN";
        return k > mouseKey ? "MOUSE " + std::to_string(k - mouseKey)
                            : SDL_GetScancodeName(SDL_Scancode(k));
    }
};
// SA2PlayerInput.Jump and SA2PlayerController.CheckJumpOrDuck retain a
// press briefly before landing. A held key cannot request another jump.
struct JumpButton {
    float until = -1;
    void press(float now) {
        if (now > until)
            until = now + .116f;
    }
    int consume(float now, bool ready) {
        if (now > until || !ready)
            return 0;
        until = -1;
        return Jump;
    }
};
// Remember taps across frames shorter than a simulation tick. Returning from a
// modal screen must never turn the click that dismissed it into an attack.
struct AttackButtons {
    bool fire = false, special = false, waitFire = true, waitSpecial = true;
    void release(bool left, bool right) {
        waitFire &= left;
        waitSpecial &= right;
    }
    void press(bool left, bool right) {
        fire |= left && !waitFire;
        special |= right && !waitSpecial;
    }
    int consume(int slot, bool left, bool right, bool sniper = false) {
        int keys = (fire || (left && !waitFire)) ? Fire : 0;
        if ((slot == Gurkha || (slot == M4A1 && sniper)) && (special || (right && !waitSpecial)))
            keys |= Alternate;
        fire = special = false;
        return keys;
    }
};
struct Options {
    int width = 1280, height = 720, mode = 1, brightness = 50, quality = 1, fps = 2;
    int shadow = 0, ao = 1, lighting = 1, level = 1, texture = 1, effect = 1, character = 1;
    int master = 100, music = 42, effects = 80, bgm = 1, sfx = 1, boost = 0, amplification = 5;
    int gunStyle = 0, hitStyle = 0, footStyle = 0, killStyle = 0;
    int fov = 1, blood = 1, health = 1, hand = 0, flash = 1, shell = 1, reloadBar = 1, autoColor = 1,
        crosshair = 0, custom = 0, tint = 0, gap = 5, length = 8, portrait = 1, death = 0,
        hitMarker = 1, weaponBob = 0, fireEffect = 1, labels = 1, profile = 0;
    int m4Sight = 0, ssaa = 0;
    Controls profiles[2];
    Controls &input() { return profiles[profile]; }
    // Preserve the two values used by earlier settings files. Other
    // selections store the horizontal angle at the 16:9 reference aspect.
    static constexpr int minFov = 70, maxFov = 120;
    int fieldOfView() const { return fov == 0 ? 85 : fov == 1 ? 90 : std::clamp(fov, minFov, maxFov); }
    void setFieldOfView(int angle) {
        fov = angle == 85 ? 0 : angle == 90 ? 1 : std::clamp(angle, minFov, maxFov);
    }
    // Append to the persisted retail indices so saved caps keep their meaning.
    static constexpr int uncapped = 3;
    int cap() const { return fps == uncapped ? 0 : fps == 0 ? 120 : fps == 1 ? 84 : 62; }
    // SA2OptionDataGraphic.UpdateQuality. The retail flags for shadow and AO are inverted.
    void preset(int value) {
        quality = value;
        shadow = value >= 2;
        ao = value >= 1;
        lighting = level = texture = effect = value;
        character = value == 0 ? 0 : value == 3 ? 2 : 1;
    }
    // Keep saved quality indices and individual overrides compatible with older clients.
    bool maxGraphics() const {
        return ssaa && fps == uncapped && !shadow && !ao && !lighting && !level &&
               !texture && !effect && !character;
    }
    void setMaxGraphics() {
        preset(0);
        ssaa = 1;
        fps = uncapped;
    }
    void style(int sa2) {
        fov = sa2;
        width = 1280;
        height = sa2 ? 720 : 960;
        gunStyle = hitStyle = footStyle = killStyle = !sa2;
    }
    bool differentDisplay(const Options &o) const {
        return mode != o.mode || width != o.width || height != o.height;
    }
    template <class F> void fields(F field) {
#define SETTING(key, lo, hi) field(#key, key, lo, hi)
        SETTING(width, 800, 8192);
        SETTING(height, 500, 8192);
        SETTING(mode, 0, 2);
        SETTING(brightness, 0, 100);
        SETTING(quality, 0, 3);
        SETTING(fps, 0, uncapped);
        SETTING(shadow, 0, 1);
        SETTING(ao, 0, 1);
        SETTING(lighting, 0, 3);
        SETTING(level, 0, 3);
        SETTING(texture, 0, 3);
        SETTING(effect, 0, 3);
        SETTING(character, 0, 2);
        SETTING(master, 0, 100);
        SETTING(music, 0, 100);
        SETTING(effects, 0, 100);
        SETTING(bgm, 0, 1);
        SETTING(sfx, 0, 1);
        SETTING(boost, 0, 1);
        SETTING(amplification, 1, 10);
        SETTING(gunStyle, 0, 1);
        SETTING(hitStyle, 0, 1);
        SETTING(footStyle, 0, 1);
        SETTING(killStyle, 0, 1);
        SETTING(fov, 0, maxFov);
        SETTING(blood, 0, 1);
        SETTING(health, 0, 1);
        SETTING(hand, 0, 1);
        SETTING(ssaa, 0, 1);
        SETTING(m4Sight, 0, 1);
        SETTING(weaponBob, 0, 1);
        SETTING(fireEffect, 0, 1);
        SETTING(flash, 0, 1);
        SETTING(shell, 0, 1);
        SETTING(reloadBar, 0, 1);
        SETTING(autoColor, 0, 1);
        SETTING(crosshair, 0, 3);
        SETTING(custom, 0, 1);
        SETTING(tint, 0, 4);
        SETTING(gap, 0, 20);
        SETTING(length, 1, 24);
        SETTING(portrait, 0, 1);
        SETTING(death, 0, 1);
        SETTING(hitMarker, 0, 1);
        SETTING(labels, 0, 3);
        SETTING(profile, 0, 1);
#undef SETTING
        for (int i = 0; i < 2; i++) {
            auto &p = profiles[i];
            std::string pre = "profile" + std::to_string(i) + ".";
            field(pre + "sensitivity", p.sensitivity, 1, 100);
            field(pre + "invert", p.invert, 0, 1);
            field(pre + "acceleration", p.acceleration, 0, 1);
            field(pre + "hold", p.hold, 0, 1);
            for (int j = 0; j < ActionCount; j++)
                field(pre + "bind" + std::to_string(j), p.keys[j], 0, scrollDown);
        }
    }
    static std::string path() {
        const char *env = SDL_getenv("SA2_SETTINGS");
        return env ? env : "sa2-settings.ini";
    }
    void read() {
        std::ifstream in(path());
        std::map<std::string, int> values;
        std::string record;
        while (std::getline(in, record)) {
            auto at = record.find('=');
            if (at == std::string::npos)
                continue;
            int v;
            std::istringstream entry(record.substr(at + 1));
            if (entry >> v)
                values[record.substr(0, at)] = v;
        }
        fields([&](std::string key, int &v, int low, int high) {
            if (values.count(key) && values[key] >= low && values[key] <= high)
                v = values[key];
        });
        if (fov > 1 && fov < minFov)
            fov = 1;
        for (auto &p : profiles)
            for (auto &k : p.keys)
                if (!Controls::allowed(k))
                    k = 0;
    }
    bool write() {
        std::ofstream out(path());
        fields([&](std::string key, int v, int, int) { out << key << "=" << v << "\n"; });
        out.close();
        return bool(out);
    }
};
inline Options prefs;
using Size = std::pair<int, int>;
inline std::vector<Size> resolutions(SDL_Window *window) {
    std::vector<Size> list = {{800, 600},  {1024, 768}, {1152, 864}, {1280, 720},
                              {1280, 960}, {1366, 768}, {1600, 900}, {1920, 1080}};
    int display = SDL_GetWindowDisplayIndex(window);
    for (int i = 0; i < SDL_GetNumDisplayModes(display); i++) {
        SDL_DisplayMode m;
        if (!SDL_GetDisplayMode(display, i, &m) && m.w >= 800 && m.h >= 500 && m.w <= 8192 &&
            m.h <= 8192 && std::find(list.begin(), list.end(), Size{m.w, m.h}) == list.end())
            list.emplace_back(m.w, m.h);
    }
    SDL_DisplayMode desktop;
    if (SDL_GetDesktopDisplayMode(display, &desktop) == 0) {
        for (auto choice : {Size{2560, 1080}, Size{3440, 1440}, Size{3840, 1600}, Size{5120, 1440}})
            if (choice.first <= desktop.w && choice.second <= desktop.h &&
                std::find(list.begin(), list.end(), choice) == list.end())
                list.push_back(choice);
    }
    return list;
}
inline bool displayMode(SDL_Window *win, const Options &o) {
    if (SDL_SetWindowFullscreen(win, 0))
        return false;
    if (o.mode == 2) {
        SDL_DisplayMode want{}, got{};
        want.w = o.width;
        want.h = o.height;
        if (!SDL_GetClosestDisplayMode(SDL_GetWindowDisplayIndex(win), &want, &got) ||
            got.w != want.w || got.h != want.h || SDL_SetWindowDisplayMode(win, &got))
            return false;
    }
    SDL_SetWindowSize(win, o.width, o.height);
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    if (o.mode != 1 && SDL_SetWindowFullscreen(win, o.mode == 0 ? SDL_WINDOW_FULLSCREEN_DESKTOP
                                                                : SDL_WINDOW_FULLSCREEN))
        return false;
    SDL_GL_SetSwapInterval(0);
    return true;
}
inline void pace(Uint64 start) {
    int cap = prefs.cap();
    if (!cap)
        return;
    auto freq = SDL_GetPerformanceFrequency(), target = start + freq / cap;
    auto now = SDL_GetPerformanceCounter();
    if (now < target)
        SDL_Delay(Uint32((target - now) * 1000 / freq));
    while (SDL_GetPerformanceCounter() < target)
        SDL_Delay(0);
}
} // namespace sa
