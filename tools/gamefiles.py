#!/usr/bin/env python3
"""Package only the local data consumed by the playable build. Exclude executables and user state."""
import argparse
import os
from pathlib import Path
import re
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

    for filename in ("environment.txt", "agency.bin", "rifle.bin", "motion.txt", "magazine.txt",
                     "Gurkha/weapon.bin", "Gurkha/motion.txt", "USP45/weapon.bin",
                     "USP45/weapon.frames", "USP45/motion.txt"):
        add(filename)
    for name in ("radar cone teammate timer score ammo crosshair damage health-red health-blue "
                 "health-plain scoreboard row-red row-blue m4a1-icon").split():
        sprite(name)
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
                 "filter-on filter-line weapon weapon-hover weapon-m4a1 weapon-usp45 weapon-gurkha "
                 "slots-open slots-open-hover slots-close slots slot slot-empty slot-on slot-hover").split():
        sprite("inventory/" + name)
    for name in ("esc-bg esc-dialog esc-fill esc-hover esc-leave-hover esc-thumb esc-track close close-hover "
                 "replace-key replace-line replace-list replace-selected respawn-bar respawn-bar-locked "
                 "respawn-bg respawn-bg-locked respawn-key respawn-warning death killed killed-flash grade-00 "
                 "options-alert options-warning options-timer options-timer-ring room-swap room-swap-hover").split():
        sprite("menu-details/" + name)
    add("preview/ak47.bin")
    for player in players:
        prefix = {"m_blue01": "", "m_red01": "red-"}.get(player, f"characters/{player}/")
        sprite("menu/character-" + player)
        sprite("inventory/portrait-" + player)
        for suffix in ("pose", "dyn"):
            add(f"preview/{prefix}soldier.{suffix}")
        if prefix.endswith("/"):
            sprite("health-" + player)
        for suffix in ("soldier.bin", "soldier-materials.bin", "soldier.frames", "soldier-crouch.frames", "soldier-death.frames",
                       "soldier.rig", "arms.bin", "arms.frames"):
            add(prefix + suffix)
        add(f"secondary/{prefix}soldier.frames")
        for weapon in ("Gurkha", "USP45"):
            for part in ("arms", "soldier"):
                add(f"{weapon}/{prefix}{part}.frames")
    for name in maps + list(SCENES):
        prefix = "" if name == maps[0] else "maps/" + name + "/"
        add(prefix + "warehouse.bin")
        add(prefix + "light.rgb")
        if name in SCENES:
            add(prefix + "camera.txt")
            continue
        sprite("menu/banner-" + name.lower())
        sprite("menu/map-" + name.lower())
        for suffix in ("warehouse.txt", "navigation.txt", "loading.rgba", "minimap.rgba"):
            add(prefix + suffix)
        if prefix:
            add(prefix + "radar.txt")
        add(f"audio/{name}.surfaces")
        for row in add(f"audio/{name}.txt").read_text().splitlines():
            add("audio/" + row.split()[8] + ".wav")
    for bank in ("clips", "loadout", "surfaces", "legacy"):
        for row in add(f"audio/{bank}.txt").read_text().splitlines():
            add("audio/" + row.split()[0] + ".wav")
    return sorted(files)


def package(destination):
    paths = inventory()
    destination = destination.resolve()
    if destination.suffix != ".7z" or destination.exists():
        raise ValueError("Choose a new .7z name. Existing archives are never updated in place.")
    print(f"{len(paths)} data files, {sum((ROOT / f).stat().st_size for f in paths):,} bytes", flush=True)
    with TemporaryDirectory(dir=destination.parent, prefix=".gamefiles-") as folder:
        archive = Path(folder) / "data.7z"
        items = Path(folder) / "items.txt"
        items.write_text("\n".join(paths) + "\n", encoding="utf-8")
        subprocess.run(["7z", "a", "-t7z", "-mx=3", "-ms=128m", "-mmt=12", "-mtm=off", "-bsp0",
                        str(archive), "@" + str(items)], cwd=ROOT, check=True)
        report = subprocess.check_output(["7z", "l", "-slt", "-ba", str(archive)], text=True)
        actual = sorted(x[7:].replace("\\", "/") for x in report.splitlines() if x.startswith("Path = "))
        if actual != paths:
            raise ValueError("Unexpected archive content")
        subprocess.run(["7z", "t", "-bsp0", str(archive)], check=True)
        os.link(archive, destination)
    print("Verified", destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "SA_Gamefiles.7z")
    args = parser.parse_args()
    package(args.output)
