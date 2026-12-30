#!/usr/bin/env python3
"""Bind authored SA2 water surfaces to WH02 sections, wave maps and local reflection probes."""
import argparse
from functools import lru_cache
import json
from pathlib import Path
import struct
from zlib import adler32

import numpy as np
from PIL import Image

from level import Package
from warehouse import Library


# Material families, not a substring match. In particular, "WaterA" also
# contains vertical fog volumes, and FloorWater01Cube is painted stone.
OCEAN = 'Parent_LV.Parent_Ocean'
FLOW = 'Parent_LV.Parent_FlowWater2_1sideAlpha'
CASCADES = ('Env_FX_01.Water.M_Waterfall_Test_Panner_081',
            'Env_FX_01.Water.M_LV_Waterfall_Test_Panner_05')
MAPS = ('Mansion', 'StormVill', 'NigerDelta', 'CastleTown', 'MGarden', 'Waterfall', 'First_5min')


def properties(pkg, index):
    props = pkg.properties(index)[0]
    obj = pkg.exports[index]
    result = {}
    for field in ('VectorParameterValues', 'ScalarParameterValues', 'TextureParameterValues'):
        if field not in props:
            continue
        data = props[field]
        pos = pkg.data.index(data, obj.offset, obj.offset + obj.size) + 4
        for _ in range(struct.unpack_from('<I', data)[0]):
            entry, pos = pkg.tags(pos, obj.offset + obj.size)
            key, value = entry['ParameterName'], entry['ParameterValue']
            result[key] = pkg.path(value) if field == 'TextureParameterValues' else value
    return pkg.path(props.get('Parent', 0)), result


def material(lib, ref):
    if ref in CASCADES:
        # The two dam materials have inline panner nodes instead of instances.
        return (1, (.77, .85, .89), (.93, .98, 1), (1, 1.5, .25 if ref == CASCADES[0] else .42),
                .8, ('Parent_Texture.Ocean_N2', 'Env_FX_01.Water.T_WaterStream0002_1_M'))
    if not ref.startswith(('COM_Nature_WaterA.', 'MS_Architec_GroundA.MS_Architec_GroundA_BlueRespawnWater',
                           'Env_FX_02.Water.MI_Interior_Water')):
        return
    parent, d = properties(*lib.lookup(ref))
    if parent in (OCEAN, OCEAN + '_Simple'):
        return (0, d['Water_NearColor'], d['Water_FarColor'],
                (d['WaveSize_Xcoord'], d['WaveSize_Ycoord'], d['WaveSpeed']),
                .86, (d['Normal'], d['FoamandMacro']))
    if parent == FLOW:
        return (0, d['DiffuseTexture_Color'], d['Cubemap_Color'],
                (d['MasterWaveScale'], d['MasterWaveScale'], d['DiffuseWaveSpeed']),
                d['Opacity'], ('Parent_Texture.Ocean_N1', 'Parent_Texture.Faom1_D'))
    if parent == 'Env_FX_02.Water.M_Interior_Water_Param_03':
        return (1, d['Emissive-Color'], d['Emissive-Color'],
                (d['Normal-Under-ScaleX'], d['Normal-Under-ScaleY'], d['Tex-Panner-Time']),
                d['Opacity-Intensity'], (d['Normal-Under-Tex'], d['Under-Tex']))
    if parent == 'Parent_LV.Parent_FlowWater_1SideAlpha':
        # The sample package referenced by MGarden isn't shipped. Reuse the
        # waterfall stream and normal map that ship with the dam level.
        return (1, d['Water_Color'], d['Cubemap_Color'],
                (d['NoiseTexture01_UCoord'], d['NoiseTexture01_VCoord'], d['NoiseTexture01_Speed']),
                d['Opasity_Intensity'], ('Parent_Texture.Ocean_N2', 'Env_FX_01.Water.T_WaterStream0002_1_M'))


