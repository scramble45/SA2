"""Convert the original G400 and its paired first-person animation sets."""
import numpy as np

if __package__:
    from . import ak47, models, sidearms
else:
    import ak47, models, sidearms

CLIPS = [('select', 'FP_Select_G400', 29, 41, 1),
         ('idle', 'FP_idle_G400', 30, 42, 1),
         ('pull', 'FP_Prefire_G400', 40, 52, 1),
         ('held', 'FP_Fire_G400', 34, 46, 1),
         ('throw', 'FP_Postfire_G400', 39, 51, 1)]


def build(archive, out, *, clips=CLIPS):
    out.mkdir(parents=True, exist_ok=True)
    pkg = models.Package(next(models.SOURCE.rglob('Anim_PC_FP_G400.upk')))
    path = '- weapons and components/Grenade_G400/Grenade_G400_L0.psk'
    table = models.chunks(archive.read(path))
    bones = models.skeleton(table)
    selection = {}
    batches = list(models.mesh(archive, path, selection=selection))
    models.write(archive, out / 'weapon.bin', [batches])
    weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    # The ring has a shared seam. Bake each distinct mixed influence into
    # one additional matrix per sample so the seam bends with both bones.
    points = np.zeros((len(weights), len(bones)))
    np.add.at(points, (weights['f1'], weights['f2']), weights['f0'])
    vertices = points[sidearms.vertex_order(selection)]
    if not np.allclose(vertices.sum(axis=1), 1):
        raise ValueError('Missing grenade skin weights')
    joint = vertices.argmax(axis=1).astype('u1')
    mixed = vertices.max(axis=1) < 1
    blends, ids = np.unique(vertices[mixed], axis=0, return_inverse=True)
    if len(bones) != 8 or len(blends) != 1:
        raise ValueError('Unexpected grenade rig')
    joint[mixed] = len(bones) + ids
    joint.tofile(out / 'joints.bin')
    ak47.animate(archive, out, bones, pkg, clips, set(joint), combined=True, blends=blends.tolist())


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT / 'build/assets/G400')
