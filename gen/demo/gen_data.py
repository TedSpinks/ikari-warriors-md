import sys,json
sys.path.insert(0,'@WORK@/scripts')
import render_map
# map tokens >= $ED expand to (n+2) tiles, n from the token table: the original's row renderer ($e2a6/$f37e/$f48a) draws n+1 tiles
# in its loop and one more in the caller. render_map.rowtiles drew n+1, so walls came out one tile short and the leftover token
# byte started a second, bogus copy (the 5-wide wall at rows 7-9 was drawn 8 wide).
def rowtiles(row):
    out=[];c=0
    while c<13:
        t=row[c]
        if t>=0xed:
            n,s_=render_map.T.get(t,(1,0x131))
            for k in range(n+2):
                if c<13: out.append(s_+k)
                c+=1
        else:
            out.append(t);c+=1
    return out
ram=bytearray(open('@WORK@/ikari/ram_r1000.bin','rb').read())
# the game zeroes this byte (plane0, row0 of tile 0) once play starts; the tile is drawn with its value from before play
ram[0x36a12]=0xca
# first mask byte of the player-left frame PLT0 holds stray bits ($94); sibling frames have 0 there and its planes are empty
ram[0x42b88]=0x00
# same clobber in enemy-leg frame ELG0 ($50d28): first mask byte $18 = two isolated black pixels
ram[0x50d28]=0x00
# the end-of-level structure graphics $64dc8-$66447 (colonel frames 10-18, gate frames 0-2), written by extract.py as their own file
_fx=open('@WORK@/ikari/data/end_gfx_flashtro_64dc8.bin','rb').read(); assert len(_fx)==0x66448-0x64dc8
ram[0x64dc8:0x66448]=_fx
pal=json.load(open('@WORK@/ikari/data/palette_gameplay.json'))
def md(c): return min(7,round(c*7/13))
def cram(p):
    r,g,b=[int(ch,16) for ch in p]
    return (md(b)<<9)|(md(g)<<5)|(md(r)<<1)
pal0=[cram(p) for p in pal]
dark=pal.index('333')
pal1=[0]+pal0[1:]
ram2=bytearray(ram)
_t2=open('@WORK@/ikari/data/tiles_set2.bin','rb').read()
ram2[0x36a12:0x36a12+len(_t2)]=_t2
# start screen: the crashed-plane picture (original $29ee2, 208x192 playfield part of the 320x200 frame) becomes 13x12 extra 16x16 tiles
import numpy as _np
_pic=_np.frombuffer(open('@WORK@/gen/demo/data/screens/game_screen_frame_320x200_8bpp.bin','rb').read(),dtype=_np.uint8).reshape(200,320)[8:200,65:273]
NT0=0x134
def tilepix(i,rr=None):
    if i>=NT0:
        k=i-NT0; tr,tc=divmod(k,13)
        return [[int(_pic[tr*16+y,tc*16+x]) for x in range(16)] for y in range(16)]
    rr=rr or ram
    b=0x36a12+i*128
    px=[[0]*16 for _ in range(16)]
    for y in range(16):
        for x in range(16):
            v=0
            for p in range(4): v|=((rr[b+p*32+y*2+(x>>3)]>>(7-(x&7)))&1)<<p
            px[y][x]=v
    return px
def pack_cell(px,x0,y0):
    out=[]
    for y in range(8):
        w=0
        for x in range(8): w|=px[y0+y][x0+x]<<(28-4*x)
        out.append(w)
    return tuple(out)
NT=NT0+156
cells=[(0,)*8]; cellidx={cells[0]:0}
t2cs=[]
for rr_ in (ram,ram2):
  t2c=[]
  for t in range(NT):
    px=tilepix(t,rr_); e=[]
    for cy in range(2):
        for cx in range(2):
            sub=[row[cx*8:cx*8+8] for row in px[cy*8:cy*8+8]]
            c=pack_cell(sub,0,0)
            hf=pack_cell([r_[::-1] for r_ in sub],0,0); vf=pack_cell(sub[::-1],0,0); hv=pack_cell([r_[::-1] for r_ in sub[::-1]],0,0)
            if c in cellidx: e.append(cellidx[c])
            elif hf in cellidx: e.append(cellidx[hf]|0x0800)      # stored cell drawn H-flipped
            elif vf in cellidx: e.append(cellidx[vf]|0x1000)
            elif hv in cellidx: e.append(cellidx[hv]|0x1800)
            else: cellidx[c]=len(cells); cells.append(c); e.append(cellidx[c])
    t2c+=e
  t2cs.append(t2c)
t2c=t2cs[0]+t2cs[1]      # set 1 entries 0..NT*4-1, set 2 entries NT*4..
print("unique cells (both tile sets)",len(cells))
m=open('@WORK@/ikari/data/terrain_map_level1.bin','rb').read()
rows=[]
for r in range(936):
    base=len(m)-(r+1)*13
    rows.append(rowtiles(m[base:base+13]))
# start region below map row 0 (15 rows = raw W 0..240): blank row, the 12 picture rows, then the two map rows the original keeps below row 0
_ram_raw=bytes(ram[0x26360:0x26360+len(m)+26])
_ext=[list(_ram_raw[len(m)+13*k:len(m)+13*k+13]) for k in (1,0)]     # rows -2 and -1 (bytes after the file end, row -1 first in memory)
PRE_RAW=[[0]*13]+[[0]*13 for _ in range(12)]+_ext
PRE=[[0]*13]+[[NT0+(11-(i-1))*13+c for c in range(13)] for i in range(1,13)]+[rowtiles(r_) for r_ in _ext]
NPRE=len(PRE); rows=PRE+rows
NR=len(rows)
SET2_ROW=636+NPRE   # the original swaps the tile set when its row counter reaches 638, but its renderer is 2 rows ahead of the map row: rows 636.. carry set-2 art (638 left a strip of jungle pieces at the join, user state 470a977b)
POOL=416
def row_ids(r):
    t2=t2cs[1 if r>=SET2_ROW else 0]
    ids=set()
    for t in rows[r]:
        for k in range(4):
            i=t2[t*4+k]&0x7ff
            if i: ids.add(i)
    return ids
_rid=[row_ids(r) for r in range(NR)]
_mx=0
for r in range(NR-15):
    u=set().union(*_rid[r:r+16]); _mx=max(_mx,len(u))
