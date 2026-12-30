#pragma once
#include "catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sa {
constexpr float dt = 1.f / 60, pi = 3.14159265f, reloadTime = 2.916f, interval = .10805f;
enum Weapon { M4A1, USP45, Gurkha };
struct SpreadTuning {
    float standard, moving, increase, recovery;
    int minimum, verticalLimit;
    float crouched = 0;
};
struct Tuning {
    const char *name;
    int capacity, reserve;
    float damage, reach, interval, reload, swap, partialNotify, emptyNotify;
    SpreadTuning spread;
};
constexpr SpreadTuning rifleSpread{.1f, .2f, .32f, 2.08f, 3, 10};
constexpr SpreadTuning pistolSpread{.3f, .4f, .60f, 1.91f, 5, 30};
constexpr SpreadTuning knifeSpread{0, 0, 0, 1.8f, 1, 0};
inline constexpr Tuning loadout[] = {
    {"M4A1", 30, 150, 71, 7600, interval, reloadTime, 1.161f, 2.522340f, 2.207064f, rifleSpread},
    {"USP45", 12, 36, 38, 5730, .108f, 2.472f, .778f, 1.768856f, 1.903441f, pistolSpread},
    {"Gurkha", 0, 0, 70, 120, 1.16384f, 0, .681f, 0, 0, knifeSpread}};
// Multiplayer SA2Weapon_AK47 #134. Both reload clips transfer at 87.5%.
inline constexpr Tuning ak47Tuning{
    "AK47", 30, 150, 85, 7750, .12001f, 3.024f, 1.22f, 2.646f, 2.646f, {.1f, .2f, .327f, 2.1f, 3, 50}};
// Multiplayer SA2Weapon_M16 #21, transfer times scaled to the three-second reload.
inline constexpr Tuning m16Tuning{
    "M16", 30, 150, 64, 7430, .108f, 3.f, 1.221f, 2.541177f, 2.596238f, {.1f, .3f, .333f, 2.08f, 3, 70}};
// SA2Weapon_CM901 #94. Both magazine transfers use the same animation marker.
inline constexpr Tuning cm901Tuning{
    "CM901", 30, 150, 75, 7430, .10805f, 2.9368f, 1.037f, 2.540332f, 2.540332f,
    {.1f, .2f, .32f, 2.09f, 3, 55}};
// Multiplayer SA2Weapon_MP5 #119. Reload markers are in weapon clips 74 and 73.
inline constexpr Tuning mp5Tuning{
    "MP5", 30, 120, 52, 6950, .096f, 2.52f, .935f, 2.059703f, 2.249101f, {.1f, .2f, .302f, 2.1f, 3, 1}};
// SA2Weapon_TRG21 #117 and the two SA2AnimNotify_Reloaded markers.
inline constexpr Tuning trgTuning{
    "TRG21", 5, 25, 320, 9870, 1.21f, 3.18f, .99492f, 2.862f, 2.862f, {2, 2, 1, 1.54f, 0, 20}};
// SA2Weapon_Magnum #16, shared reload transfer marker in Anim_PC_FP_Magnum #37.
inline constexpr Tuning magnumTuning{
    "Magnum", 8, 40, 100, 5970, .204f, 2.064f, .825f, 1.81116f, 1.81116f, {.3f, .4f, .64f, 1.96f, 4, 30}};
// PT1 uses two bits per player. Zero leaves the USP45 / MG1 slot unchanged.
enum class Pistol : unsigned { Standard, DesertEagle, Anaconda, B93R };
inline constexpr Tuning extraPistols[] = {
    {"DesertEagle", 7, 35, 100, 5970, .216f, 2.064f, .825f, 1.624209f, 1.692480f,
     {.3f, .4f, .64f, 1.96f, 4, 30}},
    {"Anaconda", 6, 30, 90, 5970, .204f, 2.124f, .705f, 1.806626f, 1.806626f,
     {.3f, .4f, .60f, 2.15f, 4, 30}},
    {"B93R", 15, 45, 38, 5500, .096f, 2.3152f, .97f, 1.810995f, 1.448354f,
     {.3f, .4f, .64f, 1.96f, 5, 20, .1f}}};
