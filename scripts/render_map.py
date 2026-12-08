from PIL import Image
import json,sys
ram=open('@WORK@/ikari/ram_r1000.bin','rb').read()
pal=json.load(open('@WORK@/ikari/data/palette_gameplay.json'))
P=[tuple(int(c,16)*17 for c in p) for p in pal]
cache={}
def tile(i):
    if i in cache: return cache[i]
    b=0x36a12+i*128
    im=Image.new('RGB',(16,16))
    for y in range(16):
        for x in range(16):
            v=0
            for p in range(4):
                v|=((ram[b+p*32+y*2+(x>>3)]>>(7-(x&7)))&1)<<p
            im.putpixel((x,y),P[v])
    cache[i]=im; return im
# token table: byte -> (d3 count-1, start index)
T={0xf0:(2,0xf0),0xf1:(2,0xf4),0xf2:(2,0xf8),0xf3:(2,0xfc),0xf4:(3,0x100),0xf5:(3,0x105),0xf6:(3,0x10a),
0xf7:(2,0x10f),0xf8:(2,0x113),0xf9:(2,0x117),0xfa:(2,0x11b),0xfb:(1,0x11f),0xfc:(1,0x122),0xfd:(1,0x125),
0xfe:(1,0x128),0xed:(1,0xed),0xee:(1,0x12b),0xef:(1,0x12e)}
def rowtiles(row):
    out=[];c=0
    while c<13:
        t=row[c]
        if t>=0xed:
            n,s=T.get(t,(1,0x131))
            for k in range(n+1):
                if c<13: out.append(s+k)
                c+=1
        else:
            out.append(t);c+=1
    return out
if __name__=='__main__':
    m=open('@WORK@/ikari/data/terrain_map_level1.bin','rb').read()
    N=int(sys.argv[1]);start=int(sys.argv[2]);out=sys.argv[3]
    img=Image.new('RGB',(13*16,16*N))
    for r in range(start,start+N):
        base=len(m)-(r+1)*13
        for c,t in enumerate(rowtiles(m[base:base+13])):
            img.paste(tile(t),(c*16,(start+N-1-r)*16 - start*16+0))
    img.save(out)
