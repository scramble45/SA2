#include "actor_lights.hpp"
#include <cassert>
#include <sstream>
using namespace sa;
static void localLights() {
    ActorLights lights("assets/missing/");
    assert(lights.sources.empty());
    for (std::string bad : {std::string("AL00"), std::string("AL01\1\0\0\0", 8), std::string("AL01xxxx")}) {
        std::istringstream broken(bad);
        try {
            lights.load(broken);
            assert(false);
        } catch (const std::runtime_error &) {
        }
    }
    lights.sources.clear();
    ActorLights::Source lamp{{0, 0, 10}, {1, 0, 0}, 20, 2, {0, 0, -1}, 1, .8f, 1};
    lights.sources.push_back(lamp);
    int rays = 0;
    bool blocked = false;
    auto sample = [&](Vec point, int id = 0, bool local = false) {
        LightVolume::Irradiance sh{};
        lights.apply(sh, id, local, point, [&](Vec, Vec axis, float range) {
            ++rays;
            assert(axis.z > .8f && range < 20);
            return blocked;
        });
        return sh.c[3].x;
    };
    lights.begin(0);
    assert(sample({15, 0, 0}, 8) == 0 && rays == 0); // Outside the cone.
    assert(sample({0, 0, -12}, 9) == 0 && rays == 0); // Outside the radius.
    float expected = .5f * .75f * .75f;
    assert(std::abs(sample({}) - expected) < .0001f && rays == 1);
    blocked = true;
    lights.begin(.1f);
    assert(sample({0, 0, 3}) == expected && rays == 1);
    lights.begin(.2f);
    assert(sample({0, 0, 3}) == expected && rays == 2);
    lights.begin(.3f);
    assert(std::abs(sample({0, 0, 3}) - .5f * expected) < .0001f);
    lights.begin(.4f);
    assert(sample({0, 0, 3}) == 0 && rays == 2);
    // Remote players cannot exhaust the foreground budget. A deferred
    // sample is retried next frame and receives no light through a wall.
    lights.sources.assign(7, lamp);
    blocked = false;
    rays = 0;
    lights.begin(1);
    for (int i = 0; i < maxPlayers; ++i)
        sample({}, i);
    assert(rays == 8);
    assert(sample({}, 1, true) > 0 && rays == 12);
    lights.begin(1.01f);
    assert(sample({}, maxPlayers - 1) > 0 && rays == 16);
    lights.sources = {lamp};
    lights.sources.front().shadow = 0;
    lights.begin(3);
    assert(sample({}) == expected && rays == 16);
}
int main() {
    localLights();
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
        ActorLights lamps(path);
        if (std::ifstream(path + "actor-lights.bin"))
            assert(!lamps.sources.empty());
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