print('max distinct terrain cells in a 16-row window',_mx,'pool',POOL)
if _mx>POOL+168-24: raise SystemExit('terrain pool too small')   # +168: the gate/colonel slots serve as extra pool cells while the start picture is in the plane (hot.s, main28.c purge_extras)
# sprites
def sprpix(gfx,rows_,mask,planes):
    return gfx
LOWC=NEARC=0
# Player 1's vertical and "/" hull frames at $5b408..$5c308 are broken in the data (mask = the light-blue frame, interior = a BLUE tank:
# they show as brackets, with the transparency flipped). Player 2's blue set ($5e108 vertical, $5f008 "/") has identical silhouettes to the
# red set in the poses where both are fine ($5ca88.., $5d208..), and its colours map 1:1 to red, so those frames are rebuilt by recolouring.
BLUE_MAP={0:0,8:6,9:7,11:11,12:2,13:1}
BLUE_ADDRS=set(0x5e108+0x1e0*k for k in range(8))|set(0x5f008+0x1e0*k for k in range(4))
def recol(addr,v): return BLUE_MAP[v] if addr in BLUE_ADDRS else v
def sprite_cells(addr,rws,mirror=False,recolor=True):
    stride=rws*4
    px=[[0]*32 for _ in range(rws)]
    for y in range(rws):
        for x in range(32):
            bi=y*4+(x>>3);bit=7-(x&7)
            mk=(ram[addr+bi]>>bit)&1
            v=0
            for p in range(4): v|=((ram[addr+stride+p*stride+bi]>>bit)&1)<<p
            if mk:
                if recolor: v=recol(addr,v)
            if mk and v==LOWC: v=NEARC
            elif mk and v==0: v=LOWC
            if not mk: v=0
            px[y][31-x if mirror else x]=v
    ch=rws//8; out=[]
    for cx in range(4):          # column-major
        for cy in range(ch): out.append(pack_cell(px,cx*8,cy*8))
    return out
