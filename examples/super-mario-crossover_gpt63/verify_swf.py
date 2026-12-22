"""Check atlas pixels and pivots against independently rendered FFDec sprite PNGs."""
from pathlib import Path
import sys
from PIL import Image

reference = Path(sys.argv[1]).resolve()
import extract as swf  # changes cwd to the project

# FFDec pads all PNGs in a timeline to the same symbol bounds. The pair
# below is the pivot in that canvas, constant across all of its frames.
symbols = {
    28: ("Candle",12,32), 73: ("MegaManHead",18,26), 142: ("SelMega",28,64),
    201: ("SelLink",16,56), 238: ("SelBill",29,90), 330: ("SelMario",18,64),
    503: ("SelSamus",27,78), 605: ("SelSimon",48,62), 609: ("Triangle",16,16),
    649: ("HudCoin",5,8), 1141: ("BillLegs",20,0), 1152: ("BillTorso",16,50),
    1503: ("Platform",64,0), 1512: ("FlyingCoin",8,14),
    690: ("Link",19,56), 691: ("MegaMan",28,64), 726: ("Simon",48,62),
    735: ("Mario",27,64), 1195: ("Samus",27,78), 1131: ("Bill",34,32),
    1582: ("BarFlame",8,8), 1646: ("Portrait",25,34),
}
atlas = Image.open("assets/atlas.png").convert("RGBA")
frames = {}
for line in Path("assets/frames.txt").read_text().splitlines():
    name, n, label, *fields = line.split()
    frames[name,int(n)] = tuple(map(int,fields))


def composite(dst, name, frame, x, y):
    if (name,frame) not in frames:
        return
    u,v,w,h,dx,dy = frames[name,frame]
    dst.alpha_composite(atlas.crop((u,v,u+w,v+h)),(x+dx,y+dy))


checked = visible = 0
for symbol,(name,x,y) in symbols.items():
    folder = next(p for p in reference.glob("DefineSprite_*") if int(p.name.split("_")[1])==symbol)
    for j,(label,layers) in enumerate(swf.clips[symbol]):
        path = folder/f"{j+1}.png"
        expected = Image.open(path).convert("RGBA")
        actual = Image.new("RGBA",expected.size)
        if symbol in (690,691,726,735,1195):
            # FFDec also renders the HRect and ARect debug layers behind the
            # sprites. Remove just their red/blue fills and antialiased overlap.
            pixels = expected.load()
            for py in range(expected.height):
                for px in range(expected.width):
                    rgba = pixels[px,py]
                    if rgba[:3] in ((255,0,0),(0,0,255)) or rgba==(97,0,158,184):
                        pixels[px,py] = (0,0,0,0)
        composite(actual,name,(8,23,33)[j] if symbol==1131 else j,x,y)
        if symbol in (142,691):
            # FFDec runs the nested timeline without ActionScript. Recompose
            # it here to verify the anchor, including the parked teleport head.
            anchor = frames.get((name+"Anchor",j))
            if anchor:
                composite(actual,"MegaManHead",j%len(swf.clips[73]),x+anchor[4],y+anchor[5])
        if expected.tobytes()!=actual.tobytes():
            raise AssertionError(f"{symbol} {name} frame {j+1} ({label}): {path}")
        checked += 1
        visible += int(bool(expected.getbbox()))
print(f"OK: {len(symbols)} symbols, {checked} frames ({visible} nonempty), exact RGBA and registration")

