#pragma once
#include "menu.hpp"
namespace sa {
struct MatchMenu {
    enum Panel { Main, Confirm, Weapons, Options } panel = Main;
    enum Result { Stay, Resume, Leave };
    int drag = 0;
    bool changed = false;
    void finish(Lobby &l) {
        if (changed && !prefs.write())
            std::cerr << "Could not save match options\n";
        changed = false;
        l.click = false;
        drag = 0;
    }
    template <class Game> Result select(Game &g, int slot) {
        if (slot >= M4A1 && slot <= Gurkha && g.replaceSeconds() >= 0) {
            if (g.self.hp)
                g.choose(slot);
            else
                g.nextSlot = slot;
            return Resume;
        }
        return Stay;
    }
    template <class Game> Result event(Lobby &l, Game &g, const SDL_Event &ev) {
        if (panel == Options) {
            l.optionsEvent(ev);
            return l.page == Lobby::Settings ? Stay : Resume;
        }
        int key = Controls::event(ev);
        if (!key)
            return Stay;
        if (key == mouseKey + SDL_BUTTON_LEFT)
            l.pointer(ev.button);
        if (key == SDL_SCANCODE_ESCAPE) {
            if (panel == Confirm) {
                panel = Main;
                return Stay;
            }
            return Resume;
        }
        if (panel == Weapons) {
            if (key == prefs.input().keys[Replace])
                return Resume;
            if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_3)
                return select(g, key - SDL_SCANCODE_1);
        } else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
            if (panel == Confirm)
                return Leave;
            panel = Confirm;
        }
        return Stay;
    }
    void slider(Lobby &l, int id, int y, const char *name, int &value, int low) {
        auto &ui = l.ui;
        if (l.press(name, 875, y - 10, 280, 32))
            drag = id;
        if (drag == id) {
            int v = std::clamp(int(std::lround((l.x - 889) * (100 - low) / 251)) + low, low, 100);
            changed |= v != value;
            value = v;
            if (id == 2)
                l.sensitivity = prefs.input().speed();
            if (!l.held)
                drag = 0;
        }
        ui.text(762, y - 4, 16, name, 0xb3b3b3);
        ui.text(1162, y - 6, 21, std::to_string(value), 0xffc926);
        ui.detail("esc-track").draw(888, y);
        float w = 251.f * (value - low) / (100 - low);
        ui.detail("esc-fill").fit(889, y + 2, w, 6);
        ui.detail("esc-thumb").draw(876 + w, y - 8);
    }
    template <class Game> Result draw(Lobby &l, Game &g) {
        if (panel == Options) {
            l.overlay();
            return l.page == Lobby::Settings ? Stay : Resume;
        }
        float px = l.x, py = l.y;
        l.viewport(false);
        if (l.click) {
            l.x = px;
            l.y = py;
        }
        l.hover.clear();
        auto &ui = l.ui;
        auto close = [&](int x, int y) {
            ui.detail(l.inside(x, y, 17, 20) ? "close-hover" : "close").draw(x, y);
            return l.press("close", x, y, 17, 20);
        };
        if (panel == Confirm) {
            ui.rect(-l.margin, 0, 1920 + 2 * l.margin, 1080, 0, .5f);
            ui.detail("esc-dialog").draw(660, 352);
            ui.text(960, 380, 27, "LEAVE GAME", ui.white, .5);
            ui.text(960, 482, 30, "Leave this match?", ui.white, .5);
            if (l.button(734, 638, 208, 56, "OK", true))
                return Leave;
            if (l.button(978, 638, 208, 56, "CANCEL") || close(1210, 382))
                panel = Main;
        } else if (panel == Weapons) {
            if (g.replaceSeconds() < 0)
                return Resume;
            float x = 1663 + l.margin;
            ui.detail("replace-list").draw(x, 615);
            for (int i = 0; i < 10; i++) {
                int y = 617 + 27 * i;
                if (i == (g.self.hp ? g.selected : g.nextSlot))
                    ui.detail("replace-selected").draw(x + 2, y - 1);
                if (i < 3) {
                    ui.text(x + 32, y + 4, 16, g.self.item(i).name,
                            l.inside(x, y, 254, 27) ? ui.yellow : ui.white);
                    if (l.press(g.self.item(i).name, x, y, 254, 27))
                        return select(g, i);
                }
            }
        } else {
            ui.detail("esc-bg").draw(0, 330);
            const char *labels[] = {"Report",         "Replace weapon", "Options",
                                    "Macro settings", "Leave game",     "Return to game"};
            int top[] = {331, 370, 408, 447, 485, 523};
            for (int i = 0; i < 6; ++i) {
                bool active = i != 0 && i != 3 && (i != 1 || g.replaceSeconds() >= 0);
                int y = top[i];
                bool hot = active && l.inside(732, y, 461, 36);
                if (hot)
                    ui.detail(i == 4 ? "esc-leave-hover" : "esc-hover").draw(732, y);
                ui.text(962, y + 6, 21, labels[i],
                        !active  ? 0x3f454b
                        : i == 4 ? (hot ? 0xcccccc : 0x888b8c)
                                 : (hot ? 0x333333 : 0xc1c3c4),
                        .5f);
                if (active && l.press(labels[i], 732, y, 461, 36)) {
                    if (i == 1)
                        panel = Weapons;
                    if (i == 2) {
                        l.switchTo(Lobby::Settings);
                        panel = Options;
                    }
                    if (i == 4)
                        panel = Confirm;
                    if (i == 5)
                        return Resume;
                }
            }
            slider(l, 1, 593, "Brightness", prefs.brightness, 0);
            slider(l, 2, 638, "Sensitivity", prefs.input().sensitivity, 1);
        }
        l.click = false;
        if (!l.hover.empty() && l.hover != l.lastHover)
            l.sound.play("over", .22f);
        l.lastHover = l.hover;
        return Stay;
    }
};
} // namespace sa
