"""Compare all captured 3840x2160 states and RGB samples; report random AI differences too."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

waves='--waves' in sys.argv
fields=('root checkpoint goal cameraX count' if waves else 'root cameraX cameraY checkpoint goal playerX playerY pose health enemyX enemyY enemyHP enemyPose combo rage facing body speedX speedY').split()
def states(path,filename='state.txt'):
    result={}
    for line in (path/filename).read_text().splitlines():
        key,data=line.split()
        values=data.split(',')
        assert len(values)==(1 if waves and key=='f11' else len(fields)) and key not in result
        result[key]=[None if x=='undefined' else float(x) for x in values]
    return result

def different(a,b):
    if a is None or b is None: return a!=b
    return abs(a-b)>1e-5

original,native=map(Path,sys.argv[1:3])
ref,game=states(original),states(native,'waves.txt' if waves else 'state.txt')
assert ref.keys()==game.keys() and len(ref)==(12 if waves else 28)
size=(3840,2160)
half=(1920,1080)
errors=[]
print('frame  RGB MAE   pixels>25  state mismatches (Flash -> C++)')
for key in sorted(ref,key=lambda k:int(k[1:])):
    a=Image.open(original/(key+'.png')).convert('RGB')
    name='wave'+key[1:] if waves else key
    b=Image.open(native/(name+'.png'))
    assert a.size==size and b.size==size, f'Expected 3840x2160 frames, got {a.size} and {b.size}'
    b=b.convert('RGB')
    pair=Image.new('RGB',(size[0],half[1]))
    pair.paste(a.resize(half,Image.Resampling.LANCZOS),(0,0))
    pair.paste(b.resize(half,Image.Resampling.LANCZOS),(half[0],0))
    pair.save(native/(name+'-pair.png'))
    delta=np.abs(np.asarray(a,dtype=np.int16)-np.asarray(b,dtype=np.int16))
    errors.append(delta.mean())
    diff=[f'{field}:{x}->{y}' for field,x,y in zip(fields,ref[key],game[key]) if different(x,y)]
    print(f'{key:6} {errors[-1]:7.3f}     {(delta.max(axis=2)>25).mean():6.2%}   ',*diff)
print(f'{len(errors)} frames, mean RGB absolute error: {np.mean(errors):.3f}/255')
