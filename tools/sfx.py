#!/usr/bin/env python3
"""Build the stereo soundtrack and gameplay effects from the supplied UE3 SoundNodeWave exports."""

import argparse
from pathlib import Path
from functools import lru_cache
import struct
import subprocess
import wave
import numpy as np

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
    if not ogg.startswith(b'OggS') or not 0 < props['Duration'] < 240:
        raise ValueError(f'Unexpected audio type or duration for {name}')
    # Preserve the PC stereo image. Mono positional sources are panned at playback.
    pcm = subprocess.run(
        ['ffmpeg', '-v', 'error', '-nostdin', '-f', 'ogg', '-i', 'pipe:0',
         '-ac', '2', '-ar', str(RATE),
         '-f', 's16le', 'pipe:1'],
        input=ogg, stdout=subprocess.PIPE, check=True,
    ).stdout
    if (not any(pcm) and '_none_' not in name.lower()) or abs(len(pcm) / (4 * RATE) - props['Duration']) > 0.03:
        raise ValueError(f'Invalid decoded effect for {name}')
    return pcm


def rifle_sequence(rifle, actions, duration, source_duration):
    # The tactical reload and draw have overlapping notifies. Mix in float first.
    parts = []
    size = round(duration * RATE)
    for when, suffix in actions:
        part = np.frombuffer(sound(rifle, f'SA2_Weapon_AR_M4A1_{suffix}_Wav'), '<i2').reshape(-1, 2)
        start = round(when * duration / source_duration * RATE)
        parts.append((start, part))
        size = max(size, start + len(part))
    pcm = np.zeros((size, 2), dtype='f4')
    for start, part in parts:
        pcm[start:start+len(part)] += part
    return np.clip(pcm, -32768, 32767).astype('<i2').tobytes()


def save(path, pcm):
    with wave.open(str(path), 'wb') as wav:
        wav.setnchannels(2)
        wav.setsampwidth(2)
        wav.setframerate(RATE)
        wav.writeframes(pcm)


def ambience(content, out, banks):
    """Resolve placed ambient sources, including the level's inline slot arrays."""
    exported = set()
    common = banks('SA2_Amb_Common')
    waves = {e.name.casefold(): e.name for e in common.exports.values() if e.kind == 'SoundNodeWave'}

    def visit(p, node, near=0, far=0, gain=1, delay=0, depth=0):
        if depth > 20 or not node:
            return
        if node < 0:
            name = p.imports[node].name.casefold()
            if name in waves:
                yield waves[name], near, far, gain, delay
            return
        props, _ = p.properties(node)
        e = p.exports[node]
        if e.kind == 'SoundNodeAmbient' and 'SoundSlots' in props:
            data = props['SoundSlots']
            pos = p.data.index(data, e.offset, e.offset + e.size) + 4
            if props.get('bAttenuate', True):
                near, far = props.get('RadiusMin', 400), props.get('RadiusMax', 4000)
            for _ in range(struct.unpack_from('<I', data)[0]):
                slot, pos = p.tags(pos, e.offset + e.size)
                yield from visit(p, slot.get('Wave'), near, far, gain*slot.get('VolumeScale', 1),
                                 delay, depth+1)
            return
        if e.kind == 'SoundNodeAttenuation':
            near, far = props.get('RadiusMin', 400), props.get('RadiusMax', 4000)
        if e.kind == 'SoundNodeModulator':
            gain *= (props.get('VolumeMin', 1) + props.get('VolumeMax', 1)) / 2
        if e.kind == 'SoundNodeDelay':
            delay += (props.get('DelayMin', 0) + props.get('DelayMax', 0)) / 2
        data = props.get('ChildNodes', b'')
        for i, (child,) in enumerate(struct.iter_unpack('<i', data[4:])):
            factor = 1
            if 'InputVolume' in props and len(props['InputVolume']) >= (i+2)*4:
                factor = struct.unpack_from('<f', props['InputVolume'], (i+1)*4)[0]
            yield from visit(p, child, near, far, gain*factor, delay, depth+1)

    for path in sorted((content / 'SA-RE/Umap').glob('*/*_Snd.umap')):
        if path.parent.name in ('WaveDefence', 'First_5min'):
            continue
        p = Package(path)
        rows = []
        for i, e in p.exports.items():
            if e.kind not in ('AmbientSound', 'AmbientSoundSimple'):
                continue
            props, _ = p.properties(i)
            component = p.properties(props['AudioComponent'])[0]
            cue = component.get('SoundCue', 0)
            q = p
            if cue < 0:
                bank, name = p.path(cue).split('.', 1)
                q = banks(bank)
                cue = next((j for j, x in q.exports.items() if x.name.casefold() == name.casefold()), 0)
            if not cue:
                continue
            entry = q.properties(cue)[0].get('FirstNode')
            group = list(dict.fromkeys(visit(q, entry)))
            for name, near, far, gain, delay in group:
                if name not in exported:
                    save(out / (name + '.wav'), sound(common, name))
                    exported.add(name)
                rows.append(' '.join(map(str, [i, *props.get('Location', (0, 0, 0)), near, far,
                                               gain, delay, name])))
        (out / (path.parent.name + '.txt')).write_text(''.join(row+'\n' for row in rows))
        print(path.parent.name, len(rows), 'source variants')
    print(len(exported), 'distinct ambient waves')


