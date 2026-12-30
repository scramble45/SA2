// CPU-only tests for the collision and trail paths used by cosmetic G400 debris.
#include "metal_trails.hpp"
#include <cassert>
using namespace sa;

static void plane(Receiver &level, float height, bool reverse = false) {
    size_t start = level.positions.size();
    level.positions.insert(level.positions.end(), {{-500, -500, height}, {500, -500, height}, {0, 500, height}});
    if (reverse)
        std::swap(level.positions[start], level.positions[start + 1]);
    level.groups.push_back({{{-500, -500, height}, {500, 500, height}}, start, start + 3, 0});
}
static Fractures::Particle fragment(float height, float speed) {
    Fractures::Particle p;
    p.pos = {0, 0, height};
    p.velocity = {0, 0, speed};
    p.life = 2;
    p.hits = 2;
    p.spin.x = 4;
    p.spinDamping = {.25f, .5f, .75f};
    p.damping = {.8f, .6f, .5f};
    return p;
}
static void collisions(const Receiver &floor) {
    // The center crosses a zero-thickness triangle after 1/240 s. A 144 Hz
    // draw must already show the reflected trajectory within the first tick.
    auto p = fragment(5, -1200);
    p.velocity.x = 600;
    assert(p.advance(1.f / 144, &floor));
    Vec visible = p.pos + p.travel(1.f / 144 - p.time);
    assert(visible.z > 1.6f && visible.z < 1.7f);
    assert(p.advance(dt, &floor));
    assert(p.hits == 1 && p.ticks == 1);
    assert(std::abs(p.pos.z - 7.5f) < .01f && std::abs(p.pos.x - 8.5f) < .001f);
    assert(std::abs(p.velocity.x - 480) < .001f && p.velocity.z == 600);
    assert(p.spin.x == 1 && std::abs(p.angle.x - (4 + 3) / 240.f) < .00001f);

    // The normal decal ray epsilon is larger than this starting clearance.
    p = fragment(.02f, -1000);
    assert(p.advance(dt, &floor) && p.hits == 1 && p.pos.z > 8);
    p = fragment(10.025f, -600);
    assert(p.advance(dt, &floor) && p.hits == 2 && p.pos.z > 0);
    assert(p.advance(2 * dt, &floor) && p.hits == 1 && p.pos.z > 4.9f);
    p = fragment(5, -1200);
    p.hits = 0; // Clay has no collision in the original table.
    assert(p.advance(dt, &floor) && p.pos.z < -14);

    // A curved path may enter and leave the same half-space within one tick.
    Receiver ceiling;
    plane(ceiling, .5f, true);
    p = fragment(0, 140);
    p.acceleration.z = -16800;
    assert(p.advance(dt, &ceiling) && p.hits == 1 && p.velocity.z < -140);

    // Impact speed is evaluated at contact, before the post-bounce fall.
    p = fragment(.36f, -40);
    p.acceleration.z = -1250;
    assert(p.advance(dt, &floor));
    assert(std::abs(p.velocity.z - (25 - 1250 * (dt - .008f))) < .01f);
}
static void trails(const Receiver &floor) {
    Receiver gap = floor;
    plane(gap, 2, true);
    MetalTrails::Spark spark;
    spark.duration = .6f;
    spark.body = fragment(1, -1200);
    spark.path.push_back({spark.body.pos, 0});
    spark.advance(.002f, 30, &gap);
    assert(spark.alive && spark.path.size() == 2 && spark.head(.002f).z > .6f);
    spark.advance(dt, 30, &gap);
    assert(!spark.alive && spark.path.size() == 3);
    assert(std::abs(spark.path[1].pos.z) < .001f && std::abs(spark.path[2].pos.z - 2) < .001f);
    assert(spark.path[1].time < spark.path[2].time && spark.path[2].time < dt);
    spark.advance(1, 30, &gap);
    assert(spark.path.empty());

    MetalTrails::Spark initial;
    initial.duration = .6f;
    initial.body = fragment(45, -1200);
    initial.body.velocity.x = 180;
    initial.body.acceleration.z = -1250;
    initial.path.push_back({initial.body.pos, 0});
    auto single = initial;
    single.advance(.25f, 30, &floor);
    assert(single.alive && single.body.hits == 1 && single.path.size() >= 6);
    for (int hz : {30, 60, 90, 144, 240, 1000}) {
        auto sampled = initial;
        for (int frame = 1; frame < hz * .25f; ++frame) {
            float t = float(frame) / hz;
            sampled.advance(t, 30, &floor);
            assert(sampled.head(t).z >= 0);
        }
        sampled.advance(.25f, 30, &floor);
        assert((sampled.head(.25f) - single.head(.25f)).len() < .001f);
        assert((sampled.body.angle - single.body.angle).len() < .0001f);
        assert(sampled.path.size() == single.path.size());
        for (size_t i = 0; i < single.path.size(); ++i) {
            assert((sampled.path[i].pos - single.path[i].pos).len() < .001f);
            assert(sampled.path[i].time == single.path[i].time);
        }
    }
}
int main(int, char **) {
    Receiver floor;
    plane(floor, 0);
    collisions(floor);
    trails(floor);
    std::cout << "Debris impacts, rebound travel and metal trails passed\n";
    return 0;
}
