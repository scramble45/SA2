#!/usr/bin/env python3
"""Package only the local data consumed by the playable build. Exclude executables and user state."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
ASSETS = Path("build/assets")
SCENES = ("First_5min", "Lobby", "WaveDefence")


def inventory(root=ROOT):
    # The catalog controls the map paths, portrait keys and default team prefixes.
    catalog = (root / "server/catalog.hpp").read_text()
    maps = re.findall(r'\{\d+, "([A-Za-z0-9_]+)", "', catalog)
    players = re.findall(r'\{"([fm]_(?:red|blue)\d\d)",', catalog)
    if len(maps) != 13 or len(players) != 18 or maps[0] != "WareHouse":
        raise ValueError("Review the updated player and map catalog before packaging")
    files = set()

    def add(path):
        name = ASSETS / path
        if ".." in name.parts or not name.is_relative_to(ASSETS):
            raise ValueError(name)
        source = root / name
        if not source.is_file() or source.is_symlink() or not source.resolve().is_relative_to((root / ASSETS).resolve()):
            raise FileNotFoundError(name)
        files.add(name.as_posix())
        return source

    def sprite(name):
        add(f"{name}.rgba")

    for name in "device lamp colon zone glow 0 1 2 3 4 5 6 7 8 9".split():
        sprite("bomb-notice/" + name)
    rig = ("motion.txt", "hands.frames", "joints.frames", "joints.bin", "weapon.bin", "equip.wav")
    for name in ("body", "bullet-small", "bullet-medium", "bullet-large", "knife-horizontal",
                 "knife-vertical", "infinite"):
        sprite("menu-details/hit-" + name)
    for name in ("CombatKnife", "TigerStripe", "Axe"):
        sprite("inventory/weapon-" + name.lower())
        sprite("kill-" + name)
        sounds = ["slash1.wav", "stab1.wav", "sa1-slash.wav", "sa1-stab.wav"]
        if name != "TigerStripe":
            sounds.extend(("slash2.wav", "slash3.wav", "stab2.wav"))
        for item in (*rig, *sounds):
            add(f"melee/{name}/{item}")
    for gun in ("AK103", "Dragunov", "Famas", "KSG12", "M249", "M870", "P90", "PSG1",
                "SSG69", "WinchesterM73", "RPG7"):
        items = ["held.bin", "icon.rgba", "shot.wav", "near.wav", "reload.wav", "empty-reload.wav"]
        if gun != "RPG7":
            sprite("kill-" + gun)
            items.extend(("dry.wav", "far.wav"))
        else:
            items.append("projectile.bin")
        if gun in ("M870", "KSG12"):
            items.extend(("prereload.wav", "postreload.wav"))
        if gun in ("AK103", "Dragunov", "KSG12", "PSG1", "SSG69", "WinchesterM73", "RPG7"):
            items.append("shot2.wav")
        if gun not in ("PSG1", "RPG7"):
            items.append("sa1-shot.wav")
        if gun not in ("M870", "RPG7"):
            items.append("sa1-near.wav")
        for item in (*rig, *items):
            add(f"primaries/{gun}/{item}")
    for gun in ("DesertEagle", "Anaconda", "B93R"):
        sprite("kill-" + gun)
        sprite("inventory/weapon-" + gun.lower())
        for file in ("motion.txt", "hands.frames", "joints.frames", "joints.bin", "weapon.bin",
                     "held.bin", "dry.wav", "empty-reload.wav", "equip.wav", "far.wav", "near.wav",
                     "reload.wav", "shot.wav"):
            add(f"pistols/{gun}/{file}")
    for filename in ("environment.txt", "agency.bin", "rifle.bin", "motion.txt", "magazine.txt",
                     "Gurkha/weapon.bin", "Gurkha/motion.txt", "USP45/weapon.bin",
                     "USP45/weapon.frames", "USP45/motion.txt", "Magnum/weapon.bin",
                     "Magnum/weapon.frames", "Magnum/motion.txt"):
        add(filename)
    for weapon in "G400 USP45 TRG21 AK47 MP5 M4A1 M16 CM901 Gurkha Magnum".split():
        for file in ("motion.txt", "hands.frames", "joints.frames"):
            add(f"signals/{weapon}/{file}")
        if weapon in ("USP45", "Magnum", "Gurkha"):
            add(f"signals/{weapon}/weapon.bin")
            add(f"signals/{weapon}/joints.bin")
    for name in ("radar cone teammate teammate-up teammate-down teammate-dead radio-0 radio-1 radio-2 timer score ammo crosshair damage health-red health-blue "
                 "health-plain scoreboard row-red row-blue m4a1-icon").split():
        sprite(name)
    for name in "G400 USP45 TRG21 AK47 MP5 M4A1 M16 CM901 Gurkha Magnum head wall".split():
        sprite("kill-" + name)
    for name in "wall0 wall1 wall2 wall3 floor body spray hit dot streak head spot".split():
        sprite("blood/" + name)
    for kind in range(4):
        for idx in range(1 if kind == 3 else 10):
            sprite(f"sight-{kind}-{idx}")
    for name in ("back back-over cancel cancel-over card-blue card-blue-over card-red card-red-over "
                 "card-selected customize earth lobby logo ok ok-over options options-line-on "
                 "options-line play-over popup room room-list room-start vignette").split():
        sprite("menu/" + name)
    for name in ("icon-exit icon-options icon-credits icon-event").split():
        sprite("menu/" + name)
    for name in ("toolbar toolbar-storage toolbar-shop panel tab tab-first tab-first-on tab-on tab-hover "
                 "use use-hover delete info info-blue info-red info-side info-tab info-tab-on equipped "
                 "filter-on filter-line weapon weapon-hover weapon-ak47 weapon-m16 weapon-cm901 weapon-trg21 weapon-mp5 weapon-m4a1 weapon-usp45 weapon-magnum weapon-gurkha "
                 "slots-open slots-open-hover slots-close slots slot slot-empty slot-on slot-hover").split():
        sprite("inventory/" + name)
    for name in ("esc-bg esc-dialog esc-fill esc-hover esc-leave-hover esc-thumb esc-track close close-hover "
                 "replace-key replace-line replace-list replace-selected respawn-bar respawn-bar-locked "
                 "respawn-bg respawn-bg-locked respawn-key respawn-warning death killed killed-flash grade-00 "
                 "options-alert options-warning options-timer options-timer-ring room-swap room-swap-hover").split():
        sprite("menu-details/" + name)
    for index in (1, 4, 7, 9, 15, 19, 26, 29, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 75, 79, 83, 104):
        sprite(f"menu-details/kill-event-{index}")
    add("weapon-fx/knife.txt")
    for index in range(7):
        sprite(f"weapon-fx/knife-{index}")
    add("weapon-fx/bullets.txt")
    for index in range(29):
        sprite(f"weapon-fx/bullet-{index}")
    add("weapon-fx/bursts.txt")
    add("weapon-fx/metal-trails.txt")
    for sheet in (22558, 22559, 22560):
        sprite(f"weapon-fx/{sheet}")
    add("weapon-fx/chips.txt")
    sprite("weapon-fx/2909")
    add("weapon-fx/water-mesh.txt")
    for sheet in (2918, 2919, 2922):
        sprite(f"weapon-fx/{sheet}")
    add("weapon-fx/fractures.txt")
    sprite("weapon-fx/22508")
    sprite("weapon-fx/22509")
    add("weapon-fx/g400.txt")
    add("weapon-fx/g400-lods.txt")
    sprite("weapon-fx/g400-scorch")
    for surface in ("Metal", "Wood", "Clay", "StagnantWater", "Water"):
        add(f"weapon-fx/g400-{surface}.txt")
    for sheet in (2789, 2792, 2829, 2861, 2864, 2874, 2878, 2880, 2888, 2896, 2908,
                  2915, 2916, 2920, 2925, 2927, 2929):
        sprite(f"weapon-fx/{sheet}")
    for sheet in (2786, 2823, 2840, 2841, 2860, 2890, 2899, 2900, 2901, 22547, 22548, 2839, 2907, 22549):
        sprite(f"weapon-fx/{sheet}")
    sprite("TRG21/scope")
    add("C4/planted.bin")
    add("C4/digits.rgb")
    add("MP5/held.bin")
    add("preview/ak47.bin")
    for part in ("weapon.bin", "motion.txt", "hands.frames", "joints.frames", "joints.bin"):
        add("AK47/" + part)
        add("M16/" + part)
        add("CM901/" + part)
        add("MP5/" + part)
        add("TRG21/" + part)
        add("G400/" + part)
    for rifle in ("AK47", "M4A1"):
        for part in ("motion.txt", "hands.frames", "joints.frames", "joints.bin"):
            add(f"rifles/{rifle}/{part}")
    for part in ("sight.bin", "sight.txt", "metal.bin"):
        add("CM901/" + part)
    add("rifles/M4A1/sight.bin")
    add("rifles/M4A1/sight.txt")
    add("rifles/M4A1/metal.bin")
    add("movement/contacts.txt")
    for player in players:
        add(f"AK47/{player}.rig")
        if player not in ("m_blue01", "m_red02"):
            add(f"hair/{player}.bin")
        prefix = {"m_blue01": "", "m_red01": "red-"}.get(player, f"characters/{player}/")
        sprite("menu/character-" + player)
        sprite("inventory/portrait-" + player)
        for suffix in ("pose", "dyn"):
            add(f"preview/{prefix}soldier.{suffix}")
        for suffix in ("pose", "motion", "actions", "grenade", "sniper", "smg", "radio", "nodes", "melee"):
            add(f"movement/{prefix}soldier.{suffix}")
        if prefix.endswith("/"):
            sprite("health-" + player)
        for suffix in ("soldier.bin", "soldier-materials.bin", "soldier.frames", "soldier-crouch.frames", "soldier-death.frames",
                       "soldier.rig", "soldier.phys", "arms.bin"):
            add(prefix + suffix)
        add(f"secondary/{prefix}soldier.frames")
        for weapon in ("M4A1", "USP45", "Magnum"):
            add(f"firing/{weapon}/{prefix}soldier.frames")
        for weapon in ("M4A1", "USP45"):
            add(f"firing/{weapon}/{prefix}soldier.socket")
        for weapon in ("Gurkha", "USP45", "Magnum"):
            for part in ("arms", "soldier"):
                add(f"{weapon}/{prefix}{part}.frames")
    add("water.bin")
    if (root / ASSETS / "optic-glass.bin").exists():
        add("optic-glass.bin")
    for name in maps + list(SCENES):
        prefix = "" if name == maps[0] else "maps/" + name + "/"
        add(prefix + "warehouse.bin")
        add(prefix + "light.rgb")
        add(prefix + "light-volume.bin")
        if (root / ASSETS / (prefix + "actor-lights.bin")).exists():
            add(prefix + "actor-lights.bin")
        if (root / ASSETS / (prefix + "optic-probes.bin")).exists():
            add(prefix + "optic-probes.bin")
        with add(prefix + "particles.txt").open(encoding="ascii") as table:
            magic, layers, _ = table.readline().split()
            if magic != "PS01" or not 0 <= int(layers) <= 64:
                raise ValueError("Invalid particle table for " + name)
            for _ in range(int(layers)):
                material, *textures = map(int, table.readline().split())
                if material <= 0 or len(textures) != 4:
                    raise ValueError("Invalid particle material for " + name)
                for texture in textures:
                    if texture:
                        sprite(f"particles/{texture}")
        if name == "Salvatore":
            add(prefix + "flight.txt")
        if name in SCENES:
            add(prefix + "camera.txt")
            continue
        sprite("menu/banner-" + name.lower())
        sprite("menu/map-" + name.lower())
        for suffix in ("impacts.bin", "warehouse.txt", "navigation.txt", "loading.rgba", "minimap.rgba"):
            add(prefix + suffix)
        if prefix:
            add(prefix + "radar.txt")
        add(f"audio/{name}.surfaces")
        for row in add(f"audio/{name}.txt").read_text().splitlines():
            add("audio/" + row.split()[8] + ".wav")
    for bank in ("clips", "loadout", "surfaces", "legacy", "callouts", "bomb", "precision"):
        for row in add(f"audio/{bank}.txt").read_text().splitlines():
            add("audio/" + row.split()[0] + ".wav")
    return sorted(files)


def archive_members(archive):
    """Return explicit folders and files separately, retaining any duplicate entries."""
    report = subprocess.check_output(["7z", "l", "-slt", "-ba", str(archive)], text=True)
    folders, files = [], []
    for record in report.strip().split("\n\n"):
        fields = dict(line.split(" = ", 1) for line in record.splitlines() if " = " in line)
        group = folders if fields["Attributes"].startswith("D") else files
        group.append(fields["Path"].replace("\\", "/"))
    return folders, files


def verify_layout(archive, files):
    """Require real directory entries, even for extractors that don't infer parents."""
    directories = {d.as_posix() for f in files for d in f.parents if d != Path('.')}
    actual_dirs, actual_files = archive_members(archive)
    if sorted(actual_files) != sorted(f.as_posix() for f in files):
        raise ValueError("Unexpected archive files")
    if sorted(actual_dirs) != sorted(directories):
        raise ValueError("Missing or unexpected archive directories")
    print(f"Verified {len(files)} files and {len(directories)} explicit folders", flush=True)