// WX1 IDs are one based, with zero reserved for the legacy loadouts.
// Multiplayer package defaults. Timings are seconds, reserve excludes the
// loaded magazine. The two pumps reload one round at a time.
enum class FireAction { Auto, Bolt, SelfLoading, Pump, Launcher };
struct Primary {
    Tuning item;
    FireAction action;
    int pellets = 1;
    float open = 0, close = 0;
};
inline constexpr Primary primaries[] = {
    {{"AK103", 30, 150, 92, 7750, .12001f, 2.9248f, 1.2418f, 2.9248f*.797501f, 2.9248f*.852501f,
      {.1f,.2f,.35f,2.1f,3,75}}, FireAction::Auto},
    {{"Dragunov", 5, 25, 205, 9870, .312f, 3.216f, .993f, 3.216f*.9f, 3.216f*.825f,
      {4,4,1,1.24f,0,30,4}}, FireAction::SelfLoading},
    {{"Famas", 30, 120, 69, 7320, .096f, 3.084f, .982f, 3.084f*.8125f, 3.084f*.8125f,
      {.1f,.2f,.3f,2.2f,3,20}}, FireAction::Auto},
    {{"KSG12", 14, 70, 77, 5230, .797f, .5f, 1.042f, .25375f, .25375f,
      {.4f,.4f,.5f,1.74f,19,30,.4f}}, FireAction::Pump, 5, .504f, 1.02f},
    {{"M249", 100, 300, 76, 5430, .096f, 4.356f, 1.187f, 4.356f*.897501f, 4.356f*.897501f,
      {.3f,.5f,.41f,2.1f,7,50,.1f}}, FireAction::Auto},
    {{"M870", 8, 40, 75, 5100, .92f, .612f, 1.042f, .612f*.77f, .612f*.77f,
      {.39f,.39f,.5f,1.74f,17,30,.39f}}, FireAction::Pump, 6, .55f, .9f},
    {{"P90", 50, 200, 52, 6430, .096f, 3.61f, 1.019f, 3.61f*.915f, 3.61f*.9725f,
      {.3f,.3f,.34f,2.14f,5,15,.1f}}, FireAction::Auto},
    {{"PSG1", 5, 15, 200, 9870, .252f, 3.11f, 1.014f, 3.11f*.9425f, 3.11f*.945f,
      {.9f,1,.05f,2,1,20,.9f}}, FireAction::SelfLoading},
    {{"SSG69", 10, 50, 195, 9870, 1.176f, 2.82f, .922f, 2.82f*.94f, 2.82f*.94f,
      {2,2,1,1.84f,0,20,2}}, FireAction::Bolt},
    {{"WinchesterM73", 3, 27, 320, 9870, .7625f, 2.5f, .863f, 2.5f*.923568f, 2.8f*.923568f,
      {2,2,1,1.54f,0,20,2}}, FireAction::Bolt},
    {{"RPG7", 1, 99, 260, 3600, 1, 3.5f, 1.2f, 2.24f, 2.24f,
      {.39f,.39f,.5f,1.74f,17,30,.39f}}, FireAction::Launcher}
};
struct Blade {
    Tuning item;
    float heavyDamage, heavyTime, contact, heavyContact;
};
inline constexpr Blade blades[] = {
    {loadout[Gurkha], 250, 1.08f, .25996f, .45f},
    {{"CombatKnife", 0, 0, 40, 75, .312f, 0, .514f, 0, 0, knifeSpread}, 150, .912f, .075f, .481f},
    {{"TigerStripe", 0, 0, 63, 95, .5f, 0, .6f, 0, 0, knifeSpread}, 150, .9f, .1f, .35f},
    {{"Axe", 0, 0, 160, 78, .66f, 0, .813f, 0, 0, knifeSpread}, 250, .92f, .18504f, .2788f}
};
constexpr int maxPlayers = 16, autoRespawnDelay = 10, quickRespawnDelay = 2;
enum Key {
    Forward = 1,
    Back = 2,
    Left = 4,
    Right = 8,
    Jump = 16,
    Duck = 32,
    Fire = 64,
    Reload = 128,
    Walk = 256,
    SelectMask = 1536,
    Alternate = 2048,
    Respawn = 4096,
    SelectG400 = 8192
};
struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(Vec b) const { return x * b.x + y * b.y + z * b.z; }
    float len() const { return std::sqrt(dot(*this)); }
    Vec unit() const { return *this * (1 / std::max(.00001f, len())); }
};
inline Vec look(float yaw, float pitch = 0) {
    return {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
}
inline std::istream &operator>>(std::istream &in, Vec &v) {
    return in >> v.x >> v.y >> v.z;
}
inline std::ostream &operator<<(std::ostream &out, Vec v) {
    return out << v.x << ' ' << v.y << ' ' << v.z;
}
// The first four H fields also serve older SA2R4 peers that play only audio.
struct HitEvent {
    int from = 0, to = 0, slot = 0;
    bool critical = false;
    Vec point, direction;
    bool head = false, lethal = false;
    int damage = 0, node = -1;
    bool located() const { return direction.dot(direction) > .99f; }
    bool read(std::istream &in) {
        if (!(in >> from >> to >> slot >> critical) || slot < M4A1 || slot > Gurkha)
            return false;
        if ((in >> std::ws).eof()) {
            direction = {};
            return true;
        }
        if (!(in >> point >> direction >> head >> lethal) || !(point.len() < 101000) ||
            !(std::abs(direction.len() - 1) < .001f) || critical != (head || lethal))
            return false;
        damage = 0;
        node = -1;
        return (in >> std::ws).eof() ||
               (in >> damage >> node && damage >= 0 && damage <= 100 && node >= -1 && node < 23);
    }
    std::string line() const {
        std::ostringstream out;
        out << std::setprecision(8) << "H " << from << ' ' << to << ' ' << slot << ' ' << critical
            << ' ' << point << ' ' << direction << ' ' << head << ' ' << lethal << ' ' << damage << ' ' << node << '\n';
        return out.str();
    }
};
struct Input {
    int seq = 0, keys = 0;
    float yaw = 0, pitch = 0;
    int viewTick = -1; // Optional VT1 time of the rendered remote players
};
// SA2Game.u Default__SA2Pawn. Coordinates are UE units at the pawn's feet.
constexpr float pawnRadius = 24, standingHeight = 128, crouchHeight = 108, stepHeight = 28;
constexpr float ladderSpeed = 300;
constexpr float groundSpeed = 330, crouchedPct = .43f, accelRate = 3000, jumpZ = 566, superJumpZ = 10;
// Game config values unavailable in the supplied build. Keep the existing estimates.
constexpr float gravityZ = -1500, walkSpeed = 180;
constexpr float blastRadius = 400; // Shared by G400 and RPG7 in the current damage model.
enum class Movement { Grounded, Falling, Climbing, Inactive };
struct Pawn {
    int character = 0, weapon = M4A1;
    // SA2Pawn.DoHandSignal, with stance and attachment frozen on activation.
    int signalClip = -1;
    float signalAge = 0;
    int movementGroup(bool grenade = false) const {
        return grenade ? 3 : weapon != M4A1 ? weapon : mp5 || primary == 7 ? 4 : sniper() ? 5 : 0;
    }
    bool ak47 = false, m16 = false, trg = false, magnum = false, mp5 = false, cm901 = false;
    Pistol pistol = Pistol::Standard;
    unsigned primary = 0, melee = 0;
    enum ShellStage { Insert, Open, Close } shell = Insert;
    bool extended() const { return (weapon == M4A1 && primary) || (weapon == Gurkha && melee); }
    FireAction actionType() const {
        return primary ? primaries[primary - 1].action : trg ? FireAction::Bolt : FireAction::Auto;
    }
    bool pump() const { return weapon == M4A1 && actionType() == FireAction::Pump; }
    int zoomStates() const { return primary == 8 ? 2 : 3; }
    float strikeDuration() const {
        return heavy ? blades[melee].heavyTime : blades[melee].item.interval;
    }
    int sight = 0; // ADS1: stock, mounted, aiming.
    bool supportsSight() const { return !primary && !ak47 && !m16 && !mp5 && !trg; }
    bool baseRifle() const { return supportsSight() && !cm901; }
    int zoom = 0;
    int scopedShot = -1; // -1 when the peer lacks shot-time scope data
    bool sniper() const {
        return weapon == M4A1 && (actionType() == FireAction::Bolt || actionType() == FireAction::SelfLoading);
    }
    const Tuning &item(int slot) const {
        if (slot == M4A1 && primary)
            return primaries[primary - 1].item;
        if (slot == Gurkha && melee)
            return blades[melee].item;
        if (slot == USP45 && pistol != Pistol::Standard)
            return extraPistols[unsigned(pistol) - 1];
        if (slot == USP45 && magnum)
            return magnumTuning;
        if (slot == M4A1 && cm901)
            return cm901Tuning;
        if (slot == M4A1 && mp5)
            return mp5Tuning;
        if (slot == M4A1 && trg)
            return trgTuning;
        if (slot == M4A1 && m16)
            return m16Tuning;
        return ak47 && slot == M4A1 ? ak47Tuning : loadout[slot];
    }
    const Tuning &item() const { return item(weapon); }
    const SpreadTuning &spreadProfile() const {
        static constexpr SpreadTuning cmAimed{.1f, .2f, .4f, 4.2f, 2, 28};
        return cm901 && weapon == M4A1 && sight == 2 ? cmAimed : item().spread;
    }
    float reloadDuration() const {
        if (pump() && shell != Insert) {
            auto &pump = primaries[primary - 1];
            return shell == Open ? pump.open : pump.close;
        }
        if (weapon == M4A1 && primary == 10 && emptyReload)
            return 2.8f;
        return weapon == USP45 && pistol == Pistol::B93R && emptyReload ? 2.30f : item().reload;
    }
    float draw = 0;
    bool heavy = false, emptyReload = false;
    int id = 0, team = 0, hp = 100, armor = 100, ammo = 30, reserve = 150, kills = 0, deaths = 0,
        shots = 0, hits = 0, seq = 0;
    std::string name;
    Vec pos, vel;
    float yaw = 0, pitch = 0, reload = 0, dead = 0, cool = 0, shield = 0;
    bool duck = false, ground = true;
    float height() const { return duck ? crouchHeight : standingHeight; }
    float jumpSpeed() const {
        // SA2Pawn.DoJump: SuperJumpZ is extra height, not extra speed.
        return duck ? std::sqrt(jumpZ * jumpZ - 2 * superJumpZ * gravityZ) : jumpZ;
    }
    Vec eye() const { return pos + Vec{0, 0, height() - 20}; }
};
// SA2Weapon.UpdatePerturb runs once per movement tick. A shot contributes
// exactly one increase on the following tick, even when held on full auto.
struct WeaponSpread {
    float movement = 0, firing = 0;
    bool fired = false;
    void update(const Pawn &p, int keys, bool jumpingOrClimbing) {
        const auto &s = p.spreadProfile();
        bool moving = p.vel.dot(p.vel) > 0 || (keys & (Forward | Back | Left | Right | Jump));
        float target = p.duck ? s.crouched : moving && !(keys & Walk) ? s.moving : s.standard;
        if (p.sniper())
            target = p.zoom && !moving && p.ground ? 0.f : s.standard;
        if (jumpingOrClimbing || p.reload > 0)
            movement = 2;
        movement += std::clamp(target - movement, -3 * dt, 3 * dt);
        firing = fired ? std::min(1.f, firing + s.increase) : std::max(0.f, firing - dt * s.recovery);
        fired = false;
    }
    // AddSpread uses thousandths of the forward vector. All three weapons have
    // a nonzero nMaxPerturb, which enables the calculation but does not cap it.
    int width(const Pawn &p) const {
        // The scope has no widening reticle. At rest, each legal scoped
        // shot goes through its center, even on a self-loading follow-up.
        if (p.sniper() && p.zoom && p.ground && p.vel.dot(p.vel) == 0)
            return 0;
        float drift = p.sniper() ? p.item().spread.standard : movement;
        float value = std::max(drift, firing) * (p.ground ? 1.f : p.pump() ? 1.2f : 1.8f);
        return p.spreadProfile().minimum + int(std::min(value * 40, 200.f));
    }
};
inline std::ostream &operator<<(std::ostream &o, const Pawn &p) {
    return o << p.id << ' ' << p.team << ' ' << p.name << ' ' << p.seq << ' ' << p.pos << ' ' << p.vel
             << ' ' << p.yaw << ' ' << p.pitch << ' ' << p.hp << ' ' << p.armor << ' ' << p.ammo << ' '
             << p.reserve << ' ' << p.kills << ' ' << p.deaths << ' ' << p.shots << ' ' << p.hits << ' '
             << p.duck << ' ' << p.ground << ' ' << p.reload << ' ' << p.dead << ' ' << p.shield << ' '
             << p.character << ' ' << p.weapon << ' ' << p.draw << ' ' << p.heavy << ' '
             << p.emptyReload;
}
inline std::istream &operator>>(std::istream &i, Pawn &p) {
    return i >> p.id >> p.team >> p.name >> p.seq >> p.pos >> p.vel >> p.yaw >> p.pitch >> p.hp >>
           p.armor >> p.ammo >> p.reserve >> p.kills >> p.deaths >> p.shots >> p.hits >> p.duck >>
           p.ground >> p.reload >> p.dead >> p.shield >> p.character >> p.weapon >> p.draw >> p.heavy >>
           p.emptyReload;
}
struct Box {
    Vec lo, hi;
    bool over(Vec p) const {
        return p.x > lo.x - pawnRadius && p.x < hi.x + pawnRadius && p.y > lo.y - pawnRadius &&
               p.y < hi.y + pawnRadius;
    }
    // Slab intersection. The direction is normalized and the result is in Unreal units.
    float ray(Vec o, Vec d, float limit, float *exit = nullptr) const {
        float enter = 0, leave = exit ? 1e9f : limit;
        auto axis = [&](float a, float b, float x, float v) {
            if (std::abs(v) < .000001f)
                return x >= a && x <= b;
            float t = (a - x) / v, u = (b - x) / v;
            enter = std::max(enter, std::min(t, u));
            leave = std::min(leave, std::max(t, u));
            return enter <= leave;
        };
        if (!axis(lo.x, hi.x, o.x, d.x) || !axis(lo.y, hi.y, o.y, d.y) ||
            !axis(lo.z, hi.z, o.z, d.z) || enter >= limit)
            return limit;
        if (exit)
            *exit = leave;
        return enter;
    }
};
struct Spawn {
    Vec pos;
    float yaw;
};
struct World {
    float minHeight = 1e7f, maxHeight = -1e7f;
    struct Ladder {
        Vec foot, top;
        bool attached(const Pawn &p) const {
            if (p.ground || p.pos.z < foot.z - 3 || p.pos.z > top.z + 12 || std::abs(p.vel.z) > ladderSpeed + 1 ||
                std::hypot(p.vel.x, p.vel.y) >= .1f)
                return false;
            Vec axis = top - foot;
            axis.z = 0;
            Vec inward = axis.unit(), from = p.pos - foot;
            return std::abs(from.dot(inward)) < .02f &&
                   std::abs(from.dot({-inward.y, inward.x, 0})) < .02f;
        }
    };
    std::vector<Ladder> ladders;
    std::vector<Box> boxes;
    std::vector<Box> water;
    struct Cover {
        int component = 0;
        float thickness = 0;
        bool detailed = false;
    };
    std::vector<Cover> cover;
    // A movement hull can span an open window. Only weapon rays substitute
    // the original faces for such hulls. Walking still uses the same boxes.
    struct ShotFace {
        Vec a, b, c;
        float ray(Vec o, Vec d, float range) const {
            auto perpendicular = [](Vec u, Vec v) {
                return Vec{u.y*v.z - u.z*v.y, u.z*v.x - u.x*v.z, u.x*v.y - u.y*v.x};
            };
            Vec e = b - a, f = c - a, h = perpendicular(d, f), s = o - a;
            float det = e.dot(h);
            if (std::abs(det) < .00001f)
                return range;
            float u = s.dot(h) / det;
            if (u < 0 || u > 1)
                return range;
            Vec q = perpendicular(s, e);
            float v = d.dot(q) / det, distance = f.dot(q) / det;
            return v >= 0 && u + v <= 1 && distance >= 0 ? std::min(distance, range) : range;
        }
    };
    struct ShotGroup {
        Box bounds;
        std::vector<ShotFace> faces;
    };
    std::vector<ShotGroup> surfaces;
    float traceSurfaces(Vec o, Vec d, float range) const {
        for (const auto &group : surfaces)
            if (group.bounds.ray(o, d, range) < range)
                for (const auto &face : group.faces)
                    range = face.ray(o, d, range);
        return range;
    }
    bool detailed(size_t i) const { return i < cover.size() && cover[i].detailed; }
    float shotTrace(Vec o, Vec d, float range) const {
        for (size_t i = 0; i < boxes.size(); ++i)
            if (!detailed(i))
                range = boxes[i].ray(o, d, range);
        return traceSurfaces(o, d, range);
    }
    void loadCover(const std::string &path) {
        cover.clear();
        surfaces.clear();
        std::ifstream in(path);
        if (!in)
            return; // Older local packs have solid collision only.
        std::string version;
        size_t count, index;
        if (!(in >> version >> count) || (version != "C1" && version != "C2") || count != boxes.size())
            throw std::runtime_error("Mismatched cover table " + path);
        cover.assign(count, {});
        if (version == "C2") {
            size_t replaced, faces;
            if (!(in >> replaced >> faces) || !replaced || replaced > count || !faces || faces > 100000)
                throw std::runtime_error("Invalid shot geometry count " + path);
            for (size_t i = 0; i < replaced; ++i) {
                Box b;
                if (!(in >> index >> b.lo >> b.hi) || index >= count || detailed(index) ||
                    (b.lo - boxes[index].lo).len() > .01f || (b.hi - boxes[index].hi).len() > .01f)
                    throw std::runtime_error("Mismatched shot geometry " + path);
                cover[index].detailed = true;
            }
            for (size_t i = 0; i < faces; ++i) {
                ShotFace f;
                if (!(in >> f.a >> f.b >> f.c))
                    throw std::runtime_error("Missing shot face " + path);
                if (i % 32 == 0)
                    surfaces.push_back({{f.a, f.a}, {}});
                auto &g = surfaces.back();
                g.faces.push_back(f);
                auto &[lo, hi] = g.bounds;
                for (Vec p : {f.a, f.b, f.c}) {
                    if (!(p.len() < 100000))
                        throw std::runtime_error("Invalid shot face " + path);
                    lo = {std::min(lo.x,p.x), std::min(lo.y,p.y), std::min(lo.z,p.z)};
                    hi = {std::max(hi.x,p.x), std::max(hi.y,p.y), std::max(hi.z,p.z)};
                }
            }
        }
        while (in >> std::ws && !in.eof()) {
            Cover c;
            Box b;
            if (!(in >> index >> c.component >> c.thickness >> b.lo >> b.hi) ||
                index >= count || detailed(index) || cover[index].component || c.component <= 0 ||
                !(c.thickness > 0 && c.thickness <= 1000) ||
                (b.lo - boxes[index].lo).len() > .01f || (b.hi - boxes[index].hi).len() > .01f)
                throw std::runtime_error("Invalid cover record " + path);
            cover[index] = c;
        }
    }
    std::vector<Spawn> starts[2];
    explicit World(const std::string &path) {
        std::ifstream in(path);
        std::string kind;
        while (in >> kind) {
            if (kind == "box") {
                Box b;
                in >> b.lo >> b.hi;
                boxes.push_back(b);
            } else if (kind == "ladder") {
                Ladder l;
                if (!(in >> l.foot >> l.top) || l.top.z <= l.foot.z ||
                    std::hypot(l.top.x - l.foot.x, l.top.y - l.foot.y) < .01f ||
                    std::hypot(l.top.x - l.foot.x, l.top.y - l.foot.y) > 25)
                    throw std::runtime_error("Bad ladder");
                ladders.push_back(l);
            } else if (kind == "spawn") {
                int team;
                Spawn s;
                if (!(in >> team >> s.pos >> s.yaw) || team < 0 || team > 1)
                    throw std::runtime_error("Bad spawn");
                starts[team].push_back(s);
                minHeight = std::min(minHeight, s.pos.z - 1400);
                maxHeight = std::max(maxHeight, s.pos.z + 1600);
            } else
                throw std::runtime_error("Unknown map record");
        }
        if (boxes.empty() || starts[0].empty() || starts[1].empty())
            throw std::runtime_error("Missing or invalid map: " + path);
        // Only SA2WaterVolume in the 13 arenas. Final_StormVill_LD #434,
        // BrushComponent #211. The original map tables omit nonblocking volumes.
        std::string source = "/" + path;
        std::replace(source.begin(), source.end(), '\\', '/');
        const std::string storm = "/StormVill/warehouse.txt";
        if (source.size() >= storm.size() &&
            source.compare(source.size() - storm.size(), storm.size(), storm) == 0)
            water.push_back({{-3027, 195, 56}, {-2808, 983, 136}});
    }
    float trace(Vec from, Vec direction, float range = 7600) const {
        for (auto &b : boxes)
            range = b.ray(from, direction, range);
        return range;
    }
    bool clear(Vec pos, float height) const {
        for (auto &b : boxes)
            if (b.over(pos) && pos.z + height > b.lo.z + .001f && pos.z < b.hi.z - .001f)
                return false;
        return true;
    }
    bool inWater(const Pawn &p) const {
        for (const auto &b : water)
            if (b.over(p.pos) && p.pos.z < b.hi.z && p.pos.z + p.height() > b.lo.z)
                return true;
        return false;
    }
    bool onLadder(const Pawn &p) const {
        return std::any_of(ladders.begin(), ladders.end(), [&](const Ladder &l) { return l.attached(p); });
    }
    // SA2Pawn.DoJump also accepts PHYS_Falling with zero vertical velocity.
    // A head bump can zero it too, so check for space to rise before consuming
    // the press. A stationary climber uses the separate ladder jump.
    bool atEdge(const Pawn &p) const {
        return !p.ground && p.vel.z == 0 && !onLadder(p) && clear(p.pos, p.height() + .05f);
    }
    bool canJump(const Pawn &p) const {
        return p.hp && (p.ground || onLadder(p) || atEdge(p));
    }
    bool climb(Pawn &p, Vec wish, bool jump, bool duck) const {
        for (const auto &ladder : ladders) {
            Vec from = p.pos - ladder.foot;
            if (std::abs(from.x) > 60 || std::abs(from.y) > 60 || from.z < -3 ||
                p.pos.z > ladder.top.z + 12)
                continue;
            Vec axis = ladder.top - ladder.foot;
            axis.z = 0;
            Vec inward = axis.unit();
            float depth = from.dot(inward), side = from.dot({-inward.y, inward.x, 0});
            float drive = wish.dot(inward);
            bool attached = ladder.attached(p);
            if (!attached) {
                // Engine.Pawn.CanGrabLadder and LadderVolume.PawnEnteredVolume
                // allow a running jump onto a ladder, but not a crouched grab.
                if (p.duck || std::abs(side) >= 28)
                    continue;
                bool withinReach = depth >= -12 && depth <= 6;
                if (p.ground) {
                    bool bottom = withinReach && from.z < 20 && drive > .1f;
                    bool lip = std::abs(p.pos.z - ladder.top.z) < 18 && drive < -.65f &&
                               depth >= 0 && depth <= axis.len() + 4;
                    if (!bottom && !lip)
                        continue;
                } else {
                    // Velocity or input can catch the rungs. Never pull a
                    // player back onto the ladder after jumping away.
                    float toward = Vec{p.vel.x, p.vel.y, 0}.unit().dot(inward);
                    if (!withinReach || p.pos.z >= ladder.top.z || toward < 0 || std::max(toward, drive) <= .1f ||
                        sweep(p.pos, {-from.x, -from.y, 0}, p.height()).time < 1)
                        continue;
                }
            }
            if (attached && !jump)
                p.duck = duck || (p.duck && !clear(p.pos, standingHeight));
            if (jump) {
                if (attached)
                    p.vel = inward * -ladderSpeed; // SA2Pawn.DoJump, line 3489
                return false;
            }
            // UE3 physLadder uses the sign of input, not its projected magnitude.
            // All nine supplied volumes disable ladder strafing.
            float climbSpeed = wish.dot(wish) == 0 ? 0 : drive > .00001f ? ladderSpeed : -ladderSpeed;
            Vec target = ladder.foot;
            target.z = std::clamp(p.pos.z + climbSpeed * dt, ladder.foot.z, ladder.top.z);
            // Clear the lip before stepping in. On descent first move out of it.
            bool top = climbSpeed > 0 && target.z >= ladder.top.z;
            if (top)
                target = ladder.top;
            if (!clear(target, p.height()))
                continue;
            p.ground = top || target.z <= ladder.foot.z;
            p.pos = target;
            p.vel = {0, 0, p.ground ? 0 : climbSpeed};
            return true;
        }
        return false;
    }
    struct Wall {
        float time = 1, edge = 0, top = -1e9f;
        bool alongX = false;
    };
    // PHYS_Walking tests the axis-aligned bounds of the collision component.
    // Sweeping both axes together keeps the first contact independent of axis order.
    Wall sweep(Vec start, Vec delta, float height) const {
        Wall hit;
        const Vec end = start + delta;
        const float xmin = std::min(start.x, end.x), xmax = std::max(start.x, end.x);
        const float ymin = std::min(start.y, end.y), ymax = std::max(start.y, end.y);
        for (const auto &b : boxes) {
            if (xmax <= b.lo.x - pawnRadius || xmin >= b.hi.x + pawnRadius ||
                ymax <= b.lo.y - pawnRadius || ymin >= b.hi.y + pawnRadius ||
                start.z + height <= b.lo.z + .001f || start.z >= b.hi.z - .001f)
                continue;
            const float x = delta.x > 0 ? b.lo.x - pawnRadius : b.hi.x + pawnRadius;
            const float y = delta.y > 0 ? b.lo.y - pawnRadius : b.hi.y + pawnRadius;
            float tx = delta.x ? (x - start.x) / delta.x : -1;
            float ty = delta.y ? (y - start.y) / delta.y : -1;
            float t = std::max(tx, ty);
            if (t >= 1)
                continue;
            if (t < 0) {
                // SA2R4 snapshots round to four decimal places. A player
                // flush with a wall may replay from just inside its plane.
                if (std::abs(tx >= ty ? x - start.x : y - start.y) > .0001f)
                    continue;
                t = 0;
            }
            // A diagonal can graze the broad-phase rectangle after leaving
            // the opposite slab. Touching a corner alone doesn't block it.
            Vec at = start + delta * t;
            if ((delta.x > 0 && at.x >= b.hi.x + pawnRadius) ||
                (delta.x < 0 && at.x <= b.lo.x - pawnRadius) ||
                (delta.y > 0 && at.y >= b.hi.y + pawnRadius) ||
                (delta.y < 0 && at.y <= b.lo.y - pawnRadius))
                continue;
            // Several overlapping stair and floor pieces can occupy one tread.
            // The pawn must clear all of them before advancing to the next one.
            if (t < hit.time)
                hit = {t, tx >= ty ? x : y, b.hi.z, tx >= ty};
            else if (t == hit.time)
                hit.top = std::max(hit.top, b.hi.z);
        }
        return hit;
    }
    void slide(Pawn &p) const {
        Vec delta = {p.vel.x * dt, p.vel.y * dt, 0};
        // One contact per horizontal axis. Keep the unspent tangent motion.
        for (int pass = 0; pass < 2 && (delta.x || delta.y); ++pass) {
            Wall hit = sweep(p.pos, delta, p.height());
            if (hit.time == 1) {
                p.pos = p.pos + delta;
                return;
            }
            if (p.ground && hit.top - p.pos.z <= stepHeight + .01f) {
                Vec raised = {p.pos.x, p.pos.y, hit.top};
                while (raised.z - p.pos.z <= stepHeight + .01f && clear(raised, p.height())) {
                    Wall next = sweep(raised, delta, p.height());
                    if (next.time == 1) {
                        p.pos = raised + delta;
                        return;
                    }
                    if (next.top <= raised.z)
                        break;
                    raised.z = next.top;
                }
            }
            p.pos = p.pos + delta * hit.time;
            delta = delta * (1 - hit.time);
            // An ascending pawn can touch the side of a crate before its
            // feet clear the lip. Keep takeoff momentum only while the top
            // is within this arc. Never apply blocked displacement later.
            bool rising = !p.ground && p.vel.z > 0 &&
                          hit.top <= p.pos.z - p.vel.z * p.vel.z / (2 * gravityZ);
            if (hit.alongX) {
                p.pos.x = hit.edge;
                delta.x = 0;
                if (!rising)
                    p.vel.x = 0;
            } else {
                p.pos.y = hit.edge;
                delta.y = 0;
                if (!rising)
                    p.vel.y = 0;
            }
        }
    }
    void vertical(Pawn &p) const {
        // TerminalVelocity comes from Engine.PhysicsVolume. MaxFallSpeed on
        // Pawn is a landing threshold, not a cap on the velocity of a fall.
        const float terminal = inWater(p) ? 1500.f : 4000.f;
        float initial = p.vel.z;
        p.vel.z += gravityZ * dt;
        float next = p.pos.z + (initial + p.vel.z) * (.5f * dt);
        float floor = -1e9f, ceiling = 1e9f;
        for (const auto &b : boxes)
            if (b.over(p.pos)) {
                if (p.pos.z >= b.hi.z - .001f)
                    floor = std::max(floor, b.hi.z);
                if (p.pos.z + p.height() <= b.lo.z + .001f)
                    ceiling = std::min(ceiling, b.lo.z - p.height());
            }
        // UE3 StartFalling begins at zero Z velocity after a completed
        // walking step. That step already spent the tick's movement time.
        if (p.ground && initial == 0 && p.pos.z - floor > stepHeight) {
            p.ground = false;
            p.vel.z = 0;
            return;
        }
        // Walk down shallow stairs without repeatedly entering free fall.
        p.ground = initial <= 0 && (next <= floor || (p.ground && p.pos.z - floor <= stepHeight));
        if (p.ground) {
            p.vel.z = 0;
            next = floor;
        } else if (next >= ceiling) {
            p.vel.z = 0;
            next = ceiling;
        }
        p.pos.z = next;
        // APawn::physFalling caps the resulting 3D speed after displacement.
        if (!p.ground && p.vel.dot(p.vel) > terminal * terminal)
            p.vel = p.vel.unit() * terminal;
    }
    // UE3 APawn::CalcVelocity, dry ground without root motion. At 60 Hz
    // braking always fits in one of UE3's 30 ms integration steps.
    static Vec walkingVelocity(Vec velocity, Vec wish, float modifier) {
        constexpr float friction = 5.f; // Engine.u Default__PhysicsVolume
        velocity.z = 0;
        if (wish.dot(wish) == 0) {
            velocity = velocity * (1 - 2 * friction * dt);
            if (velocity.dot(velocity) < 100.f)
                return {};
        } else {
            float turn = friction * dt;
            float thrust = accelRate * modifier * dt;
            velocity = velocity * (1 - turn) + wish * (velocity.len() * turn + thrust);
        }
        float limit = groundSpeed * modifier;
        return velocity.dot(velocity) > limit * limit ? velocity.unit() * limit : velocity;
    }
    Movement move(Pawn &p, Input input) const {
        p.yaw = input.yaw;
        p.pitch = input.pitch;
        if (!p.hp)
            return Movement::Inactive;
        int k = input.keys;
        // SA2PlayerInput handles three or four pressed directions specially.
        // Two-key opposites still cancel. Other actions stay untouched.
        if ((k & (Forward | Back)) && (k & (Left | Right))) {
            if ((k & (Forward | Back)) == (Forward | Back))
                k &= ~Back;
            if ((k & (Left | Right)) == (Left | Right))
                k &= ~(Left | Right);
        }
        // SA2PlayerController.CheckJumpOrDuck processes jump before duck.
        // Keep the takeoff stance while falling, including head clearance.
        if (p.ground && !(k & Jump))
            p.duck = (k & Duck) || (p.duck && !clear(p.pos, standingHeight));
        Vec forward = look(p.yaw), right = {-forward.y, forward.x, 0};
        Vec wish = (forward * float(!!(k & Forward) - !!(k & Back)) +
                    right * float(!!(k & Right) - !!(k & Left)))
                       .unit();
        bool edgeJump = (k & Jump) && atEdge(p);
        if (climb(p, wish, k & Jump, k & Duck))
            return Movement::Climbing;
        if (p.ground) {
            float modifier = p.duck ? crouchedPct : (k & Walk) ? walkSpeed / groundSpeed : 1.f;
            p.vel = walkingVelocity(p.vel, wish, modifier);
        }
        if ((k & Jump) && (p.ground || edgeJump)) {
            p.vel.z = p.jumpSpeed();
            p.ground = false;
        }
        slide(p);
        vertical(p);
        return p.ground ? Movement::Grounded : Movement::Falling;
    }
};
inline bool messageText(const std::string &text) {
    return !text.empty() && text.size() <= 96 &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c < 127; });
}
inline bool label(const std::string &s, size_t max) {
    return !s.empty() && s.size() <= max &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
               std::string::npos;
}
} // namespace sa