def probes(folder):
    for file in sorted(folder.glob('*_ArtData*.umap')):
        pkg = Package(file)
        for i, obj in pkg.exports.items():
            if obj.kind != 'SceneCaptureCubeMapAutoSaveActor':
                continue
            p = pkg.properties(i)[0]
            ref = p.get('AutoSaveTexture', 0)
            if ref > 0 and 'FacePosX' in pkg.properties(ref)[0]:
                yield np.array(p['Location']), (file, ref)


def cube(pkg, index):
    """Decode six RGBM captures into display RGB in GL cube face order."""
    faces = pkg.properties(index)[0]
    for axis in ('X', 'Y', 'Z'):
        for sign in ('Pos', 'Neg'):
            props, pos = pkg.properties(faces['Face' + sign + axis])
            pos += 16 + struct.unpack_from('<I', pkg.data, pos + 8)[0] + 4
            flags, _, size, _ = struct.unpack_from('<4I', pkg.data, pos)
            pos += 16
            w, h = struct.unpack_from('<II', pkg.data, pos + size)
            if (flags or w != h or size != w * h * 4 or props['Format'] != 'PF_A8R8G8B8'
                    or props['CompressionSettings'] != 'TC_RGBM'):
                raise ValueError(f'Unsupported reflection capture in {pkg.stem}')
            bgra = np.frombuffer(pkg.data, 'u1', size, pos).reshape(h, w, 4)
            rgb = bgra[:, :, 2::-1].astype('f4') * bgra[:, :, 3:] * (8 / 255**2)
            display = np.rint(np.clip(rgb, 0, 1)**(1 / 2.2) * 255).astype('u1')
            yield Image.fromarray(display).resize((64, 64), Image.Resampling.BOX).tobytes()


def build(content, assets):
    lib = Library(content)
    lookup = lru_cache(maxsize=None)(lambda ref: material(lib, ref))
    waves, captures, records = {}, {}, []
    for name in MAPS:
        folder = assets / 'maps' / name
        actors = json.loads((folder / 'warehouse.json').read_text())['actors']
        raw = np.memmap(folder / 'warehouse.bin', mode='r', dtype='u1')
        candidates = list(probes(content / 'SA-RE/Umap' / name))
        hits = 0
        for actor in actors:
            for section in actor['sections']:
                params = lookup(section['material'])
                if not params:
                    continue
                fall, near, far, motion, opacity, wave = params
                offset, n = section['offset'], section['vertices']
                if not n or n % 3 or offset + n * 40 > len(raw) or section['layer'] not in (1, 3):
                    raise ValueError(f'Invalid water geometry on {name}')
                data = raw[offset:offset + n * 40]
                center = data.view('<f4').reshape(-1, 10)[:, :3].mean(axis=0)
                key = min(candidates, key=lambda pair: np.linalg.norm(pair[0] - center))[1]
                records.append(struct.pack('<16s6I10f', name.encode(), offset, n, adler32(data), fall,
                                           waves.setdefault(wave, len(waves)), captures.setdefault(key, len(captures)),
                                           *near[:3], *far[:3], *motion, opacity))
                hits += 1
        if not hits:
            raise ValueError(f'No water surfaces resolved for {name}')
        print(name, hits)
    print(len(records), 'sections,', len(waves), 'wave maps,', len(captures), 'reflections')
    tmp = assets / 'water.bin.tmp'
    with tmp.open('wb') as stream:
        stream.write(struct.pack('<4s3I', b'WA01', len(records), len(waves), len(captures)))
        stream.writelines(records)

        def channels(texture):
            return lib.pixels(texture, 512).resize((256, 256), Image.Resampling.LANCZOS).split()

        caustics = channels('Env_FX_01.Water.T_Water_Caustics')[0]
        for normal, foam in waves:
            x, y = channels(normal)[:2]
            stream.write(Image.merge('RGBA', (x, y, channels(foam)[0], caustics)).tobytes())
        package = lru_cache(maxsize=1)(Package)
        for path, index in captures:
            stream.writelines(cube(package(path), index))
    tmp.replace(assets / 'water.bin')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--assets', type=Path, default=Path('build/assets'))
    args = parser.parse_args()
    build(args.content, args.assets)
