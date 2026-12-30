// Exercise the same model skinning, lighting, mip selection and off-screen path as live games.
#include "hud.hpp"
#include "footsteps.hpp"
#include "sound.hpp"
#include "preview.hpp"
#include <cassert>
using namespace sa;
void saveScreen(const std::string &name) {
    std::vector<char> pixels(960 * 540 * 3);
    glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    auto error = glGetError();
    if (error)
        std::cerr << "GL error " << std::hex << error << std::endl;
    assert(error == GL_NO_ERROR);
    std::ofstream out("captures/" + name + ".ppm", std::ios::binary);
    assert(out);
    out << "P6\n960 540\n255\n";
    for (int i = 539; i >= 0; i--)
        out.write(pixels.data() + i * 960 * 3, 960 * 3);
}
void checkSpawnScene(const std::string &name) {
    // Sample the upper 60% before drawing the weapon. A rifle against a clear
    // framebuffer must not count as a rendered map.
    constexpr int width = 960, height = 540 * 3 / 5, count = width * height;
    std::vector<unsigned char> rgb(count * 3);
    glReadPixels(0, 540 - height, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    assert(glGetError() == GL_NO_ERROR);
    double sum = 0, squares = 0;
    for (int i = 0; i < count; ++i) {
        double value = (rgb[3 * i] + 2 * rgb[3 * i + 1] + rgb[3 * i + 2]) * .25;
        sum += value;
        squares += value * value;
    }
    double mean = sum / count;
    double deviation = std::sqrt(std::max(0., squares / count - mean * mean));
    std::cout << name << " scene brightness " << mean << ", deviation " << deviation << std::endl;
    if (deviation < 5 || mean < 4 || mean > 251)
        throw std::runtime_error("Blank or nearly uniform spawn scene: " + name);
}
int main() {
    for (float aspect : {referenceAspect, 2560.f / 1080, 3440.f / 1440, 32.f / 9})
        for (float fov : {70.f, 75.f, 85.f, 90.f, 103.f, 110.f, 120.f})
            assert(std::abs(horizontalTangent(fov, aspect) / aspect -
                            horizontalTangent(fov, referenceAspect) / referenceAspect) < .00001f);
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window *win = SDL_CreateWindow("Physics test", 0, 0, 960, 540, SDL_WINDOW_OPENGL);
    assert(win);
    auto context = SDL_GL_CreateContext(win);
    assert(context);
    {
        // Two equally weighted samples with opposite incoming light. Averaging
        // their directions first would erase the difference between X and Y.
        LightVolume probes("assets/missing/");
        auto &band = probes.bands[0];
        band.reach = 10;
        for (float side : {-1.f, 1.f})
            band.points.push_back({{side, 0, 0}, {}, {{1, 0, 0}, {side, 0, 0}},
                                   {{0, 0, .5f}, {0, 0, 1}}, .01f, 0});
        auto sample = probes.at({}, {0, 1, 0});
        FaceProgram shader;
        shader.setVolume(sample, {Vec{0, 1, 0}, Vec{-1, 0, 0}, Vec{0, 0, 1}});
        unsigned char white[] = {255, 255, 255, 255};
        GLuint tex = texture(1, 1, GL_RGBA, white);
        shader.begin(0, false);
        auto check = [](Vec n, float r, float b) {
            glBegin(GL_TRIANGLES);
            glNormal3f(n.x, n.y, n.z);
            glVertex3f(-1, -1, -.5f);
            glVertex3f(1, -1, -.5f);
            glVertex3f(0, 1, -.5f);
            glEnd();
            unsigned char rgb[4]{};
            glReadPixels(480, 270, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
            auto expected = [](float x) { return 255 * std::pow(x, 1.f / 2.2f); };
            assert(std::abs(rgb[0] - expected(r)) < 2 && rgb[1] == 0);
            assert(std::abs(rgb[2] - expected(b)) < 2);
        };
        check({0, 1, 0}, .5625f, .046875f);
        check({0, -1, 0}, .5625f, .046875f);
        check({1, 0, 0}, .09375f, .046875f);
        check({0, 0, 1}, .09375f, .53125f);
        shader.UseProgram(0);
        glDeleteTextures(1, &tex);
    }
    {
        {
            BlastMesh splash;
            assert(splash.systems.size() == 2 && splash.meshes.size() == 3);
            assert(splash.chips.size() == 4 && splash.meshes.at(2762).size() == 102);
            for (const auto &batch : splash.chips.at("Metal"))
                assert(batch.size() >= 5 && batch.size() <= 6);
            auto &clean = splash.systems.at("Water");
            auto &stagnant = splash.systems.at("StagnantWater");
            assert(clean[2].delay == 0 && stagnant[2].delay == .1f);
            assert(clean[0].variants[0].acceleration.z == -400);
            assert(stagnant[0].variants[0].acceleration.z == -500);
            assert(clean[1].variants[0].sample(.2f).scale.len() > 0);
            Fractures fragments;
            assert(fragments.sets.size() == 4 && fragments.geometry.size() == 2);
            Receiver floor;
            floor.positions = {{-50, -50, 0}, {50, -50, 0}, {0, 50, 0}};
            floor.groups.push_back({{{-50, -50, -.01f}, {50, 50, .01f}}, 0, 3, 0});
            auto wood = fragments.sets.at("Wood").variants[0][0];
            assert(wood.hits == 2);
            wood.pos = {0, 0, 10};
            wood.velocity = {0, 0, -200};
            auto slow = wood, fast = wood;
            for (int i = 1; i <= 3; ++i)
                assert(slow.advance(i / 60.f, &floor));
            for (int i = 1; i <= 12; ++i)
                assert(fast.advance(i / 240.f, &floor));
            assert(slow.hits == 1 && slow.velocity.z > 0);
            assert((slow.pos - fast.pos).len() < .001f && (slow.angle - fast.angle).len() < .001f);
            assert(!slow.advance(.5f, &floor));
            MetalTrails trails;
            assert(trails.spacing == 30 && trails.variants[0].size() >= 4);
            MetalTrails::Spark ribbon;
            ribbon.duration = .6f;
            ribbon.body.life = 1;
            ribbon.body.velocity = {600, 0, 0};
            ribbon.path.push_back({{}, 0});
            auto smooth = ribbon;
            ribbon.advance(.25f, trails.spacing, nullptr);
            for (int i = 1; i <= 60; ++i)
                smooth.advance(i / 240.f, trails.spacing, nullptr);
            assert(ribbon.path.size() == 6 && smooth.path.size() == ribbon.path.size());
            for (size_t i = 0; i < ribbon.path.size(); ++i) {
                assert(std::abs(ribbon.path[i].pos.x - i * 30.f) < .001f);
                assert((smooth.path[i].pos - ribbon.path[i].pos).len() < .001f);
            }
            ribbon.advance(1.7f, trails.spacing, nullptr);
            assert(ribbon.path.empty() && !ribbon.alive);
            auto clay = fragments.sets.at("Clay").variants[0][0];
            clay.pos = wood.pos;
            clay.velocity = wood.velocity;
            assert(!clay.hits && clay.advance(.1f, &floor) && clay.pos.z < 0);
        }
        Preview preview;
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_NORMALIZE);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        for (int id = 0; id < int(families.size()); id++) {
            glClearColor(.13f, .17f, .21f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            View::lens(34, 16.f / 9, 1);
            GLfloat light[] = {-.74f, -.34f, .86f, 0}, white[] = {1, 1, 1, 1};
            glLightfv(GL_LIGHT0, GL_POSITION, light);
            glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);
            View::light(.78f, .8f, .98f, 1, 1.04f);
            glTranslatef(110, 0, id < 6 ? -171 : -167);
            glRotatef(173, 0, 0, 1);
            preview.draw(id, -1, 1, 173);
            int eyes = 0, faces = 0, cutouts = 0;
            for (auto &b : preview.body) {
                eyes += b.eye;
                faces += b.shader && !b.eye && !b.hair;
                cutouts += b.masked;
            }
            assert(eyes == 1 && faces == 1);
            if (id >= 6 || id == 0)
                assert(cutouts >= 2);
            assert(!glIsEnabled(GL_ALPHA_TEST) && !glIsEnabled(GL_BLEND));
            saveScreen("face-" + families[id].key);
        }
    }
    {
        World level("assets/warehouse.txt");
        View view(arena(1));
        if (view.hasWX) {
            Preview preview;
            Hud hud(arena(1));
            hud.engineSplash(referenceAspect);
            saveScreen("aftershock");
            for (unsigned i = 1; i <= std::size(primaries) + std::size(blades) - 1; ++i) {
                Pawn p;
                p.id = 1;
                p.pos = level.starts[0].front().pos;
                p.yaw = level.starts[0].front().yaw;
                if (i <= std::size(primaries))
                    p.primary = i;
                else {
                    p.melee = i - std::size(primaries);
                    p.weapon = Gurkha;
                }
                std::string name = p.item().name;
                assert(hud.weaponIcon(name));
                view.scene(p, referenceAspect, 0);
                preview.draw(0, Preview::newRifles + int(i) - 1, .15f, 173);
                for (int mode = 0; mode < 4; ++mode) {
                    p.draw = mode == 0 ? p.item().swap / 2 : 0;
                    p.reload = mode == 1 ? p.reloadDuration() / 2 : 0;
                    p.heavy = mode == 3 && p.weapon == Gurkha;
                    float age = mode < 2 ? 100 : mode == 2 ? .03f : p.heavy ? .23f : p.item().interval + .05f;
                    view.scene(p, referenceAspect, 0);
                    Pawn remote = p;
                    remote.id = 9;
                    remote.pos = p.pos + look(p.yaw) * 180;
                    remote.yaw += pi;
                    view.actor(remote, 1, age, &level);
                    view.weapon(p, referenceAspect, 1, age);
                    assert(!glGetError());
                    if (mode == 2) {
                        hud.begin(referenceAspect);
                        hud.weaponStrip(p, false, true, .5f);
                        saveScreen("arsenal-" + name);
                    }
                }
                if (p.pump()) {
                    for (auto stage : {Pawn::Open, Pawn::Close}) {
                        p.shell = stage;
                        p.reload = p.reloadDuration() / 2;
                        view.scene(p, referenceAspect, 0);
                        view.weapon(p, referenceAspect, 1, 100);
                    }
                }
            }
        }
        auto checkPistol = [&](Pistol choice) {
            Pawn pistol;
            pistol.weapon = USP45;
            pistol.pistol = choice;
            std::string name = pistol.item().name;
            auto folder = "pistols/" + name;
            if (!std::ifstream("assets/" + folder + "/motion.txt"))
                return;
            auto &fx = view.weaponFX;
            assert(fx.pistolFlash(pistol, false) == 14);
            assert(fx.pistolFlash(pistol, true) == (choice == Pistol::B93R ? 2 : 14));
            auto &rig = view.pistolRig(pistol);
            pistol.pos = level.starts[0].front().pos;
            pistol.yaw = level.starts[0].front().yaw;
            for (const char *action : {"idle", "fire", "postfire", "reload", "select",
                                       "go", "bk", "no", "ok", "hold"}) {
                view.scene(pistol, referenceAspect, 0);
                glDisable(GL_FOG);
                glClear(GL_DEPTH_BUFFER_BIT);
                View::lens(75, referenceAspect, .5f);
                View::ActorLighting lighting(view, pistol.eye(), &pistol);
                View::ActorFlashes flashes(view.level.baked, pistol.eye(), &pistol);
                rig.draw(view.arms(0), 0, action, .5f, view.weaponFX, pistol, 100);
                saveScreen("pistol-" + name + "-" + action);
            }
            Pawn remote = pistol;
            remote.id = 9;
            remote.pos = pistol.pos + look(pistol.yaw, 0) * 180;
            remote.yaw += pi;
            view.scene(pistol, referenceAspect, 0);
            view.actor(remote, 1, .035f, &level);
            view.weapon(pistol, referenceAspect, 1, .035f);
            assert(!view.sidearms[unsigned(choice) - 1].empty());
            saveScreen("pistol-" + name + "-match");
        };
        checkPistol(Pistol::Anaconda);
        checkPistol(Pistol::DesertEagle);
        checkPistol(Pistol::B93R);
        if (view.hasCM) {
            Pawn rifle;
            rifle.pos = level.starts[0].front().pos;
            rifle.yaw = level.starts[0].front().yaw;
            rifle.cm901 = true;
            for (int stage = 0; stage < 6; ++stage) {
                float age = stage == 2 ? .03f : 100.f;
                rifle.draw = stage == 3 ? .4f : 0;
                rifle.reload = stage > 3 ? 1.3f : 0;
                rifle.emptyReload = stage == 5;
                bool aiming = stage == 1 || stage == 2;
                view.scene(rifle, referenceAspect, 0, 0, 0, aiming ? -28 : 0);
                view.weapon(rifle, referenceAspect, 0, age, -1, 0, {}, true, aiming ? 1 : 0);
                saveScreen("cm901-" + std::to_string(stage));
                assert(view.cm && view.reflex && glGetError() == GL_NO_ERROR);
                if (aiming) {
                    unsigned char center[4];
                    glReadPixels(480, 270, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center);
                    assert(center[0] > 190 && center[1] < 100 && center[2] < 100);
                }
            }
        }
        if (view.fullM4 && view.hasSight) {
            Pawn rifle;
            rifle.pos = level.starts[0].front().pos;
            rifle.yaw = level.starts[0].front().yaw;
            rifle.hp = 100;
            auto &rig = view.rifleRig(rifle);
            auto &select = rig.motion.clips.at("select");
            assert(select.front() <= 487 && select.back() >= 487);
            assert(rig.handleOffset(0, 0, 0).len() < .001f);
            assert((rig.handleOffset(487, 488, 0) - Vec{-5.961057f, 0, 0}).len() < .001f);
            assert(std::abs(rig.handleOffset(486, 487, .5f).x + 5.957692f) < .0001f);
            rifle.draw = rifle.item().swap * (1.f - float(487 - select.front()) / (select.size() - 1));
            view.scene(rifle, referenceAspect, 0);
            view.weapon(rifle, referenceAspect, 0, 100, -1, 0, {}, true);
            assert(view.sight && view.sight->parts[2].vertices.size() == 2064);
            saveScreen("m4-sight-select");
            rifle.draw = 0;
            view.scene(rifle, referenceAspect, 0);
            view.weapon(rifle, referenceAspect, 0, 100, -1, 0, {}, true, 1);
            unsigned char center[4];
            glReadPixels(480, 270, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center);
            assert(center[0] > 190 && center[1] < 100 && center[2] < 100);
            saveScreen("m4-sight-aim");
        }
        auto wall = [&](Vec p, const char *expected) {
            ImpactSurfaces::Face face;
            auto name = view.level.surfaces.lookup(view.level.receiver, p, {1, 0, 0}, &face);
            assert(name && std::string(name) == expected);
            auto &holes = view.bulletDecals;
            assert(holes.knifeSets.size() == 8);
            assert(holes.textures.size() == 36 && holes.sets.size() == 8);
            assert(face.normal.x < -.99f && (face.point - p).len() < .01f);
            holes.place(face, {1, 0, 0}, 4000, 0);
            assert(holes.stamps.empty());
            holes.place(face, {1, 0, 0}, 25, 0);
            assert(holes.stamps.size() == 1);
            Pawn eye;
            eye.pos = p - Vec{25, 0, 108};
            view.scene(eye, referenceAspect, 0);
            std::vector<unsigned char> before(960 * 540 * 3), after(before.size());
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, before.data());
            holes.draw(.5f);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, after.data());
            size_t changed = 0;
            for (size_t j = 0; j < before.size(); ++j)
                changed += std::abs(int(before[j]) - int(after[j])) > 3;
            std::cerr << name << " decal changed " << changed << " channels\n";
            saveScreen(std::string("bullet-") + name);
            assert(changed > 300);
            holes.draw(BulletDecals::life);
            assert(holes.stamps.empty());
            holes.place(face, {1, 0, 0}, 25, 0, 1);
            assert(holes.stamps.size() == 1 && holes.stamps.front().mark.art >= 29);
            view.scene(eye, referenceAspect, 0);
            holes.draw(.5f);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, after.data());
            changed = 0;
            for (size_t j = 0; j < before.size(); ++j)
                changed += std::abs(int(before[j]) - int(after[j])) > 3;
            saveScreen(std::string("knife-") + name);
            assert(changed > 300);
            holes.draw(BulletDecals::life);
            face.material = "Water";
            holes.place(face, {1,0,0}, 25, 0);
            assert(holes.stamps.empty());
        };
        wall({-1568.1398f, -113.99569f, 1262.4146f}, "Metal");
        wall({-960.89386f, -469.33334f, 1225.1985f}, "Stone");
        wall({-404.71997f, 206.26448f, 1291.625f}, "Wood");
        wall({2430.0244f, 376.64578f, 1389.6396f}, "Glass");
        ImpactSurfaces mixed;
        mixed.masks.push_back({2, 1, {3, 4}});
        mixed.sections[400] = {3, -1, {0, 0, 1, 0, 0, 1}};
        assert(std::string(mixed.sample({400, .2f, .1f})) == "Glass");
        assert(std::string(mixed.sample({400, .8f, .1f})) == "Metal");
        Canvas canvas;
        Post post;
        Pawn camera;
        camera.pos = {-1450, 200, 1176.9f};
        camera.pitch = -.3f;
        {
            std::vector<unsigned char> normal(960 * 540 * 3), blurred(normal.size());
            for (bool firing : {false, true}) {
                post.beginScene();
                view.scene(camera, referenceAspect, 0, 0, 0, .35f);
                post.apply(&view.env, 50, firing);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE,
                             firing ? blurred.data() : normal.data());
                saveScreen(firing ? "fire-blur" : "fire-clear");
            }
            assert(normal != blurred);
        }
        {
            Pawn runner = camera;
            runner.ak47 = true;
            runner.weapon = M4A1;
            runner.vel = {groundSpeed, 0, 0};
            LocalSteps steps;
            std::vector<unsigned char> first(960 * 540 * 3), second(first.size());
            for (int i = 0; i < 32; ++i) {
                steps.tick(runner, Forward, Movement::Grounded, false);
                if (i != 11 && i != 31)
                    continue;
                auto bob = steps.sample(1, true);
                Pawn eye = camera;
                eye.pos.z += bob.x;
                view.scene(eye, referenceAspect, 0);
                view.weapon(runner, referenceAspect, 1, 100, -1, 0, bob);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE,
                             i == 11 ? first.data() : second.data());
                saveScreen(i == 11 ? "stride-right" : "stride-left");
            }
            int changed = 0;
            for (size_t i = 0; i < first.size(); ++i)
                changed += std::abs(first[i] - second[i]) > 8;
            assert(changed > 500);
        }
        for (int family = 0; family < int(families.size()); ++family) {
            Pawn shooter = camera;
            shooter.weapon = M4A1;
            for (std::string rifle : {"ak", "m4", "m16", "trg"}) {
                bool m16 = rifle == "m16";
                shooter.ak47 = rifle == "ak";
                shooter.trg = rifle == "trg";
                shooter.m16 = m16;
                shooter.character = family;
                for (int stage = 0; stage < (family == 0 || family == 6 ? 5 : 1); ++stage) {
                    shooter.draw = stage == 1 ? .35f : 0;
                    shooter.reload = stage >= 3 ? 1.7f : 0;
                    shooter.emptyReload = stage == 4;
                    view.scene(camera, referenceAspect, 0);
                    Pawn remote;
                    remote.id = 8;
                    remote.pos = {-1210, 200, 1176.9f};
                    remote.yaw = 2.f;
                    remote.weapon = M4A1;
                    remote.ak47 = shooter.ak47;
                    remote.trg = shooter.trg;
                    remote.m16 = m16;
                    remote.character = family;
                    for (bool crouch : {false, true}) {
                        remote.duck = crouch;
                        view.actor(remote, 1, 2.f / 30, &level);
                        auto &body = view.body(family);
                        if (remote.trg) {
                            assert(body.movement.hasSniper());
                            Locomotion::State state;
                            remote.zoom = 2;
                            body.movement.evaluate(state, remote, 1, &level, -1, 0);
                            assert(state.primaryKey == 6 + crouch);
                            remote.zoom = 0;
                            ++remote.shots;
                            body.movement.evaluate(state, remote, 1.03f, &level, -1, 0);
                            assert(state.primaryKey == 10 + crouch);
                            body.movement.evaluate(state, remote, 1.23f, &level, -1, 0);
                            auto fired = body.movement.current.back();
                            remote.reload = 1.7f;
                            body.movement.evaluate(state, remote, 1.3f, &level, -1, 0);
                            body.movement.evaluate(state, remote, 1.5f, &level, -1, 0);
                            assert(state.primaryKey == 2 + crouch);
                            assert(body.movement.current.back() != fired);
                            remote.reload = 0;
                            // A quick scope can begin and end between snapshots.
                            remote.scopedShot = 1;
                            ++remote.shots;
                            body.movement.evaluate(state, remote, 1.6f, &level, -1, 0);
                            assert(state.primaryKey == 10 + crouch);
                            remote.scopedShot = -1;
                            continue;
                        }
                        auto &fire = body.fire[M4A1];
                        assert(fire.hasSocket && fire.weight == 1);
                        auto base = body.movement.current.back();
                        auto kicked = Locomotion::recoil(base, fire.motion);
                        Vec barrel{52, 0, 0};
                        Vec before = PoseBank::transform(base, barrel, 0);
                        Vec after = PoseBank::transform(kicked, barrel, 0);
                        assert((after - before).dot(after - before) > .01f);
                        assert(std::abs(after.dot(after) - 52 * 52) < .01f);
                    }
                    view.weapon(shooter, referenceAspect, 1, stage == 2 ? .07f : 100);
                    assert(view.rifleRig(shooter).motion.clips.count("postfire"));
                    assert(view.arms(family).hands[M4A1].empty());
                    assert(glGetError() == GL_NO_ERROR);
                    if (family == 0 || family == 6)
                        saveScreen(rifle + "-" + std::to_string(family) + "-" +
                                   std::to_string(stage));
                }
                shooter.draw = shooter.reload = 0;
                view.scene(camera, referenceAspect, 0);
                view.weapon(shooter, referenceAspect, 1, .618f);
                assert(glGetError() == GL_NO_ERROR);
                if (!family)
                    saveScreen(rifle + "-recovery");
            }
            shooter.trg = false;
            shooter.m16 = false;
            shooter.ak47 = true;
            assert(view.hasG400);
            const float times[] = {.32f, 1.2f, .215f, .5f, .32f};
            for (int stage = 0; stage < 5; ++stage) {
                if (family != 0 && family != 6 && stage != 1)
                    continue;
                view.scene(camera, referenceAspect, 0);
                Pawn other = shooter;
                other.pos = {-1210, 200, 1176.9f};
                other.yaw = 2;
                other.id = 8;
                view.actor(other, 1, 100, &level, stage, stage != 4, times[stage]);
                if (stage == 4)
                    view.projectile({-1350,200,1250}, .17f, 1800);
                view.weapon(shooter, referenceAspect, 1, 100, stage, times[stage]);
                assert(view.grenade && glGetError() == GL_NO_ERROR);
                if (family == 0 || family == 6)
                    saveScreen("g400-" + std::to_string(family) + "-" + std::to_string(stage));
            }
            view.sleeves.clear();
        }
        assert(view.ak->sleeves.size() == families.size());
        Pawn p;
        p.pos = {-1210, 200, 1176.9f};
        p.id = 1;
        p.character = 1;
        p.weapon = USP45;
        p.yaw = 2.f;
        Pawn q = p;
        q.id = 2;
        q.weapon = Gurkha;
        q.character = 6;
        p.pos.y -= 69;
        q.pos.y += 69;
        {
            Hud hud;
            if (std::ifstream("assets/bomb-notice/device.rgba")) {
                BombNotice notice;
                ObjectiveState obj;
                auto draw = [&](float clock) {
                    glClear(GL_COLOR_BUFFER_BIT);
                    hud.begin(referenceAspect);
                    notice.update(obj, true, clock, .025f);
                    hud.bombNotice(notice, clock);
                    std::vector<unsigned char> rgb(220 * 64 * 3);
                    glReadPixels(370, 434, 220, 64, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
                    return rgb;
                };
                auto zone = draw(0);
                assert(hud.bombSprites.size() == 15 && draw(.6f) != zone);
                saveScreen("bomb-zone");
                auto hidden = draw(2);
                assert(zone != hidden);
                obj.site = 0;
                obj.fuse = 1905;
                auto timer = draw(3);
                assert(timer != hidden && timer != zone);
                saveScreen("bomb-countdown");
                obj.result = 5;
                assert(draw(4) != hidden && draw(5) == hidden);
            }
            if (std::ifstream("assets/radio-0.rgba")) {
                Pawn viewer, caller;
                viewer.id = 1;
                caller.id = 2;
                caller.pos.y = 300;
                hud.radioStart[2] = 0;
                auto radar = [&](float clock, int team) {
                    caller.team = team;
                    glClear(GL_COLOR_BUFFER_BIT);
                    hud.begin(referenceAspect);
                    hud.radar(viewer, {{2, caller}}, clock);
                    std::vector<unsigned char> rgb(120 * 120 * 3);
                    glReadPixels(0, 420, 120, 120, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
                    return rgb;
                };
                auto quiet = radar(0, 0);
                assert(radar(.2f, 0) != quiet);
                saveScreen("radio-waves");
                assert(radar(.8f, 0) == quiet);
                assert(radar(.2f, 1) == radar(0, 1));
                hud.radioStart.clear();
                if (std::ifstream("assets/teammate-dead.rgba")) {
                    auto absent = radar(0, 1);
                    assert(quiet != absent);
                    float level = viewer.eye().z - caller.height() * .5f;
                    caller.pos.z = level + 100;
                    assert(radar(0, 0) == quiet);
                    caller.pos.z += 1;
                    auto above = radar(0, 0);
                    assert(above != quiet && above != absent);
                    saveScreen("radar-up");
                    caller.pos.z = level - 100;
                    assert(radar(0, 0) == quiet);
                    caller.pos.z -= 1;
                    auto below = radar(0, 0);
                    assert(below != above && below != quiet && below != absent);
                    saveScreen("radar-down");
                    caller.hp = 0;
                    caller.dead = autoRespawnDelay - 4.99f;
                    auto dead = radar(0, 0);
                    assert(dead != below && dead != absent && dead != quiet);
                    saveScreen("radar-dead");
                    assert(radar(0, 1) == absent);
                    caller.dead = autoRespawnDelay - 5;
                    assert(radar(0, 0) == absent);
                }
            }
            if (std::ifstream("assets/kill-Magnum.rgba")) {
                KillFeed log;
                Pawn shooter, victim;
                victim.team = 1;
                for (int i = 0; i < 8; ++i) {
                    shooter.ak47 = i == 1;
                    shooter.m16 = i == 2;
                    shooter.trg = i == 3;
                    shooter.magnum = i == 5;
                    log.add(i, "LongPlayerName01", "LongPlayerName02",
                            i < 4 ? 0 : i < 6 ? 1 : i - 4, i % 2, &shooter, &victim, i == 4 || i == 7, i == 7);
                    if (i == 4 || i == 7) {
                        view.scene(camera, referenceAspect, 0);
                        hud.begin(referenceAspect);
                        log.tick(i + .24f);
                        hud.killLog(log);
                        saveScreen("kill-feed-" + std::to_string(i));
                    }
                }
                log.tick(7.5f);
                view.scene(camera, referenceAspect, 0);
                hud.begin(referenceAspect);
                hud.killLog(log);
                saveScreen("kill-feed-wall");
                assert(hud.killArt.size() == 10);
            }
            // Same character in front and behind. Use the displayed matrices
            // immediately after each draw, before the next actor reuses them.
            Pawn viewer = camera, target = p;
            viewer.pitch = viewer.yaw = 0;
            target.team = 1;
            target.pos = viewer.pos + Vec{240, 0, 0};
            target.yaw = pi;
            target.id = 81;
            for (int family = 0; family < int(families.size()); ++family) {
                target.character = family;
                target.id = 81 + family;
                AimPick aim{viewer.eye(), look(0), 0};
                view.scene(viewer, referenceAspect, 0);
                view.actor(target, 3, 100, &level, -1, true, 0, &aim);
                auto &body = view.body(family);
                assert(body.hasNodes && aim.visible(level) == target.id);
                auto blocked = level;
                blocked.boxes.push_back({viewer.pos + Vec{80,-30,0}, viewer.pos + Vec{85,30,140}});
                assert(!aim.visible(blocked));
                if (!family) {
                    hud.begin(referenceAspect);
                    hud.aim(hud.width * .5f, "EnemyPlayer", 3);
                    saveScreen("enemy-name");
                }
                AimPick over{viewer.eye(), Vec{240, 0, 18}.unit(), 0};
                body.pick(over, target, true);
                assert(!over.visible(level));
                Pawn ally = target;
                ally.team = 0;
                ally.pos.x -= 90;
                body.pick(aim, ally, true);
                assert(!aim.visible(level));
                body.pick(aim, target, true);
                assert(!aim.visible(level));
                target.duck = true;
                AimPick high{viewer.eye(), look(0), 0};
                view.scene(viewer, referenceAspect, 0);
                view.actor(target, 4, 100, &level, -1, true, 0, &high);
                assert(!high.visible(level));
                target.duck = false;
            }
            for (int gun : {M4A1, USP45}) {
                Pawn remote = p;
                remote.weapon = gun;
                for (bool crouch : {false, true}) {
                    remote.duck = crouch;
                    remote.vel = crouch ? Vec{120, 0, 0} : Vec{};
                    view.scene(camera, referenceAspect, 0);
                    view.actor(remote, .035f, .035f);
                    auto &fire = view.body(remote.character).fire[gun];
                    assert(fire.weight == 1 && !fire.data.empty());
                    assert(fire.hasSocket && fire.sockets.size() == (gun == M4A1 ? 10 : 22));
                    if (gun == USP45) {
                        const auto &base = view.body(remote.character).movement.current.back();
                        auto kicked = Locomotion::recoil(base, fire.motion);
                        Vec muzzle{25, 0, 6.5f};
                        auto axis = PoseBank::transform(kicked, muzzle, 0);
                        assert(std::abs(axis.len() - muzzle.len()) < .001f);
                        assert((axis - PoseBank::transform(base, muzzle, 0)).len() > .01f);
                        remote.magnum = true;
                        view.actor(remote, .035f, .035f);
                        assert(view.body(remote.character).revolverFire.motion == fire.motion);
                        remote.magnum = false;
                    }
                    hud.begin(referenceAspect);
                    if (!crouch && gun == M4A1) {
                        for (int index = 1; index <= KillAwards::ComeBack; ++index) {
                            view.scene(camera, referenceAspect, 0);
                            hud.begin(referenceAspect);
                            hud.killEvent(KillAwards::Index(index), .35f);
                            saveScreen("award-" + std::to_string(index));
                        }
                        view.scene(camera, referenceAspect, 0);
                        view.actor(remote, .035f, .035f);
                        hud.begin(referenceAspect);
                    }
                    hud.killEvent(gun == M4A1 ? KillAwards::Double : KillAwards::Multi, .35f);
                    saveScreen("fire-" + std::to_string(gun) + "-" + std::to_string(crouch));
                    view.scene(camera, referenceAspect, 0);
                    view.actor(remote, .5f, .5f);
                    assert(!fire.weight);
                }
            }
        }
        assert(view.weaponFX.installed());
        auto &fx = view.weaponFX;
        std::vector<unsigned char> beforeBlast(960 * 540 * 3), blastPixels(beforeBlast.size());
        view.scene(camera, referenceAspect, 0);
        glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, beforeBlast.data());
        {
            auto &marks = view.blastDecals;
            assert(marks.scorch && marks.fade(5) == 1 && marks.fade(10) == 0);
            assert(std::abs(marks.fade(7.55f) - .5f) < .001f);
            Receiver corner;
            std::vector<float> points;
            auto quad = [&](Vec a, Vec b, Vec c, Vec d) {
                for (auto v : {a, b, c, a, c, d})
                    points.insert(points.end(), {v.x, v.y, v.z, 0, 0, 0, 0, 0, 0, 0});
            };
            quad({-200,-200,0}, {200,-200,0}, {200,200,0}, {-200,200,0});
            quad({60,-200,0}, {60,200,0}, {60,200,200}, {60,-200,200});
            corner.add(points);
            marks.explode(corner, {0,0,1}, "Water", 0);
            marks.explode(corner, {0,0,1}, "StagnantWater", 0);
            marks.explode(corner, {0,0,90}, "Stone", 0);
            assert(marks.marks.empty());
            marks.explode(corner, {0,0,1}, "Stone", 0);
            assert(marks.marks.size() == 2);
            assert(marks.marks.front().points.size() == 6 && marks.marks.back().points.size() == 6);
            Vec wall = marks.explode(corner, {59,0,90}, "Stone", 0);
            assert(wall.x < -.99f);
            marks.draw(corner, 10);
            auto &lighting = view.level.baked;
            lighting.flash({100, 0, 80}, 0);
            {
                View::ActorFlashes behind(lighting, {0, 0, 80});
                assert(behind.count == 1); // UDKExplosionLight has CastShadows disabled
                View::ActorFlashes outside(lighting, {910, 0, 80});
                assert(outside.count == 0);
                View::ActorFlashes visible(lighting, {80, 0, 80});
                assert(visible.count == 1 && glIsEnabled(GL_LIGHT2));
            }
            assert(!glIsEnabled(GL_LIGHT2));
            lighting.flashes.clear();
            assert(marks.marks.empty());
            Vec floor, normal;
            assert(view.level.receiver.trace({-1210, 200, 1220}, {0,0,-1}, 100, floor, normal));
            marks.explode(view.level.receiver, floor + normal, "Stone", 0);
            assert(!marks.marks.empty());
            prefs.blood = 0;
            int previous = 0;
            for (float age : {0.f, 7.55f, 10.f}) {
                view.scene(camera, referenceAspect, 0);
                marks.draw(view.level.receiver, age);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
                int darkening = 0;
                for (size_t i = 0; i < blastPixels.size(); ++i)
                    darkening += int(beforeBlast[i]) - blastPixels[i];
                if (age < 10)
                    assert(darkening > 10000 && (!previous || darkening < previous));
                else
                    assert(beforeBlast == blastPixels && marks.marks.empty());
                previous = darkening;
                saveScreen("g400-scorch-" + std::to_string(int(age * 100)));
            }
            prefs.blood = 1;
            view.explosion(floor + normal, "Stone", 0, 1);
            auto &flashes = view.level.baked.flashes;
            assert(flashes.size() == 1);
            assert(flashes[0].radius(.1f) == 700 && flashes[0].color(.1f).x == 6);
            previous = 0;
            for (float age : {0.f, .15f, .2f}) {
                view.scene(camera, referenceAspect, 0, 0, age);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
                int change = 0;
                for (size_t i = 0; i < blastPixels.size(); ++i)
                    change += int(blastPixels[i]) - beforeBlast[i];
                if (age < .2f)
                    assert(change > 10000 && (!previous || change < previous));
                else
                    assert(beforeBlast == blastPixels && flashes.empty());
                previous = change;
                saveScreen("g400-light-" + std::to_string(int(age * 1000)));
            }
            marks.draw(view.level.receiver, 11);
            fx.drawExplosions(11);
            // Verify the fixed-function inputs shared by skin and the face shader.
            if (std::ifstream("assets/light-volume.bin")) {
                glPushMatrix();
                glLoadIdentity();
                Vec point{-1283.353f, 412.775f, 1246.9f};
                auto sample = view.level.volume.at(point, view.env.sun);
                assert(sample.sampled);
                {
                    View::ActorLighting scope(view, point);
                    assert(FaceProgram::environment == (prefs.lighting < 2 ? &view.volumeProgram : nullptr));
                    for (int i : {1, 2}) {
                        auto slot = GL_LIGHT5 + i;
                        assert(glIsEnabled(slot));
                        GLfloat d[4], c[4];
                        glGetLightfv(slot, GL_POSITION, d);
                        glGetLightfv(slot, GL_DIFFUSE, c);
                        assert((Vec{d[0], d[1], d[2]} - sample.lights[i].direction).len() < .001f);
                        assert((Vec{c[0], c[1], c[2]} - sample.lights[i].color).len() < .001f);
                    }
                }
                assert(!glIsEnabled(GL_LIGHT6) && !glIsEnabled(GL_LIGHT7));
                assert(!FaceProgram::environment);
                glPopMatrix();
            }
            // Insert the light after the scene pass to isolate actor pixels.
            Pawn remote = p;
            remote.yaw = pi;
            remote.character = 6;
            remote.pos = {-1250, 200, 1176.9f};
            for (bool arms : {false, true}) {
                for (bool lit : {false, true}) {
                    view.scene(camera, referenceAspect, 0);
                    if (lit)
                        lighting.flash({-1350, 235, 1330}, 0);
                    if (arms)
                        view.weapon(camera, referenceAspect, 0, 100);
                    else
                        view.actor(remote, 0);
                    assert(!glIsEnabled(GL_LIGHT2));
                    assert(!glIsEnabled(GL_LIGHT6) && !glIsEnabled(GL_LIGHT7));
                    glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
                    if (!lit)
                        beforeBlast = blastPixels;
                    else {
                        int brighter = 0;
                        for (size_t i = 0; i < blastPixels.size(); ++i)
                            brighter += int(blastPixels[i]) > beforeBlast[i] + 5;
                        assert(brighter > 500);
                    }
                    saveScreen(std::string("g400-") + (arms ? "arms" : "actor") + (lit ? "-on" : "-off"));
                    lighting.flashes.clear();
                }
            }
            view.scene(camera, referenceAspect, 0);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, beforeBlast.data());
        }
        assert(Sound::grenadeSurface("Clay") == "dust");
        assert(Sound::grenadeSurface("Water") == "stagntwater");
        assert(Sound::grenadeSurface("StagWater") == "stagntwater");
        assert(Sound::grenadeSurface("Metal") == "metal");
        std::vector<std::vector<unsigned char>> materials;
        for (std::string surface : {"Metal", "Wood", "Water", "StagnantWater", "Clay", "Stone"}) {
            fx.explode({-1000, 200, 1177}, 0, 1, surface);
            view.scene(camera, referenceAspect, 0);
            fx.drawExplosions(.24f, &view.level.receiver);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
            assert(beforeBlast != blastPixels);
            for (const auto &prior : materials)
                assert(prior != blastPixels);
            materials.push_back(blastPixels);
            saveScreen("g400-material-" + surface);
            fx.drawExplosions(9);
            float middle = surface == "Stone" ? 2000 : surface == "Clay" || surface == "Metal" ? 1800 : 1500;
            float farDistance = surface == "Stone" ? 4000 : surface == "StagnantWater" ? 2500 : 3000;
            assert(fx.blastLevel(surface, middle - 1) == 0);
            assert(fx.blastLevel(surface, middle) == 1 && fx.blastLevel(surface, farDistance - 1) == 1);
            assert(fx.blastLevel(surface, farDistance) == 2);
            auto previous = blastPixels;
            for (float distance : {middle, farDistance}) {
                fx.explode({-1000, 200, 1177}, 0, 1, surface, {0,0,1}, distance);
                view.scene(camera, referenceAspect, 0);
                fx.drawExplosions(.24f, &view.level.receiver);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
                assert(previous != blastPixels && beforeBlast != blastPixels);
                previous = blastPixels;
                saveScreen("g400-lod-" + surface + (distance == middle ? "-1" : "-2"));
                fx.drawExplosions(9);
            }
        }
        for (std::string surface : {"Water", "StagnantWater"}) {
            fx.explode({-1000, 200, 1177}, 0, 1, surface);
            int detail = prefs.effect;
            for (int quality : {2, 0}) {
                prefs.effect = quality;
                view.scene(camera, referenceAspect, 0);
                fx.drawExplosions(.15f);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
                if (quality == 2)
                    beforeBlast = blastPixels;
                else {
                    assert(blastPixels != beforeBlast);
                    saveScreen("g400-splash-" + surface);
                }
            }
            prefs.effect = detail;
            fx.drawExplosions(9);
        }
        view.scene(camera, referenceAspect, 0);
        glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, beforeBlast.data());
        fx.explode({-1000, 200, 1177}, 0, 1);
        for (float age : {.075f, .19f, .45f, 1.2f, 3.f, 7.f}) {
            view.scene(camera, referenceAspect, 0);
            fx.drawExplosions(age);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, blastPixels.data());
            if (age < .3f)
                assert(beforeBlast != blastPixels);
            if (age >= 7)
                assert(beforeBlast == blastPixels);
            assert(glGetError() == GL_NO_ERROR);
            saveScreen("g400-blast-" + std::to_string(int(age * 1000)));
        }
        assert((fx.socket(M4A1, false, true) - Vec{52.277901f, 0, 3.5f}).len() < .0001f);
        assert((fx.socket(M4A1, true, true) - Vec{10.502032f, 1.055205f, 6}).len() < .0001f);
        assert(fx.socket(USP45, false, true).x == fx.socket(USP45, false).x);
        {
            Pawn shooter = camera;
            shooter.ak47 = true;
            shooter.id = 11;
            shooter.shots = 1;
            prefs.flash = prefs.shell = 1;
            for (float age : {.012f, .09f, .18f}) {
                view.scene(camera, referenceAspect, 0);
                view.weapon(shooter, referenceAspect, 1 + age, age);
                assert(!glIsEnabled(GL_LIGHT1));
                saveScreen("burst-ak-" + std::to_string(int(age * 1000)));
            }
            shooter.ak47 = false;
            view.scene(camera, referenceAspect, 0);
            view.weapon(shooter, referenceAspect, 1.2f, .01f);
            // Reusing a player ID and shot serial with another rifle must not
            // carry over the old smoke, casing or time of birth.
            std::vector<unsigned char> switched(960 * 540 * 3), fresh(switched.size());
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, switched.data());
            shooter.id = 12;
            view.scene(camera, referenceAspect, 0);
            view.weapon(shooter, referenceAspect, 1.2f, .01f);
            glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, fresh.data());
            assert(switched == fresh);

            // Same two shots delivered normally, together, or as a serial gap.
            auto burst = [&](float first, int count, int ticks) {
                fx.forget(shooter.id);
                if (first > 0) {
                    shooter.shots = 1;
                    fx.record(shooter, first, 120 - ticks, 1);
                }
                shooter.shots = 2;
                fx.record(shooter, 1, 120, count);
                fx.record(shooter, 1, 120, count);
                view.scene(camera, referenceAspect, 0);
                view.weapon(shooter, referenceAspect, 1.012f, .012f);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, fresh.data());
                return fresh;
            };
            auto single = burst(0, 1, 0);
            auto paired = burst(1 - 6 * dt, 1, 6);
            assert(single != paired);
            assert(paired == burst(1, 1, 6));
            assert(burst(0, 2, 0) == burst(1 - shooter.item().interval, 1, 6));
            assert(single == burst(1, 1, 75));
            assert(fx.sniperEffects());
            shooter.trg = true;
            assert(fx.lifetime(shooter) > 1.535f);
            auto sniperFrame = [&](float age, bool flash, bool shell) {
                prefs.flash = flash;
                prefs.shell = shell;
                fx.forget(shooter.id);
                view.scene(camera, referenceAspect, 0);
                view.weapon(shooter, referenceAspect, 3 + age, age);
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, fresh.data());
                return fresh;
            };
            auto dark = sniperFrame(.012f, false, false);
            assert(sniperFrame(.012f, true, false) != dark);
            saveScreen("burst-trg");
            auto beforeBolt = sniperFrame(.51f, false, false);
            assert(sniperFrame(.51f, false, true) == beforeBolt);
            auto afterBolt = sniperFrame(.58f, false, false);
            assert(sniperFrame(.58f, false, true) != afterBolt);
            saveScreen("case-trg");

            // At 200 ms the sniper flash has expired. Only the distortion
            // and smoke remain. Test refraction against a striped backdrop.
            auto heat = [&](int detail, bool flash) {
                prefs.effect = detail;
                prefs.flash = flash;
                prefs.shell = 0;
                fx.forget(shooter.id);
                glPushAttrib(GL_ALL_ATTRIB_BITS);
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_CULL_FACE);
                glEnable(GL_SCISSOR_TEST);
                for (int i = 0; i < 960; i += 4) {
                    float v = (i / 4) % 2;
                    glScissor(i, 0, 4, 540);
                    glClearColor(v, v, v, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                }
                glDisable(GL_SCISSOR_TEST);
                glMatrixMode(GL_PROJECTION);
                glPushMatrix();
                glLoadIdentity();
                glOrtho(-160, 160, -90, 90, 1, 500);
                glMatrixMode(GL_MODELVIEW);
                glPushMatrix();
                glLoadIdentity();
                glTranslatef(-117, 0, -200);
                fx.draw(shooter, 3.2f, .2f, false);
                glPopMatrix();
                glMatrixMode(GL_PROJECTION);
                glPopMatrix();
                glMatrixMode(GL_MODELVIEW);
                glPopAttrib();
                glReadPixels(0, 0, 960, 540, GL_RGB, GL_UNSIGNED_BYTE, fresh.data());
                return fresh;
            };
            int detail = prefs.effect;
            auto plain = heat(0, false);
            assert(heat(2, true) == plain);
            auto warped = heat(0, true);
            // Refraction moves white into adjacent black edge pixels. Smoke
            // alone also lightens stripe interiors, so count only sharp edges.
            int displaced = 0;
            for (int y = 0; y < 540; ++y)
                for (int x = 0; x < 960; x += 8) {
                    int i = 3 * (y * 960 + x);
                    displaced += warped[i] > 150 && warped[i + 3] < 80;
                    displaced += warped[i + 9] > 150 && warped[i + 6] < 80;
                }
            assert(displaced > 10);
            saveScreen("trg-distortion");
            prefs.effect = detail;
        }
        for (int slot : {M4A1, USP45}) {
            Pawn shooter = camera;
            shooter.weapon = slot;
            shooter.id = 10;
            shooter.shots = 3;
            prefs.flash = prefs.shell = 1;
            for (int frame : {0, 1, 2}) {
                float age = frame == 0 ? .012f : frame == 1 ? .09f : .18f;
                view.scene(camera, referenceAspect, 0);
                Pawn spectator = p;
                spectator.weapon = slot;
                spectator.shots = 3;
                view.actor(spectator, slot + age, age, &level);
                view.weapon(shooter, referenceAspect, slot + age, age);
                saveScreen("burst-" + std::to_string(slot) + "-" + std::to_string(frame));
            }
        }
        if (std::ifstream("assets/signals/M4A1/motion.txt")) {
            for (std::string key : {"M4A1", "M16", "AK47", "TRG21", "MP5", "CM901", "USP45", "Magnum", "Gurkha", "G400"}) {
                Pawn caller = camera;
                caller.ak47 = key == "AK47";
                if (key == "CM901" && !view.hasCM)
                    continue;
                caller.cm901 = key == "CM901";
                caller.m16 = key == "M16";
                caller.mp5 = key == "MP5";
                caller.trg = key == "TRG21";
                caller.magnum = key == "Magnum";
                caller.weapon = key == "Gurkha" ? Gurkha : caller.magnum || key == "USP45" ? USP45 : M4A1;
                bool grenade = key == "G400";
                for (int gesture = 0; gesture < 5; ++gesture) {
                    caller.character = gesture % 2 ? 6 : 0;
                    caller.signalClip = 10 * caller.movementGroup(grenade) + 2 * gesture;
                    caller.signalAge = .6f;
                    view.scene(camera, referenceAspect, 0);
                    view.weapon(caller, referenceAspect, 0, 100, grenade ? 1 : -1);
                    assert(view.signalRigs.at(key));
                    saveScreen("hands-" + key + "-" + std::to_string(gesture));
                }
            }
        }
        if (std::ifstream("assets/movement/soldier.radio")) {
            for (int gesture = 0; gesture < 5; ++gesture) {
                Pawn caller = p;
                caller.weapon = M4A1;
                caller.character = gesture % 2 ? 6 : 0;
                caller.duck = gesture % 2;
                caller.signalClip = 2 * gesture + caller.duck;
                caller.signalAge = .6f;
                view.scene(camera, referenceAspect, 0);
                view.actor(caller, 15.f + gesture, 100, &level);
                assert(glGetError() == GL_NO_ERROR);
                saveScreen("signal-" + std::to_string(gesture));
            }
        }
        if (std::ifstream("assets/MP5/weapon.bin")) {
            Pawn shooter = camera, target = p;
            shooter.weapon = target.weapon = M4A1;
            shooter.mp5 = target.mp5 = true;
            for (int family = 0; family < int(families.size()); ++family) {
                auto &motion = view.body(family).movement;
                Pawn smg = target;
                smg.character = family;
                for (bool crouch : {false, true}) {
                    smg.duck = crouch;
                    smg.reload = 0;
                    smg.draw = .5f;
                    Locomotion::State state;
                    view.actor(smg, .1f, 100, &level);
                    assert(motion.hasSMG());
                    auto check = [&](float time, int key) {
                        motion.evaluate(state, smg, time, &level, -1, 0);
                        assert(state.primaryKey == key + crouch);
                    };
                    check(1.6f, 0);
                    smg.draw = 0;
                    check(1.8f, 4);
                    ++smg.shots;
                    check(2, 6);
                    ++smg.shots;
                    check(2.1f, 6);
                    check(2.16f, 6);
                    assert(state.primaryStart == 2);
                    check(2.25f, 4);
                    smg.reload = 2;
                    check(2.3f, 2);
                }
            }
            shooter.shots = target.shots = 1;
            for (int stage = 0; stage < 5; ++stage) {
                float age = stage == 1 ? .012f : stage == 2 ? .20f : 100.f;
                shooter.reload = target.reload = stage >= 3 ? .9f : 0;
                shooter.emptyReload = stage == 4;
                view.scene(camera, referenceAspect, 0);
                view.actor(target, 4.f + stage, age, &level);
                view.weapon(shooter, referenceAspect, 4.f + stage, age);
                assert(view.mp5 && !view.mp5Held.empty() && glGetError() == GL_NO_ERROR);
                saveScreen("mp5-" + std::to_string(stage));
            }
        }
        if (std::ifstream("assets/Magnum/weapon.bin")) {
            Pawn shooter = camera, target = p;
            shooter.weapon = target.weapon = USP45;
            shooter.magnum = target.magnum = true;
            shooter.shots = target.shots = 1;
            for (int stage = 0; stage < 5; ++stage) {
                float age = stage == 1 ? .012f : stage == 2 ? .20f : 100.f;
                shooter.reload = target.reload = stage >= 3 ? .9f : 0;
                shooter.emptyReload = stage == 4;
                view.scene(camera, referenceAspect, 0);
                view.actor(target, 4.f + stage, age, &level);
                view.weapon(shooter, referenceAspect, 4.f + stage, age);
                assert(view.revolverTrack && glGetError() == GL_NO_ERROR);
                if (stage == 1)
                    assert(view.body(target.character).revolverFire.weight > 0);
                saveScreen("magnum-" + std::to_string(stage));
            }
        }
        for (int slot : {M4A1, USP45, Gurkha}) {
            Pawn strafe = q;
            strafe.weapon = slot;
            strafe.yaw = pi;
            strafe.vel = {0, -groundSpeed, 0};
            Pawn air = strafe;
            air.id = 3;
            air.pos = p.pos;
            air.pos.z += 35;
            air.vel.z = -300;
            air.pitch = -.25f;
            air.ground = false;
            for (int frame = 0; frame < 2; ++frame) {
                view.scene(camera, referenceAspect, 0);
                view.actor(strafe, slot + .2f * frame, 100, &level);
                view.actor(air, slot + .2f * frame, 100, &level);
            }
            auto &model = view.body(strafe.character);
            assert(model.movement.clips.size() == 176 && model.movement.current.size() > 1);
            assert(model.movement.vertices.size() == model.bodyOnlyCount);
            saveScreen("strafe-" + std::to_string(slot));
        }
        assert(View::knifeFrame(true, true, 1.08f) == 71);
        assert(View::knifeFrame(false, false, 0) == 0);
        q.heavy = true;
        view.impacts[1] = {{1, 0, 0}, false};
        view.impacts[2] = {{1, 0, 0}, true};
        auto direction = look(0, -.34f);
        view.wound({3, 1, 0, true, p.pos + Vec{-18, 0, 88}, direction, false, true}, p, 0, false);
        view.wound({3, 2, 0, true, q.pos + Vec{-12, 0, 110}, direction, true, true}, q, 0, false);
        assert(!view.blood.world.empty() && !view.blood.particles.empty());
        assert(!view.blood.skin.at(1).front().points.empty());
        prefs.mode = 0;
        prefs.width = 800;
        prefs.height = 600;
        for (int frame = 0; frame < 48; ++frame) {
            bool save = frame == 0 || frame == 5 || frame == 13 || frame == 23 || frame == 47;
            if (frame == 1)
                p.hp = q.hp = 0;
            p.dead = q.dead = 10 - std::max(frame - 1, 0) * .1f;
            if (frame % 12 == 0)
                prefs.preset(frame / 12);
            bool render = save || !view.corpses.count(1) || !view.corpses.count(2);
            if (render) {
                canvas.begin(win);
                post.beginScene();
                view.scene(camera, canvas.aspect(), 0);
            }
            for (auto actor : {p, q}) {
                if (actor.hp)
                    view.actor(actor, 0, .45f);
                else if (render) {
                    view.fallen(actor, level, .1f, frame * .1f);
                } else
                    view.corpses.at(actor.id).advance(view.body(actor.character).rig, level, .1f);
            }
            if (!render)
                continue;
            view.blood.update(frame * .1f);
            view.blood.scene(view.level.receiver, camera, frame * .1f);
            post.apply(&view.env);
            post.apply(nullptr, 55);
            canvas.finish();
            if (!save)
                continue;
            saveScreen("fall-" + std::to_string(frame));
        }
        Hud hud;
        hud.begin(16.f / 9);
        hud.status(p, 0, 2, "", true, 4.6f);
        saveScreen("respawn");
        view.blood.update(5.1f);
        assert(view.blood.world.empty() && view.blood.particles.empty() && !view.blood.skin.empty());
        prefs.blood = 0;
        view.blood.update(6);
        view.wound({3, 1, 0, true, p.pos, direction, false, true}, p, 6, false);
        assert(view.blood.skin.empty() && view.blood.particles.empty() && view.blood.world.empty());
        prefs.blood = 1;
        assert(view.corpses.size() == 2);
        assert(view.corpses.at(1).physical && view.corpses.at(2).physical);
        assert(view.corpses.at(1).fromLive && !view.corpses.at(2).fromLive);
        assert(!view.livePoses.count(1) && !view.livePoses.count(2));
        for (auto &[id, body] : view.corpses) {
            std::cout << "Body " << id << " at " << body.pos[0] << " after " << body.ticks
                      << " steps\n";
            assert(body.pos[0].z >= 1176.f && body.pos[0].z < 1210.f);
        }
    }
    prefs.preset(0);
    {
        View view(arena(11));
        const auto &flight = view.level.flight;
        assert(flight.keys.size() == 27);
        assert((flight.at(0).pos - flight.at(30).pos).len() < .01f);
        assert(flight.at(16.63f).pos.z < -110);
        assert(flight.rotors[0].rate == -2880 && flight.rotors[1].rate == 2880);
        Pawn camera;
        camera.pos = {1200, -900, 732};
        camera.yaw = .64f;
        camera.pitch = .63f;
        Post post;
        for (int i : {0, 1}) {
            post.beginScene();
            view.scene(camera, referenceAspect, 0, i * 16.63f);
            post.apply(&view.env);
            saveScreen("flight-" + std::to_string(i));
        }
    }
    for (const std::string code : {"Lobby", "First_5min", "WaveDefence"}) {
        Arena scene{14, code, code};
        std::ifstream in("assets/" + scene.directory() + "camera.txt");
        Pawn cam;
        assert(in >> cam.pos >> cam.yaw >> cam.pitch);
        cam.pos.z -= 108;
        View view(scene);
        Post post;
        post.beginScene();
        view.scene(cam, 16.f / 9, 0);
        post.apply(&view.env);
        saveScreen(code);
        std::cout << "Rendered " << code << " from original camera or spawn\n";
    }
    prefs.preset(0);
    for (const auto &map : arenas) {
        World world("assets/" + map.directory() + "warehouse.txt");
        View view(map);
        assert(!view.level.surfaces.sections.empty());
        for (auto &[offset, section] : view.level.surfaces.sections)
            if (section.material)
                assert(view.level.surfaces.sample({offset, .33f, .33f}));
        Post post;
        for (int team : {0, 1}) {
            assert(!world.starts[team].empty());
            const auto &spawn = world.starts[team].front();
            Pawn camera;
            camera.pos = spawn.pos;
            camera.yaw = spawn.yaw;
            camera.team = team;
            camera.character = team;
            camera.weapon = M4A1;
            const auto name = "spawn-" + map.code + "-" + std::to_string(team);
            post.beginScene();
            view.scene(camera, referenceAspect, 0, 2.1f);
            post.apply(&view.env);
            checkSpawnScene(name);
            view.weapon(camera, referenceAspect, 3.2f, 100);
            saveScreen(name);
        }
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(win);
    SDL_Quit();
}
