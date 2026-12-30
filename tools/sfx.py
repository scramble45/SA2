#!/usr/bin/env python3
"""Build four local gameplay effects from the supplied UE3 SoundNodeWave exports."""

import argparse
from pathlib import Path
import struct
import subprocess
import wave

if __package__:
    from .level import Package
else:
    from level import Package


RATE = 44100
RELOAD_SECONDS = 2.916


def sound(package, name):
    """Decode only an inline PC Ogg payload with the expected UE3 bulk records."""
    matches = [(i, e) for i, e in package.exports.items()
               if e.kind == 'SoundNodeWave' and e.name == name]
    if len(matches) != 1:
        raise ValueError(f'Expected one SoundNodeWave for {name} in {package.stem}')
    index, entry = matches[0]
    props, pos = package.properties(index)
    end = entry.offset + entry.size
    # Empty raw data followed by the compressed PC audio.
    raw, count, size, offset = struct.unpack_from('<4I', package.data, pos)
    if (raw, count, size, offset) != (0, 0, 0, pos + 16) or pos + 32 > end:
        raise ValueError(f'Unexpected raw audio layout in {name}')
    flags, count, size, offset = struct.unpack_from('<4I', package.data, pos + 16)
    if flags or size != count or offset != pos + 32 or offset + size > end:
        raise ValueError(f'Invalid compressed audio bounds in {name}')
    ogg = package.data[offset:offset + size]
    if not ogg.startswith(b'OggS') or not 0 < props['Duration'] < 3:
        raise ValueError(f'Unexpected audio type or duration for {name}')
    # Leave headroom for the stereo fire and hit effects during downmix.
    volume = '0.55' if props['NumChannels'] == 2 else '1'
    pcm = subprocess.run(
        ['ffmpeg', '-v', 'error', '-nostdin', '-f', 'ogg', '-i', 'pipe:0',
         '-t', '3', '-af', f'volume={volume}', '-ac', '1', '-ar', str(RATE),
         '-f', 's16le', 'pipe:1'],
        input=ogg, stdout=subprocess.PIPE, check=True,
    ).stdout
    if not any(pcm) or abs(len(pcm) / (2 * RATE) - props['Duration']) > 0.03:
        raise ValueError(f'Invalid decoded effect for {name}')
    return pcm


def reload_sound(rifle):
    # FP_Reload2_M4A1 in Anim_PC_FP_M4A1.upk, export 100. Rescale its four
    # SoundCue notifications from sequence time to the weapon's reload time.
    pcm = bytearray(2 * round(RELOAD_SECONDS * RATE))
    previous_end = 0
    for when, suffix in [(0, 'Clipout_01_01'), (1.75, 'Clipin_02_01'),
                         (2.7, 'Clipin_02_02'), (3.325, 'Rattle_02_01')]:
        part = sound(rifle, f'SA2_Weapon_AR_M4A1_{suffix}_Wav')
        offset = 2 * round(when * RELOAD_SECONDS / 3.63333344 * RATE)
        end = offset + len(part)
        if previous_end > offset or end > len(pcm):
            raise ValueError('Reload notification audio exceeds its slot')
        pcm[offset:end] = part
        previous_end = end
    return pcm


def build(content, output):
    root = content / 'SA-RE/SA2_Snd/Snd_Original'
    rifle = Package(root / 'Weapon/Weapon_AR/SA2_Weapon_M4A1.upk')
    steps = Package(root / 'Character/SA2_Char_Footstep.upk')
    hits = Package(root / 'Character/SA2_Char_Hit.upk')
    effects = {
        'shot': sound(rifle, 'SA2_Weapon_AR_M4A1_fire_01_Wav'),
        'reload': reload_sound(rifle),
        'step': sound(steps, 'SA2_Char_Footstep_Foot_Stone_L_01_Wav'),
        'hit': sound(hits, 'SA2_Char_Hit_Bullet_hit_Random_01_Wav'),
    }
    output.mkdir(parents=True, exist_ok=True)
    for name, pcm in effects.items():
        path = output / f'{name}.wav'
        with wave.open(str(path), 'wb') as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(RATE)
            wav.writeframes(pcm)
        print(f'{path} {len(pcm)/(2 * RATE):.3f}s')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets'))
    args = parser.parse_args()
    build(args.content, args.output)
