"""Convert the original scope normal and coating masks for the optical glass shader."""
from struct import Struct

import numpy as np

if __package__:
    from . import models, warehouse
else:
    import models, warehouse


HEADER = Struct('<4sII')


def build(content=models.SOURCE, out=models.ROOT/'build/assets/optic-glass.bin'):
    lib = warehouse.Library(content)
    normal = 'Parent_Texture.Lens_N'
    mask = 'Parent_Texture.Scope_Mask'
    package, index = lib.lookup(normal)
    props = package.properties(index)[0]
    if (props.get('CompressionSettings') != 'TC_Normalmap' or props.get('Format') != 'PF_DXT1'
            or props.get('SRGB', True)
            or any(props.get(key) != -1 for key in ('UnpackMin', 'UnpackMin[1]', 'UnpackMin[2]'))):
        raise ValueError('Unexpected scope normal format')
    normal_image = lib.pixels(normal, 2048)
    mask_image = lib.pixels(mask, 2048)
    width, height = normal_image.size
    if mask_image.size != normal_image.size or (width, height) != (props['SizeX'], props['SizeY']):
        raise ValueError('Mismatched scope textures')

    # DXT1 stores signed tangent XYZ in RGB, unlike the DXT5 weapon maps.
    # Correct the length after block decompression. U and V both increase
    # along the corresponding texture axes, with no green-channel inversion.
    xyz = np.asarray(normal_image, dtype=np.float32)[:, :, :3] / 127.5 - 1
    if np.any(xyz[:, :, 2] <= 0):
        raise ValueError('Scope normals must face the positive tangent-space hemisphere')
    xyz /= np.linalg.norm(xyz, axis=2, keepdims=True)
    packed = np.empty((height, width, 4), dtype='u1')
    packed[:, :, :2] = np.rint((xyz[:, :, :2] + 1) * 127.5)
    # Preserve raw centre and edge coverage, independent of the material tint.
    packed[:, :, 2:] = np.asarray(mask_image)[:, :, (0, 2)]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(HEADER.pack(b'OGL1', width, height) + packed.tobytes())


if __name__ == '__main__':
    build()
