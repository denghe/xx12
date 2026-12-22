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
        elif tag in (26, 70):
            # PlaceObject3 in these timelines adds filter lists after the name.
            assert tag == 26 or b[1] == 1
            offset = 2 if tag == 70 else 1
            flags, depth = b[0], word(b, offset)
            ref, mat = layers.get(depth, (0, (1,1,0,0)))
            if flags & 2:
                ref = word(b, offset+2)
            if flags & 4:
                bits = Bits(b, offset + (4 if flags & 2 else 2))
                mat = bits.matrix()
                assert not any(bits.skew)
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
    # Follow StateNewStyles. Some sections have a single bitmap
    # fill without a preceding 0xffff entry (e.g. the second platform tile).
    while True:
        count = s[p]
        p += 1
        for _ in range(count):
            if s[p] == 0:
                p += 4
                continue
            assert s[p] in range(64,68), (word(s),p)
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
            p = bits.offset()
        bits = Bits(s, p+1+5*s[p])
        fill, line = bits.read(4), bits.read(4)
        while True:
            if bits.read():
                straight = bits.read()
                n = bits.read(4)+2
                if not straight:
                    bits.read(4*n)
                elif bits.read():
                    bits.read(2*n)
                else:
                    bits.read(n+1)
                continue
            flags = bits.read(5)
            if flags & 1:
                bits.coords(2)
            for mask, n in ((2,fill),(4,fill),(8,line)):
                if flags & mask:
                    bits.read(n)
            if not flags or flags & 16:
                break
        if not flags:
            break
        p = bits.offset()
    if layers:
        shapes[word(s)] = layers


def parts(i, frame=0, mat=(1,1,0,0), overrides=None):
    if i in (658,660,1317) or frame == -1:  # collision rectangles
        return
    a, d, x, y = mat
    if i in images:
        img = images[i]
        # Bill's three slide bitmaps use 175% scaling. The projector
        # snaps the two shape edges independently and samples from the left.
        if i in (1153,1172,1183) and a==d==1.75:
            ox,oy = round(x),round(y)
            w,h = round(x+img.width*a)-ox,round(y+img.height*d)-oy
            scaled = Image.new("RGBA",(w,h))
            for row in range(h):
                for col in range(w):
                    scaled.putpixel((col,row),img.getpixel((int(col/a),int(row/d))))
            yield scaled,ox,oy
            return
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


def glyphs(font=46):
    # The embedded Emulogic font uses straight edges on a 2560-unit grid.
    data = next(s for tag, s in outer if tag == 75 and word(s) == font)
    p = 7 + data[4]
    count = word(data, p-2)
    offsets = struct.unpack_from(f"<{count+1}I", data, p)
    for i in range(count):
        code = word(data, p + offsets[-1] + 2*i)
        if not (48 <= code <= 57 if font==47 else 33 <= code <= 90):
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
            cy = (row - (7 if font==47 else 6))*2560
            cuts = [x + (cy-y)*dx/dy for x,y,dx,dy in edges if 0 <= (cy-y)/dy < 1]
            for col in range(8):
                if sum(c < (col + .5)*2560 for c in cuts) % 2:
                    img.paste("white", (col*2, row*2, col*2+2, row*2+2))
        if font==47:
            # DefineFont3 advance values use 1/20 em units.
            advance = word(data,p+offsets[-1]+2*count+6+2*i)//1280
            img = img.crop((0,0,advance,16))
        yield code, img


