#pragma once
#include "awards.hpp"
#include "shared.hpp"

namespace sa {
// Keep First Blood first, then play the strongest simultaneous combo after
// its badge. Coalesce flags without indefinitely postponing a busy streak.
struct AwardQueue {
    unsigned pending = 0;
    float due = 0;
    static bool combo(KillAwards::Index event) {
        return event >= KillAwards::Double && event <= KillAwards::Laugh;
    }
    void add(unsigned flags, float now) {
        if (!pending)
            due = now + .2f;
        pending |= flags;
    }
    KillAwards::Index take(float now) {
        using A = KillAwards;
        if (!pending || now < due)
            return A::None;
        auto event = A::choose(pending);
        auto next = A::choose(pending & ~A::bit(A::First));
        pending = event == A::First && combo(next) ? A::bit(next) : 0;
        due = now + 1.5f;
        return event;
    }
};
// SA2GFxHUD_HitDamage and SA2GFxHUD_AttackEnemy are driven by confirmed
// damage, independently of the cosmetic crosshair flash and pain indicator.
struct CombatHud {
    struct Row {
        std::string name;
        int value = 0;
        bool killer = false;
        float added = -10;
        float alpha(float now) const {
            // HitDamage sprite 9, including the non-linear entrance.
            constexpr int fade[] = {0, 42, 73, 91, 97, 127, 154, 178, 199, 216, 231, 242, 250, 254};
            int frame = int((now - added) * 30);
            if (frame < 0 || frame >= 44)
                return 0;
            return frame < 14 ? fade[frame] / 256.f : std::min(1.f, (44 - frame) / 19.f);
        }
    };
    std::array<Row, 4> rows{};
    void push(const Row &row) {
        std::move_backward(rows.begin(), rows.end() - 1, rows.end());
        rows[0] = row;
    }
    void damage(const std::string &name, int lost, float now) {
        // Audio-only and legacy H events have no trustworthy damage amount.
        if (lost > 0)
            push({name, lost, false, now});
    }
    void killedBy(const Pawn &killer, float now) {
        push({killer.name, killer.hp, true, now});
    }
    // Five 20 ms ticks of eight pixels per new row, regardless of render FPS.
    float rise(size_t index, float now) const {
        float offset = 0;
        for (size_t i = 0; i <= index; ++i)
            offset += std::clamp((now - rows[i].added) * 400, 0.f, 40.f);
        return offset;
    }

    enum Wound { Small, Medium, Large, Horizontal, Vertical };
    struct Point {
        float x, y;
    };
    struct Injury {
        Point at{};
        Wound kind = Small;
        float added = -10;
    };
    std::array<Injury, 8> injuries{};
    int target = -1;
    float opened = -10;
    // Sprite 21 anchors ordered by the 23 damage nodes. Female spine nodes
    // 001 and 003 trade places in the supplied damage tables. The unnumbered
    // spine uses the lower trunk, as there is no separate movie anchor.
    static Point anchor(const HitEvent &e, const Pawn &victim) {
        constexpr Point points[] = {
            {93, 37.75f}, {95, 191}, {95, 191}, {95, 154}, {95, 123}, {94, 66},
            {115, 85}, {137, 107}, {152, 164}, {166, 237},
            {76, 85}, {52, 107}, {36, 164}, {21, 241}, {94.55f, 245},
            {120, 233}, {124, 323}, {129, 408}, {137, 429},
            {69, 231}, {63, 325}, {61, 403}, {51, 427}};
        int node = e.node;
        if (node >= 0 && node < 23) {
            if (victim.character >= 6 && (node == 2 || node == 4))
                node = 6 - node;
            return points[node];
        }
        // Older servers supply a world impact but no bone index.
        if (e.head)
            return points[0];
        Vec delta = e.point - victim.pos;
        Vec forward = look(victim.yaw);
        float side = delta.y * forward.x - delta.x * forward.y;
        float z = delta.z / victim.height();
        if (z < .5f)
            return points[(side < 0 ? 19 : 15) + (z < .18f ? 2 : 1)];
        if (std::abs(side) > 14)
            return points[(side < 0 ? 11 : 7) + (z < .68f ? 1 : 0)];
        return points[z < .65f ? 1 : 4];
    }
    // AttackEnemy sprite 22 slides 80 pixels over four frames at 30 Hz.
    float visibility(float now) const {
        float in = (now - opened) * 30 / 4;
        float out = (19 - (now - injuries[0].added) * 30) / 4;
        return std::clamp(std::min(in, out), 0.f, 1.f);
    }
    void onHit(const HitEvent &e, const Pawn &victim, int viewer, float now, int lost,
               bool vertical = false) {
        if (e.from != viewer || e.to == viewer || e.to != victim.id)
            return;
        damage(victim.name, lost, now);
        if (!e.located())
            return;
        if (target != victim.id || now - injuries[0].added >= 19.f / 30) {
            injuries = {};
            target = victim.id;
            opened = now;
        }
        auto kind = e.slot == Gurkha ? (vertical ? Vertical : Horizontal)
                    : lost >= 50     ? Large
                    : lost >= 25     ? Medium
                                     : Small;
        std::move_backward(injuries.begin(), injuries.end() - 1, injuries.end());
        injuries[0] = {anchor(e, victim), kind, now};
    }
};
} // namespace sa
