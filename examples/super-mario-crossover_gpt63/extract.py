"""Rebuild the native resources from the supplied 2010 SWF. Requires Pillow and FFmpeg."""
from pathlib import Path
import os
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
import zlib
from PIL import Image

os.chdir(Path(__file__).resolve().parent)
assets = Path("assets")
assets.mkdir(exist_ok=True)


def word(s, pos=0):
    return struct.unpack_from("<H", s, pos)[0]


def tags(data, pos=0):
    while pos < len(data):
        n = word(data, pos)
        pos += 2
        length = n & 63
        if length == 63:
            length = struct.unpack_from("<I", data, pos)[0]
            pos += 4
        yield n >> 6, data[pos:pos+length]
        pos += length


def movie(data):
    assert data[:3] == b"CWS"
    data = zlib.decompress(data[8:])
    return list(tags(data, (5 + (data[0] >> 3)*4 + 7)//8 + 4))


def symbols(movie):
    result = {}
    for tag, data in movie:
        if tag == 76:
            p = 2
            for _ in range(word(data)):
                end = data.index(0, p+2)
                result[word(data, p)] = data[p+2:end].decode().split(".")[-1]
                p = end+1
    return result


outer = movie(Path("super-mario-crossover.swf").read_bytes())
levels, inner = [s[6:] for tag, s in outer if tag == 87]
game = movie(inner)


def audio():
    names = symbols(outer)
    rc = ['1 RCDATA "assets/atlas.png"', '2 RCDATA "assets/frames.txt"',
          '3 RCDATA "assets/levels.txt"', '1 ICON "assets/game.ico"']
    for tag, s in outer:
        if tag != 14:
            continue
        i = word(s)
        path = assets / (names[i][:-3] + ".opus")
        # Present one DefineSound at a time to the SWF demuxer for ADPCM and PCM.
        if s[2] >> 4 == 2:
            fmt, data = "mp3", s[9:]
        else:
            body = bytes.fromhex("0800003c0100") + struct.pack("<HI", 14*64+63, len(s)) + s + bytes(2)
            fmt, data = "swf", b"FWS\n" + struct.pack("<I", len(body)+8) + body
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", fmt, "-i", "pipe:0",
                        "-c:a", "libopus", "-b:a", "24k", "-vbr", "off", str(path)],
                       input=data, check=True)
        rc.append(f'{i} RCDATA "{path.as_posix()}"')
    Path("resources.rc").write_text("\n".join(rc) + "\n")


