#include "presentation.hpp"
#include "grenades.hpp"
#include "combat_hud.hpp"
#include <cassert>
using namespace sa;
int main() {
    {
        for (int hz : {5, 30, 60, 144, 1000}) {
            SceneClock scene;
            float last = scene.sample(60, 0, 0);
            for (int frame = 1; frame <= hz * 3; ++frame) {
                float now = float(frame) / hz;
                // Deliver a snapshot 100 ms late, then resume normal cadence.
                int tick = frame < hz ? 60 : frame < hz * 2 ? 114 : 180;
                float at = frame < hz ? 0 : frame < hz * 2 ? 1 : 2;
                float t = scene.sample(tick, now, at);
                assert(t > last && t - last >= .899f / hz && t - last <= 1.101f / hz);
                assert(scene.sample(tick, now, at) == t);
                last = t;
            }
            assert(std::abs(last - 4) < .0001f);
            assert(scene.sample(0, 3.1f, 3.1f) == 0); // Reset on a new series.
        }
    }
    {
        AwardQueue queue;
        using A = KillAwards;
        for (auto combo : {A::Double, A::Multi, A::Ultra}) {
            queue.add(A::bit(A::First) | A::bit(A::Head) | A::bit(A::Double) | A::bit(combo), 0);
            assert(queue.take(.19f) == A::None);
            assert(queue.take(.2f) == A::First);
            assert(queue.take(1.6f) == A::None);
            assert(queue.take(1.71f) == combo);
            assert(queue.take(2) == A::None);
        }
        queue.add(A::bit(A::First) | A::bit(A::Double), 0);
        assert(queue.take(.21f) == A::First);
        queue.add(A::bit(A::Multi), .25f);
        assert(queue.take(.5f) == A::None && queue.take(1.72f) == A::Multi);
        queue.add(A::bit(A::Head), 2);
        queue.add(A::bit(A::Double), 2.17f);
        assert(queue.take(2.21f) == A::Double && queue.take(4) == A::None);
    }
    {
        CombatHud hud;
        Pawn enemy;
        enemy.id = 8;
        enemy.name = "Rival";
        HitEvent hit{2, 8, M4A1, false, {0, 0, 80}, {1, 0, 0}, false, false, 34, 2};
        for (int viewer : {8, 7})
            hud.onHit(hit, enemy, viewer, 1, hit.damage);
        assert(hud.target < 0 && hud.rows[0].name.empty());
        hud.onHit(hit, enemy, 2, 1, hit.damage);
        assert(hud.rows[0].name == "Rival" && hud.rows[0].value == 34);
        assert(hud.rows[0].alpha(1) == 0 && hud.rows[0].alpha(1.5f) == 1);
        assert(hud.rows[0].alpha(2.4f) < .2f && hud.rows[0].alpha(2.5f) == 0);
        assert(hud.visibility(1) == 0 && hud.visibility(1.2f) == 1 && hud.visibility(1.7f) == 0);
        assert(hud.injuries[0].at.y == 191);
        enemy.character = 6;
        assert(CombatHud::anchor(hit, enemy).y == 123);
        hit.node = 12;
        hit.slot = Gurkha;
        hud.onHit(hit, enemy, 2, 1.25f, 10, true);
        assert(hud.injuries[0].kind == CombatHud::Vertical && hud.injuries[0].at.x == 36);
        assert(hud.injuries[1].kind == CombatHud::Medium && hud.visibility(1.26f) == 1);
        assert(hud.rise(0, 1.5f) == 40 && hud.rise(1, 1.5f) == 80);
        hit.node = -1;
        hit.to = ++enemy.id;
        hit.head = true;
        hud.onHit(hit, enemy, 2, 1.4f, 0);
        assert(hud.rows[0].value == 10); // no invented damage on legacy servers
        assert(hud.injuries[0].at.y < 40 && hud.injuries[1].added < 0);
        hud.damage("Other", 23, 1.5f);
        hud.damage("Third", 51, 1.6f);
        enemy.hp = 5;
        hud.killedBy(enemy, 1.7f);
        assert(hud.rows[0].killer && hud.rows[0].value == 5);
        assert(hud.rows[3].value == 10 && hud.rise(3, 2) == 160);
        hud = {};
        assert(hud.target == -1 && hud.rows[0].name.empty() && hud.visibility(2) == 0);
    }
    {
        PrecisionAim aim;
        assert(aim.update(true, true, true, true, .1f));
        assert(aim.world(90) == 64);
        aim.update(true, true, false, true, .1f);
        assert(aim.world(85) == 38);
        assert(aim.update(true, true, false, false, .05f));
        assert(aim.amount == .75f);
        assert(aim.update(true, false, true, false, .05f));
        assert(!aim.update(true, false, false, false, .2f) && aim.amount == 1);
        assert(aim.update(true, false, true, false, .2f) && aim.amount == 0);
        aim.update(true, true, true, true, .2f);
        assert(aim.update(false, true, false, true, 0) && aim.amount == 0);
    }
    {
        SpectatorAim tracked;
        assert(!tracked.update(7, true, false, .05f));
        assert(tracked.update(7, true, true, .05f));
        assert(tracked.aim.amount == .25f);
        assert(!tracked.update(7, true, true, .05f));
        assert(tracked.aim.world(90) == 64);
        assert(tracked.update(7, true, false, .05f));
        assert(tracked.aim.amount == .25f);
        assert(!tracked.update(8, true, true, .01f) && tracked.aim.amount == 1);
        assert(tracked.update(8, false, true, .01f) && tracked.aim.amount == 0);
        assert(!tracked.update(0, true, true, .1f) && !tracked.aim.active);
    }
    {
        TeamSpectator camera;
        std::map<int, Pawn> roster;
        for (int id : {1, 2, 3, 4, 5}) {
            roster[id].id = id;
            roster[id].team = id % 2;
        }
        auto &viewer = roster.at(5);
        viewer.hp = 0;
        camera.update(viewer, roster, 60);
        camera.update(viewer, roster, 299, -1);
        assert(!camera.target);
        camera.update(viewer, roster, 300);
        assert(camera.target == 1);
        camera.update(viewer, roster, 301, -1);
        assert(camera.target == 3);
        camera.update(viewer, roster, 302, 1);
        assert(camera.target == 1);
        roster.at(1).hp = 0;
        camera.watchedDeath(303);
        camera.update(viewer, roster, 482);
        assert(!camera.target);
        auto skip = camera;
        skip.update(viewer, roster, 310, -1);
        assert(skip.target == 3);
        camera.update(viewer, roster, 483);
        assert(camera.target == 3);
        camera.update(viewer, roster, 303);
        assert(camera.target == 3);
        roster.erase(3);
        camera.update(viewer, roster, 304);
        assert(!camera.target);
        viewer.hp = 100;
        camera.update(viewer, roster, 305);
        assert(!camera.target && camera.deathTick == -1);
        viewer.hp = 0;
        roster.at(1).hp = 100;
        camera.update(viewer, roster, 306, 1);
        assert(camera.target == 1);
    }
    {
        ObjectivePose pose;
        std::istringstream flat("1 0 0 0 1 0 0 0 1"), mirrored("1 0 0 0 1 0 0 0 -1"),
            skew("1 0 0 1 0 0 0 0 1");
        assert(pose.read(flat) && pose.valid);
        assert(!pose.read(mirrored) && !pose.valid);
        assert(!pose.read(skew));
        ObjectiveState bomb;
        bomb.fuse = 2400;
        assert(bomb.display(0) == 400000 && bomb.display(.01f) == 399900);
        bomb.fuse = 1;
        assert(bomb.display(.05f) == 0);
    }
    {
        ObjectiveAudio cues;
        assert(cues.briefing(1, 0, 5) == "Briefing");
        assert(cues.briefing(3, 1, 5) == "Briefing_2");
        assert(cues.briefing(8, 4, 5) == "MatchPoint");
        assert(!cues.beep(2341) && cues.beep(2340) && !cues.beep(2340));
        assert(cues.beep(1140) && cues.nextBeep == 1080);
        assert(cues.beep(600) && cues.nextBeep == 570);
        assert(cues.beep(300) && cues.nextBeep == 285);
        assert(cues.beep(150) && cues.nextBeep == 141);
        assert(!cues.beep(0));
    }
    {
        ObjectiveState state;
        auto read = [&](std::string row) {
            std::istringstream in(row);
            return state.read(in);
        };
        assert(read("3 1 8397 0 2 0 0 0 -1 -1 0 0 0") && state.seconds() == 140);
        assert(read("601 1 7900 2299 0 2600 1100 29 1 -1 0 0 101"));
        assert(state.seconds() == 132 && state.stopped() && state.progress == 101);
        BombNotice notice;
        notice.update(state, true, 1, .02f);
        assert(notice.zoneStart < 0 && notice.visible(1) && notice.hundredths() == 3831);
        notice.update(state, true, 1.01f, .01f);
        assert(notice.hundredths() == 3830);
        assert(read("905 1 7900 1995 0 2600 1100 29 1 2 5 180 0"));
        assert(state.defuser == 2 && state.pause == 180);
        notice.update(state, false, 6, .01f);
        assert(state.seconds() == 132 && notice.hundredths() == 3325 && notice.visible(6.99f));
        notice.update(state, false, 7, .02f);
        assert(notice.hundredths() == 3325 && !notice.visible(7));
        assert(read("1100 2 8400 0 2 0 0 0 -1 -1 0 0 0"));
        notice.update(state, true, 10, .02f);
        assert(notice.zoneStart == 10 && !notice.visible(10) && !state.stopped());
        notice.update(state, true, 11, .02f);
        assert(notice.zoneStart == 10);
        notice.update(state, false, 12, .02f);
        assert(notice.zoneStart < 0);
        assert(!read("905 1 7900 1995 0 2600 1100 29 1 2 6 180 0"));
        assert(!read("905 1 7900 1995 0 2600 1100 29 1 2 5"));
    }
    {
        ScopePrediction scope;
        Pawn p;
        p.trg = true;
        assert(scope.input({5, Alternate}, 1, true));
        assert(scope.level == 1 && p.zoom == 0);
        assert(!scope.input({6, Alternate}, 1.016f, true));
        p.seq = 4;
        assert(!scope.receive(p, 1.03f, true, false) && scope.level == 1);
        scope.input({7, 0}, 1.04f, true);
        assert(scope.input({8, Alternate}, 1.05f, true));
        p.zoom = 1;
        p.seq = 6;
        assert(!scope.receive(p, 1.06f, true, false) && scope.level == 2);
        p.zoom = 2;
        p.seq = 8;
        assert(!scope.receive(p, 1.1f, true, false) && scope.camera.changed == 1.05f);
        p.zoom = 0;
        assert(scope.receive(p, 1.2f, true, true) && scope.camera.keep(1.21f));
        scope.input({9, 0}, 1.3f, false);
        assert(!scope.input({10, Alternate}, 1.4f, false));
        assert(!scope.input({11, Alternate}, 3, true));
        scope.input({12, 0}, 3.1f, true);
        assert(scope.input({13, Alternate}, 3.2f, true));
        p.seq = 13;
        assert(scope.receive(p, 3.3f, true, false) && scope.level == 0);
        assert(!scope.receive(p, 3.4f, false, false) && !scope.held);
    }
    {
        ScopeCamera scope{0, 0, false};
        auto check = [&](int to, float time, float expected) {
            assert(std::abs(scope.fov(to, time, 85) - expected) < .001f);
        };
        check(1, .011f, 85);
        check(1, .011904f + .059524f * .2f, 43);
        check(1, .011904f + .059524f * .5f, 32.5f);
        check(2, .059524f * .2f, 41);
        scope.from = 1;
        check(2, .011904f + .065476f * .6f, 11);
        check(0, .005952f, 52.5f);
        scope.from = 2;
        check(0, .005952f, 72);
        assert(!scope.keep(0));
        scope.fired = true;
        check(0, .0125f, 72);
        assert(scope.keep(.023f) && !scope.keep(.024f));
        assert(scope.fov(0, .026f, 90) == 90);
    }
    {
        KillFeed rapid;
        for (int i = 0; i < 6; ++i)
            rapid.add(1, "A", "B", M4A1, true, nullptr, nullptr, i % 2);
        assert(rapid.rows[0].frame(1) == 12 && rapid.rows[3].frame(1) == 12);
        assert(rapid.rows.back().frame(1) == 0);
        KillFeed feed;
        Pawn shooter, victim;
        shooter.magnum = shooter.trg = true;
        victim.team = 1;
        for (int i = 0; i < 6; ++i)
            feed.add(i, "Same", std::to_string(i), i == 5 ? USP45 : M4A1, i == 5, &shooter, &victim);
        assert(feed.rows.size() == 5 && feed.rows.front().victim == "1");
        assert(feed.rows.front().weapon == "TRG21" && feed.rows.back().weapon == "Magnum");
        assert(feed.rows.back().head && feed.rows.back().victimTeam == 1);
        shooter.magnum = false;
        auto normal = feed.rows.back();
        auto focus = normal;
        focus.local = true;
        auto sample = [&](int f, bool local) {
            return KillFeed::phase(local ? focus : normal, normal.added + (f + .1f) / 30);
        };
        assert(sample(0, false).opacity == 0 && sample(0, true).opacity == 0);
        assert(sample(3, false).opacity == .25f && sample(3, true).opacity == .5f);
        assert(sample(7, false).opacity == 1 && sample(7, false).backdrop == 0);
        assert(sample(7, true).scale == 1.15f && sample(7, true).white > .94f);
        assert(sample(9, true).scale == 1 && sample(9, true).badge == 0);
        assert(sample(10, true).badgeScale > 1 && sample(10, false).badgeX < 0);
        assert(sample(13, true).height > 32 && sample(13, false).badge == 1);
        feed.tick(8);
        assert(feed.rows.size() == 5);
        feed.tick(8.01f);
        assert(feed.rows.size() == 4 && feed.rows.front().victim == "2");
        feed.add(9, "Same", "Same", 3, false, &shooter, &shooter);
        feed.tick(11.5f);
        assert(feed.rows.size() == 5 && feed.rows[3].weapon == "Magnum");
        assert(feed.rows.back().weapon == "G400");
        for (int i = 0; i < 5; ++i)
            feed.tick(13 + i * 4);
        assert(feed.rows.empty());
        feed.add(34, "Same", "Same", USP45, false, nullptr, nullptr);
        assert(feed.rows.front().weapon == "USP45" && feed.rows.front().killerTeam == -1);
    }
    using T = TeamAnnouncements;
    for (bool blue : {false, true}) {
        T team;
        auto update = [&](int ours, int theirs, int end = 0, bool alive = true) {
            return team.update(blue, alive, blue ? theirs : ours, blue ? ours : theirs, 100, end);
        };
        assert(update(79, 95) == T::Silent);
        assert(update(80, 95, 0, false) == T::Silent);
        assert(update(81, 95) == T::Cheer);
        assert(update(82, 95) == T::Silent);
        assert(update(100, 95, 359) == T::Silent && !team.showing);
        assert(update(100, 95, 301) == T::Silent && !team.showing);
        assert(update(100, 95, 300, false) == T::Win && team.showing);
        assert(update(100, 95, 297) == T::Silent);
        team = {};
        assert(update(70, 100, 240) == T::Defeat);
        team = {};
        assert(update(25, 25, 299) == T::Draw);
        team = {};
        assert(update(80, 5) == T::Cheer);
    }
    for (int fps : {30, 60, 144, 360}) {
        IdleTimer timer;
        int calls = 0;
        for (int frame = 0; frame < 52 * fps; ++frame) {
            auto action = timer.step(1. / fps, true, false);
            calls += action == IdleTimer::Speak;
            assert(action != IdleTimer::Leave);
        }
        assert(calls == 1 && timer.remaining >= 8 && timer.remaining <= 10);
        timer.step(1, true, true);
        assert(!timer.remaining && !timer.elapsed);
        timer.step(6.5, true, false);
        timer.step(25, false, false);
        assert(timer.step(1, true, false) == IdleTimer::Speak);
        timer.step(43, true, false);
        assert(timer.remaining == 10);
        timer.step(9, true, false);
        assert(timer.remaining == 1);
        assert(timer.step(1, true, false) == IdleTimer::Leave);
    }
    {
        LandingCamera land{0, -1};
        float peak = 5 * pi / 180;
        assert(land.offset(-1) == 0 && land.offset(.2f) == 0);
        assert(std::abs(land.offset(.05f) - peak) < .00001f);
        assert(std::abs(land.offset(.125f) - peak / 2) < .00001f);
        FireCamera camera;
        assert(camera.offset(0) == 0 && !camera.blur(0));
        camera.fire(0);
        assert(camera.offset(0) == .35f && camera.blur(.079f) && !camera.blur(.08f));
        assert(std::abs(camera.offset(.09f) - .175f) < .00001f);
        camera.fire(.108f);
        assert(std::abs(camera.offset(.108f) - .49f) < .00001f);
        assert(camera.offset(.29f) == 0);
        for (int i = 0; i < 12; ++i)
            camera.fire(1);
        assert(camera.offset(1) == 3 && camera.offset(1.2f) == 0);
    }
    {
        Reticle reticle;
        std::istringstream batch("0.1 0.51 1 0");
        assert(reticle.read(batch) && reticle.frame() == 5);
        Pawn shooter;
        shooter.ak47 = true;
        reticle.update(shooter, 0, Movement::Grounded, false);
        assert(reticle.frame() == 8 && !reticle.spread.fired);
        for (auto bad : {"-1 0 0 0", "4.001 0 0 0", "0 1.1 0 0", "0 0 2 0", "0 0 0", "0 0 0 0 junk"}) {
            std::istringstream input(bad);
            assert(!reticle.read(input));
        }
    }
    {
        // SP1 is sent every third tick. An unscoped Dragunov crosses 2 during
        // spawn protection and reaches 4 even if the player never moves.
        for (unsigned id = 1; id <= std::size(primaries); ++id) {
            Pawn p;
            p.primary = id;
            WeaponSpread source;
            Reticle received;
            for (int tick = 1; tick <= 120; ++tick) {
                source.update(p, 0, false);
                if (tick % 3)
                    continue;
                std::stringstream wire;
                wire << std::setprecision(9) << source.movement << ' ' << source.firing
                     << ' ' << source.fired << " 0";
                assert(received.read(wire));
                assert(received.spread.movement == source.movement);
            }
            assert(received.spread.movement == p.item().spread.standard);
        }
    }
    {
        Pawn viewer;
        BlastShake shake;
        shake.begin({700, 0, 64}, viewer, 0, 10);
        Vec full = shake.sample(.1f, 0, 0);
        assert(full.len() > 0 && full.len() <= 4.8f * std::sqrt(3.f));
        assert((shake.sample(.1f, 0, 0) - full).len() == 0);
        shake.begin({750, 0, 64}, viewer, 0, 10);
        assert((shake.sample(.1f, 0, 0) - full * .5f).len() < .001f);
        assert(shake.sample(.28f, 0, 0).len() == 0);
        shake.begin({800, 0, 64}, viewer, 0, 10);
        assert(shake.sample(.1f, 0, 0).len() == 0);
        GrenadeState state;
        std::istringstream update("87 2 1 0 4 10 2 1 -1 0 1 1 1 50 10 90 1800 0 0");
        assert(state.read(update, 1.5f));
        assert(state.hand(1).stage == 4 && !state.hand(1).available && state.hand(2).available);
        assert(state.flights.size() == 1 && state.flights[0].sample(.1f).x == 140);
        for (auto bad : {"1 0", "1 1 1 1 5 0 0", "1 1 1 1 0 1 -1", "1 1 1 1 0 1 1 2 0 0 0 0 1 2 3"}) {
            std::istringstream input(bad);
            assert(!state.read(input, 2) && state.received == 1.5f);
        }
        GrenadeState::Event event;
        std::istringstream kill("208 4 1 2 15 50 100");
        assert(event.read(kill) && event.owner == 1 && event.victim == 2);
    }
    World world("build/assets/warehouse.txt");
    world.boxes = {{{-500, -500, -100}, {500, 500, 0}}};
    {
        Pawn victim, sample;
        DeathCamera cam;
        Vec killer = victim.eye() + Vec{100, 0, 0};
        cam.begin(world, victim, 10, &killer, false);
        cam.apply(sample, 10);
        assert((sample.eye() - victim.eye()).len() < .001f);
        cam.apply(sample, 10 + .45f / 4);
        assert(std::abs(sample.eye().x + 90) < .001f);
        cam.apply(sample, 11);
        assert(std::abs(sample.eye().x + 180) < .001f);
        world.boxes.push_back({{-60, -100, 0}, {-53, 100, 200}});
        cam.begin(world, victim, 10, &killer, false);
        cam.apply(sample, 11);
        assert(std::abs(sample.eye().x + 50) < .001f);
        world.boxes.pop_back();
        victim.yaw = pi - .1f;
        killer = victim.eye() + look(-pi + .1f) * 200;
        cam.begin(world, victim, 10, &killer, false);
        assert(std::abs(cam.turn - .2f) < .001f);
        cam.begin(world, victim, 10, nullptr, true);
        cam.apply(sample, 11);
        assert(sample.eye().z > victim.eye().z && sample.pitch < 0);
        cam.begin(world, victim, 10, nullptr, false);
        cam.apply(sample, 11);
        assert((sample.eye() - victim.eye()).len() < .001f);
        DeathFrames frames;
        victim.hp = 0;
        frames.receive({{3, victim}}, 5);
        frames.receive({{3, victim}}, 6);
        assert(frames.remaining(3, 6.5f) == 8.5f);
        victim.hp = 100;
        frames.receive({{3, victim}}, 7);
        assert(frames.since.empty());
    }
    Pawn p;
    p.vel.x = groundSpeed;
    PredictedCamera camera;
    Vec start = p.eye();
    camera.step(world, p, {1, Forward, 0, 0});
    p.yaw = .3f;
    for (int rate : {62, 84, 120, 144, 240, 1000}) {
        for (int frame = 0; frame <= rate; ++frame) {
            float fraction = float(frame) / rate;
            auto eye = camera.sample(p, fraction);
            assert(std::abs(eye.eye().x - dt * groundSpeed * fraction) < .0001f);
            assert(eye.yaw == .3f && eye.eye().z == start.z);
        }
    }
    assert(std::abs(p.pos.x - groundSpeed * dt) < .0001f);
    camera.step(world, p, {2, Duck, 0, 0});
    assert(p.duck && camera.sample(p, 0).eye().z == start.z);
    assert(camera.sample(p, .5f).eye().z == start.z - 10);
    assert(camera.sample(p, 1).eye().z == start.z - 20);
    p.pos = {400, 0, 0};
    assert(camera.sample(p, .1f).pos.x == 400);
    {
        RemoteClock clock;
        RemotePose displayed;
        Pawn runner;
        for (int i = 0; i < 30; i += 3) {
            Pawn last = runner;
            runner.pos.y = groundSpeed * i * dt;
            clock.receive(i, .05f, !i);
            displayed.receive(runner, i ? &last : nullptr, .05f);
            for (float age : {0.f, .01f, .025f, .04f, .05f}) {
                float target = displayed.sample(runner, age).pos.y;
                assert(std::abs(clock.sample(age) * groundSpeed * dt - target) < .001f);
            }
        }
        clock.receive(0, .05f, true);
        assert(clock.sample(.02f) == 0);
    }
    RemotePose pose;
    p.yaw = pi - .03f;
    pose.receive(p, nullptr, 0);
    Pawn next = p;
    next.yaw = -pi + .03f;
    next.pitch = .7f;
    next.pos.x += 15;
    next.reload = 1;
    pose.receive(next, &p, .05f);
    for (int i = 0; i <= 500; ++i) {
        float elapsed = i * .0001f;
        auto frame = pose.sample(next, elapsed);
        assert(frame.pos.x >= p.pos.x && frame.pos.x <= next.pos.x);
        assert(std::abs(std::abs(frame.yaw) - pi) <= .0301f);
        assert(frame.pitch <= .7f && frame.pitch >= 0);
        assert(frame.reload == 1 - elapsed);
    }
    auto at = pose.sample(next, .05f);
    auto third = next;
    third.pos.x += 16;
    pose.receive(third, &next, .05f);
    assert((pose.sample(third, 0).pos - at.pos).len() < .0001f);
    assert(pose.sample(third, 2).reload == 0);
    third.pos.z = 200;
    pose.receive(third, &next, .05f);
    assert(pose.sample(third, 0).pos.z == 200);
    next.hp = 0;
    pose.receive(p, &next, .05f);
    assert(pose.sample(p, 0).pos.x == 400);
    for (int weapon : {M4A1, USP45}) {
        Pawn shooter;
        Reticle reticle;
        shooter.weapon = weapon;
        for (int step = 0; step < 20; ++step)
            reticle.update(shooter, 0, Movement::Grounded, false);
        assert(reticle.frame() == (weapon == M4A1 ? 1 : 3));
        for (int step = 0; step < 20; ++step)
            reticle.update(shooter, Forward, Movement::Grounded, false);
        assert(reticle.frame() == (weapon == M4A1 ? 2 : 4));
        reticle.spread.fired = true;
        reticle.update(shooter, 0, Movement::Grounded, false);
        assert(reticle.frame() == (weapon == M4A1 ? 3 : 6));
        reticle.update(shooter, Jump, Movement::Falling, true);
        assert(reticle.frame() == 9);
        shooter.duck = true;
        for (int step = 0; step < 60; ++step)
            reticle.update(shooter, Duck, Movement::Grounded, false);
        assert(reticle.frame() == 0);
    }
    std::cout << "Camera, stance, aim, equipment, reticle and spawn transitions passed\n";
}
