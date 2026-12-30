"""Bake rifle, pistol and knife decal material instances from the supplied UE3 packages."""
from pathlib import Path
import numpy as np
from PIL import Image

if __package__:
    from . import level, loadout_audio, models, ui
else:
    import level, loadout_audio, models, ui


def bake(bank, index, kind):
    def params(key):
        return {v['ParameterName']: v['ParameterValue']
                for v in loadout_audio.tagged(bank, index, key+'ParameterValues', array=True)}

    textures = params('Texture')
    values = params('Scalar')

    def image(key):
        name = bank.exports[textures[key]].name
        return np.asarray(ui.texture(bank, name).convert('RGBA'), dtype=float)/255

    rgba = image(kind)
    rgb = rgba[:, :, :3]
    if kind == 'Rubber':
        # Store the complement for GL_ZERO, GL_ONE_MINUS_SRC_COLOR.
        rgb[:] = 1 - np.clip((rgb + values['Add']) * image('Black')[:, :, :3], 0, 1)
    elif kind == 'Glass':
        rgba[:, :, 3] = rgb[:, :, 0] * values['Alpha_Intensity']
        rgb *= values['Intensity']
    else:
        grey = rgb @ np.array([.3, .59, .11])
        rgb += (grey[:, :, None] - rgb) * values.get('Desaturation', 0)
        rgb *= values.get('Intensity', values.get('Multiply', 1))
        rgba[:, :, 3] = rgba[:, :, 3] >= 1/3
    return Image.fromarray(np.rint(np.clip(rgba, 0, 1)*255).astype('u1'))


def build():
    out = Path('build/assets/weapon-fx')
    out.mkdir(parents=True, exist_ok=True)
    info = level.Package(next(models.SOURCE.rglob('ImpactInfos.upk')))
    bank = level.Package(next(models.SOURCE.rglob('Weapon_FX_01.upk')))
    indices = {bank.path(i): i for i, e in bank.exports.items() if e.kind == 'MaterialInstanceConstant'}
    def rows(index):
        for p in loadout_audio.tagged(info, index, 'ImpactEffects', array=True):
            names = [info.path(i) for i, in level._array(p['DecalMaterials'], 'i')]
            if names:
                if index == 8:
                    assert (p['DecalWidth'], p['DecalHeight']) == (24, 5)
                else:
                    assert p['DecalWidth'] == p['DecalHeight']
                yield p['MaterialType'], p['DecalWidth'], names

    sets = list(rows(2))
    assert sets == list(rows(9))
    lines = []
    for kind, width, names in sets:
        for name in names:
            image = bake(bank, indices[name], kind)
            ui.save(out, 'bullet-'+str(len(lines)), image)
            lines.append(f'{kind} {width:g}')
    if len(lines) != 29:
        raise ValueError('Unexpected bullet decal set')
    (out/'bullets.txt').write_text('\n'.join(lines)+'\n', encoding='ascii')

    decals = {bank.path(i): i for i, e in bank.exports.items() if e.kind == 'DecalMaterial'}
    saved = {}
    lines = []
    for kind, width, names in rows(8):
        for name in names:
            if name not in saved:
                if kind == 'Glass':
                    image = bake(bank, indices[name], kind)
                else:
                    sample, = [i for i, e in bank.exports.items()
                               if e.outer == decals[name] and e.kind == 'MaterialExpressionTextureSample']
                    tex = bank.properties(sample)[0]['Texture']
                    image = ui.texture(bank, bank.exports[tex].name)
                saved[name] = len(saved)
                ui.save(out, 'knife-'+str(saved[name]), image)
            lines.append(f'{kind} {saved[name]}')
    assert len(saved) == 7
    (out/'knife.txt').write_text('\n'.join(lines)+'\n', encoding='ascii')


if __name__ == '__main__':
    build()