class Bits:
    def __init__(self, data, offset):
        self.data, self.pos = data, offset*8

    def read(self, count=1, signed=False):
        x = 0
        for _ in range(count):
            x = x*2 + (self.data[self.pos//8] >> (7-self.pos%8) & 1)
            self.pos += 1
        if signed and count and x >= 1 << (count-1):
            x -= 1 << count
        return x

    def offset(self):
        return (self.pos+7)//8

    def coords(self, size):
        n = self.read(5)
        return tuple(self.read(n, True) for _ in range(size))

    def matrix(self):
        a, d = self.coords(2) if self.read() else (65536, 65536)
        self.skew = self.coords(2) if self.read() else (0, 0)
        x, y = self.coords(2)
        return a/65536, d/65536, x/20, y/20


def bitmap(s, alpha):
    i, fmt, w, h = struct.unpack_from("<HBHH", s)
    if fmt == 5:
        return Image.frombytes("RGBA", (w,h), zlib.decompress(s[7:]), "raw", "ARGB")
    n = s[7]+1
    raw = zlib.decompress(s[8:])
    stride = 4 if alpha else 3
    palette = [raw[p:p+stride] + (b"" if alpha else b"\xff") for p in range(0,n*stride,stride)]
    indices = raw[n*stride:]
    pixels = b"".join(palette[indices[y*((w+3)//4*4)+x]] for y in range(h) for x in range(w))
    return Image.frombytes("RGBA", (w,h), pixels)


def timeline(s):
    layers, frames, label = {}, [], ""
    for tag, b in tags(s, 4):
        if tag == 43:
            label = b.rstrip(b"\0").decode()
        elif tag == 28:
            layers.pop(word(b), None)
        elif tag == 26:
            flags, depth = b[0], word(b, 1)
            ref, mat = layers.get(depth, (0, (1,1,0,0)))
            if flags & 2:
                ref = word(b, 3)
            if flags & 4:
                mat = Bits(b, 5 if flags & 2 else 3).matrix()
            layers[depth] = ref, mat
        elif tag == 1:
            frames.append((label, [layers[k] for k in sorted(layers)]))
            label = ""
    return frames


images = {word(s): bitmap(s, tag == 36) for tag,s in game if tag in (20,36)}
clips = {word(s): timeline(s) for tag,s in game if tag == 39}
shapes = {}
for tag, s in game:
    if tag not in (2,22):
        continue
    bits = Bits(s, 2)
    bits.coords(4)
    p = bits.offset()
    layers = []
    while p != -1:
        for _ in range(s[p]):
            p += 1
            if s[p] == 0:
                p += 3
                continue
            if s[p] not in range(64,68):
                break
            ref = word(s, p+1)
            bits = Bits(s, p+3)
            a, d, x, y = bits.matrix()
            if ref in images:
                if abs(a)+abs(d) < .1 and bits.skew[0]:
                    im = images[ref]
                    d, a = (v/65536 for v in bits.skew)
                    ref = -ref
                    images[ref] = im.transpose(Image.Transpose.TRANSPOSE)
                layers.append((ref, (a/20,d/20,x,y)))
            p = bits.offset()-1
        # DefineShape2 uses new fill styles for each additional bitmap.
        p = s.find(bytes.fromhex("0243ffff"), p+1)
    if layers:
        shapes[word(s)] = layers


def parts(i, frame=0, mat=(1,1,0,0), overrides=None):
    if i in (658,660,1317):  # collision rectangles
        return
    a, d, x, y = mat
    if i in images:
        img = images[i]
        w, h = round(img.width*abs(a)), round(img.height*abs(d))
        if w and h:
            img = img.resize((w,h), Image.Resampling.NEAREST)
            if a < 0:
                img = img.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                x -= w
            if d < 0:
                img = img.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                y -= h
            yield img, round(x), round(y)
        return
    layers = clips[i][frame][1] if i in clips else shapes.get(i, [])
    if i == 1194:
        visible = (1131,) if frame in (8,23,33) else (1141,1152) if frame in (0,15,25) else ()
        layers = [v for v in layers if v[0] not in (1131,1141,1152) or v[0] in visible]
    for ref, (sx,sy,dx,dy) in layers:
        yield from parts(ref, (overrides or {}).get(ref,0), (a*sx,d*sy,x+a*dx,y+d*dy), overrides)


def flatten(*args, **kwargs):
    pieces = list(parts(*args, **kwargs))
    if not pieces:
        return
    x, y = min(p[1] for p in pieces), min(p[2] for p in pieces)
    w = max(px+im.width for im,px,py in pieces)-x
    h = max(py+im.height for im,px,py in pieces)-y
    im = Image.new("RGBA", (w,h))
    for part, px, py in pieces:
        im.alpha_composite(part, (px-x,py-y))
    return im, x, y


def glyphs():
    # The embedded Emulogic font uses straight edges on a 2560-unit grid.
    data = next(s for tag, s in outer if tag == 75 and word(s) == 46)
    p = 7 + data[4]
    count = word(data, p-2)
    offsets = struct.unpack_from(f"<{count+1}I", data, p)
    for i in range(count):
        code = word(data, p + offsets[-1] + 2*i)
        if not 33 <= code <= 90:
            continue
        b = Bits(data, p + offsets[i])
        fill, line = b.read(4), b.read(4)
        x = y = 0
        edges = []
        while True:
            if b.read():
                straight = b.read()
                size = b.read(4) + 2
                assert straight
                dx = dy = 0
                if b.read():
                    dx, dy = b.read(size, True), b.read(size, True)
                elif b.read():
                    dy = b.read(size, True)
                else:
                    dx = b.read(size, True)
                if dy:
                    edges.append((x, y, dx, dy))
                x, y = x + dx, y + dy
            else:
                flags = b.read(5)
                if not flags:
                    break
                if flags & 1:
                    x, y = b.coords(2)
                for mask, n in [(2, fill), (4, fill), (8, line)]:
                    if flags & mask:
                        b.read(n)
        img = Image.new("RGBA", (16, 16))
        for row in range(8):
            cy = (row - 6)*2560
            cuts = [x + (cy-y)*dx/dy for x,y,dx,dy in edges if 0 <= (cy-y)/dy < 1]
            for col in range(8):
                if sum(c < (col + .5)*2560 for c in cuts) % 2:
                    img.paste("white", (col*2, row*2, col*2+2, row*2+2))
        yield code, img


def graphics():
    frames = []
    for i, name in symbols(game).items():
        if i not in clips or i in (658,660,1317,656,1658,1662,1721,1731,1732):
            continue
        for j, (label, _) in enumerate(clips[i]):
            override = {}
            if i == 691 and j >= 23:
                override[73] = 13
            if i == 1194:
                power = int(j >= 15) + int(j >= 25)
                override = {1141: 6*power, 1131: power}
            if value := flatten(i, j, overrides=override):
                frames.append((name, j, label, value))
    for power in range(3):
        for j in range(8):
            override = {1141: power*6+(j%3+2 if j < 6 else 0), 1152: 5+j if j < 6 else j-5}
            frames.append(("BillRun", power*8+j, "", flatten(1194, [0,15,25][power], overrides=override)))
        if power == 1:
            for j in range(23):
                frames.append(("Helmet", j, "", flatten(691, j, overrides={73:8})))
    for i in (34,143,202,239,331,606):
        frames.append(("Island", [34,143,202,239,331,606].index(i), "", flatten(i)))
    frames.extend([("Title",0,"",flatten(1660)), ("Clouds",0,"",flatten(13)),
                   ("Clouds",1,"",flatten(14)), ("Pixel",0,"",(Image.new("RGBA",(1,1),"white"),0,0))])
    for code, img in glyphs():
        frames.append(("Font",code,"",(img,0,0)))
    atlas = Image.new("RGBA",(2048,2048))
    x = y = height = 0
    packed = {}
    with (assets/"frames.txt").open("w") as f:
        for name, j, label, (im,dx,dy) in sorted(frames, key=lambda v: -v[-1][0].height):
            key = im.size, im.tobytes()
            if key not in packed:
                if x+im.width > atlas.width:
                    x, y, height = 0, y+height+1, 0
                assert y+im.height <= atlas.height
                packed[key] = x, y
                atlas.paste(im,(x,y))
                x += im.width+1
                height = max(height,im.height)
            print(name,j,label or "-",*packed[key],*im.size,dx,dy,file=f)
    atlas.crop((0,0,atlas.width,y+height)).save(assets/"atlas.png")
    icon = flatten(735,6)[0].resize((64,64),Image.Resampling.NEAREST)
    icon.save(assets/"game.ico")


def maps():
    with (assets/"levels.txt").open("w") as f:
        for level in ET.fromstring(levels):
            if level.get("ID") == "test":
                continue
            for area in level:
                tiles = [r.split(",") for r in area.findtext("MAP").split("],")]
                items = [r.split(",") for r in area.findtext("PICKUPS").split("],")]
                width = len(tiles[0])
                assert len(tiles) == len(items) == 15
                assert all(len(r) == width for r in tiles+items)
                print(level.get("ID"), area.get("ID"), level.get("TIME"), area.findtext("BACKGROUND"),
                      area.findtext("MUSIC"), width, file=f)
                for cells in (tiles, items):
                    for y, row in enumerate(cells):
                        for x, cell in enumerate(row):
                            if cell != "0":
                                print(y*width+x,cell,file=f)
                    print(-1,file=f)


if __name__ == "__main__":
    graphics()
    maps()
    if "--graphics-only" not in sys.argv:
        audio()

