#include "options.hpp"
#include "loadout.hpp"
#include <cassert>
using namespace sa;

static void equipment() {
    const auto path = Equipment::path();
    assert(path == "build/test-settings.ini.loadout");
    std::filesystem::remove(path);
    const auto all = [](int) { return true; };
    Equipment game;
    game.restore({}, false, all, all);
    assert(game.primary == M4A1 && game.secondary == USP45 && game.melee == Gurkha);
    assert(game.team == 0 && game.character() == 0 && game.equipped[1] == 1);
    assert(!std::filesystem::exists(path));
    for (int id = 0; id < Equipment::cardCount; ++id) {
        int category = Equipment::weaponCategory(id);
        assert(Equipment::weaponID(category, Equipment::card(id).name) == id);
        assert(game.equipWeapon(id));
        Equipment reopened;
        reopened.restore({}, false, all, all);
        assert(reopened.weapon(category) == id);
    }
    for (size_t id = 0; id < families.size(); ++id) {
        assert(game.equipCharacter(int(id)));
        Equipment reopened;
        reopened.restore({}, false, all, all);
        assert(reopened.character() == int(id) && reopened.team == families[id].team);
    }
    const int red = Equipment::familyID("f_red03"), blue = Equipment::familyID("f_blue06");
    assert(game.equipCharacter(red) && game.equipCharacter(blue));
    assert(game.equipWeapon(Equipment::cmCard));
    const int pistol = Equipment::weaponID(USP45, "B93R"), axe = Equipment::weaponID(Gurkha, "Axe");
    assert(game.equipWeapon(pistol) && game.equipWeapon(axe));
    Equipment opened;
    opened.restore({}, false, all, all);
    assert(opened.character() == blue && opened.equipped[0] == red);
    assert(opened.swapTeam());
    opened.restore({}, false, all, all);
    assert(opened.character() == red && opened.equipped[1] == blue);

    // A one-off stock loadout must win over the file, even when an unrelated
    // slot is subsequently equipped by hand. Timed/demo sessions stay isolated.
    Equipment::Overrides cli;
    cli.select(M4A1, "M4A1");
    cli.select(USP45, "USP45");
    cli.select(Gurkha, "Gurkha");
    cli.character = 1;
    opened.restore(cli, false, all, all);
    assert(opened.character() == 1 && opened.primary == M4A1 &&
           opened.secondary == USP45 && opened.melee == Gurkha);
    assert(opened.equipWeapon(Equipment::magnumCard));
    opened.restore({}, true, all, all);
    assert(opened.primary == M4A1 && opened.character() == 0);
    assert(opened.equipCharacter(1) && opened.equipWeapon(USP45));
    cli.select(M4A1, "Dragunov");
    opened.restore(cli, true, all, all);
    assert(opened.character() == 1 && opened.primary == Equipment::weaponID(M4A1, "Dragunov"));
    try {
        opened.restore(cli, false, [](int) { return false; }, all);
        assert(false);
    } catch (const std::runtime_error &e) {
        assert(std::string(e.what()).find("Dragunov") != std::string::npos);
    }
    try {
        cli.select(USP45, "CM901");
        assert(false);
    } catch (const std::runtime_error &) {
    }

    // Missing assets temporarily fall back in just the affected slots.
    opened.restore({}, false, [](int id) { return id != Equipment::cmCard; },
                   [red](int id) { return id != red; });
    assert(opened.primary == M4A1 && opened.melee == axe && opened.secondary == Equipment::magnumCard);
    assert(opened.character() == 0 && opened.equipped[1] == blue);
    assert(opened.equipWeapon(pistol));
    opened.restore({}, false, all, all);
    assert(opened.character() == red && opened.primary == Equipment::cmCard &&
           opened.secondary == pistol && opened.melee == axe);
    Options previous;
    previous.read();
    assert(previous.m4Sight && previous.brightness == 74 && previous.character == 2);

    std::ofstream(path, std::ios::binary)
        << "team=blue\r\nred=f_blue01\r\nblue=f_red01\r\nprimary=Anaconda\r\n"
           "secondary=Axe\r\nmelee=FutureKnife\r\nunknown=keep\r\n";
    opened.restore({}, false, all, all);
    assert(opened.character() == 1 && opened.equipped[0] == 0);
    assert(opened.primary == M4A1 && opened.secondary == USP45 && opened.melee == Gurkha);
    assert(opened.equipCharacter(blue));
    std::ifstream in(path);
    std::ostringstream saved;
    saved << in.rdbuf();
    assert(saved.str().find("melee=FutureKnife") != std::string::npos &&
           saved.str().find("unknown=keep") != std::string::npos);
    in.close();
    std::filesystem::remove(path);
}

