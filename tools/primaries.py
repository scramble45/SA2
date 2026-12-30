"""Assemble the remaining player firearms from the original part and animation sets."""
from functools import lru_cache
from io import BytesIO
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image, ImageDraw

if __package__:
    from . import ak47, loadout_audio as audio, models, sfx, sidearms, trg21, ui
else:
    import ak47, loadout_audio as audio, models, sfx, sidearms, trg21, ui


# Human archetype, third-person attachment, original storage card.
WEAPONS = {
    'AK103': (56, 57, 140), 'Dragunov': (97, 101, 6), 'Famas': (113, 115, 4),
    'KSG12': (39, 40, 62), 'M249': (82, 84, 8), 'M870': (80, 81, 10),
    'P90': (73, 76, 29), 'PSG1': (50, 51, 30), 'SSG69': (19, 20, 7),
    'WinchesterM73': (59, 60, 57), 'RPG7': (20, 21, None),
}


def actions(weapon, index, anim):
    """Pair production sequences by name. Ignore alternate foregrip sets."""
    def tracks(suffix):
        group, = [i for i, o in anim.exports.items() if o.kind == 'AnimSet'
                  and o.name.casefold().endswith(suffix)]
        return {anim.properties(i)[0]['SequenceName'].lower(): i
                for i, o in anim.exports.items() if o.outer == group and o.kind == 'AnimSequence'}

    gun, arms = tracks('_anim'), tracks('_arms')
    idle = audio.tagged(weapon, index, 'IdleAnimData', array=True)[0]
    reloads = audio.tagged(weapon, index, 'ReloadAnimData', array=True)
    post = audio.tagged(weapon, index, 'PostFireAnimData')
    data = dict(idle=idle, fire=audio.tagged(weapon, index, 'FireAnimData', array=True)[0],
                reload=reloads[-1], reload1=reloads[0],
                select=audio.tagged(weapon, index, 'EquipAnimData'),
                postfire=post if 'ArmAnimName' in post else idle)
    for key in ('PreReload', 'PostReload'):
        if key+'AnimData' in weapon.properties(index)[0]:
            data[key.lower()] = audio.tagged(weapon, index, key+'AnimData')
    for label in ('go', 'bk', 'ok', 'no', 'hold'):
        name, = [n for n in gun if n.startswith('fp_' + label + '_')]
        data[label] = dict(ArmAnimName=name, WeaponAnimName=name)
    pairs = []
    for action, clip in data.items():
        i = gun[clip['WeaponAnimName'].lower()]
        j = arms[clip['ArmAnimName'].lower()]
        name = anim.properties(i)[0]['SequenceName']
        # Shotgun and launcher fire clips include their recovery. Keep a
        # short idle track available for clients that request a postfire pose.
        stride = anim.properties(i)[0]['NumFrames'] - 1 if action == 'postfire' and clip is idle else 1
        pairs.append((action, name, i, j, stride))
    return pairs, data


def parts(weapon, index):
    props = weapon.properties(index)[0]
    if 'Body1' not in props:
        mesh = weapon.properties(props['Mesh'])[0]['SkeletalMesh']
        yield weapon.path(mesh).split('.')[1], False
        return
    for key in ('Body1', 'Body2', 'Barrel', 'Magazine', 'Sight'):
        if key in props:
            entry, = audio.tagged(weapon, props[key], 'Meshes', array=True)
            if key == 'Sight' and entry['Socket'] != 'SCOPE_Socket':
                raise ValueError('Unexpected scope socket')
            yield weapon.path(entry['Mesh1P']).split('.')[1], key == 'Sight'


def animated_bones(bones, anim, first):
    # Some of the optional sockets have no raw tracks. Remove these leaves
    # and remap the fixed M249 flip sight to its parent on the barrel.
    group = anim.exports[first].outer
    tracks = anim.properties(group)[0]['TrackBoneNames']
    names = [anim.names[i].replace(' ', '-').encode() for i, _ in
             np.frombuffer(tracks, '<u4', offset=4).reshape(-1, 2)]
    source = bones.copy()
    if b'Dummy_SVD_Scope_000' in names:
        source['f0'][source['f0'] == b'Point_SCOPE'] = b'Dummy_SVD_Scope_000'
    keep = np.isin(source['f0'], names)
    if not keep[:2].all() or keep.sum() != len(names):
        raise ValueError('Unexpected animation hierarchy')
    ids = np.cumsum(keep) - 1
    for i in np.flatnonzero(~keep):
        ids[i] = ids[source['f3'][i]]
    rig = source[keep]
    rig['f3'] = ids[rig['f3']]
    return rig, ids


