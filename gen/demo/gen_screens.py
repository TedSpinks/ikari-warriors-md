#!/usr/bin/env python3
"""Screen data for the title / ranking screens: scrdata.c + scrdata.h.
 - screen font: 8x8, ink colour 1 (palette line chooses the colour), transparent background; chars in SCH
 - title picture (Amiga title_picture, 320x200) as 4bpp cells + 40x25 map (palette line 3) + palette"""
import json
here='.'
SCH="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ -.:<>!/{"   # '{' = backspace arrow glyph
G={'0':"01110,10001,10011,10101,11001,10001,01110",'1':"00100,01100,00100,00100,00100,00100,01110",'2':"01110,10001,00001,00110,01000,10000,11111",
'3':"11110,00001,00001,01110,00001,00001,11110",'4':"00010,00110,01010,10010,11111,00010,00010",'5':"11111,10000,11110,00001,00001,10001,01110",
'6':"00110,01000,10000,11110,10001,10001,01110",'7':"11111,00001,00010,00100,01000,01000,01000",'8':"01110,10001,10001,01110,10001,10001,01110",
'9':"01110,10001,10001,01111,00001,00010,01100",'A':"01110,10001,10001,11111,10001,10001,10001",'B':"11110,10001,10001,11110,10001,10001,11110",
'C':"01110,10001,10000,10000,10000,10001,01110",'D':"11100,10010,10001,10001,10001,10010,11100",'E':"11111,10000,10000,11110,10000,10000,11111",
'F':"11111,10000,10000,11110,10000,10000,10000",'G':"01110,10001,10000,10111,10001,10001,01111",'H':"10001,10001,10001,11111,10001,10001,10001",
'I':"01110,00100,00100,00100,00100,00100,01110",'J':"00111,00010,00010,00010,00010,10010,01100",'K':"10001,10010,10100,11000,10100,10010,10001",
'L':"10000,10000,10000,10000,10000,10000,11111",'M':"10001,11011,10101,10101,10001,10001,10001",'N':"10001,11001,10101,10011,10001,10001,10001",
'O':"01110,10001,10001,10001,10001,10001,01110",'P':"11110,10001,10001,11110,10000,10000,10000",'Q':"01110,10001,10001,10001,10101,10010,01101",
'R':"11110,10001,10001,11110,10100,10010,10001",'S':"01111,10000,10000,01110,00001,00001,11110",'T':"11111,00100,00100,00100,00100,00100,00100",
'U':"10001,10001,10001,10001,10001,10001,01110",'V':"10001,10001,10001,10001,10001,01010,00100",'W':"10001,10001,10001,10101,10101,10101,01010",
'X':"10001,10001,01010,00100,01010,10001,10001",'Y':"10001,10001,01010,00100,00100,00100,00100",'Z':"11111,00001,00010,00100,01000,10000,11111",
' ':"00000,00000,00000,00000,00000,00000,00000",'-':"00000,00000,00000,11111,00000,00000,00000",'.':"00000,00000,00000,00000,00000,01100,01100",
':':"00000,01100,01100,00000,01100,01100,00000",'<':"00010,00100,01000,10000,01000,00100,00010",'>':"01000,00100,00010,00001,00010,00100,01000",
'!':"00100,00100,00100,00100,00100,00000,00100",'/':"00001,00010,00010,00100,01000,01000,10000",'{':"00000,00100,01000,11111,01000,00100,00000"}
def cellw(px):  # 8x8 list of palette indices -> 8 u32 words
    return [sum(px[y][x]<<(28-4*x) for x in range(8)) for y in range(8)]
# arcade font (data/hud/arcade_font.json, arcade_font.py): 4 colours on a black cell, palette index = 1 black, 2 blue-grey, 3 light grey, 4 green (scr_begin sets the lines).
# Glyphs the arcade font lacks ('<' '>' '/' and the backspace arrow) keep the hand-made shapes: ink 3 (light grey) on a black cell with the shadow dropped. Space stays transparent (arcade).
AF=json.load(open('data/hud/arcade_font.json'))
# menu arrow '>' drawn in the arcade font's own style (left highlight 2, body 1, shadow 3), 2 px strokes
AF['>']=[[('.123'.index(c)) for c in r] for r in ["...23...","...231..","2333311.","21111113","2222211.","...221..","...2...."]]+[[0]*8]
font=[]; font_shd=[]; font_grad=[]
for ch in SCH:
    if ch in AF:
        px=[[v+1 for v in row] for row in AF[ch]]
    elif ch==' ':
        px=[[0]*8 for _ in range(8)]
    else:
        px=[[1]*8 for _ in range(8)]
        for y,r in enumerate(G[ch].split(',')):
            for x,b in enumerate(r):
                if b=='1': px[y][x+1]=3
    font.append(cellw(px))
    # title-menu variant: flat ink (index 2) with a one-pixel drop shadow down and right (index 4) on the black cell (index 1); transparent stays transparent
    if ch==' ': font_shd.append(cellw(px))
    else:
        mk=[[px[y][x]>=2 for x in range(8)] for y in range(8)]
        q=[[1]*8 for _ in range(8)]
        for y in range(8):
            for x in range(8):
                if mk[y][x]: q[y][x]=2
                elif x>0 and y>0 and mk[y-1][x-1]: q[y][x]=4
        font_shd.append(cellw(q))
    # Amiga ranking look: the glyph shape in flat ink that changes per glyph row (index 2,3,3,4,4,6,6 = light to dark grey, set by the palette), black cell (index 1)
    _gi=[2,3,3,4,4,6,6,6]
    if ch==' ': font_grad.append(cellw(px))
    else: font_grad.append(cellw([[ (_gi[y] if px[y][x]>=2 else 1) for x in range(8)] for y in range(8)]))