def geometry():
    # The two invisible symbols are 8x8 rectangles with a top-left pivot.
    for ref in (657,659):
        shape = next(s for t,s in game if t in (2,22,32,83) and word(s)==ref)
        assert Bits(shape,2).coords(4) == (0,160,0,160)

    def rect(i, action, power=1, kind=658):
        label = f"{action}_{power}" if action and power else action
        frame = next(v for l,v in clips[i] if l==label)
        sx,sy,x,y = dict(frame)[kind]
        return '{' + ','.join(f"{n:.3f}f" for n in (x,y,x+8*sx,y+8*sy)) + '}'

    with Path("swf_geometry.h").open("w") as out:
        print("// Generated by extract.py from the inner SWF. Coordinates relative to the sprite pivot.", file=out)
        print("#pragma once", "namespace smc::swf {", "struct Rect { float left,top,right,bottom; };", sep="\n", file=out)
        print("inline constexpr Rect levelExit =",rect(1616,"")+";",file=out)
        for name,ref,label in [("pipeVertical",1615,"vertical"),("pipeHorizontal",1615,"horizontal"),
                               ("shell",1456,"shell_1"),("squidSmall",1351,"smushed"),
                               ("spineBall",1484,"ballStart"),("waveBeam",1239,"wave")]:
            print("inline constexpr Rect",name,"=",rect(ref,label,0)+";",file=out)
        # Ordered like Kind through FlyingFish and Weapon through Bomb.
        for name, ids in [("enemies",[914,1456,1315,1456,1456,1469,1373,1351,1402,1344,1484,1356,1409,1373]),
                          ("shots",[1524,1542,1535,1290,1283,1270,1239,1226])]:
            values = [rect(i,"walkStart" if i==1484 else clips[i][0][0],0,660 if i==1226 else 658) for i in ids]
            print("inline constexpr Rect", name+"[] = {\n    "+",\n    ".join(values)+"\n};",file=out)
        labels = ["normal","weakChargeStart","strongChargeStart","fireStart","weakChargeFireStart","strongChargeFireStart"]
        print("inline constexpr Rect plasma[] = {"+", ".join(rect(1270,l,0) for l in labels)+"};",file=out)
        for name, items in [
            ("standing", [(735,"stand"),(690,"stand"),(1194,"main"),(726,"stand"),(691,"stand"),(1195,"stand")]),
            ("air", [(735,"jump"),(690,"jump"),(1194,"jumpStart"),(726,"jump"),(691,"jump"),(1195,"jump")]),
            ("low", [(735,"crouch",2),(690,"stand"),(1194,"crouch"),(726,"crouch"),(691,"slide"),(1195,"ballStart")]),
            ("bigMario", [(735,"stand",2),(735,"jump",2)])]:
            print("inline constexpr Rect",name+"[] = {"+", ".join(rect(*args) for args in items)+"};",file=out)
        for name,i,action in [("sword",690,"attackStart"),("thrustDown",690,"dwnThrustEnd"),
                              ("thrustUp",690,"upThrustEnd"),("whip",726,"attackEnd"),("lowWhip",726,"crouchAttackEnd")]:
            print("inline constexpr Rect",name+"[] = {"+", ".join(rect(i,action,p,660) for p in (1,2,3))+"};",file=out)
        print("struct Placement { int x,y; bool left; };", file=out)
        for name,root,ids in [("title",1662,[330,201,238,605,142,503]),("selection",656,[330,201,238,605,142,503]),
                              ("names",656,[613,612,611,616,614,615])]:
            placements = dict(clips[root][0][1])
            print("inline constexpr Placement",name+"[] = {",file=out)
            for ref in ids:
                sx,sy,x,y = placements[ref]
                assert abs(sx)==sy==1 and x==int(x) and y==int(y)
                print("    {%d,%d,%s}," % (x,y,str(sx<0).lower()),file=out)
            print("};",file=out)
        print("}",file=out)


def flash_frames(frames):
    # REPL_COLOR columns from the playable AS classes. Each row corresponds
    # to one pState. Simon's first key is 0x00000002, not opaque black.
    inputs = {
        "Mario": ("d82800 7b6601 fc9838", "d82800 7b6601 fc9838", "fcd8a8 d82800 fc9838"),
        "Link": ("8ad901 974e00 ffa044", "b8b8f8 974e00 ffa044", "dc4316 974e00 ffa044"),
        "Bill": ("19398b f83800 ffcec6", "0058f8 f83800 ffcec6", "ff0000 f83800 ffcec6"),
        "Simon": ("- 522100 e79c21", "- 881400 ff9229", "- 000000 de3b3c"),
        "MegaMan": ("000000 0070ec 00e8d8", "000000 0070ec 00e8d8", "000000 e82800 ddab30"),
        "Samus": ("d82800 009400 fc9838", "d82800 009400 fcc4d8", "e40058 00b800 fcc4fc"),
    }
    common = ("00a800 fc9838 ffffff", "d82800 fc9838 ffffff", "000000 c84c0c fcbcb0")
    outputs = {
        "Simon": ("ffe7e7 b70000 f0f000", "ffffff 005d02 00ccff", "cdc3ff 004557 cb3dff"),
        "MegaMan": ("b70000 ff9600 fffea1", "005d02 ff0000 ffffff", "006680 cb3dff cdc3ff")
    }
    starts = {"Mario":(31,62), "Link":(34,60), "Bill":(15,25), "BillLegs":(6,12),
              "BillTorso":(), "Simon":(29,56), "MegaMan":(23,23), "MegaManHead":(8,13),
              "MegaManHairOutline":(), "Samus":(35,70)}
    for name, n, _, (im, dx, dy) in frames:
        if name not in starts:
            continue
        hero = next(h for h in inputs if name.startswith(h))
        power = sum(n>=start for start in starts[name])
        keys = inputs[hero][power].split()
        for phase, colors in enumerate(outputs.get(hero,common),1):
            # Character.flash bumps any colliding output before updClone's
            # sequential BitmapData.threshold replacements.
            replace = {tuple(bytes.fromhex(src+"ff")):tuple((int(dst,16)+(dst in keys)).to_bytes(3,"big"))+(255,)
                       for src,dst in zip(keys,colors.split()) if src!="-"}
            copy = im.copy()
            pixels = im.get_flattened_data() if hasattr(im,"get_flattened_data") else im.getdata()
            copy.putdata([replace.get(pixel,pixel) for pixel in pixels])
            yield name+"Flash"+str(phase), n, "", (copy,dx,dy)


