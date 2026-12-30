#pragma once
#include "view.hpp"
#include "awards.hpp"
#include "presentation.hpp"
#include "combat_hud.hpp"
namespace sa {
inline constexpr char engineName[] = "Aftershock Engine";
inline std::string windowTitle(const std::string &screen = {}) {
    return "Sudden Attack 2" + (screen.empty() ? std::string{} : "   /   " + screen) + "   |   " + engineName;
}
struct Hud {
    const Arena &level;
    CombatHud combat;
    float zeroX = 1612, zeroY = 1205, unit = .13f, offset = 16634;
    Sprite map, rim{"radar"}, cone{"cone"}, teammate{"teammate"}, timer{"timer"};
    Sprite score{"score"}, ammo{"ammo"}, reticle{"crosshair"}, damage{"damage"};
    Sprite redHP{"health-red"}, blueHP{"health-blue"}, board{"scoreboard"};
    Sprite redRow{"row-red"}, blueRow{"row-blue"}, loading, weapon{"m4a1-icon"};

    Sprite plain{"health-plain"};
    std::map<std::string, Sprite> details;
    Sprite &detail(const std::string &name) {
        return details.try_emplace(name, "menu-details/" + name).first->second;
    }
    std::map<int, Sprite> sights;
    std::map<int, Sprite> portraits;
    GLuint font;
    unsigned char advance[96];
    const int red = 0xf48f8f, blue = 0x8bf5ff, white = 0xf1f5f7, grey = 0xa6b4bf, yellow = 0xffcb58,
              dark = 0x081018;
    float width = 1280;
    explicit Hud(const Arena &arena = arenas.front())
        : level(arena), map(arena.directory() + "minimap"), loading(arena.directory() + "loading") {
        if (arena.id != 1) {
            std::ifstream in("assets/" + arena.directory() + "radar.txt");
            if (!(in >> zeroX >> zeroY >> unit >> offset))
                throw std::runtime_error("Missing radar for " + arena.title);
        }
        std::ifstream in("assets/agency.bin", std::ios::binary);
        readBytes(in, advance, 96);
        std::vector<unsigned char> atlas(1024 * 384);
        readBytes(in, atlas.data(), atlas.size());
        font = texture(1024, 384, GL_ALPHA, atlas.data());
    }
    ~Hud() { glDeleteTextures(1, &font); }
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
    float textWidth(const std::string &s, float h) const {
        float span = 0;
        for (unsigned char ch : s)
            if (ch >= 32 && ch < 128)
                span += advance[ch - 32];
        return span * h / 44;
    }
    void text(float x, float y, float h, const std::string &s, int c = 0xffffff, float align = 0,
              float alpha = 1) {
        float k = h / 44;
        x -= 3 * k + align * textWidth(s, h);
        y -= 8 * k;
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, font);
        for (int shadow = 1; shadow >= 0; shadow--) {
            float px = x + shadow * 1.3f, py = y + shadow * 1.5f;
            color(shadow ? 0 : c, (shadow ? .7f : 1.f) * alpha);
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
        width = 1080 * aspect;
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, width, 1080, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
    }
    // Shown while the sound and menu banks load. No extra wait on startup.
    void engineSplash(float aspect) {
        begin(aspect);
        const float cx = width * .5f;
        rect(0, 0, width, 1080, 0x07090c);
        glPushMatrix();
        glTranslatef(cx, 440, 0);
        glBegin(GL_TRIANGLE_FAN);
        color(0x272122);
        glVertex2f(0, 0);
        color(0x07090c);
        for (int i = 0; i <= 64; ++i)
            glVertex2f(740 * std::cos(i * pi / 32), 430 * std::sin(i * pi / 32));
        glEnd();
        // A split peak with a pulse crossing the two strokes.
        glBegin(GL_QUADS);
        color(0xffb049);
        glVertex2f(-15, -113); glVertex2f(15, -113);
        color(0xff5c21);
        glVertex2f(-79, 77); glVertex2f(-123, 77);
        color(0xffb049);
        glVertex2f(-15, -113); glVertex2f(15, -113);
        color(0xff8130);
        glVertex2f(72, -13); glVertex2f(29, -13);
        color(0xff7026);
        glVertex2f(46, 22); glVertex2f(91, 22);
        color(0xff5020);
        glVertex2f(123, 77); glVertex2f(79, 77);
        glEnd();
        glBegin(GL_TRIANGLES);
        color(0xffb049);
        glVertex2f(157, -3); glVertex2f(5, -3); glVertex2f(-16, 37);
        color(0xff7829);
        glVertex2f(-157, 57); glVertex2f(-5, 57); glVertex2f(16, 17);
        glEnd();
        glPopMatrix();
        auto lettering = [&](std::string word, float y, float h, float spacing, int tint) {
            float x = cx - (textWidth(word, h) + (word.size() - 1) * spacing) * .5f;
            for (char letter : word) {
                std::string glyph(1, letter);
                text(x, y, h, glyph, tint);
                x += textWidth(glyph, h) + spacing;
            }
        };
        lettering("AFTERSHOCK", 562, 88, 14, 0xf4f3ef);
        lettering("ENGINE", 672, 32, 18, 0xff8839);
    }
    void loadingScreen(float aspect) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        begin(aspect);
        if (width > loading.w) {
            float h = loading.h * width / loading.w;
            loading.fit(0, (1080 - h) * .5f, width, h, 1, 0x505050);
        }
        loading.draw((width - loading.w) / 2, 0);
    }
    std::map<int, float> radioStart;
    std::array<std::optional<Sprite>, 3> radioWaves;
    void radioIcon(float x, float y, float age) {
        if (age < 0 || age >= .8f)
            return;
        // SA2HUD_Radar sprite 97, mirrored by the two children of sprite 106.
        int frame = int(age * 30) % 13;
        for (int i = 0; i < 3; ++i) {
            int phase = frame - 2 * i;
            if (phase <= 0 || phase >= 8)
                continue;
            auto &wave = radioWaves[i];
            if (!wave) {
                auto name = "radio-" + std::to_string(i);
                if (!std::ifstream("assets/" + name + ".rgba"))
                    continue;
                wave.emplace(name);
            }
            float dx = i ? (i == 2 ? 3.f : 0.f) + .5f * std::min(phase, 4) : 0;
            float top = y - 6 - (i == 0 ? 0.f : i == 1 ? 2.15f : 6.f);
            float alpha = 1 - .25f * std::abs(phase - 4);
            wave->fit(x + 7 + dx, top, wave->w, wave->h, alpha, 0x80dfe0);
            wave->fit(x - 6 - dx, top, -wave->w, wave->h, alpha, 0x80dfe0);
        }
    }
    std::array<std::optional<Sprite>, 3> teammateIcons;
    std::array<bool, 3> checkedIcons{};
    void radar(const Pawn &p, const std::map<int, Pawn> &all, float clock = 0,
               std::optional<float> eyeZ = {}) {
        // SA2GFxHUD_Radar rotates the map under a fixed camera cone.
        float angle = -p.yaw - offset * 2 * pi / 65536;
        float c = std::cos(angle), s = std::sin(angle);
        float base = (offset - 16634) * 2 * pi / 65536;
        float u = unit * (zeroX + p.pos.x * std::cos(base) - p.pos.y * std::sin(base));
        float v = unit * (zeroY + p.pos.x * std::sin(base) + p.pos.y * std::cos(base));
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, map.tex);
        color(white);
        glBegin(GL_TRIANGLE_FAN);
        glTexCoord2f(u / map.w, v / map.h);
        glVertex2f(115, 113);
        for (int i = 0; i <= 80; i++) {
            float x = 112 * std::cos(i * pi / 40), y = 112 * std::sin(i * pi / 40);
            glTexCoord2f((u + c * x + s * y) / map.w, (v - s * x + c * y) / map.h);
            glVertex2f(115 + x, 113 + y);
        }
        glEnd();
        glDisable(GL_TEXTURE_2D);
        rim.draw(0, 0);
        cone.draw(34, 4);
        c = std::cos(angle + base);
        s = std::sin(angle + base);
        int visible = 0;
        for (auto &[id, t] : all) {
            if (visible == 8)
                break;
            if (t.team != p.team || p.id == id || (!t.hp && t.dead <= autoRespawnDelay - 5))
                continue;
            ++visible;
            auto d = (t.pos - p.pos) * unit;
            float scale = 100 / std::max(100.f, std::hypot(d.x, d.y));
            float x = 116 + scale * (c * d.x - s * d.y), y = 114 + scale * (s * d.x + c * d.y);
            // UE3 pawn locations are cylinder centers. Our positions are feet.
            float dz = t.pos.z + t.height() * .5f - eyeZ.value_or(p.eye().z);
            int frame = !t.hp ? 3 : dz > 100 ? 1 : dz < -100 ? 2 : 0;
            if (frame && !checkedIcons[frame - 1]) {
                constexpr const char *names[] = {"teammate-up", "teammate-down", "teammate-dead"};
                std::string name = names[frame - 1];
                if (std::ifstream("assets/" + name + ".rgba"))
                    teammateIcons[frame - 1].emplace(name);
                checkedIcons[frame - 1] = true;
            }
            if (frame && !teammateIcons[frame - 1]) {
                if (!t.hp)
                    continue;
                frame = 0;
            }
            auto signal = radioStart.find(id);
            if (signal != radioStart.end())
                radioIcon(x, y, clock - signal->second);
            constexpr float top[] = {9.5f, 10.5f, 7.5f, 10.f};
            auto &icon = frame ? *teammateIcons[frame - 1] : teammate;
            icon.draw(x - (frame == 3 ? 10.f : 9.5f), y - top[frame]);
        }
    }
    static std::string padded(int value, int places = 3) {
        auto number = std::to_string(value);
        return std::string(std::max(0, places - int(number.size())), '0') + number;
    }
    void scoreboard(const Pawn &p, const std::map<int, Pawn> &all, int a, int b, int end) {
        float cx = width / 2;
        board.draw(cx - 524, 268);
        text(cx, 274, 36, level.title, white, .5);
        if (end) {
            std::string result = a == b ? "DRAW" : a > b ? "RED WINS" : "BLUE WINS";
            text(cx, 192, 46, result + "    /    NEXT ROUND IN " + std::to_string((end + 59) / 60),
                 white, .5);
        }
        for (int side = 0; side < 2; side++) {
            int color = side ? blue : red;
            float x = cx - 520 + side * 523;
            text(x + 257, 274, 36, side ? "BLUE TEAM" : "RED TEAM", color, .5);
            text(x + 180, 347, 25, "PLAYER", grey, .5);
            text(x + 331, 347, 25, "CLAN", grey, .5);
            text(x + 440, 347, 25, "K", grey, .5);
            text(x + 491, 347, 25, "D", grey, .5);
            int y = 375;
            for (auto &[id, t] : all) {
                if (t.team != side)
                    continue;
                if (id == p.id)
                    (side ? blueRow : redRow).draw(x, y + 2);
                if (!t.hp)
                    text(x + 52, y + 7, 29, "DOWN", red, .5);
                text(x + 180, y + 7, 29, t.name, t.hp ? white : grey, .5);
                text(x + 440, y + 7, 29, std::to_string(t.kills), white, .5);
                text(x + 491, y + 7, 29, std::to_string(t.deaths), white, .5);
                y += 45;
            }
            text(x + 443, 745, 29, "TEAM KILLS", white, 1);
            text(x + 486, 745, 29, std::to_string(side ? b : a), color, .5);
        }
    }
    void cross(float cx, float cy, const Options &opt, bool enemy, int size = 5) {
        int colors[] = {0x78ff60, 0xffffff, 0x57e2ff, 0xffcf43, 0xff7dbc};
        int tint = enemy && opt.autoColor ? 0xff4848
                   : opt.custom           ? colors[opt.tint]
                   : opt.crosshair == 1   ? 0xffe944
                                          : 0x78ff60;
        if (!opt.custom) {
            int n = opt.crosshair;
            if (n == 3)
                size = 0;
            auto &picture = sights
                                .try_emplace(n * 10 + size,
                                             "sight-" + std::to_string(n) + "-" + std::to_string(size))
                                .first->second;
            picture.fit(cx - picture.w * .5f, cy - picture.h * .5f, picture.w, picture.h, 1, tint);
        } else {
            for (int sign : {-1, 1}) {
                int offset = sign > 0 ? opt.gap : -opt.gap - opt.length;
                rect(cx + offset, cy - 1, opt.length, 2, tint);
                rect(cx - 1, cy + offset, 2, opt.length, tint);
            }
            if (opt.crosshair != 0)
                rect(cx - 1, cy - 1, 2, 2, tint);
        }
    }
    void aim(float cx, const std::string &name, int frame) {
        cross(cx, 540, prefs, !name.empty(), frame);
        // SA2HUD_Crosshair, sprite 189, EnemyName at (-48,45), width 96.
        if (!name.empty())
            text(cx, 585, 16, name, 0xff4848, .5f);
    }
    std::unique_ptr<Sprite> optic;
    void scope() {
        if (!optic)
            optic = std::make_unique<Sprite>("TRG21/scope");
        float w = 1080.f * optic->w / optic->h;
        float margin = (width - w) * .5f;
        optic->fit(margin, 0, w, 1080);
        if (margin > 0) {
            rect(0, 0, margin, 1080, 0);
            rect(width - margin, 0, margin, 1080, 0);
        }
    }
    std::map<std::string, Sprite> killArt;
    Sprite *weaponIcon(const std::string &key) {
        auto it = killArt.find(key);
        if (it != killArt.end())
            return &it->second;
        std::string path = "kill-" + key;
        if (!std::ifstream("assets/" + path + ".rgba")) {
            path = "primaries/" + key + "/icon";
            if (!std::ifstream("assets/" + path + ".rgba"))
                return nullptr;
        }
        return &killArt.try_emplace(key, path).first->second;
    }
    void weaponStrip(const Pawn &p, bool grenade, bool available, float elapsed) {
        if (elapsed < 0 || elapsed >= 2 || !prefs.health)
            return;
        const float fade = std::clamp((2 - elapsed) * 1.75f, 0.f, 1.f);
        for (int slot = 0; slot < 4; ++slot) {
            auto *sprite = weaponIcon(slot == 3 ? "G400" : p.item(slot).name);
            if (!sprite)
                continue;
            bool active = slot == (grenade ? 3 : p.weapon);
            float x = width / 2 + (slot - 1.5f) * 138;
            float alpha = (active ? .9f : slot == 3 && !available ? .15f : .42f) * fade;
            rect(x - 66, 999, 132, 54, dark, alpha * .4f);
            sprite->fit(x - 48, 1005, 112, 40, alpha);
            text(x - 61, 1003, 20, std::to_string(slot + 1), white, 0, alpha);
            if (active)
                rect(x - 66, 1052, 132, 2, yellow, alpha);
        }
    }
    void killLog(const KillFeed &feed) {
        auto tint = [](int team) { return team == 0 ? 0xed7611 : team == 1 ? 0x7ca4fc : 0xffffff; };
        float y = 18;
        for (const auto &row : feed.rows) {
            float x = width - 290;
            auto phase = KillFeed::phase(row, feed.clock);
            if (phase.backdrop)
                rect(x - 300, y + phase.top, 565, phase.height, 0, phase.backdrop * 76 / 255);
            auto name = [&](const std::string &s, float center, int team) {
                float size = std::min(24.f, 44 * 148 / std::max(textWidth(s, 44), 1.f));
                text(center, y + 10 + (24 - size) / 2, size, s, tint(team), .5f);
            };
            name(row.killer, x - 100, row.killerTeam);
            name(row.victim, x + 188, row.victimTeam);
            if (auto *art = weaponIcon(row.weapon)) {
                // Storage cards are full-color rather than the brighter
                // 112x40 kill sprites. Lift dark weapons against the strip.
                bool card = art->w > 112 || art->h > 40;
                float flash = card ? std::max(.6f, phase.white) : phase.white;
                if (flash) {
                    // GL_BLEND interpolates the primary color to the environment
                    // color by texture RGB, retaining the source alpha channel.
                    glPushAttrib(GL_TEXTURE_BIT);
                    const GLfloat whiteEnv[] = {1, 1, 1, 1};
                    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, whiteEnv);
                    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_BLEND);
                }
                float fit = std::min(112.f / art->w, 40.f / art->h);
                float w = art->w * fit, h = art->h * fit;
                art->fit(x + phase.x + (112 - w) * phase.scale / 2,
                         y + 3 + phase.y + (40 - h) * phase.scale / 2, w * phase.scale, h * phase.scale,
                         phase.opacity, flash ? int(flash * 255) * 0x010101 : 0xffffff);
                if (flash)
                    glPopAttrib();
            } else if (row.weapon == "M4A1")
                weapon.draw(x + 2, y + 4);
            else
                text(x + 56, y + 10, 24, row.weapon, white, .5f);
            if ((row.wall || row.head) && phase.badge > 0) {
                if (auto *art = weaponIcon(row.wall ? "wall" : "head"))
                    art->fit(x - 300 + phase.badgeX, y + 9 + phase.badgeY,
                             art->w * phase.badgeScale, art->h * phase.badgeScale, phase.badge);
                else
                    text(x - 211, y + 12, 18, row.wall ? "WALL SHOT" : "HEADSHOT", yellow, 1);
            }
            y += 40;
        }
    }
    // SA2HUD_BombNotice, 800 x 1080 centered movie at 32 fps.
    bool checkedBombSprites = false;
    std::map<std::string, Sprite> bombSprites;
    void bombNotice(const BombNotice &notice, float clock) {
        if (!notice.visible(clock) && notice.zoneStart < 0)
            return;
        if (!checkedBombSprites) {
            checkedBombSprites = true;
            for (auto key : {"device", "lamp", "colon", "zone", "glow", "0", "1", "2", "3", "4",
                             "5", "6", "7", "8", "9"})
                if (!std::ifstream(std::string("assets/bomb-notice/") + key + ".rgba"))
                    break;
                else
                    bombSprites.try_emplace(key, std::string("bomb-notice/") + key);
        }
        float cx = width * .5f;
        if (notice.visible(clock)) {
            int value = notice.hundredths();
            std::string digits = padded(value / 6000, 2) + padded(value / 100 % 60, 2) + padded(value % 100, 2);
            if (bombSprites.size() != 15) {
                text(cx, 116, 56, digits.substr(0, 2) + ":" + digits.substr(2, 2) + ":" + digits.substr(4),
                     white, .5f);
                return;
            }
            float x = cx - 195;
            int frame = int((clock - notice.planted) * 32) % 30;
            bombSprites.at("device").draw(x, 106);
            bombSprites.at("lamp").draw(x + 64, 105, frame <= 14 ? frame / 14.f : (29 - frame) / 15.f);
            // Sprite 32, settled frame 20. Shape 11 has a seven-unit inset.
            constexpr int offsets[] = {101, 140, 204, 243, 306, 344};
            for (int i = 0; i < 6; ++i)
                bombSprites.at(digits.substr(i, 1)).draw(x + offsets[i] + (digits[i] == '1' ? 7 : 0),
                                                         digits[i] == '4' ? 104 : 105);
            bombSprites.at("colon").draw(x + 183.85f, 118);
            bombSprites.at("colon").draw(x + 286.1f, 118);
        } else if (notice.zoneStart >= 0 && bombSprites.size() == 15) {
            // ZoneNotice starts at frame 2 on entry, ends at frame 45.
            int frame = int((clock - notice.zoneStart) * 32);
            if (frame >= 43)
                return;
            float pulse = frame < 6 ? .7f * frame / 6 : frame < 23 ? .7f + .1f * (frame - 6) / 17
                                                                   : .8f * (43 - frame) / 20;
            float alpha = 225.f / 256;
            bombSprites.at("zone").fit(cx - 44.75f, 98, 92.25f, 75.75f, alpha);
            bombSprites.at("glow").fit(cx - 54.5f, 87.5f, 111.75f, 93, alpha * pulse);
        }
    }
    std::map<std::string, std::optional<Sprite>> hitArt;
    Sprite *hitSprite(const std::string &key) {
        auto [it, added] = hitArt.try_emplace(key);
        if (added && std::ifstream("assets/menu-details/hit-" + key + ".rgba"))
            it->second.emplace("menu-details/hit-" + key);
        return it->second ? &*it->second : nullptr;
    }
    void hitFeedback(float clock, bool alive) {
        for (size_t i = 0; i < combat.rows.size(); ++i) {
            auto &row = combat.rows[i];
            float alpha = row.alpha(clock);
            if (alpha <= 0)
                continue;
            // HitDamage sprite 8. Allow long player names and center the
            // complete line, keeping the respawn gauge clear when dead.
            std::string label = row.killer ? "[Killer HP]" : "[Hit Damage]";
            std::string value = std::to_string(row.value) + "%";
            float y = (alive ? 940.f : 1068.f) - combat.rise(i, clock);
            float nameWidth = textWidth(row.name, 23);
            float x = (width - textWidth(label, 25) - nameWidth - textWidth(value, 37) - 26) / 2;
            text(x, y + 10, 25, label, row.killer ? 0xa2c7db : 0xff6226, 0, alpha);
            x += textWidth(label, 25) + 13;
            text(x, y + 12, 23, row.name, white, 0, alpha);
            text(x + nameWidth + 13, y, 37, value, row.killer ? 0xfe1f1f : 0xff7e00, 0, alpha);
        }
        float alpha = combat.visibility(clock);
        if (!alive || alpha <= 0)
            return;
        auto *body = hitSprite("body");
        if (!body)
            return;
        constexpr float scale = .74f;
        float x = 116 - scale * (body->w * .5f + 80 * (1 - alpha)), y = 347;
        body->fit(x, y, body->w * scale, body->h * scale, alpha);
        constexpr const char *marks[] = {"bullet-small", "bullet-medium", "bullet-large",
                                        "knife-horizontal", "knife-vertical"};
        for (auto it = combat.injuries.rbegin(); it != combat.injuries.rend(); ++it) {
            float fade = std::clamp((19 - (clock - it->added) * 30) / 4, 0.f, alpha);
            if (fade <= 0)
                continue;
            float cx = x + it->at.x * scale, cy = y + it->at.y * scale;
            if (auto *mark = prefs.blood ? hitSprite(marks[it->kind]) : nullptr) {
                mark->fit(cx - mark->w * scale / 2, cy - mark->h * scale / 2,
                          mark->w * scale, mark->h * scale, fade);
            } else {
                rect(cx - 5, cy - 5, 10, 10, yellow, fade);
            }
        }
    }
    // WeaponStat sprite 16 shows unused digits at 59/256 opacity.
    void ammoCount(float right, float y, float size, int value, int color) {
        std::string digits = std::to_string(value);
        if (digits.size() < 3)
            text(right - textWidth(digits, size), y, size, std::string(3 - digits.size(), '0'),
                 color, 1, 59.f / 256);
        text(right, y, size, digits, color, 1);
    }
    void draw(const Pawn &p, const std::map<int, Pawn> &all, int ticks, int a, int b, int goal, int end,
              bool tab, float hurt, float angle, float hit, const KillFeed &feed,
              const std::string &enemyName, int reticleFrame, int grenadeAmmo = -1,
              bool showResult = true, float clock = 0, std::optional<float> eyeZ = {}, const ObjectiveState *objective = nullptr, float precision = 0) {
        float cx = width / 2;
        if (!p.hp && prefs.death)
            rect(0, 0, width, 1080, 0x400207, .4f);
        if (p.hp && hurt >= 0 && hurt < 2.3f) {
            constexpr float scale[] = {1.134f, 1.0754f, 1.0335f, 1.0084f, 1};
            float alpha = std::clamp((69 - hurt * 30) / 58, 0.f, 1.f);
            float size = scale[std::min(4, int(hurt * 30))];
            glPushMatrix();
            glTranslatef(cx, 540, 0);
            glRotatef(angle * 180 / pi, 0, 0, 1);
            glScalef(size, size, 1);
            damage.draw(11.75f - damage.w * .5f, -279 - damage.h * .5f,
                        alpha * (prefs.blood ? 1.f : .699f));
            glPopMatrix();
        }
        for (auto it = radioStart.begin(); it != radioStart.end();)
            if (clock - it->second >= .8f || !all.count(it->first))
                it = radioStart.erase(it);
            else
                ++it;
        radar(p, all, clock, eyeZ);
        timer.draw(4, 237);
        int playTicks = end ? ticks - (360 - end) : ticks;
        int remain = objective ? objective->seconds() : std::max(0, 600 - playTicks / 60);
        bool stopped = end || (objective && objective->stopped());
        text(120, 238, 45, padded(remain / 60, 2) + " : " + padded(remain % 60, 2),
             stopped ? 0x797b7c : 0xdfdfdf, .5);
        std::string kd = std::to_string(p.kills) + " / " + std::to_string(p.deaths);
        float statSize = std::min(27.f, 44 * 92 / std::max(1.f, textWidth(kd, 44)));
        text(12, 300, 20, "KILLS / DEATHS", 0xdfdfdf);
        text(230, 296 + (27 - statSize) / 2, statSize, kd, yellow, 1);
        score.draw(cx - 261.5f, 0);
        text(cx - 109, 2, 55, padded(a), red, .5);
        text(cx + 109, 2, 55, padded(b), blue, .5);
        text(cx, 5, 48, padded(goal), 0xcccccc, .5);
        killLog(feed);
        if (prefs.hitMarker && !end && !tab)
            hitFeedback(clock, p.hp > 0);
        if (p.hp && !end) {
            if (precision < .75f && (!p.sniper() || grenadeAmmo >= 0))
                aim(cx, enemyName, reticleFrame);
            if (prefs.hitMarker && hit > 0) {
                color(white);
                glLineWidth(2);
                glBegin(GL_LINES);
                for (int i : {-1, 1})
                    for (int j : {-1, 1}) {
                        glVertex2f(cx + i * 8, 540 + j * 8);
                        glVertex2f(cx + i * 17, 540 + j * 17);
                    }
                glEnd();
            }
            if (p.shield > 0)
                text(cx, 646, 24, "SPAWN PROTECTION", yellow, .5);
            if (prefs.reloadBar && p.reload > 0) {
                text(cx, 673, 25, "RELOADING", white, .5);
                rect(cx - 98, 708, 196, 5, dark);
                rect(cx - 98, 708, 196 * (1 - p.reload / p.reloadDuration()), 5, yellow);
            }
        }
        if (prefs.health && p.hp) {
            if (!prefs.portrait)
                plain.draw(0, 881);
            else if (p.character < 2)
                (p.team ? blueHP : redHP).draw(0, 881);
            else
                portraits.try_emplace(p.character, "health-" + families.at(p.character).key)
                    .first->second.draw(0, 881);
            text(93, 1013, 60, std::to_string(p.hp), p.hp < 35 ? red : white, .5);
            text(241, 1013, 60, std::to_string(p.armor), white, .5);
            float x = width - 372;
            if (grenadeAmmo >= 0 || p.weapon != Gurkha) {
                ammo.draw(x, 899);
                bool grenade = grenadeAmmo >= 0;
                text(x + 245, 938, 43, grenade ? "G400" : p.item().name, white, 1);
                int count = grenade ? grenadeAmmo : p.ammo;
                bool low = !grenade && count <= p.item().capacity / 5;
                ammoCount(x + 246, 988, 84, count, low ? red : 0xf4f4f4);
                if (!grenade && p.weapon == M4A1 && p.actionType() == FireAction::Launcher) {
                    if (auto *infinite = hitSprite("infinite"))
                        infinite->draw(x + 283, 1029);
                    else
                        text(x + 361, 1011, 59, "INF", 0x9dc1ce, 1);
                } else
                    ammoCount(x + 361, 1011, 59, grenade ? 0 : p.reserve, 0x9dc1ce);
            } else
                text(width - 38, 984, 48, p.item().name, white, 1);
        }
        if (tab || (end && showResult))
            scoreboard(p, all, a, b, showResult ? end : 0);
    }
    void prompt(Action action, float right, float y, bool quick) {
        auto key = prefs.input().keys[action];
        if (!key)
            return;
        auto name = Controls::name(key);
        float w = std::max(30.f, float(name.size() * 14 + 12));
        detail(quick ? "respawn-key" : "replace-key").fit(right - w, y, w, 27);
        text(right - w * .5f, y + 1, quick ? 26 : 22, name, quick ? 0x30ff74 : white, .5f);
        if (!quick)
            detail("replace-line").fit(right - w, y + 27, 231 + w, 5);
    }
    void killEvent(KillAwards::Index event, float age) {
        using A = KillAwards;
        if (event == A::None || age < 0 || age >= 1.5f)
            return;
        static constexpr const char *titles[] = {
            "", "HEADSHOT", "KNIFE SHOT", "DOUBLE KILL", "MULTI KILL", "ULTRA KILL",
            "GREAT KILL", "FANTASTIC", "UNBELIEVABLE", "CRAZY KILL", "GOD SEND", "HAHAHA",
            "FIRST BLOOD", "REVENGE KILL", "FLASH ZOOM", "WELCOME BACK"};
        static constexpr int sprites[] = {0, 4, 19, 26, 36, 40, 44, 48, 52, 56, 60, 64, 68, 75, 79, 83};
        int sprite = event == A::Knife && !prefs.blood ? 104 : sprites[event];
        static const bool art = std::ifstream("assets/menu-details/kill-event-29.rgba").good();
        static const bool extended = std::ifstream("assets/menu-details/kill-event-83.rgba").good();
        if (!art || (!extended && (sprite == 64 || sprite > 75))) {
            text(width / 2, 240, 44, sprite == 104 ? "KNIFE KILL" : titles[event], yellow, .5f);
            return;
        }
        float scale = .73f + .29f * std::max(0.f, 1 - age * 7);
        float alpha = std::min(1.f, (1.5f - age) * 4);
        auto badge = [&](int sprite, float x, float y, float size) {
            auto &image = detail("kill-event-" + std::to_string(sprite));
            float w = image.w * size * scale, h = image.h * size * scale;
            image.fit(width / 2 + x * scale - w / 2, y - h / 2, w, h, alpha);
        };
        static const bool revenge = std::ifstream("assets/menu-details/kill-event-75.rgba").good();
        if (revenge && prefs.blood)
            badge(1, 0, 206, 1.34f);
        if (event == A::Revenge) {
            if (revenge)
                badge(age < .1f ? 72 : 75, 0, 208, 1.28f);
            else
                text(width / 2, 240, 44, titles[event], yellow, .5f);
        } else if (event == A::Double || event == A::Head) {
            bool cracks = age > .1f && age < .30f;
            if (event == A::Double)
                badge(cracks ? 32 : 26, 26, 187, .95f);
            else
                badge(cracks ? 9 : 4, 0, 189, .74f);
            badge(event == A::Double ? 29 : 7, 0, 279, event == A::Double ? 1.f : .8f);
        } else {
            badge(sprite, 0, 212, sprite == 104 ? 2.f : 1.f);
        }
        if (age < .45f)
            badge(15, (age / .45f - .5f) * 240, 260, .72f);
    }
    void killMark(const std::string &opponent, bool died, float elapsed) {
        float cx = width * .5f;
        if (!opponent.empty() && elapsed >= 0 && elapsed < (died ? 41 : 44) / 32.f) {
            glPushMatrix();
            glTranslatef(cx - 960, 0, 0);
            float fade =
                std::clamp(std::min(elapsed * 6, ((died ? 41 : 44) / 32.f - elapsed) * 6), 0.f, 1.f);
            float size = std::min(22.f, 44 * 184 / std::max(1.f, textWidth(opponent, 44)));
            if (died) {
                detail("death").fit(771, 331, 386, 58, .7f * fade);
                if (elapsed >= .25f) {
                    text(896, 343, 28, "Death by", 0xa6df72, 1, fade);
                    detail("grade-00").draw(915, 339, fade);
                    text(969, 347 + (22 - size) / 2, size, opponent, 0xe5e5e5, 0, fade);
                }
            } else {
                detail("killed").fit(838, 354, 342, 43, .8f * fade);
                if (elapsed < .19f)
                    detail("killed-flash").draw(838, 348, 1 - elapsed / .19f);
                else {
                    text(902, 357, 28, "Killed", 0xffe2d4, 1, fade);
                    detail("grade-00").fit(917, 356, 38, 38, fade);
                    text(967, 363 + (22 - size) / 2, size, opponent, 0xe5e5e5, 0, fade);
                }
            }
            glPopMatrix();
        }
    }
    void status(const Pawn &p, int replaceSeconds, int quickDelay, const std::string &opponent,
                bool died, float elapsed) {
        float cx = width * .5f;
        killMark(opponent, died, elapsed);
        if (!p.hp) {
            float since = autoRespawnDelay - p.dead;
            int progress = int(std::floor(100 * since / autoRespawnDelay));
            bool quick = quickDelay >= 0 && since >= quickDelay && prefs.input().keys[Use];
            if (progress > 10) {
                text(cx, 740, 35, "RESPAWN", quick ? 0x66ff00 : 0xeba48e, .5f);
                detail(quick ? "respawn-bg" : "respawn-bg-locked").draw(cx - (quick ? 259 : 250), 790);
                auto &bar = detail(quick ? "respawn-bar" : "respawn-bar-locked");
                float frac = std::clamp((progress - 10) / 89.f, 0.f, 1.f);
                bar.fit(cx - (quick ? 256 : 247), 793, (quick ? 516 : 498) * frac, 19);
                text(cx, 818, 18, "Spawn protection after respawn", white, .5f);
                if (quick) {
                    prompt(Use, cx - 47, 856, true);
                    text(cx - 38, 857, 21, "Instant respawn", white);
                } else if (quickDelay >= 0 && since < quickDelay) {
                    detail("respawn-warning").draw(cx - 100, 855);
                    text(cx, 857, 20, "Please wait", grey, .5);
                }
            }
        }
        if (replaceSeconds >= 0 && prefs.input().keys[Replace]) {
            prompt(Replace, width - 231, 888, false);
            text(width - 223, 891, 20, "Replace weapon", 0xe3e9fb);
            text(width - 75, 889, 25, p.hp ? std::to_string(replaceSeconds) : "-", white, 1);
        }
    }
};
} // namespace sa
