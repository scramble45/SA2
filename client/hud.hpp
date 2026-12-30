#pragma once
#include "view.hpp"
namespace sa {
struct Hud {
    GLuint font;
    unsigned char advance[96];
    const int red = 0xff6455, blue = 0x57baff, white = 0xf1f5f7, grey = 0xa6b4bf, yellow = 0xffcb58,
              dark = 0x081018;
    float width = 1280;
    Hud() {
        std::ifstream in("assets/hud.bin", std::ios::binary);
        readBytes(in, advance, 96);
        std::vector<unsigned char> atlas(1024 * 384);
        readBytes(in, atlas.data(), atlas.size());
        font = texture(1024, 384, GL_ALPHA, atlas.data());
    }
    void color(int c, float a = 1) {
        glColor4f(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a);
    }
    void rect(float x, float y, float w, float h, int c, float alpha = 1) {
        color(c, alpha);
        glBegin(GL_QUADS);
        glVertex2f(x, y);
        glVertex2f(x + w, y);
        glVertex2f(x + w, y + h);
        glVertex2f(x, y + h);
        glEnd();
    }
    void text(float x, float y, float h, std::string s, int c = 0xffffff, float align = 0) {
        float k = h / 44;
        for (unsigned char ch : s)
            if (ch >= 32 && ch < 128)
                x -= align * k * advance[ch - 32];
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, font);
        for (int shadow = 1; shadow >= 0; shadow--) {
            float px = x + shadow * 1.3f, py = y + shadow * 1.5f;
            color(shadow ? 0 : c, shadow ? .7f : 1.f);
            glBegin(GL_QUADS);
            for (unsigned char ch : s) {
                if (ch < 32 || ch >= 128)
                    continue;
                int i = ch - 32;
                float u = (i % 16) / 16.f, v = (i / 16) / 6.f;
                glTexCoord2f(u, v);
                glVertex2f(px, py);
                glTexCoord2f(u + 1 / 16.f, v);
                glVertex2f(px + 64 * k, py);
                glTexCoord2f(u + 1 / 16.f, v + 1 / 6.f);
                glVertex2f(px + 64 * k, py + 64 * k);
                glTexCoord2f(u, v + 1 / 6.f);
                glVertex2f(px, py + 64 * k);
                px += advance[i] * k;
            }
            glEnd();
        }
        glDisable(GL_TEXTURE_2D);
    }
    void begin(float aspect) {
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_FOG);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        width = 720 * aspect;
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, width, 720, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
    }
    void radar(const Pawn &p, const World &world, const std::map<int, Pawn> &all) {
        float x = 26, y = 26;
        rect(x, y, 204, 105, dark, .76);
        auto project = [&](Vec v) {
            return Vec{x + 9 + (v.x + 1551) * .046f, y + 14 + (v.y + 896) * .046f, 0};
        };
        for (auto &b : world.boxes) {
            if (b.hi.z < 1272 || b.lo.z > 1360)
                continue;
            Vec a = project(b.lo), z = project(b.hi);
            float l = std::max(x, a.x), t = std::max(y, a.y), w = std::min(x + 204, z.x) - l,
                  h = std::min(y + 105, z.y) - t;
            if (w > 0 && h > 0)
                rect(l, t, std::max(w, 1.f), std::max(h, 1.f), 0x94a5b2, .58);
        }
        for (auto &[id, f] : all)
            if (f.hp && f.team == p.team && id != p.id) {
                auto a = project(f.pos);
                rect(a.x - 2, a.y - 2, 5, 5, p.team ? blue : red);
            }
        auto a = project(p.pos);
        color(yellow);
        glBegin(GL_TRIANGLES);
        for (float k : {0.f, 2.4f, -2.4f})
            glVertex2f(a.x + 7 * std::cos(p.yaw + k), a.y + 7 * std::sin(p.yaw + k));
        glEnd();
        rect(x, y + 105, 204, 2, p.team ? blue : red, .9);
        text(x, y + 112, 14, "WAREHOUSE   /   " + std::string(p.team ? "BLUE" : "RED"), white);
    }
    static std::string two(int v) { return (v < 10 ? "0" : "") + std::to_string(v); }
    void draw(const World &w, const Pawn &p, const std::map<int, Pawn> &all, int ticks, int a, int b,
              int goal, int end, bool tab, float hurt, float hit, const std::string &kill, bool paused,
              bool help) {
        float cx = width / 2;
        if (hurt > 0) {
            for (int i = 0; i < 60; i++) {
                float opacity = hurt * (1 - i / 60.f);
                for (float x : {float(i), width - i - 1})
                    rect(x, 0, 1, 720, 0xb6090b, opacity);
                for (float y : {float(i), 719.f - i})
                    rect(0, y, width, 1, 0xb6090b, opacity);
            }
        }
        radar(p, w, all);
        rect(cx - 139, 16, 278, 50, dark, .83);
        rect(cx - 139, 16, 79, 4, red);
        rect(cx + 60, 16, 79, 4, blue);
        text(cx - 100, 20, 32, two(a), red, .5);
        text(cx + 100, 20, 32, two(b), blue, .5);
        int remain = std::max(0, 600 - ticks / 60);
        text(cx, 20, 20, two(remain / 60) + ":" + two(remain % 60), white, .5);
        text(cx, 44, 13, "GOAL  " + std::to_string(goal), grey, .5);
        text(width - 26, 24, 16, kill, yellow, 1);
        if (p.hp && !end) {
            float r = 5 + std::hypot(p.vel.x, p.vel.y) * .012f;
            for (int k : {-1, 1}) {
                float d = k < 0 ? -r - 8 : r;
                rect(cx + d - 1, 358, 10, 4, dark, .65);
                rect(cx - 2, 360 + d - 1, 4, 10, dark, .65);
                rect(cx + d, 359, 8, 2, 0x8aff87);
                rect(cx - 1, 360 + d, 2, 8, 0x8aff87);
            }
            if (hit > 0) {
                color(white);
                glLineWidth(2);
                glBegin(GL_LINES);
                for (int i : {-1, 1})
                    for (int j : {-1, 1}) {
                        glVertex2f(cx + i * 6, 360 + j * 6);
                        glVertex2f(cx + i * 13, 360 + j * 13);
                    }
                glEnd();
            }
            if (p.shield > 0)
                text(cx, 415, 13, "SPAWN PROTECTION", yellow, .5);
            if (p.reload > 0) {
                text(cx, 450, 14, "RELOADING", white, .5);
                rect(cx - 65, 474, 130, 4, dark);
                rect(cx - 65, 474, 130 * (1 - p.reload / reloadTime), 4, yellow);
            }
        }
        rect(26, 625, 225, 68, dark, .77);
        rect(26, 625, 4, 68, p.team ? blue : red);
        for (int i = 0; i < 2; i++) {
            int value = i ? p.armor : p.hp, c = i ? blue : p.hp < 35 ? red : white;
            text(43, 633 + i * 27, 15, i ? "AP" : "HP", c);
            text(113, 629 + i * 27, 21, std::to_string(value), c, 1);
            rect(126, 640 + i * 27, 107, 7, 0x45505a);
            rect(126, 640 + i * 27, 1.07f * value, 7, c);
        }
        rect(width - 227, 625, 201, 68, dark, .77);
        rect(width - 30, 625, 4, 68, yellow);
        text(width - 211, 630, 15, "M4A1", white);
        text(width - 43, 631, 12, "AUTO", grey, 1);
        text(width - 107, 648, 32, two(p.ammo), p.ammo < 6 ? red : white, 1);
        text(width - 99, 658, 20, "/ " + std::to_string(p.reserve), grey);
        if (help)
            text(cx, 674, 14, "WASD  MOVE     /     LMB  FIRE     /     R  RELOAD     /     TAB  SCORE",
                 white, .5);
        if (!p.hp && !end) {
            rect(cx - 155, 289, 310, 72, dark, .85);
            text(cx, 298, 23, "ELIMINATED", red, .5);
            text(cx, 329, 16, "RESPAWN IN " + std::to_string(int(std::ceil(p.dead))), white, .5);
        }
        if (tab || end) {
            int y = 133;
            rect(cx - 313, y, 626, 97 + all.size() * 25, dark, .95);
            std::string winner = a == b ? "DRAW" : a > b ? "RED WINS" : "BLUE WINS";
            text(cx, y + 12, 24,
                 end ? winner + "   /   NEXT ROUND " + std::to_string((end + 59) / 60)
                     : "TEAM DEATHMATCH",
                 white, .5);
            text(cx - 285, y + 55, 14, "SQUAD     PLAYER", grey);
            text(cx + 266, y + 55, 14, "KILLS         DEATHS", grey, 1);
            y += 80;
            for (int team : {0, 1})
                for (auto &[id, f] : all)
                    if (f.team == team) {
                        int c = team ? blue : red;
                        if (id == p.id)
                            rect(cx - 293, y, 585, 24, c, .16f);
                        text(cx - 285, y, 16, team ? "BLUE" : "RED", c);
                        text(cx - 201, y, 16, f.name, f.hp ? white : grey);
                        text(cx + 158, y, 16, std::to_string(f.kills), white, 1);
                        text(cx + 257, y, 16, std::to_string(f.deaths), white, 1);
                        y += 25;
                    }
        }
        if (paused) {
            rect(0, 0, width, 720, dark, .73);
            text(cx, 254, 30, "WAREHOUSE", white, .5);
            text(cx, 317, 18, "ESC OR CLICK TO RESUME     /     Q TO LEAVE", yellow, .5);
            text(cx, 286, 14, "MATCH STILL IN PROGRESS", grey, .5);
            text(cx, 362, 15, "SPACE  JUMP      CTRL  CROUCH      SHIFT  WALK      RMB  FOCUS", white,
                 .5);
            text(cx, 396, 15, "F11  FULLSCREEN      TAB  SCORE      R  RELOAD", white, .5);
        }
    }
};
} // namespace sa