# title picture
pix=bytearray(open('data/screens/title_picture_320x200_8bpp.bin','rb').read())
# copyright lines redrawn in the arcade font shape (7x7 glyphs, 7 px pitch) in the picture's own letter colours: rows 3,3,f,f,f,b,b = light to dark grey top to bottom, no black cell.
# The (c) signs stay; the old text is wiped to the grey (index 4); the SNK logo (x 40..88, rows 178..188) moves 8 px right to make room for "1986".
def _px(x,y): return pix[y*320+x]
def _setpx(x,y,v): pix[y*320+x]=v
_logo=[[_px(x,y) for x in range(40,89)] for y in range(178,189)]
for y in range(166,177):
    for x in range(14,210): _setpx(x,y,4)
for y in range(178,189):
    for x in range(14,246): _setpx(x,y,4)
for y,row in enumerate(_logo):
    for x,v in enumerate(row):
        if v!=4: _setpx(50+x,178+y,v)
_GRAD=[3,3,15,15,15,11,11]
def _text(x0,y0,t):
    for k,ch in enumerate(t):
        if ch==' ' or ch not in AF: continue
        for gy in range(7):
            for gx in range(8):
                if AF[ch][gy][gx]!=0: _setpx(x0+k*8+gx,y0+gy,_GRAD[gy])
_text(16,168,"1987 ELITE SYSTEMS.")
_text(16,180,"1986")
_text(102,180,"ELECTRONICS CORP.")
# leftmost pixel column was one pixel too low in the source picture: it takes the neighbouring column
for _y in range(200): pix[_y*320]=pix[_y*320+1]
# the bottom block (copyright lines, logos, bottom stripes: from picture row 166) moves down one text row (8 px); the picture becomes 26 rows, row 27 of the screen stays free for PUSH START
_SH=166
pix=bytearray(pix[:_SH*320])+bytearray([4]*(8*320))+bytearray(pix[_SH*320:])  
# the bullet on the left moves down one text row (8 px), 24 Nov: it is a 16 px wide column (cells tx 2,3); the vacated top rows become grey
_by=[y for y in range(80,_SH+8) if any(pix[y*320+x]!=4 for x in range(16,32))]
_y0,_y1=min(_by),max(_by); print('bullet rows',_y0,_y1)
assert _y1+8<_SH+8+2
for _y in range(_y1,_y0-1,-1):
    for _x in range(16,32): pix[(_y+8)*320+_x]=pix[_y*320+_x]
for _y in range(_y0,_y0+8):
    for _x in range(16,32): pix[_y*320+_x]=4
pal=json.load(open('data/screens/title_picture.json'))['palette_rgb12']
def gw(h): r,g,b=(int(c,16) for c in h); return ((b>>1)<<9)|((g>>1)<<5)|((r>>1)<<1)
tpal=[gw(h) for h in pal]
cells=[]; idx={}; tmap=[]
for ty in range(26):
    for tx in range(40):
        px=[[pix[(ty*8+y)*320+tx*8+x]&15 for x in range(8)] for y in range(8)]
        w=tuple(cellw(px))
        if w not in idx: idx[w]=len(cells); cells.append(w)
        tmap.append(idx[w])
# the bullet's tip (cells tx 2,3 of rows 12,13 since the bullet moved down a row) is drawn on plane A with the grey made transparent, so the scrolling banner lines don't drag it along
BUL_FIRST=len(cells)
for ty_ in (12,13):
    for tx_ in (2,3):
        px=[[ ({4:0,0:4}.get(pix[(ty_*8+y)*320+tx_*8+x]&15,pix[(ty_*8+y)*320+tx_*8+x]&15)) for x in range(8)] for y in range(8)]   # grey -> 0 (transparent), black -> 4; palette line 0 has entry 4 black
        cells.append(tuple(cellw(px)))
# muzzle flash (arcade: a plain round blob with a ragged edge, one colour): 16x16, red (index 6) for player 1, blue (index 9) for player 2; 4 cells each, column-major (sprite order)
import math, os
FLR=float(os.environ.get('FLR','2.9'))
def _blob():
    g=[[0]*16 for _ in range(16)]
    for y in range(16):
        for x in range(16):
            d=math.hypot(x-7.5,y-7.5)
            if d<FLR: g[y][x]=1
            elif d<FLR+1.6 and ((x*7+y*13+(x*y))%5)<3: g[y][x]=1
    return g
