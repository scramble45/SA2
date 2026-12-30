"""Rasterize a local HUD typeface into a portable alpha atlas and advances."""
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

font = ImageFont.truetype(os.environ.get('SA2_FONT','DejaVuSansCondensed-Bold.ttf'), 44)
atlas = Image.new('L', (1024, 384))
draw = ImageDraw.Draw(atlas)
widths = []
for i in range(96):
    ch=chr(i+32)
    draw.text((64*(i%16)+3, 64*(i//16)+47), ch, font=font, anchor='ls', fill=255)
    widths.append(round(font.getlength(ch)))
out=Path('build/assets/hud.bin')
out.parent.mkdir(exist_ok=True, parents=True)
out.write_bytes(bytes(widths)+atlas.tobytes())