int main() {
    SDL_setenv("SA2_SETTINGS", "build/test-settings.ini", 1);
    AttackButtons input;
    JumpButton jump;
    assert(!jump.consume(0, true));
    jump.press(0);
    assert(!jump.consume(.001f, false));
    assert(jump.consume(.1f, true) == Jump && !jump.consume(.11f, true));
    jump.press(1);
    jump.press(1.1f);
    assert(!jump.consume(1.117f, true));
    jump.press(2);
    jump = {};
    assert(!jump.consume(2.01f, true));
    for (int rate : {62, 84, 120, 144, 240, 1000}) {
        jump.press(3);
        int count = 0;
        for (int i = 0; i < rate; ++i)
            count += jump.consume(3 + float(i) / rate, i * 10 >= rate) == Jump;
        assert(count == 1);
    }
    input.press(true, true);
    assert(input.consume(Gurkha, true, true) == 0);
    input.release(false, false);
    for (int weapon : {M4A1, USP45, Gurkha}) {
        input.press(false, true);
        input.release(false, false);
        assert(input.consume(weapon, false, false) == (weapon == Gurkha ? Alternate : 0));
        assert(input.consume(weapon, false, false) == 0);
        assert(input.consume(weapon, true, true) == (weapon == Gurkha ? Fire | Alternate : Fire));
    }
    input.press(false, true);
    input.release(false, false);
    assert(input.consume(M4A1, false, false, true) == Alternate);
    assert(input.consume(M4A1, false, false, true) == 0);
    Options initial;
    assert(initial.fieldOfView() == 90);
    Options angle;
    for (int degrees = 70; degrees <= 120; ++degrees) {
        angle.setFieldOfView(degrees);
        assert(angle.write());
        Options check;
        check.read();
        assert(check.fieldOfView() == degrees && !check.differentDisplay(initial));
        if (degrees == 85 || degrees == 90)
            assert(check.fov == (degrees == 90));
    }
    for (int invalid : {-1, 2, 69, 121}) {
        std::ofstream(Options::path()) << "fov=" << invalid << "\n";
        Options check;
        check.read();
        assert(check.fieldOfView() == 90);
    }
    angle.style(0);
    assert(angle.fieldOfView() == 85);
    angle.style(1);
    assert(angle.fieldOfView() == 90);
    assert(initial.width == 1280 && initial.height == 720 && initial.mode == 1 && initial.cap() == 62);
    int table[][7] = {
        {0, 0, 0, 0, 0, 0, 0}, {0, 1, 1, 1, 1, 1, 1}, {1, 1, 2, 2, 2, 2, 1}, {1, 1, 3, 3, 3, 3, 2}};
    for (int i = 0; i < 4; ++i) {
        Options o;
        o.preset(i);
        int actual[] = {o.shadow, o.ao, o.lighting, o.level, o.texture, o.effect, o.character};
        assert(std::equal(actual, actual + 7, table[i]));
    }
    Options maximum;
    assert(!maximum.maxGraphics() && maximum.cap() == 62);
    maximum.width = 3440;
    maximum.height = 1440;
    maximum.mode = 2;
    maximum.brightness = 70;
    maximum.preset(3);
    maximum.setMaxGraphics();
    assert(maximum.maxGraphics() && maximum.cap() == 0 && maximum.ssaa);
    assert(maximum.write());
    Options loaded;
    loaded.read();
    assert(loaded.maxGraphics() && !loaded.differentDisplay(maximum) && loaded.brightness == 70);
    loaded.texture = 1;
    assert(!loaded.maxGraphics());
    Options saved;
    assert(saved.fireEffect);
    saved.fireEffect = 0;
    assert(!saved.weaponBob);
    assert(!saved.m4Sight && !saved.ssaa);
    saved.ssaa = 1;
    saved.m4Sight = 1;
    saved.weaponBob = 1;
    for (int i : {0, 1, 2, Options::uncapped}) {
        saved.fps = i;
        assert(saved.write());
        Options check;
        check.read();
        constexpr int caps[] = {120, 84, 62, 0};
        assert(check.ssaa && check.m4Sight && check.weaponBob && !check.fireEffect && check.fps == i && check.cap() == caps[i]);
    }
    prefs.fps = Options::uncapped;
    pace(SDL_GetPerformanceCounter());
    saved.style(0);
    saved.profile = 1;
    saved.input().bind(Refill, SDL_SCANCODE_W);
    saved.input().invert = 1;
    saved.brightness = 74;
    saved.preset(3);
    assert(saved.write());
    Options restored;
    restored.read();
    assert(restored.input().invert && restored.profiles[0].invert == 0);
    assert(restored.input().keys[MoveForward] == 0 && restored.input().keys[Refill] == SDL_SCANCODE_W);
    assert(restored.height == 960 && restored.brightness == 74 && restored.character == 2 &&
           restored.lighting == 3);
    equipment();
    std::ofstream(Options::path())
        << "width=-1\nmode=3\nfps=20\nbrightness=600\nprofile=-30\nprofile0.bind0=41\n";
    Options bad;
    bad.read();
    assert(bad.input().keys[0] == 0 && bad.cap() == 62 && bad.brightness == 50 &&
           !bad.differentDisplay(initial));
    std::cout << "Graphic presets, control profiles, loadout persistence and invalid preferences passed\n";
}
