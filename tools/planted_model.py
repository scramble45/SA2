"""Export the visible standard planted objective and its original timer glyphs."""
from pathlib import Path

if __package__:
    from . import models, warehouse
else:
    import models, warehouse


def build(content, out):
    lib = warehouse.Library(content)
    weapon, proj = lib.lookup('SA2Weapon_C4Base.Projectiles.SA2WeapC4_Base_Proj')
    component = weapon.properties(proj)[0]['C4Mesh']
    mesh = weapon.path(weapon.properties(component)[0]['StaticMesh'])
    if mesh != 'C4.C4_Pivot':
        raise ValueError('Unexpected planted objective ' + mesh)
    parts = sorted(warehouse.geometry(*lib.lookup(mesh)), key=lambda x: x[1])
    if [s for _, s, _ in parts] != list(range(4)) or parts[3][0] != 'C4.C4_Lcd_mat':
        raise ValueError('Unexpected objective material slots')
    images = {}
    batches = []
    for mat, slot, vertices in parts:
        if slot == 3:
            images[mat] = lib.pixels('Parent_C4.TimeUI_D', 256)
            if images[mat].size != (256, 256):
                raise ValueError('Unexpected display size')
        else:
            images[mat] = lib.pixels(lib.diffuse(mat), 4096)
        batches.append((mat, vertices[:, :8]))
    out.mkdir(parents=True, exist_ok=True)
    models.write(None, out / 'planted.bin', [batches], images)
    with lib.pixels('Parent_C4.TimeNo_D_01', 256) as sheet:
        if sheet.size != (32, 256):
            raise ValueError('Unexpected timer glyphs')
        (out / 'digits.rgb').write_bytes(sheet.convert('RGB').tobytes())


if __name__ == '__main__':
    build(models.SOURCE, Path('build/assets/C4'))
