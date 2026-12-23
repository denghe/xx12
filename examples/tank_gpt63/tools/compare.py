"""Compare the AS2 replay to tank_tests' trace and native SDR backbuffer captures."""
from pathlib import Path
from PIL import Image, ImageChops
import sys

reference, native = map(Path,sys.argv[1:])
expected = {}
for line in (reference/'frames.log').read_text().splitlines():
    if not line.startswith('state '):
        continue
    data, sounds = line.split()[1].split('|')
    row = data.split(',')
    values = {'undefined':0,'false':0,'true':1}
    selected = row[:2]+row[8:]
    expected[int(row[0])] = ([float(values.get(v,v)) for v in selected],sounds)
trace = (native/'states.csv').read_text().splitlines()
assert len(trace)==len(expected)==1800
events = 0
for i,line in enumerate(trace,1):
    data,sounds = line.split('|')
    actual = list(map(float,data.split(','))),sounds
    assert expected[i] == actual, (i,expected[i],actual)
    if sounds:
        events += len(sounds.split(','))
print(f'1800 frames: all 24 trace columns and {events} sound events match')
images = sorted(reference.glob('frame*.png'),key=lambda p:int(p.stem[5:]))
assert len(images)==58
exact = changed = above = worst = 0
for path in images:
    ref = Image.open(path).convert('RGB')
    port = Image.open(native/path.name).convert('RGB')
    # Win32 can impose a minimum caption width above 320 at high DPI. Only
    # remove the black pillarboxes; never resample or align game pixels.
    assert ref.size==(320,240) and port.height==240 and port.width>=320
    left = (port.width-320)//2
    port = port.crop((left,0,left+320,240))
    diff = ImageChops.difference(ref,port)
    errors = [max(pixel) for pixel in (diff.get_flattened_data() if hasattr(diff,'get_flattened_data') else diff.getdata())]
    count, significant = sum(n>0 for n in errors),sum(n>8 for n in errors)
    changed += count
    above += significant
    exact += count==0
    worst = max(worst,max(errors))
    print(f'{path.stem:10} changed={count:5}  >8={significant:5}'
          f'  mean_max_channel={sum(errors)/len(errors):.4f}  bounds={diff.getbbox()}')
    diff.point(lambda x:min(255,x*4)).save(native/('diff_'+path.name))
print(f'{exact}/{len(images)} identical; {changed}/{320*240*len(images)} different pixels; {above} above 8; peak {worst}')