def package(destination, *, beside_exe=False):
    paths = inventory()
    destination = destination.resolve()
    if destination.suffix != ".7z" or destination.exists():
        raise ValueError("Choose a new .7z name. Existing archives are never updated in place.")
    print(f"{len(paths)} data files, {sum((ROOT / f).stat().st_size for f in paths):,} bytes", flush=True)
    with TemporaryDirectory(dir=destination.parent, prefix=".gamefiles-") as folder:
        archive = Path(folder) / "data.7z"
        # Archive a complete folder tree, but only stage the runtime allowlist.
        # Recursing through the real build/ would include private config and executables.
        prefix = ASSETS.parent if beside_exe else Path(".")
        top_folder = ASSETS.name if beside_exe else ASSETS.parent.name
        files = [Path(f).relative_to(prefix) for f in paths]
        for source, relative in zip(paths, files):
            target = Path(folder) / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            try:
                os.link(ROOT / source, target)
            except OSError:
                # The selected output drive may not support hard links.
                shutil.copyfile(ROOT / source, target)
        subprocess.run(["7z", "a", "-t7z", "-mx=3", "-ms=128m", "-mmt=12", "-mtm=off", "-bsp0",
                        str(archive), top_folder], cwd=folder, check=True)
        verify_layout(archive, files)
        subprocess.run(["7z", "t", "-bsp0", str(archive)], check=True)
        os.link(archive, destination)
    print("Verified", destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--beside-exe", action="store_true",
                        help="Package assets/ for extraction directly beside the game executable")
    args = parser.parse_args()
    default = "SA_Assets.7z" if args.beside_exe else "SA_Gamefiles.7z"
    package(args.output or ROOT / default, beside_exe=args.beside_exe)