def scope(source, table, bones, name):
    point, = np.flatnonzero(bones['f0'] == b'Point_SCOPE')
    rotation, origin = models.bind_pose(bones)
    xyz = models.records(table, 'PNTS0000', '(3,)<f4')
    posed = (xyz @ rotation[point].T + origin[point]) @ sidearms.MIRROR
    raw = [n.decode().lower() for n in models.records(table, 'MATT0000', 'S64,V24')['f0']]
    diffuse, = [n for n, _ in models.mesh(source, name) if not n.endswith('Scope_Mask.tga')]
    slots = ['lens-in' if 'lens_in' in n else 'lens-out' if 'lens_out' in n else diffuse for n in raw]
    return posed, slots


def weapon_mesh(source, paths, weapon, index, anim, clips, out):
    batches, rows = [], []
    for part, is_scope in parts(weapon, index):
        path = paths[part.lower()]
        table = models.chunks(source.read(path))
        skeleton = models.skeleton(table)
        if not batches:
            bones = skeleton
            rig, ids = animated_bones(bones, anim, clips[0][2])
        pose, slots = None, None
        if is_scope:
            pose, slots = scope(source, table, bones, path)
            weights = np.zeros((len(pose), len(rig)))
            weights[:, 1] = 1
        else:
            w = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
            weights = np.zeros((len(w), len(rig)))
            # PSG1 components list the same sockets in a different order.
            remap = np.array([ids[list(bones['f0']).index(name)] for name in skeleton['f0']])
            np.add.at(weights, (w['f1'], remap[w['f2']]), w['f0'])
        selected = {}
        batches.append(list(models.mesh(source, path, pose, selected, slots)))
        rows.append(weights[sidearms.vertex_order(selected)])
    weights = np.concatenate(rows)
    if not np.allclose(weights.sum(axis=1), 1):
        raise ValueError('Missing weapon skin weights')
    joints = weights.argmax(axis=1).astype('u1')
    mixed = weights.max(axis=1) < 1
    blends, remap = np.unique(weights[mixed], axis=0, return_inverse=True)
    if len(blends) + len(rig) > 256:
        raise ValueError('Too many weapon joint blends')
    joints[mixed] = len(rig) + remap
    joints.tofile(out/'joints.bin')
    ak47.animate(source, out, rig, anim, clips, set(joints), blends=blends.tolist())
    (out/'hands.txt').unlink()
    def images():
        maps = {}
        for batch in batches:
            for key, _ in batch:
                if key.startswith('lens-'):
                    mask, = [n for n in source.namelist() if n.endswith('/Scope_Mask.tga')]
                    maps[key] = trg21.lens(source, mask, 1 if key == 'lens-in' else 2)
                else:
                    maps[key] = Image.open(BytesIO(source.read(key)))
        return maps

    models.write(source, out/'weapon.bin', batches, images())
    # Bake the first idle pose once for lobby and other players.
    count = len(rig) + len(blends)
    transforms = np.fromfile(out/'joints.frames', '<f4', count*12).reshape(count, 3, 4)
    offset = 0
    for batch in batches:
        for i, (name, vertices) in enumerate(batch):
            bones_here = joints[offset:offset+len(vertices)]
            matrix = transforms[bones_here]
            vertices[:, :3] = (matrix[:, :, :3] @ vertices[:, :3, None])[:, :, 0] + matrix[:, :, 3]
            vertices[:, 3:6] = (matrix[:, :, :3] @ vertices[:, 3:6, None])[:, :, 0]
            offset += len(vertices)
            if out.name == 'AK103' and 'Magazine' in name:
                # Bone005-1 carries the hidden spare below the first-person camera.
                spare = rig['f0'][bones_here] == b'Bone005-1'
                if not spare.any() or np.any(spare.reshape(-1, 3) != spare[::3, None]):
                    raise ValueError('Bad spare AK103 magazine')
                batch[i] = name, vertices[~spare]
    models.write(source, out/'held.bin', batches, images())
    frames = len((out/'motion.txt').read_text().splitlines())
    print('RIG', out.name, frames, count, len(joints))
    return batches


