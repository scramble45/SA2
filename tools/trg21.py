"""Build the stock TRG21 and its scope from SA2Weapon_TRG21 export 117."""
from io import BytesIO
from PIL import Image
import numpy as np

if __package__:
    from . import ak47, models, sidearms, ui, loadout_audio
else:
    import ak47, models, sidearms, ui, loadout_audio

CLIPS = [('idle', 'FP_Idle_TRG', 61, 69, 1),
         ('fire', 'FP_Prefire_TRG', 57, 73, 1),
         ('reload', 'FP_Reload2_TRG', 51, 75, 1),
         ('reload1', 'FP_Reload1_TRG', 56, 74, 1),
         ('select', 'FP_Select_TRG', 47, 76, 1),
         ('postfire', 'FP_Postfire_TRG', 58, 72, 1)]


def lens(archive, mask, index):
    # The scope mask is packed data. Bake a diffuse approximation using
    # the two material instances, without the original dynamic cubemap.
    package = models.Package(next(models.SOURCE.rglob('SR_TRG_Scope.upk')))
    params = {d['ParameterName']: d['ParameterValue'] for kind in ('Vector', 'Scalar')
              for d in loadout_audio.tagged(package, index, kind+'ParameterValues', array=True)}
    with Image.open(BytesIO(archive.read(mask))) as im:
        channels = np.asarray(im.convert('RGB'), float) / 255
    base = np.array(params['Lens_Lit_Diffuse_Color'][:3]) * params['Lens_Lit_Diffuse']
    edge = np.array(params['Fresnel_Color'][:3]) * params['Fresnel_UnLit_Intensity']
    color = channels[:, :, :1] * base + channels[:, :, 2:] * edge
    return Image.fromarray((np.clip(color, 0, 1)**(1/2.2)*255).astype('u1'))


def build(archive, out, *, clips=CLIPS):
    out.mkdir(parents=True, exist_ok=True)
    weapon = models.Package(next(models.SOURCE.rglob('SA2Weapon_TRG21.upk')))
    data = weapon.properties(117)[0]
    anim = models.Package(next(models.SOURCE.rglob('Anim_PC_FP_TRG21.upk')))
    batches, indices = [], []
    for key in ('Body1', 'Body2', 'Barrel', 'Magazine', 'Sight'):
        record, = loadout_audio.tagged(weapon, data[key], 'Meshes', array=True)
        name = weapon.path(record['Mesh1P']).split('.')[-1]
        path, = [p for p in archive.namelist() if p.endswith('/'+name+'.psk')]
        table = models.chunks(archive.read(path))
        skeleton = models.skeleton(table)
        if key == 'Body1':
            bones = skeleton
        selection = {}
        textures = [path.replace('_L0.psk', '_D.tga')]
        posed = None
        if key == 'Sight':
            # Upper socket 77 has identity offset on the unanimated Point_SCOPE leaf.
            assert record['Socket'] == 'SCOPE_Socket' and bones[10]['f0'] == b'Point_SCOPE'
            rotation, origin = models.bind_pose(bones)
            points = models.records(table, 'PNTS0000', '(3,)<f4')
            posed = (points @ rotation[10].T + origin[10]) @ sidearms.MIRROR
            mask, = [p for p in archive.namelist() if p.endswith('/Scope_Mask.tga')]
            textures.extend(['lens-in', 'lens-out'])
            ids = np.full(len(points), bones[10]['f3'], dtype='u1')
        else:
            assert np.array_equal(skeleton['f0'], bones['f0'])
            weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
            assert np.allclose(weights['f0'], 1)
            ids = np.zeros(len(weights), dtype='u1')
            ids[weights['f1']] = weights['f2']
        batches.append(list(models.mesh(archive, path, posed, selection, textures)))
        indices.append(ids[sidearms.vertex_order(selection)])
    joints = np.concatenate(indices)
    assert set(joints) == {3, 5, 7, 9}
    images = {name: Image.open(BytesIO(archive.read(name))) for group in batches
              for name, _ in group if name not in ('lens-in', 'lens-out')}
    images.update({'lens-in': lens(archive, mask, 1), 'lens-out': lens(archive, mask, 2)})
    models.write(archive, out/'weapon.bin', batches, images)
    joints.tofile(out/'joints.bin')
    ak47.animate(archive, out, bones[:10], anim, clips, set(joints))
    scope = models.Package(next(models.SOURCE.parent.rglob('UIBase.upk')))
    ui.save(out, 'scope', ui.texture(scope, 'ScopeDefault'))


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT/'build/assets/TRG21')