def sprite_cells16(addr,rws=16):
    # 16-pixel-wide blitter objects: per row 2 bytes; mask block then 4 planes, each rws*2 bytes ($a0 bytes for 16x16)
    stride=rws*2
    px=[[0]*16 for _ in range(rws)]
    for y in range(rws):
        for x in range(16):
            bi=y*2+(x>>3);bit=7-(x&7)
            mk=(ram[addr+bi]>>bit)&1
            v=0
            for p in range(4): v|=((ram[addr+stride+p*stride+bi]>>bit)&1)<<p
            if mk and v==LOWC: v=NEARC
            elif mk and v==0: v=LOWC
            if not mk: v=0
            px[y][x]=v
    out=[]
    for cx in range(2):
        for cy in range(rws//8): out.append(pack_cell(px,cx*8,cy*8))
    return out
def sprite_pixels16(addr,rws=16):
    stride=rws*2; out=[]
    for y in range(rws):
        for x in range(16):
            bi=y*2+(x>>3);bit=7-(x&7)
            mk=(ram[addr+bi]>>bit)&1
            v=0
            for p in range(4): v|=((ram[addr+stride+p*stride+bi]>>bit)&1)<<p
            out.append((mk,v))
    return out
# 16x16 resident objects: items by pickup slot 0-7 (grenades, bullets, fuel, S, L, K, F, B),
# player bullets (normal, F), tank shells (normal, B, F)
SPR16=[('IT%d'%k,a_) for k,a_ in enumerate([0x4af68,0x4b008,0x4b148,0x4b0a8,0x4b288,0x4b3c8,0x4b328,0x4b468])]
SPR16+=[('PB0',0x4a388),('PB1',0x4a428),('PB2',0x4a4c8),('PB3',0x4a568),('PB4',0x4a608),('TS0',0x4a748),('TS1',0x4a7e8),('TS2',0x4a888)]
# mines / rocket triggers (blink frames), rockets, big-blast pieces (up-left, up, up-right, left, right, down-left, down, down-right), enemy grenade frames
SPR16+=[('HM0',0x4a928),('HM1',0x4a9c8),('CM0',0x4aa68),('CM1',0x4ab08),('RT0',0x4aba8),('RT1',0x4ac48),('RK0',0x4ad88),('RK1',0x4ae28)]
SPR16+=[('BB%d'%k,a_) for k,a_ in enumerate([0x4bf08,0x4bc88,0x4bfa8,0x4bdc8,0x4be68,0x4c048,0x4bd28,0x4c0e8])]
SPR16+=[('EG%d'%k,0x4b508+0xa0*k) for k in range(6)]
HLF_ALL={0:[0x5e108,0x5e4c8,0x5e888,0x5ec48],1:[0x5f008,0x5f3c8],2:[0x5ca88,0x5ce48],3:[0x5d208,0x5d5c8,0x5d988,0x5dd48]}
# streamed frames (ROM only; one VRAM slot each)
TORSO_BASE=[0x43448,0x44348,0x42b88,0x43808,0x43088,0x43bc8,None,0x43f88]   # port dir order: up, up-left, left, down-left, down, down-right, right(=mirrored left), up-right
GREN_FR=[0x4b508,0x4b5a8,0x4b648,0x4b6e8,0x4b788,0x4b828, 0x4b8c8,0x4b968,0x4ba08,0x4baa8,0x4bb48,0x4bbe8]   # normal 0-5, with B 6-11
EXPL_FR=[[0x4c188+f*0x280+q*0xa0 for q in range(4)] for f in range(4)]   # frames 0-2 are the player's explosion, 3 is only used by enemy explosions
SPRS=[]
# player torso: not resident, streamed from TORSO_FR (below) into one 8-cell slot
# red (item-carrying) soldier, a single 32x16 figure: walk cycle 0,1,0,2 (decoded: rec 15 frames $526c8 $52808 $52588)
# enemy soldiers are single 32x16 figures (decoded from the records; there is no separate legs record):
# walk sets of 3 frames per AI direction 0 down, 1 down-left, 2 down-right; standing; 8 death frames
for d_,b_ in enumerate([0x4d308,0x4da88,0x4de48]):
    for k_ in range(3): SPRS.append(('BW%d'%(d_*3+k_),b_+0x140*k_,16))
for d_,b_ in enumerate([0x4d6c8,0x4e208,0x4e5c8]):   # retreating soldiers (AI mode 1): up, up-right (dir 1), up-left (dir 2): sets 3-5
    for k_ in range(3): SPRS.append(('BW%d'%(9+d_*3+k_),b_+0x140*k_,16))
SPRS.append(('BST',0x4e988,16)); SPRS.append(('BSL',0x4ee88,16)); SPRS.append(('BSR',0x4efc8,16))   # standing / shooting left / shooting right
for k_,a_ in enumerate([0x4f9c8,0x4fb08,0x4fc48,0x4fd88,0x4fec8,0x50008,0x50148,0x4f888]): SPRS.append(('BD%d'%k_,a_,16))
# enemy soldier LEGS (each soldier record has a second gfx pointer at +18, found by tracing the original): 32x8 frames drawn 16 rows below the torso.
# walk legs = 4 frames per direction (down $50788, down-left $50c88, down-right $50f08, stride $a0), cycle j=0..3 goes with torso k=0,1,2,1;
# death legs per death frame; standing legs. Red soldiers' legs are the blue ones + $4380 (palette swap, same 8->6, 9->7, 13->1).
for d_,b_ in enumerate([0x50788,0x50c88,0x50f08]):
    for j_ in range(4): SPRS.append(('BL%d'%(d_*4+j_),b_+0xa0*j_,8))
for d_,b_ in enumerate([0x50a08,0x51188,0x51408]):   # legs for the three retreat sets (3-5)
    for j_ in range(4): SPRS.append(('BL%d'%(12+d_*4+j_),b_+0xa0*j_,8))
SPRS.append(('BLS',0x51688,8)); SPRS.append(('BLSL',0x51908,8)); SPRS.append(('BLSR',0x519a8,8))
SPRS.append(('WL0',0x4a1a8,8)); SPRS.append(('WL1',0x4a248,8))   # water legs
for k_,a_ in enumerate([0x50d28,0x50468,0x514a8,0x50be8,0x51188,0x50648,0x50fa8,0x50968]): SPRS.append(('BLD%d'%k_,a_,8))
# red soldiers (walk $52588.., death $53c08..) are the blue frames with 8->6, 9->7, 13->1 (verified, 6 stray pixels in 3 frames): palette line 2, no frames of their own
# player legs: 7 sets x 6 frames (traced in the original, per facing: left $46288, right $46648, up/down $46a08, down-left $46dc8, down-right $47188, up-right $47548, up-left $47908; stride $3c0 per set, $a0 per frame): streamed, see LEGS below
LEG_BASE=0x46288
# tank: hull (plain / 'IN' marker) and the 8 gun frames, order = up, up-left, left, down-left, down, down-right, right, up-right (from the dispatch at $928c)
SPRS.append(('TANK0',0x5a328,24)); SPRS.append(('TANK1',0x5a508,24))
# player's tank burning out (record $12814 overlay, 70 ticks): 4 flame frames over the grey wreck TANK0
BURN_FR=[0x5a6e8,0x5a8c8,0x5aaa8,0x5ac88]   # streamed (one slot per player)
for k,a_ in enumerate([0x59428,0x59608,0x597e8,0x599c8,0x59ba8,0x59d88,0x59f68,0x5a148]): SPRS.append(('GUN%d'%k,a_,24))
# gunner poses (aim up, right, left, up-right, up-left; down / down-left / down-right are BST/BSL/BSR), bazooka soldier poses, gun-turret barrels
for n_,a_ in (('GT_UP',0x4ed48),('GT_R',0x4ec08),('GT_L',0x4eac8),('GT_UR',0x4f248),('GT_UL',0x4f108),('ZT_D',0x4f388),('ZT_U',0x4f4c8),('ZT_R',0x4f748),('ZT_L',0x4f608)): SPRS.append((n_,a_,16))
for n_,a_ in (('GL_UP',0x51868),('GL_R',0x517c8),('GL_L',0x51728),('GL_UR',0x51ae8),('GL_UL',0x51a48),('ZL_D',0x51b88),('ZL_U',0x51c28),('ZL_R',0x51d68),('ZL_L',0x51cc8)): SPRS.append((n_,a_,8))
for n_,a_ in (('TUR0',0x5b048),('TURP',0x5b228),('TURM',0x5ae68)): SPRS.append((n_,a_,24))
ETF={0:[0x62c08],1:[0x60e08],2:[0x62488],3:[0x61d08]}
for v_,fr_ in ETF.items():
    for k_,a_ in enumerate(fr_):
        SPRS.append(('TA%d_%d'%(v_,k_),a_,24)); SPRS.append(('TB%d_%d'%(v_,k_),a_+0x1e0,24))
# player's driven tank: rotating hull, 2 stacked 32x24 layers per frame (B = A+$1e0 drawn at +4,+8); sets 0 vertical, 1 "/" diagonal, 2 "\\" diagonal, 3 horizontal
# player's turret overlay (record 25, set via $1282a): 8 directions, up, up-left, left, down-left, down, down-right, right, up-right
def sprite_pixels(addr,rws):
    stride=rws*4; out=[]
    for y in range(rws):
        for x in range(32):
            bi=y*4+(x>>3);bit=7-(x&7)
            mk=(ram[addr+bi]>>bit)&1
            v=0
            for p in range(4): v|=((ram[addr+stride+p*stride+bi]>>bit)&1)<<p
            if mk: v=recol(addr,v)
            out.append((mk,v))
    return out
usage=[0]*16
for it in SPRS:
    for mk,v in sprite_pixels(it[1],it[2]):
        if mk and v: usage[v]+=1
for a_ in [a for n,a in SPR16]+GREN_FR+[a for f in EXPL_FR for a in f]:
    for mk,v in sprite_pixels16(a_):
        if mk and v: usage[v]+=1
for b_ in [b for b in TORSO_BASE if b]+[0x42b88]:
    for k_ in range(3):
        for mk,v in sprite_pixels(b_+0x140*k_,16):
            if mk and v: usage[v]+=1
for s_ in range(7):
    for j_ in range(6):
        for mk,v in sprite_pixels(0x46288+0x3c0*s_+0xa0*j_,8):
            if mk and v: usage[v]+=1
print('sprite colour usage',usage)
def rgb12(p): return tuple(int(c,16) for c in p)
LOW=min(range(1,16),key=lambda i:usage[i])
def dist(a,b): return sum((x-y)**2 for x,y in zip(rgb12(a),rgb12(b)))
NEAR=min((i for i in range(1,16) if i!=LOW),key=lambda i:dist(pal[LOW],pal[i]))
print('sacrificing colour',LOW,pal[LOW],'-> merged into',NEAR,pal[NEAR],'; index',LOW,'becomes true black')
pal1[LOW]=0
# palette line 2 = red soldiers: blue frame colour v is drawn as colour RED_MAP[v]; cells hold the remapped index r(v)
def rmap(v): return NEAR if v==LOW else (LOW if v==0 else v)
RED_MAP={8:6,9:7,13:1}
pal2=list(pal1)
for v_,w_ in RED_MAP.items(): pal2[rmap(v_)]=pal1[rmap(w_)]
_used_blue=[0,1,2,8,9,10,13,14,12]
for u_ in _used_blue:
    for v_ in RED_MAP:
        assert u_==v_ or rmap(u_)!=rmap(v_), 'palette-swap index clash %d %d'%(u_,v_)
print('pal2 (red soldiers):',[hex(x) for x in pal2])
LOWC=LOW; NEARC=NEAR
# VRAM cell allocation: plane A 0xC000, SAT 0xD000, HSCROLL 0xD400, plane B 0xE000 -> free cell ranges 0..1535, 1728..1791 (0xD800), 1920..2047 (0xF000)
# extra free cells: plane A rows 28-31 are never displayed ($CE00-$CFFF = cells 1648..1663), the sprite table needs only 80*8 bytes ($D000-$D27F)
# and the horizontal scroll table only 4 bytes at $D400 (full-screen scroll): cells 1684..1695 and 1697..1727
SEGS=[(POOL+1,1536),(1648,1664),(1684,1696),(1697,1792),(1920,2047)]   # cell 2047 = the black border tile written by the demo
FREE=[list(sg) for sg in SEGS]
pos=0
def place(n):
    # first fit over the free ranges
    global pos
    for fr_ in FREE:
        if fr_[1]-fr_[0]>=n:
            a=fr_[0]; fr_[0]+=n; pos=max(pos,a+n); return a
    raise SystemExit('VRAM full: %d cells requested, free ranges %s'%(n,FREE))
placed=[]; names=[]
addr_cell={}
FONTABS=place(70)   # the HUD font (75 cells) needs one contiguous run: placed first so the later (fragmenting) placements cannot split the free space

# the big streamed slots first (they need contiguous cells): enemy explosion, heli/boss, end objects
ab=place(16); names.append(('EEXP',ab)); placed.append((ab,[(0,)*8]*16))
ab=place(16); names.append(('WEXP',ab)); placed.append((ab,[(0,)*8]*16))   # wall-object explosion (streamed frame, shared by its 8 pieces)
ab=place(60); names.append(('HB',ab)); placed.append((ab,[(0,)*8]*60))
ab=place(168); names.append(('GC',ab)); placed.append((ab,[(0,)*8]*168))
for it in SPRS:
    n,a_,r_=it[:3]; mir=len(it)>3
    if n.startswith('BLD') and (a_,r_) in addr_cell:      # a death-legs frame that is also a walking frame: share the cells
        names.append((n,addr_cell[(a_,r_)])); continue
    cl=sprite_cells(a_,r_,mir)
    ab=place(len(cl)); names.append((n,ab)); placed.append((ab,cl))
    if r_==8: addr_cell[(a_,r_)]=ab
BBBASE=None
for n,a_ in SPR16:
    cl=sprite_cells16(a_)
    if n.startswith('BB'):   # the 8 blast pieces must be contiguous: the code uses S_BB0+4*i (a first-fit split across the reserved scroll-table cell 1696 broke them)
        if BBBASE is None: BBBASE=place(32)
        ab=BBBASE+4*int(n[2:])
    else: ab=place(4)
    names.append((n,ab)); placed.append((ab,cl))
torso_fr=[]
for d,b_ in enumerate(TORSO_BASE):
    for k_ in range(3):
        torso_fr.append(sprite_cells(0x42b88+0x140*k_,16,True) if b_ is None else sprite_cells(b_+0x140*k_,16))
gren_fr=[sprite_cells16(a_) for a_ in GREN_FR]
expl_fr=[[c_ for a_ in f for c_ in sprite_cells16(a_)] for f in EXPL_FR]
ab=place(8); names.append(('TORSO',ab)); placed.append((ab,torso_fr[0]))
# player's tank, streamed: hull frame = set*4+f (2-frame sets repeated), 24 cells (A then B); turret 8 directions, 12 cells
hull_fr=[]
for v_ in range(4):
    fr_=HLF_ALL[v_]
    for f_ in range(4):
        a_=fr_[f_%len(fr_)]; hull_fr.append(sprite_cells(a_,24)+sprite_cells(a_+0x1e0,24))
tur_fr=[sprite_cells(0x57628+0x1e0*k_,24) for k_ in range(8)]
ab=place(24); names.append(('HULLA',ab)); names.append(('HULLB',ab+12)); placed.append((ab,hull_fr[0]))
ab=place(12); names.append(('TURRET',ab)); placed.append((ab,tur_fr[0]))
# player 2 (decoded): torso = P1 layout + $1b80 (right = mirrored left $44708), blue hull set = red + $2d00 (taken WITHOUT the red recolour), turret $58528
P2D=0x1b80
for d,b_ in enumerate(TORSO_BASE):
    for k_ in range(3):
        torso_fr.append(sprite_cells(0x44708+0x140*k_,16,True) if b_ is None else sprite_cells(b_+P2D+0x140*k_,16))
HLF2={0:[0x5e108,0x5e4c8,0x5e888,0x5ec48],1:[0x5f008,0x5f3c8],2:[0x5f788,0x5fb48],3:[0x5ff08,0x602c8,0x60688,0x60a48]}
for v_ in range(4):
    fr_=HLF2[v_]
    for f_ in range(4):
        a_=fr_[f_%len(fr_)]; hull_fr.append(sprite_cells(a_,24,recolor=False)+sprite_cells(a_+0x1e0,24,recolor=False))
tur_fr+=[sprite_cells(0x58528+0x1e0*k_,24) for k_ in range(8)]
# player death animation ($8f28/$8ee0: torso table $12f58 / P2 $12f74 over base $47cc8, legs table $12f90 over $49ac8; 12 frames, 2 ticks each, 24 ticks):
# torso frames 48+i*12+f, legs frames 44+f
DEATH_T=[0x47e08,0x47f48,0x48088,0x481c8,0x48308,0x48448,0x48588,0x486c8,0x48808,0x48948,0x48a88,0x48948]
DEATH_L=[0x49b68,0x49c08,0x49ca8,0x49d48,0x49de8,0x49e88,0x49f28,0x49fc8,0x4a068,0x4a108,0x4a108,0x4a108]
torso_fr+=[sprite_cells(a_,16) for a_ in DEATH_T]+[sprite_cells(a_+0xf00,16) for a_ in DEATH_T]
torso_fr.append(sprite_cells(0x44ac8,16))   # frame 72: player 2 facing right as the title shows it (not the mirrored left set)
burn_fr=[sprite_cells(a_,24) for a_ in BURN_FR]
legs_fr=[sprite_cells(LEG_BASE+0x3c0*s_+0xa0*j_,8) for s_ in range(7) for j_ in range(6)]+[sprite_cells(0x4a1a8,8),sprite_cells(0x4a248,8)]+[sprite_cells(a_,8) for a_ in DEATH_L]   # 42,43 = in water ($fb70), 44-55 = death legs
for nm_,n_ in (('LEGS',4),('LEGS2',4),('TORSO2',8),('HULLA2',24),('TURRET2',12),('GREN2',4),('EXPL2',16),('BURN',12),('BURN2',12)):
    ab=place(n_); names.append((nm_,ab)); placed.append((ab,[(0,)*8]*n_))
    if nm_=='HULLA2': names.append(('HULLB2',ab+12))
ab=place(4); names.append(('GREN',ab)); placed.append((ab,gren_fr[0]))
ab=place(16); names.append(('EXPL',ab)); placed.append((ab,expl_fr[0]))
# streamed slots: enemy explosion (4 frames, 16 cells), heli/boss (5 pieces x 12 cells), end objects (14 pieces x 12 cells)
HB_ADDR=[a_ for a_s in ([0x55dc8,0x56908,0x56728],[0x55fa8,0x56ae8,0x56188],[0x56548,0x57088,0x56ea8],[0x55a08,0x57268,0x56368],[0x55be8,0x57448,0x56cc8]) for a_ in a_s]   # heli: piece*3 + rotor frame (pieces = records 26..30)
HB_ADDR+=[0x68d88,0x68f68,0x69148,0x69328]                                                      # boss hull quarters (records 26..29)
HB_ADDR+=[0x68608,0x687e8,0x689c8,0x68068,0x68428,0x68ba8,0x67e88,0x68248]                      # boss turret: down, up, right, down-right, up-right, left, down-left, up-left
hb_fr=[sprite_cells(a_,24) for a_ in HB_ADDR]
GC_ADDR=[0x65ea8+0x1e0*k for k in range(9)]+[0x66f88+0x1e0*k for k in range(8)]+[0x63b08+0x1e0*k for k in range(19)]   # gate closed 0-8, rubble 9-16, colonel 17-35
gc_fr=[sprite_cells(a_,24) for a_ in GC_ADDR]
# tread animation: one resident frame per group; later frames are applied by overwriting only the cells that differ
HLF_ALL={0:[0x5e108,0x5e4c8,0x5e888,0x5ec48],1:[0x5f008,0x5f3c8],2:[0x5ca88,0x5ce48],3:[0x5d208,0x5d5c8,0x5d988,0x5dd48]}
ETF_ALL={0:[0x62c08,0x62fc8,0x63388,0x63748],1:[0x60e08,0x611c8,0x61588,0x61948],2:[0x62488,0x62848],3:[0x61d08,0x620c8]}
nmap=dict(names)
groups=[('TA%d_0'%v,'TB%d_0'%v,ETF_ALL[v]) for v in range(4)]   # enemy tanks only; the player's hull is streamed whole
pt_hdr=[];pt_run=[];pt_data=[];pt_nfr=[]
for na,nb,fr in groups:
    A=[sprite_cells(a,24) for a in fr]; B=[sprite_cells(a+0x1e0,24) for a in fr]
    chA=[i for i in range(12) if len(set(f[i] for f in A))>1]
    chB=[i for i in range(12) if len(set(f[i] for f in B))>1]
    pt_nfr.append(len(fr)); tot=0
    for f in range(4):
        ff=f if f<len(fr) else 0
        ents=sorted([(nmap[na]+i,A[ff][i]) for i in chA]+[(nmap[nb]+i,B[ff][i]) for i in chB])
        start=len(pt_run); k=0
        while k<len(ents):
            m=k
            while m+1<len(ents) and ents[m+1][0]==ents[m][0]+1: m+=1
            pt_run+=[ents[k][0]*32,len(pt_data)*32,(m-k+1)*16]
            for q in range(k,m+1): pt_data.append(ents[q][1])
            k=m+1
        pt_hdr+=[start,(len(pt_run)-start)//3]
        if f<len(fr): tot=max(tot,len(pt_run)-start)
    print('tread group',na,'frames',len(fr),'cells swapped',len(chA)+len(chB),'max DMA runs per frame',tot//3)
from PIL import ImageFont,ImageDraw,Image
# HUD font = the Amiga game font (data/hud/font_16x8_4bpp.bin: 44 glyphs of 16x8 as two 8x8 cells, nibble = Amiga colour index) on its own palette line 3
# (pal3 = the gameplay palette; index 0 would be transparent, so background pixels use index 15 = true black).
# Cell order: 0..43 = left halves of the glyphs " 0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ" (index = char - 0x2f, space = 0), 44 = right half of the gun icon '<',
# 45..53 = fuel gauge left cells with 0..8 red rows from the top, 54..62 = right cells.  The gauge frame is the '?' glyph (16x8), the used fuel is overdrawn in red ('@' row, 6 px wide).
CH=" 0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ"
_fb=open('@WORK@/gen/demo/data/hud/font_16x8_4bpp.bin','rb').read()
def _cellpx(off):
    rows=[]
    for y in range(8):
        w=int.from_bytes(_fb[off+y*4:off+y*4+4],'big')
        rows.append([(w>>(28-4*x))&15 for x in range(8)])
    return rows
def _pack(rows):
    return tuple(sum((0xF if v==0 else v)<<(28-4*x) for x,v in enumerate(r)) for r in rows)
fcells=[]
for _gi in range(44): fcells.append(_pack(_cellpx(_gi*64)))
fcells.append(_pack(_cellpx(CH.index('<')*64+32)))
_fl=_cellpx(CH.index('?')*64); _fr=_cellpx(CH.index('?')*64+32)
for _half,_fh in ((0,_fl),(1,_fr)):
    for _m in range(9):
        _rw=[list(r) for r in _fh]
        for _y in range(_m):
            for _x in range(8):
                _gx=_x+8*_half
                if 5<=_gx<=10: _rw[_y][_x]=6
        fcells.append(_pack(_rw))
# arcade font (arcade_font.py): digits, ':', '-', A-Z replace the Amiga glyphs (the icons '<' '=' '>' '?' '@' stay). Arcade colour -> palette line 3 index: black 15, light grey 11 (0xAAA), green 4 (0x0A0), blue-grey 2 (set to 0xA88 below; index 2 is not used by any other cell)
import json as _json
_AF=_json.load(open('@WORK@/gen/demo/data/hud/arcade_font.json'))
_AM={0:15,1:2,2:11,3:4}
def _acell(rows): return tuple(sum(_AM[v]<<(28-4*x) for x,v in enumerate(r)) for r in rows)
for _ch in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ":
    fcells[CH.index(_ch)]=_acell(_AF[_ch])
fcells[CH.index(':')]=_acell(_AF[':'])
fcells[12]=_acell(_AF['-'])   # cell 12 = the dash the game text uses ('-')
# 63..66 = the gauge labels F (full) and E (empty), centred on the 16-px gauge: left / right cell of each (the arcade glyph, 7 px wide, from x 4)
for _ch in 'FE':
    _strip=[[15]*16 for _y in range(8)]
    for _y in range(8):
        for _x in range(8): _strip[_y][_x+4]=_AM[_AF[_ch][_y][_x]]
    fcells.append(tuple(sum(v<<(28-4*x) for x,v in enumerate(r[:8])) for r in _strip)); fcells.append(tuple(sum(v<<(28-4*x) for x,v in enumerate(r[8:])) for r in _strip))
# 67..70 grenade icon, 71..74 gun icon: the pick-up item art (items 0 and 1, 16x16) without its box (frame pixels and the black fill -> index 15 = black), cells top-left, top-right, bottom-left, bottom-right
for _a in (0x4af68,0x4b008):
    _p=sprite_pixels16(_a)
    _g=[[15]*16 for _y in range(16)]
    for _y in range(1,15):
        for _x in range(1,15):
            _mk,_v=_p[_y*16+_x]
            if _mk and _v!=0: _g[_y][_x]=_v
    for _cy in range(2):
        for _cx in range(2):
            fcells.append(tuple(sum(_g[_cy*8+_y][_cx*8+_x]<<(28-4*_x) for _x in range(8)) for _y in range(8)))
pal3=list(pal0); pal3[15]=0; pal3[2]=0xA88
assert len(fcells)==75
# AMIGA font colour (OPTIONS > FONT COLOR): the same glyph shapes with the Amiga table's grey gradient, flat ink that changes per glyph row (light to dark: EEE, AAA, AAA, 777, 777, 444, 444),
# in palette line 3 entries 1 5 5 8 8 9 9 (unused by every other cell on that line); the black cell stays index 15. main28.c writes these cells and the four colours at game start when the setting is AMIGA.
_GR=[1,5,5,8,8,9,9,9]
def _gcell(rows): return tuple(sum((_GR[y] if v else 15)<<(28-4*x) for x,v in enumerate(r)) for y,r in enumerate(rows))
fcg=list(fcells)
for _ch in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ": fcg[CH.index(_ch)]=_gcell(_AF[_ch])
fcg[CH.index(':')]=_gcell(_AF[':'])
fcg[12]=_gcell(_AF['-'])
for _k,_ch in ((63,'F'),(65,'E')):
    _st=[[0]*16 for _y in range(8)]
    for _y in range(8):
        for _x in range(8): _st[_y][_x+4]=_AF[_ch][_y][_x]
    fcg[_k]=_gcell([r[:8] for r in _st]); fcg[_k+1]=_gcell([r[8:] for r in _st])
# drop the cells nothing displays any more (the old Amiga gun / grenade icon cells '<' '=' and the glyphs '?' '@', and the gun icon's right half; the gauge frame was built from '?' above): 75 -> 70 cells
fcells=[fcells[i] for i in list(range(0,13))+[15]+list(range(18,44))+list(range(45,75))]
fcg=[fcg[i] for i in list(range(0,13))+[15]+list(range(18,44))+list(range(45,75))]
assert len(fcg)==70
assert len(fcells)==70
placed.append((FONTABS,fcells))
runs=[]; off=0
for ab,cl in placed:
    if runs and runs[-1][0]+runs[-1][1]==ab: runs[-1][1]+=len(cl)
    else: runs.append([ab,len(cl),off])
    off+=len(cl)
sprcells=[c_ for ab,cl in placed for c_ in cl]
print('cell runs',runs,'last cell',pos,'free cells left',sum(b-a for a,b in FREE))
d=open('@WORK@/ikari/data/spawn_script_full.bin','rb').read()
spawn=[]
for i in range(0,len(d),6):
    trig=int.from_bytes(d[i:i+2],'big'); x,cnt,typ,sp=d[i+2],d[i+3],d[i+4],d[i+5]
    if trig>=65000: break
    spawn.append((trig,x,cnt,sp,typ))   # 252/253 random blue soldiers off/on, 254/255 red soldiers off/on
spawn.insert(0,(130,100,1,50,5))   # the original starts with the spawn pointer one record early (VERIFY_TABLE 1b)
print('spawn records',len(spawn),'types',sorted(set(r_[4] for r_ in spawn)))
# ---- terrain collision (decoded) ----
# raw map bytes bottom-up (row R*13+col), as the original's probe $10c2c reads them; attribute bits per byte value:
#  1 = blocked (not in the walkable list $13d88), 2 = no tank ($8b..$9e), 4 = slow/water ($9d,$9e), 8 = wall object (> $ec: touching it blows it up)
WALK1=set(ram[0x13d88:0x13d88+0x62]); WALK2=set(open('@WORK@/ikari/data/walkable_set2.bin','rb').read())
FORTT=[0x1b,0x1c,0x22,0x23,0x17,0x18,0x1e,0x1f,0x78,0x79]    # $13ded: tiles of destroyable fortress objects
attr=[0]*512
for si_,WALK in enumerate((WALK1,WALK2)):
  for v in range(256):
    a=0
    if v not in WALK: a|=1
    if 0x8b<=v<=0x9e: a|=2
    if v in (0x9d,0x9e): a|=4
    if v>0xec: a|=8
    if si_==1 and v in FORTT: a|=16        # only a player's explosion destroys these ($11724)
    attr[si_*256+v]=a
MAPB=open('@WORK@/ikari/data/terrain_map_level1.bin','rb').read(); raw=[v for r_ in PRE_RAW for v in r_]
for R in range(936):
    base=len(MAPB)-(R+1)*13; raw+=list(MAPB[base:base+13])
# destroyable fortress objects ($13ded): found by tile pattern (rows listed top first)
FORT_PAT=[([[0x14,0xe8],[0x1b,0x1c],[0x22,0x23]],[[0x2f,0xe8],[0x35,0x36],[0x3b,0x3c]]),
          ([[0xe8,0x11],[0x17,0x18],[0x1e,0x1f]],[[0xe8,0x2e],[0x1d,0x34],[0x3c,0x3a]]),
          ([[0x70,0x71],[0x78,0x79]],[[0xaa,0xab],[0x78,0x79]])]
fort=[]
for gi_,(pat,aft) in enumerate(FORT_PAT):
    nrow=len(pat)
    for R in range(SET2_ROW,NR-nrow+1):
        for c_ in range(12):
            if all(raw[(R+nrow-1-k)*13+c_+j]==pat[k][j] for k in range(nrow) for j in range(2)):
                tl=[aft[nrow-1-k][j] for k in range(nrow) for j in range(2)]      # bottom row first
                fort.append((R,c_,nrow,2)+tuple(tl)+(0,)*(6-len(tl)))
    print('fortress group',gi_,[(f[0],f[1]) for f in fort if len(f)==10 and f[2]==nrow and False])
print('fortress objects',len(fort),[(f[0],f[1],f[2]) for f in fort])
# wall objects: 4-connected groups of token bytes; size must match the original's table $13114 (rows-1, cols-1 by top token)
seen=set(); walls=[]
for R in range(NR):
    for c_ in range(13):
        if raw[R*13+c_]>0xec and (R,c_) not in seen:
            st=[(R,c_)]; grp=[]
            seen.add((R,c_))
            while st:
                a_,b_=st.pop(); grp.append((a_,b_))
                for da,db in ((1,0),(-1,0),(0,1),(0,-1)):
                    q=(a_+da,b_+db)
                    if 0<=q[0]<NR and 0<=q[1]<13 and q not in seen and raw[q[0]*13+q[1]]>0xec: seen.add(q); st.append(q)
            r0=min(a_ for a_,b_ in grp); r1=max(a_ for a_,b_ in grp); c0=min(b_ for a_,b_ in grp); c1=max(b_ for a_,b_ in grp)
            top=raw[r1*13+c0]
            if 0xed<=top<=0xfe:
                hh,ww=[int.from_bytes(ram[0x13114+4*(top-0xed)+k:0x13116+4*(top-0xed)+k],'big',signed=True) for k in (0,2)]
                if (hh+1,ww+1)!=(r1-r0+1,c1-c0+1): print('WARNING wall size mismatch at',r0,c0,(r1-r0+1,c1-c0+1),'table',(hh+1,ww+1))
            walls.append((r0,c0,r1-r0+1,c1-c0+1))
print('wall objects',len(walls))
if len(walls)>64: raise SystemExit('too many walls for the 64-bit destroyed mask')
with open('gdata.c','w') as f:
    f.write('typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;\n')
    f.write('const u16 arr_pal0[16]={%s};\nconst u16 arr_pal1[16]={%s};\nconst u16 arr_pal2[16]={%s};\nconst u16 arr_pal3[16]={%s};\n'%(','.join(map(str,pal0)),','.join(map(str,pal1)),','.join(map(str,pal2)),','.join(map(str,pal3))))
    f.write('const u16 arr_t2c[%d]={%s};\n'%(len(t2c),','.join(map(str,t2c))))
    f.write('const u32 arr_spr[%d]={%s};\n'%(len(sprcells)*8,','.join('0x%x'%v for c in sprcells for v in c)))
    f.write('const u16 arr_map[%d]={%s};\n'%(NR*13,','.join(str(t) for r in rows for t in r)))
    f.write('const u32 arr_font[%d]={%s};\n'%(len(fcells)*8,','.join('0x%x'%v for c in fcells for v in c)))
    f.write('const u32 arr_font_g[%d]={%s};\n'%(len(fcg)*8,','.join('0x%x'%v for c in fcg for v in c)))
    f.write('const u16 arr_seg[%d]={%s};\n'%(len(runs)*3,','.join(str(v) for r in runs for v in r)))
    f.write('const u16 arr_pt_hdr[%d]={%s};\nconst u16 arr_pt_run[%d]={%s};\nconst u16 arr_pt_nfr[4]={%s};\n'%(len(pt_hdr),','.join(map(str,pt_hdr)),len(pt_run),','.join(map(str,pt_run)),','.join(map(str,pt_nfr))))
    f.write('const u32 arr_pt_data[%d]={%s};\n'%(len(pt_data)*8,','.join('0x%x'%v for c in pt_data for v in c)))
    for nm_,fr_ in (('arr_torso',torso_fr),('arr_gren',gren_fr),('arr_expl',expl_fr),('arr_hull',hull_fr),('arr_tur',tur_fr),('arr_burn',burn_fr),('arr_legs',legs_fr),('arr_hb',hb_fr),('arr_gc',gc_fr)):
        f.write('const u32 %s[%d]={%s};\n'%(nm_,sum(len(x) for x in fr_)*8,','.join('0x%x'%v for x in fr_ for c_ in x for v in c_)))
    f.write('const u8 arr_endtxt[167]={%s};\n'%','.join(str(v) for v in ram[0x13f80:0x13f80+167]))   # ending message: 9 strings, from the disk
    f.write('const u16 arr_spawn[%d]={%s};\n'%(len(spawn)*5,','.join(str(v) for r in spawn for v in r)))
    f.write('const u8 arr_raw[%d]={%s};\n'%(len(raw),','.join(map(str,raw))))
    f.write('const u8 arr_attr[512]={%s};\n'%','.join(map(str,attr)))
    f.write('const u16 arr_fort[%d]={%s};\n'%(len(fort)*10,','.join(str(v) for w in fort for v in w)))
    f.write('const u16 arr_walls[%d]={%s};\n'%(len(walls)*4,','.join(str(v) for w in walls for v in w)))
    f.write('const u32 arr_terrain[%d]={%s};\n'%(len(cells)*8,','.join('0x%x'%v for c in cells for v in c)))
with open('font.h','w') as f:
    f.write('static const char font_chars[]="%s";\n'%CH)
with open('gdata.h','w') as f:
    for n,o in names: f.write('#define S_%s %d\n'%(n,o))
    f.write('typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;\n#define N_TCELLS %d\n#define N_SCELLS %d\n'%(len(cells),len(sprcells)))
    f.write('extern const u16 *const pal0; extern const u16 *const pal1; extern const u16 *const pal2; extern const u16 *const pal3; extern const u16 *const tile2cell; extern const u16 *const levelmap; extern const u32 *const terrain_cells; extern const u32 *const spr_cells; extern const u32 *const font_cells; extern const u32 *const font_cells_g; extern const u16 *const spawn_tab; extern const u8 *const raw_map; extern const u8 *const tile_attr; extern const u16 *const wall_tab; extern const u16 *const fort_tab; extern const u16 *const seg_tab; extern const u16 *const pt_hdr; extern const u16 *const pt_run; extern const u32 *const torso_cells; extern const u32 *const hull_cells; extern const u32 *const tur_cells; extern const u32 *const burn_cells; extern const u32 *const legs_cells; extern const u32 *const gren_cells; extern const u32 *const expl_cells; extern const u16 *const pt_nfr; extern const u32 *const pt_data; extern const u32 *const hb_cells; extern const u32 *const gc_cells; extern const u8 *const end_txt;\n#define FONT_BASE %d\n#define N_SEG %d\n#define N_FONT %d\n#define N_SPAWN %d\n#define N_WALLS %d\n#define N_FORT %d\n#define POOL %d\n#define SET2_ROW %d\n#define NT %d\n#define N_FONTCELLS %d\n'%(FONTABS,len(runs),len(CH),len(spawn),len(walls),len(fort),POOL,SET2_ROW,NT,len(fcells)))
with open('gptr.c','w') as f:
    f.write('#include "gdata.h"\n')
    f.write('extern const u16 arr_pal0[],arr_pal1[],arr_pal2[],arr_pal3[],arr_t2c[],arr_map[]; extern const u32 arr_terrain[],arr_spr[],arr_font[],arr_font_g[]; extern const u16 arr_spawn[]; extern const u8 arr_raw[],arr_attr[]; extern const u16 arr_fort[]; extern const u16 arr_walls[]; extern const u16 arr_seg[]; extern const u16 arr_pt_hdr[],arr_pt_run[],arr_pt_nfr[]; extern const u32 arr_pt_data[]; extern const u32 arr_torso[],arr_gren[],arr_expl[],arr_hull[],arr_tur[],arr_burn[],arr_legs[],arr_hb[],arr_gc[]; extern const u8 arr_endtxt[];\n')
    f.write('/* absolute pointers: code reaches big data through these (clang only emits 16-bit PC-relative addressing) */\n')
    f.write('const u16 *const pal0=arr_pal0; const u16 *const pal1=arr_pal1; const u16 *const pal2=arr_pal2; const u16 *const pal3=arr_pal3; const u16 *const tile2cell=arr_t2c;\n')
    f.write('const u16 *const levelmap=arr_map; const u32 *const terrain_cells=arr_terrain; const u32 *const spr_cells=arr_spr; const u32 *const font_cells=arr_font; const u32 *const font_cells_g=arr_font_g; const u16 *const spawn_tab=arr_spawn; const u8 *const raw_map=arr_raw; const u8 *const tile_attr=arr_attr; const u16 *const wall_tab=arr_walls; const u16 *const seg_tab=arr_seg; const u16 *const fort_tab=arr_fort;\n')
    f.write('const u32 *const hb_cells=arr_hb; const u32 *const gc_cells=arr_gc; const u8 *const end_txt=arr_endtxt; const u32 *const torso_cells=arr_torso; const u32 *const hull_cells=arr_hull; const u32 *const tur_cells=arr_tur; const u32 *const burn_cells=arr_burn; const u32 *const legs_cells=arr_legs; const u32 *const gren_cells=arr_gren; const u32 *const expl_cells=arr_expl; const u16 *const pt_hdr=arr_pt_hdr; const u16 *const pt_run=arr_pt_run; const u16 *const pt_nfr=arr_pt_nfr; const u32 *const pt_data=arr_pt_data;\n')
    f.write('const u16 gpose_t[9]={S_GT_UL,S_GT_UP,S_GT_UR,S_GT_L,S_BST,S_GT_R,S_BSL,S_BST,S_BSR};\nconst u16 gpose_l[9]={S_GL_UL,S_GL_UP,S_GL_UR,S_GL_L,S_BLS,S_GL_R,S_BLSL,S_BLS,S_BLSR};\n')
    f.write('const u16 zpose_t[9]={S_ZT_U,S_ZT_U,S_ZT_U,S_ZT_L,S_ZT_D,S_ZT_R,S_ZT_D,S_ZT_D,S_ZT_D};\nconst u16 zpose_l[9]={S_ZL_U,S_ZL_U,S_ZL_U,S_ZL_L,S_ZL_D,S_ZL_R,S_ZL_D,S_ZL_D,S_ZL_D};\n')
