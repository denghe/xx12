"""Generate the compact BMFont atlases used by the Robokill frontend.

The three original fonts live inside robokill.swf. Export them first with:

    java -jar ffdec.jar -export font <font_dir> examples/robokill_gpt63/robokill.swf

Then run:

    python examples/robokill_gpt63/tools/generate_ui_fonts.py <font_dir> \
        examples/robokill_gpt63/assets/fonts

To refresh the Chinese glyphs in either the exported or checked-in atlases:

    python examples/robokill_gpt63/tools/generate_ui_fonts.py --zh C:/Windows/Fonts/NotoSansSC-VF.ttf

The Chinese glyphs are rasterized from Noto Sans SC (SIL Open Font License).
The game needs only the resulting atlases, not the system font or Python.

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


def add_chinese(base: Path, ttf: str, chars: list[str], italic: bool) -> None:
    # Reuse the ASCII glyphs and metrics so updating a translation needs no SWF export.
    fnt = base.with_suffix('.fnt')
    data = bytearray(fnt.read_bytes())
    offsets = {}
    pos = 4
    while pos < len(data):
        block, length = struct.unpack_from('<BI', data, pos)
        offsets[block] = pos + 5
        pos += 5 + length
    size, = struct.unpack_from('<h', data, offsets[1])
    line_h, _, width = struct.unpack_from('<HHH', data, offsets[2])
    record = struct.Struct('<I HHHH hhh BB')
    ascii_chars = [r for r in record.iter_unpack(data[offsets[4]:]) if r[0] < 128]
    top = max(r[2] + r[4] for r in ascii_chars) + 2
    png = base.with_name(base.name + '_0.png')
    font = ImageFont.truetype(ttf, round(size * .90))
    font.set_variation_by_axes([850 if italic else 550])
    shear = .16 if italic else 0
    cell = size + 10
    cols = width // cell
    atlas = Image.new('L', (width, top + (len(chars) + cols - 1) // cols * cell))
    with Image.open(png) as old:
        atlas.paste(old.getchannel('A').crop((0, 0, width, top)))
    _, y1, _, y2 = font.getbbox('中')
    origin_y = (line_h - y1 - y2) // 2
    records = bytearray(b''.join(record.pack(*r) for r in ascii_chars))
    for i, ch in enumerate(chars):
        glyph = Image.new('L', (cell, cell))
        ImageDraw.Draw(glyph).text((5, 5 + origin_y), ch, font=font, fill=255)
        if shear:
            glyph = glyph.transform(glyph.size, Image.AFFINE, (1, shear, -shear * cell / 2, 0, 1, 0),
                                    resample=Image.BICUBIC)
        box = glyph.getbbox()
        if not box or min(box[:2]) == 0 or max(box[2:]) == cell:
            raise ValueError(f'Missing or clipped glyph {ch}')
        x, y = i % cols * cell, top + i // cols * cell
        atlas.paste(glyph, (x, y))
        left, upper, right, lower = box
        records += record.pack(ord(ch), x + left, y + upper, right - left, lower - upper,
                               left - 5, upper - 5, round(font.getlength(ch)), 0, 0)
    image = Image.new('RGBA', atlas.size, (255, 255, 255, 0))
    image.putalpha(atlas)
    image.save(png, optimize=True)
    struct.pack_into('<H', data, offsets[2] + 6, atlas.height)
    struct.pack_into('<I', data, offsets[4] - 4, len(records))
    fnt.write_bytes(data[:offsets[4]] + records)
    print(f'{base.name}: {atlas.size}, {len(chars)} Chinese glyphs')


def main() -> None:
    if len(sys.argv) == 3 and sys.argv[1] == '--zh':
        root = Path(__file__).resolve().parents[1]
        chars = sorted({ch for pattern in ('*.cpp', '*.h') for path in root.glob(pattern)
                        for ch in path.read_text(encoding='utf-8') if ord(ch) >= 128})
        for name in ('SFChromeFenders', 'TitleItalic'):
            add_chinese(root / 'assets/fonts' / name, sys.argv[2], chars, name == 'TitleItalic')
        return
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