def enemy_effects(frames):
    # Enemy.changeColor matrix columns for the red, green and blue mask
    # pixels in each _flash cel. Enemy.flashWhite preserves source alpha.
    palettes = [((255,150,0),(255,254,161),(183,0,0)),
                ((255,0,0),(255,255,255),(0,134,3)),
                ((0,116,197),(180,197,255),(0,0,0))]
    for name,j,label,(im,x,y) in frames:
        if name not in {"Goomba","Koopa","Piranha","Cheep","Bloopa","Spiney","HammerBro","Lakitu","Bowser"}:
            continue
        if label.endswith("_flash"):
            for i,colors in enumerate(palettes,1):
                table = dict(zip([(255,0,0),(0,255,0),(0,0,255)],colors))
                mapped = im.copy()
                mapped.putdata([(*table[(r,g,b)],a) if a else (0,0,0,0)
                                for r,g,b,a in (im.get_flattened_data() if hasattr(im,"get_flattened_data") else im.getdata())])
                yield name+"Hit"+str(i),j,label,(mapped,x,y)
        else:
            white = Image.new("RGBA",im.size,(255,255,180,255))
            white.putalpha(im.getchannel("A"))
            yield name+"White",j,label,(white,x,y)


def graphics():
    frames = []
    symbols_to_draw = symbols(game)
    symbols_to_draw.update({330:"SelMario", 201:"SelLink", 238:"SelBill", 605:"SelSimon",
                            142:"SelMega", 503:"SelSamus", 28:"Candle", 609:"Triangle",
                            1582:"BarFlame", 649:"HudCoin", 1646:"Portrait", 1649:"Times", 1731:"Logo"})
    for i, name in symbols_to_draw.items():
        if i not in clips or i in (658,660,1317,656,1658,1662,1721,1732):
            continue
        for j, (label, _) in enumerate(clips[i]):
            override = {}
            if i in (142,691):
                # AS removes the head during teleport (parked at x=49).
                override[73] = -1
                for ref, mat in clips[i][j][1]:
                    if ref == 73:
                        frames.append((name+"Anchor", j, "", (Image.new("RGBA",(1,1)), *map(round,mat[2:]))))
            if i == 1194:
                power = int(j >= 15) + int(j >= 25)
                override = {1141: 6*power, 1131: power}
            if value := flatten(i, j, overrides=override):
                frames.append((name, j, label, value))
    geometry()
    for j in (0,2,4):
        im,dx,dy = flatten( next(i for i,name in symbols(game).items() if name=="SamusShot"), j)
        frames.append(("BeamUp",j,"",(im.transpose(Image.Transpose.ROTATE_90),dy,-dx-im.width)))
    frames.append(("Lives",0,"",flatten(655)))
    frames.append(("HudTimes",0,"",flatten(651)))
    # MessageBox.setUpBackground + MessageBoxTitleContainer.setUpText.
    title = flatten(1724)[0]
    w, h = title.width + 2*13 - 2, title.height + 2*10
    panel = Image.new("RGBA",(w+4,h+4))
    for ref,rect in [(1663,(2,2,w+2,h+2)),(1708,(2,0,w+2,2)),(1708,(0,2,2,h+2)),
                     (617,(w+2,2,w+4,h+2)),(617,(2,h+2,w+2,h+4))]:
        data = next(s for t,s in game if t==2 and word(s)==ref)
        bits = Bits(data,2)
        bits.coords(4)
        p = bits.offset()
        assert data[p:p+2] == bytes([1,0])
        panel.paste(tuple(data[p+2:p+5])+(255,),rect)
    corner = flatten(1707)[0]
    for x in (6,w-corner.width):
        for y in (6,h-corner.height):
            panel.alpha_composite(corner,(x,y))
    panel.alpha_composite(title,(13,10))
    frames.append(("TitlePanel",0,"",(panel,-panel.width//2,-panel.height//2)))
    for i in (34,143,202,239,331,606):
        frames.append(("Island", [34,143,202,239,331,606].index(i), "", flatten(i)))
    frames.extend([("Title",0,"",flatten(1660)), ("Clouds",0,"",flatten(13)),
                   ("Clouds",1,"",flatten(14)), ("Pixel",0,"",(Image.new("RGBA",(1,1),"white"),0,0))])
    for code, img in glyphs():
        frames.append(("Font",code,"",(img,0,0)))
    for code, img in glyphs(47):
        frames.append(("ScoreFont",code-48,"",(img,0,0)))
    atlas = Image.new("RGBA",(2048,4096))
    x = y = height = 0
    packed = {}
    with (assets/"frames.txt").open("w") as f:
        ordered = sorted(frames, key=lambda v: -v[-1][0].height)
        ordered.extend(flash_frames(ordered.copy()))
        ordered.extend(enemy_effects(frames))
        for name, j, label, (im,dx,dy) in ordered:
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