BLOB=_blob()
FLASH_FIRST=len(cells)
for col_ in (6,9):
    big=[[ (col_ if BLOB[y][x] else 0) for x in range(16)] for y in range(16)]
    for cx_ in range(2):
        for cy_ in range(2):
            cells.append(tuple(cellw([[big[cy_*8+y][cx_*8+x] for x in range(8)] for y in range(8)])))

# Sega boot logo (data/sega/sega_logo.json, read from a Genesis ROM supplied by the player (byo/extract_sega_logo.py): 48 tiles of 4 bpp (12x4 cells), 21 palette states of line 0, one state index per frame)
try: _SL=json.load(open('data/sega/sega_logo.json'))
except FileNotFoundError: _SL=dict(tiles=[0]*1536,states=[[0]*16]*21,seq=[0]*96)     # no Sega logo data (optional input): same sizes as the real logo (the prebuilt engine and the data layout do not depend on it), all black: the logo screen is black for about two seconds
_st=bytes(_SL['tiles']); sega_tiles=[int.from_bytes(_st[i:i+4],'big') for i in range(0,len(_st),4)]
sega_pal=[v for s_ in _SL['states'] for v in s_]
sega_seq=_SL['seq']
FONT_CELL=1; TITLE_CELL=FONT_CELL+len(font)
with open('scrdata.c','w') as f:
    f.write('/* generated by gen_screens.py -- do not edit */\ntypedef unsigned short u16; typedef unsigned int u32;\n')
    f.write('const u32 scr_font[%d]={%s};\n'%(len(font)*8,','.join('0x%x'%v for c in font for v in c)))
    f.write('const u32 scr_font_shd[%d]={%s};\n'%(len(font_shd)*8,','.join('0x%x'%v for c in font_shd for v in c)))
    f.write('const u32 scr_font_grad[%d]={%s};\n'%(len(font_grad)*8,','.join('0x%x'%v for c in font_grad for v in c)))
    f.write('const u32 title_cells[%d]={%s};\n'%(len(cells)*8,','.join('0x%x'%v for c in cells for v in c)))
    f.write('const u16 title_map[%d]={%s};\n'%(len(tmap),','.join(str(0x6000|(TITLE_CELL+t)) for t in tmap)))
    f.write('const u16 title_pal[16]={%s};\n'%','.join('0x%x'%v for v in tpal))
    f.write('const u32 sega_tiles[%d]={%s};\nconst u16 sega_pal[%d]={%s};\nconst u16 sega_seq[%d]={%s};\n'%(len(sega_tiles),','.join('0x%x'%v for v in sega_tiles),len(sega_pal),','.join(str(v) for v in sega_pal),len(sega_seq),','.join(str(v) for v in sega_seq)))
with open('gptr_scr.c','w') as f:   # pointer constants: the linker puts gptr*.o next to main's rodata (PC16 reach)
    f.write('/* generated by gen_screens.py */\ntypedef unsigned short u16; typedef unsigned int u32;\nextern const u32 scr_font[]; extern const u32 scr_font_shd[]; extern const u32 scr_font_grad[]; extern const u32 title_cells[]; extern const u16 title_map[]; extern const u16 title_pal[]; extern const u32 sega_tiles[]; extern const u16 sega_pal[]; extern const u16 sega_seq[];\n')
    f.write('const u32 *const p_sega_tiles=sega_tiles; const u16 *const p_sega_pal=sega_pal; const u16 *const p_sega_seq=sega_seq;\n')
    f.write('const u32 *const p_scr_font=scr_font; const u32 *const p_scr_font_shd=scr_font_shd; const u32 *const p_scr_font_grad=scr_font_grad; const u32 *const p_title_cells=title_cells; const u16 *const p_title_map=title_map; const u16 *const p_title_pal=title_pal;\n')
with open('scrdata.h','w') as f:
    f.write('/* generated by gen_screens.py */\nextern const u32 *const p_scr_font; extern const u32 *const p_scr_font_shd; extern const u32 *const p_scr_font_grad; extern const u32 *const p_title_cells; extern const u16 *const p_title_map; extern const u16 *const p_title_pal;\nextern const u32 *const p_sega_tiles; extern const u16 *const p_sega_pal; extern const u16 *const p_sega_seq;\n#define SEGA_NFRAMES %d\n'%len(sega_seq))
    f.write('#define SCR_FONT_CELL %d\n#define SCR_NFONT %d\n#define TITLE_CELL %d\n#define TITLE_NCELLS %d\n#define BUL_CELL %d\n#define FLASH_CELL %d\n'%(FONT_CELL,len(font),TITLE_CELL,len(cells),TITLE_CELL+BUL_FIRST,TITLE_CELL+FLASH_FIRST))
print('screen font',len(font),'title cells',len(cells))
