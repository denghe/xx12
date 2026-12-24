"""Generate the compact BMFont atlases used by the Robokill frontend.

The three original fonts live inside robokill.swf. Export them first with:

    java -jar ffdec.jar -export font <font_dir> examples/robokill_gpt63/robokill.swf

Then run:

    python examples/robokill_gpt63/tools/generate_ui_fonts.py <font_dir> \
        examples/robokill_gpt63/assets/fonts

SFChromeFenders.fnt is used for story/typewriter text and "Unregistered".
TitleItalic.fnt is SF Chrome Fenders with the synthetic oblique used by the
original title buttons (FFDec's SFC.ttf export has wider, overlapping advances).
Pixelation.fnt is the original Pixelation-34 bitmap font, rasterized at 28px
(4x its in-game size 7) so HUD digits stay blocky and crisp at any window scale.
"""
import struct
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


def make_font(ttf: Path, out_base: Path, size: int, font_name: str, shear: float = 0.0) -> None:
    font = ImageFont.truetype(str(ttf), size)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent
    pad = 2
    atlas_w = 1024
    x = y = pad
    row_h = 0
    rendered = []
    for code in range(32, 127):
        ch = chr(code)
        adv = int(round(font.getlength(ch)))
        if ch == ' ':
            rendered.append((code, None, adv, 0, 0, None))
            continue
        if shear:
            canvas = size * 8
            ox = oy = size * 3
            tmp = Image.new('L', (canvas, canvas), 0)
            ImageDraw.Draw(tmp).text((ox, oy), ch, font=font, fill=255)
            pivot = oy + ascent
            tmp = tmp.transform(tmp.size, Image.AFFINE,
                                (1, shear, -shear * pivot, 0, 1, 0), resample=Image.BICUBIC)
        else:
            canvas = size * 4
            ox = oy = size
            tmp = Image.new('L', (canvas, canvas), 0)
            ImageDraw.Draw(tmp).text((ox, oy), ch, font=font, fill=255)
        bb = tmp.getbbox()
        if not bb:
            rendered.append((code, None, adv, 0, 0, None))
            continue
        glyph = tmp.crop(bb)
        w, h = glyph.size
        if x + w + pad > atlas_w:
            x = pad
            y += row_h + pad
            row_h = 0
        rendered.append((code, (x, y, w, h), adv, bb[0] - ox, bb[1] - oy, glyph))
        x += w + pad
        row_h = max(row_h, h)

    atlas_h = y + row_h + pad
    atlas = Image.new('RGBA', (atlas_w, atlas_h), (255, 255, 255, 0))
    chars = []
    for code, rect, adv, xoff, yoff, glyph in rendered:
        if rect is None:
            chars.append((code, 0, 0, 1, 1, 0, 0, adv, 0, 0))
            continue
        gx, gy, w, h = rect
        image = Image.new('RGBA', (w, h), (255, 255, 255, 0))
        image.putalpha(glyph)
        atlas.paste(image, (gx, gy))
        chars.append((code, gx, gy, w, h, xoff, yoff, adv, 0, 0))

    tex_name = out_base.stem + '_0.png'
    atlas.save(out_base.parent / tex_name)

    # Binary BMFont v3, matching xx::BMFont's parser (block 4 has no count field).
    blocks = bytearray(b'BMF\x03')
    info = struct.pack('<hBBHBBBBBBBB', size, 3, 0, 100, 1, 1, 1, 1, 1, 1, 1, 0) + font_name.encode('ascii') + b'\0'
    blocks += struct.pack('<BI', 1, len(info)) + info
    common = struct.pack('<HHHHHBBBBB', line_h, ascent, atlas_w, atlas_h, 1, 0, 0, 0, 0, 0)
    blocks += struct.pack('<BI', 2, len(common)) + common
    pages = tex_name.encode('ascii') + b'\0'
    blocks += struct.pack('<BI', 3, len(pages)) + pages
    cblock = b''.join(struct.pack('<I HHHH hhh BB', *c) for c in chars)
    blocks += struct.pack('<BI', 4, len(cblock)) + cblock
    out_base.with_suffix('.fnt').write_bytes(blocks)
    print(f'{out_base.name}: {size}px, atlas {atlas.size}, line {line_h}, {len(chars)} glyphs')


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit('usage: generate_ui_fonts.py <ffdec-font-dir> <out-dir>')
    fonts = Path(sys.argv[1])
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    chrome = fonts / '500_Main_mainFont_SF Chrome Fenders.ttf'
    make_font(chrome, out / 'SFChromeFenders', 40, 'SF Chrome Fenders')
    make_font(chrome, out / 'TitleItalic', 48, 'SF Chrome Fenders', shear=0.24)
    pixelation = fonts / '488_Main_pixelation_Pixelation-34.ttf'
    make_font(pixelation, out / 'Pixelation', 28, 'Pixelation-34')


if __name__ == '__main__':
    main()