def build(content, output):
    root = content / 'SA-RE/SA2_Snd/Snd_Original'
    files = {p.stem.casefold(): p for p in root.rglob('*.upk')}

    @lru_cache(maxsize=8)
    def bank(name):
        return Package(files[name.casefold()])

    out = output / 'audio'
    out.mkdir(parents=True, exist_ok=True)
    exports = []
    def emit(key, source, name):
        save(out / (key + '.wav'), sound(bank(source), 'SA2_' + name + '_Wav'))
        exports.append(f'{key} {source} SA2_{name}_Wav')
    for key, suffix in [('shot1', 'fire_01'), ('shot2', 'fire_02'), ('near', 'fire_3p'),
                        ('far', 'fire_3p_far')]:
        emit(key, 'SA2_Weapon_M4A1', 'Weapon_AR_M4A1_' + suffix)
    sequences = {
        'reload': (RELOAD_SECONDS, 3.63333344, [(0, 'Clipout_01_01'), (1.75, 'Clipin_02_01'),
                    (2.7, 'Clipin_02_02'), (3.325, 'Rattle_02_01')]),
        'tactical': (RELOAD_SECONDS, 3.63333344, [(.058, 'Clipout_01_01'), (1.76, 'Clipin_01_01'),
                    (1.9815, 'Clipin_01_02'), (2.95, 'Rattle_02_01')]),
        'equip': (1.161, 1.1666666, [(.01, 'Select_Rattle_01'), (.4, 'Select_Boltup'),
                    (.84, 'Select_Rattle_02')]),
    }
    for key, (duration, source, events) in sequences.items():
        save(out / (key + '.wav'), rifle_sequence(bank('SA2_Weapon_M4A1'), events, duration, source))
        exports.append(f'{key} SA2_Weapon_M4A1 {key}')
    for key, suffix in [('lobby', ''), ('room', '_gameroom_01'), ('win', '_Resultpage_Winbgm'),
                        ('lose', '_Resultpage_Losebgm'), ('draw', '_Resultpage_Drawbgm')]:
        emit(key, 'BGM', 'Music_Lobby_BGM' + suffix)
    for key, suffix in [('click', 'Click'), ('over', 'Over')]:
        emit(key, 'Common', 'UI_System_Common_Button_' + suffix)
    for name in ['Ready', 'Start']:
        emit(name.lower(), 'Gameroom', 'UI_System_Gameroom_' + name)
    for side in ['Blue', 'Red']:
        emit('brief'+side, 'SystemVoice_Tdm', 'Voice_System_Tdm_' + side + '_Briefing_01')
    for seq in ['FirstBlood', 'Headshot', '2Kill', '3Kill', '4Kill', '5Kill']:
        emit(seq, 'KillCombo_Common_Male', 'UI_KillCombo_Common_Male_' + seq)
    for i in range(1, 4):
        emit('hurt'+str(i), 'SA2_Char_Hit', f'Char_Hit_Bullet_hit_Random_0{i}')
        emit('pain'+str(i), 'Char_Common_Male', f'Voice_Character_Common_Male_Damage_0{i}')
        emit('fall'+str(i), 'SA2_Char_BodyDrop', f'Char_BodyDrop_Bodyfall_Stone_0{i}')
        emit('impact'+str(i), 'SA2_impact_Stone', f'Amb_Impact_Stone_0{i}')
        emit('femaleJump'+str(i), 'Char_Common_Female', f'Voice_Character_Common_Female_Jump_0{i}')
        emit('femalePain'+str(i), 'Char_Common_Female', f'Voice_Character_Common_Female_Damage_0{i}')
        emit('jump'+str(i), 'Char_Common_Male', f'Voice_Character_Common_Male_Jump_0{i}')
        emit('count'+str(i), 'SystemVoice_Common', f'Voice_System_Common_Count_{i}')
    for i in range(4):
        side = 'LR'[i%2]
        for key, stem in [('step', 'Foot_Stone'), ('cloth', 'Cloth_male'), ('gear', 'Rattle_male')]:
            emit(key+str(i), 'SA2_Char_Footstep', f'Char_Footstep_{stem}_{side}_0{i//2+1}')
    (out / 'clips.txt').write_text('\n'.join(exports)+'\n')
    print(len(exports), 'gameplay, menu and music clips')
    ambience(content, out, bank)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets'))
    args = parser.parse_args()
    build(args.content, args.output)