def mix(*samples):
    pcm = np.zeros(max(len(part) for part in samples)//2, np.int32)
    for part in samples:
        pcm[:len(part)//2] += np.frombuffer(part, '<i2')
    peak = np.abs(pcm).max()
    if peak > 32767:
        pcm = np.rint(pcm * (32767 / peak))
    return pcm.astype('<i2').tobytes()


def sounds(out, weapon, index, attachment, anim, pairs, data, bank):
    def waves(path):
        sources = audio.cue_sources(bank(path.split('.')[0]), path)
        return [(name, sfx.sound(bank(source), name)) for source, name in sources]

    def action(key):
        _, name, export, _, _ = next(clip for clip in pairs if clip[0] == key)
        clock = dict(sequence=name, seconds=data[key]['Duration'])
        return audio.timed_clip(anim, None, clock, export=export, resolve_bank=bank)

    for clip, label in [('select', 'equip'), ('reload1', 'reload'), ('reload', 'empty-reload'),
                        ('prereload', 'prereload'), ('postreload', 'postreload')]:
        if clip in data:
            sfx.save(out/(label+'.wav'), action(clip))
    first = waves(weapon.path(data['fire']['Sound']))
    other = weapon.properties(attachment)[0]
    remote = waves(weapon.path(other['FireSound3P']))
    for key, ref in [('sa1-shot', data['fire'].get('SoundSA1Style')), ('sa1-near', other.get('FireSound3PSA1Style'))]:
        if ref:
            (_, classic), = waves(weapon.path(ref))
            sfx.save(out/(key+'.wav'), classic)
    if out.name == 'RPG7':
        # Two parallel random nodes in each cue. Select the first recording
        # from both the discharge and backblast branches of the mixer.
        for label, options, variant in [('shot', first, '_01_'), ('shot2', first, '_02_'), ('near', remote, '_01_')]:
            main, tail = [pcm for name, pcm in options if variant in name]
            sfx.save(out/(label+'.wav'), mix(main, tail))
        return
    dry, = waves(weapon.path(weapon.properties(index)[0]['EmptyClipSound']))
    sfx.save(out/'dry.wav', dry[1])
    bolt = action('fire') if out.name in ('SSG69', 'WinchesterM73', 'KSG12', 'M870') else None
    for key, (_, pcm) in zip(('shot', 'shot2'), first):
        sfx.save(out/(key+'.wav'), mix(pcm, bolt) if bolt else pcm)
    for name, pcm in remote:
        sfx.save(out/('far.wav' if '_far_' in name.lower() else 'near.wav'), pcm)


def launcher_card(source, batches):
    # No RPG7 entry in the supplied storage atlas. Project its textured
    # launcher onto the same transparent 256x128 canvas as the other cards.
    image = Image.new('RGBA', (1024, 512))
    draw = ImageDraw.Draw(image)
    for batch in batches:
        for name, vertices in batch:
            diffuse = np.asarray(Image.open(BytesIO(source.read(name))).convert('RGB'))
            xyz = vertices[:, :3]
            lo, hi = xyz.min(axis=0), xyz.max(axis=0)
            centered = (xyz - .5*(lo+hi)) * (880 / (hi[0]-lo[0]))
            triangles = centered.reshape(-1, 3, 3)
            for i in np.argsort(-triangles[:, :, 1].mean(axis=1)):
                face = triangles[i]
                normal = vertices[3*i:3*i+3, 3:6].mean(axis=0)
                u, v = vertices[3*i:3*i+3, 6:].mean(axis=0) % 1
                rgb = diffuse[int(v*diffuse.shape[0]), int(u*diffuse.shape[1])]
                color = np.clip(rgb * (1 + .35*normal[2] - .15*normal[1]), 0, 255)
                draw.polygon([(512+float(v[0]), 256-float(v[2])) for v in face], tuple(map(int, color)))
    return image.resize((256, 128), Image.Resampling.LANCZOS)


def build(source, target):
    target.mkdir(parents=True, exist_ok=True)
    paths = {Path(n).stem.lower(): n for n in source.namelist()
             if n.startswith('- weapons and components/') and n.endswith('.psk')}
    packages = {p.stem.lower(): p for p in models.SOURCE.rglob('*.upk')}
    icons = models.Package(models.SOURCE/'UI/SA2WeaponImages.upk')

    @lru_cache(maxsize=6)
    def bank(name):
        return models.Package(packages[name.lower()])

    with TemporaryDirectory(dir=target) as folder:
        for name, (index, attachment, icon) in WEAPONS.items():
            weapon = models.Package(packages['sa2weapon_'+name.lower()])
            tracks = weapon.path(weapon.properties(index)[0]['ArmsAnimSet']).split('.')[0]
            anim = models.Package(packages[tracks.lower()])
            out = Path(folder)/name
            out.mkdir()
            clips, data = actions(weapon, index, anim)
            batches = weapon_mesh(source, paths, weapon, index, anim, clips, out)
            sounds(out, weapon, index, attachment, anim, clips, data, bank)
            if name == 'RPG7':
                models.write(source, out/'projectile.bin', [models.mesh(source, paths['hw_rpg7_bullet'])])
                image = launcher_card(source, batches)
            else:
                image = ui.texture(icons, 'WeaponImage_' + str(icon))
            ui.save(out, 'icon', image)
        for path in Path(folder).glob('*/*'):
            final = target/path.relative_to(folder)
            final.parent.mkdir(exist_ok=True)
            path.replace(final)


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT/'build/assets/primaries')
