#include "light_volume.hpp"
#include <cassert>
using namespace sa;
int main() {
    auto compare = [](Vec a, Vec b) { assert((a - b).len() < .001f); };
    const unsigned char encoded[] = {0, 128, 255, 129};
    compare(LightVolume::radiance(encoded), {2.f, 256.f / 255, 0.f});
    auto sun = look(1, .65f);
    assert(!LightVolume("assets/missing/").at({}, sun).sampled);
    LightVolume split("assets/missing/");
    split.sunColor = {0, 1, 0};
    auto &band = split.bands[0];
    band.reach = 10;
    band.points.push_back({{}, {}, {{1, 0, 0}, {1, 0, 0}}, {{0, 0, 1}, {-1, 0, 0}}, .01f, 1});
    auto sample = split.at({}, {0, 1, 0});
    auto shade = [&](Vec n) {
        Vec output = sample.ambient;
        for (auto &l : sample.lights)
            output = output + l.color * std::max(0.f, n.dot(l.direction));
        return output;
    };
    float floor = std::pow(.25f, 1.f / 2.2f);
    compare(shade({1, 0, 0}), {1, 0, floor});
    compare(shade({-1, 0, 0}), {floor, 0, 1});
    compare(shade({0, 1, 0}), {floor, 1, floor});
    band.points[0].visibility = 0;
    sample = split.at({}, {0, 1, 0});
    compare(shade({0, 1, 0}), {floor, 0, floor});
    band.points[0].sky = band.points[0].bounce;
    sample = split.at({}, {0, 1, 0});
    compare(shade({1, 0, 0}), {std::pow(2.f, 1.f / 2.2f), 0, 0});
    LightVolume mixed("assets/missing/");
    mixed.character = LightVolume::factors("assets/maps/CrossCounter/");
    auto &pair = mixed.bands[0];
    pair.reach = 10;
    for (float visible : {0.f, 1.f})
        pair.points.push_back({{}, {0, 1, 0}, {{1, 0, 0}, {1, 0, 0}}, {}, .01f, visible});
    // CrossCounter scales shadowed directional light by 1.5 * 1.5 and
    // shadowed ambient by 1.5 / 1.5. The two samples have equal radius.
    auto character = mixed.at({}, sun);
    compare(character.indirect.c[0], {.09375f * 1.625f, .25f, 0});
    compare(character.indirect.c[1], {.5f * 1.625f, 0, 0});
    compare(mixed.at({}, sun, false).indirect.c[0], {.09375f, .25f, 0});
    assert(character.visibility == .5f);
    LightVolume warehouse("assets/");
    assert(warehouse.bands[0].points.size() == 2965);
    auto warm = warehouse.at({2156.84f, -223.465f, 1312}, sun);
    auto cool = warehouse.at({-1283.353f, 412.775f, 1246.9f}, sun);
    assert(warm.sampled && warm.visibility < .01f && warm.ambient.x > warm.ambient.z);
    assert(cool.sampled && cool.visibility > .99f && cool.ambient.x < cool.ambient.z);
    assert(!warehouse.at({0, 0, -100000}, sun).sampled);
    int points = 0, sampled = 0;
    for (const auto &arena : arenas) {
        std::string path = "assets/" + arena.directory();
        LightVolume volume(path);
        World world(path + "warehouse.txt");
        int coverage = 0;
        for (const auto &team : world.starts)
            for (const auto &spawn : team) {
                ++points;
                auto light = volume.at(spawn.pos + Vec{0, 0, 70}, sun);
                if (!light.sampled)
                    continue;
                ++coverage;
                assert(light.visibility >= 0 && light.visibility <= 1);
                assert(std::isfinite(light.ambient.len()));
                for (const auto &l : light.lights) {
                    assert(std::isfinite(l.color.len()));
                    assert(std::abs(l.direction.len() - 1) < .001f);
                }
            }
        assert(coverage > 0);
        sampled += coverage;
    }
    std::cout << "Light volumes sampled at " << sampled << "/" << points << " spawn positions\n";
}
