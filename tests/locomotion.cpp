#include "locomotion.hpp"
#include <cassert>
using namespace sa;

static void valid(const Locomotion &m) {
    for (size_t i = 0; i < m.bones; ++i) {
        const auto &r = m.current[i];
        Vec x{r[0], r[4], r[8]}, y{r[1], r[5], r[9]}, z{r[2], r[6], r[10]};
        float orientation = i + 1 == m.bones ? 1 : -1;
        assert(std::abs(cross(x, y).dot(z) - orientation) < .0001f);
        for (auto v : r)
            assert(std::isfinite(v) && std::abs(v) < 1000);
    }
    // The muzzle and weapon origin should remain exactly 50 mesh units apart.
    auto n = m.vertices.size();
    assert(std::abs((m.position(n, {50, 0, 0}) - m.position(n + 1, {})).len() - 50) < .0001f);
}

static void checkFrame(const Locomotion &m, const std::string &name, int frame) {
    const auto &clip = m.clips.at(name);
    for (size_t j = 0; j < m.bones; ++j)
        for (int k = 0; k < 12; ++k)
            assert(std::abs(m.current[j][k] - clip.rows[frame * m.bones + j][k]) < .001f);
}

int main() {
    Pawn p;
    Locomotion absent;
    assert(!absent.sample(p, 0, "uninstalled/", 20000));
    World world("assets/warehouse.txt");
    world.boxes = {{{-1000, -1000, -10}, {1000, 1000, 0}}};
    int banks = 0, headings = 0, hair = 0;
    for (const auto &family : families) {
        std::string base = family.prefix();
        std::ifstream file("assets/movement/" + base + "soldier.pose", std::ios::binary);
        uint32_t header[4];
        assert(file.read((char *)header, sizeof header));
        size_t n = header[1];
        Locomotion m;
        auto apply = [&](float t) {
            assert(m.sample(p, t, base, n, &world));
            valid(m);
        };
        // Nonzero actor yaw separates local strafing from world velocity.
        for (int w = 0; w < 3; ++w) {
            std::string type = std::array{"AR", "PT", "KN"}[w];
            for (int gait = 0; gait < 3; ++gait) {
                std::string mode = std::array{"Walk", "Run", "Sit"}[gait];
                for (int dir = 0; dir < 8; ++dir) {
                    std::string suffix = std::array{"F", "RF", "R", "RB", "B", "LB", "L", "LF"}[dir];
                    p = {};
                    p.weapon = w;
                    p.yaw = 1.2f;
                    p.vel = look(p.yaw + dir * pi / 4) * (gait == 1 ? groundSpeed : walkSpeed);
                    p.duck = gait == 2;
                    apply(++headings);
                    checkFrame(m, "M_" + type + "_" + mode + "_" + suffix, 0);
                }
            }
        }
        // Playback speed follows the rate tables rather than a common clock.
        p = {};
        p.vel.x = 183.663025f;
        apply(0);
        apply(7.f / 20 * (19.f / 30));
        checkFrame(m, "M_AR_Walk_F", 7);
        p = {};
        p.id = 1;
        p.weapon = USP45;
        p.vel.y = 332.66f;
        apply(0);
        auto &right = m.clips.at("M_PT_Run_R");
        apply(4.f / right.count * right.seconds);
        checkFrame(m, "M_PT_Run_R", 4);
        p = {};
        p.vel.x = 183.663025f;
        apply(8.f / 20 * (19.f / 30));
        checkFrame(m, "M_AR_Walk_F", 8);

        // Aim offsets change the gun angle while preserving its attachment.
        p = {};
        apply(1);
        checkFrame(m, "W_Ready_AR", 0);
        p.pitch = 1.2f;
        apply(1.01f);
        assert(m.current.back()[8] > .60f);
        p.pitch = -1.2f;
        apply(1.02f);
        assert(m.current.back()[8] < -.70f);
        p.hp = 0;
        assert(!m.sample(p, 1.03f, base, n));

        // Sample all four jump stages with an actual physics trajectory.
        for (int heading = 0; heading < 5; ++heading) {
            p = {};
            p.weapon = heading % 3;
            p.yaw = heading * pi / 2;
            p.vel = look(p.yaw) * (heading ? groundSpeed : 0);
            p.yaw = 0;
            float time = 2.f + heading * 2;
            apply(time);
            for (int step = 1; step <= 72; ++step) {
                if (step == 1) {
                    p.ground = false;
                    p.vel.z = jumpZ;
                }
                world.vertical(p);
                apply(time + step * dt);
                if (step == 20)
                    assert(!p.ground);
            }
            assert(p.ground);
        }

        // The two players must not share secondary hair state.
        p = {};
        apply(13);
        auto original = m.current;
        p.yaw = .5f;
        apply(13.05f);
        bool moved = m.current != original;
        if (moved)
            ++hair;
        bool hasHair = family.key == "f_red01" || family.key == "f_red02";
        if (std::ifstream("assets/preview/" + base + "soldier.dyn"))
            assert(moved == hasHair);
        else
            assert(!moved);
        p.id = 1;
        apply(13.05f);
        assert(m.current == original);
        ++banks;
    }
    std::cout << banks << " movement banks, " << headings << " direction checks, " << hair
              << " dynamic hairstyles passed\n";
}
