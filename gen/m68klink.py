#!/usr/bin/env python3
"""Tiny static linker for m68k ELF32-BE relocatable objects -> Sega Genesis ROM.
Layout: .vectors@0, .header@0x100, then .text/.rodata (+ .data init image) from 0x200 in ROM;
.data VMA and .bss in work RAM at 0xFF0000 (data copied at startup by crt, symbols __data_*, __bss_* provided).
Usage: m68klink.py -o rom.bin [-m map.txt] [--pad N] obj1.o obj2.o ..."""
import sys,struct,json
RAM=0xFF0000
HOLE_START,HOLE_END=0x3F7F6,0x40000   # the MegaSD / MD+ interface overlay hides this ROM window while it is open: nothing is placed there
R_32,R_16,R_8,R_PC32,R_PC16,R_PC8,R_PLT32,R_PLT16,R_PLT8=1,2,3,4,5,6,13,14,15
class Sec:
    def __init__(s,obj,idx,name,typ,flags,off,size,link,info,align,data):
        s.obj,s.idx,s.name,s.type,s.flags,s.size,s.align,s.data=obj,idx,name,typ,flags,size,align or 1,data; s.link,s.info=link,info; s.addr=None
class Obj:
    def __init__(s,path):
        d=open(path,'rb').read(); s.path=path; s.d=d
        assert d[:4]==b'\x7fELF' and d[4]==1 and d[5]==2, "need ELF32 big-endian: "+path
        (e_type,e_machine,_,_,_,shoff,_,_,_,_,shentsize,shnum,shstrndx)=struct.unpack('>HHIIIIIHHHHHH',d[16:52])
        assert e_machine==4,"not m68k"
        raw=[]
        for i in range(shnum):
            raw.append(struct.unpack('>IIIIIIIIII',d[shoff+i*shentsize:shoff+(i+1)*shentsize]))
        stab=raw[shstrndx]; strs=d[stab[4]:stab[4]+stab[5]]
        def nm(o): return strs[o:strs.index(b'\0',o)].decode()
        s.secs=[]
        for i,(n,t,f,a,o,sz,l,inf,al,es) in enumerate(raw):
            data=b'' if t in(0,8) else d[o:o+sz]
            s.secs.append(Sec(s,i,nm(n),t,f,o,sz,l,inf,al,data))
        s.syms=[]; s.relas=[]
        for sec in s.secs:
            if sec.type==2:
                strt=s.secs[sec.link].data
                for k in range(len(sec.data)//16):
                    n,v,sz,info,oth,shn=struct.unpack('>IIIBBH',sec.data[k*16:k*16+16])
                    name=strt[n:strt.index(b'\0',n)].decode() if n else ''
                    s.syms.append((name,v,sz,info>>4,info&15,shn))
            if sec.type==4: s.relas.append(sec)
def link(objs,out,mapf,pad,data_base=None,data_names=(),layout_out=None,data_out=None,layout_in=None):
    secs=[x for o in objs for x in o.secs if (x.flags&2) and x.type in(1,8,14,15,16,17)]  # SHF_ALLOC
    rom=[]; ram_data=[]; bss=[]
    fixed={'.vectors':0,'.header':0x100}
    for x in secs:
        if x.name in fixed: x.addr=fixed[x.name]
    def al(v,a): return (v+a-1)//a*a
    pc=0x200
    def is_rom(x): return x.addr is None and x.type==1 and not x.flags&1 and not x.name.startswith('.data')
    first=objs[0]
    ftext=[x for x in first.secs if x in secs and is_rom(x) and x.name.startswith('.text')]
    mid=[x for x in first.secs if x in secs and is_rom(x) and x.name.startswith('.rodata')]
    for o in objs[1:]:
        if o.path.split('/')[-1].startswith('gptr'): mid+=[x for x in o.secs if x in secs and is_rom(x)]
    # functions with PC16 references (to .rodata / pointer tables in 'mid') go next to mid, the others at the outer ends,
    # so that the PC16 references stay within +-32 KB even when the first object's code is larger than 64 KB
    pcref=set()
    for rs in first.relas:
        for k in range(len(rs.data)//12):
            ty=struct.unpack('>I',rs.data[k*12+4:k*12+8])[0]&255
            if ty in (R_PC16,R_PLT16): pcref.add(rs.info); break
    refs=[x for x in ftext if x.idx in pcref]; others=[x for x in ftext if x.idx not in pcref]
    def halves(lst):
        tot=sum(x.size for x in lst); acc=0; a=[]
        for x in lst:
            if acc*2>=tot: break
            a.append(x); acc+=x.size
        return a,[x for x in lst if x not in a]
    oa,ob=halves(others); ra,rb=halves(refs)
    order=oa+ra+mid+rb+ob
    done=set(id(x) for x in order)
    dsecs=[]   # engine/data split: sections of the data objects (in the order the objects were given) go to a block at data_base
    if data_base is not None:
        for nm in data_names:
            for o in objs:
                if o.path.split('/')[-1]==nm: dsecs+=[x for x in o.secs if x in secs and is_rom(x)]
        done|=set(id(x) for x in dsecs)
    order+=[x for x in secs if id(x) not in done and is_rom(x)]
    pend=[x for x in order if is_rom(x)]
    while pend:
        x=pend.pop(0)
        pc=al(pc,max(x.align,2))
        if pc<HOLE_END and pc+x.size>HOLE_START:   # would touch the MD+ overlay window: first fill the space before it with later sections that fit, then jump over it
            fit=[y for y in pend if al(pc,max(y.align,2))+y.size<=HOLE_START]
            if fit:
                y=max(fit,key=lambda q:q.size); pend.remove(y); pend.insert(0,x); pend.insert(0,y); continue
            pc=al(HOLE_END,max(x.align,2))
        x.addr=pc; pc+=x.size
    rom_end=pc
    data_end=None
    if data_base is not None:
        if rom_end>data_base: raise SystemExit("engine code (%x) runs into the data block at %x"%(rom_end,data_base))
        pc=data_base
        pend=list(dsecs)
        while pend:
            x=pend.pop(0)
            pc=al(pc,max(x.align,2))
            if pc<HOLE_END and pc+x.size>HOLE_START:   # same rule as for code: fill the space before the MD+ window with the largest later section that fits, then jump over it
                fit=[y for y in pend if al(pc,max(y.align,2))+y.size<=HOLE_START]
                if fit:
                    y=max(fit,key=lambda q:q.size); pend.remove(y); pend.insert(0,x); pend.insert(0,y); continue
                pc=al(HOLE_END,max(x.align,2))
            x.addr=pc; pc+=x.size
        data_end=pc
        if layout_in: data_end=json.load(open(layout_in))['end']
        rom_end=max(rom_end,data_end)
    ram=RAM; dstart=ram
    for x in secs:
        if x.addr is None and x.type==1 and x.name.startswith('.data'):
            ram=al(ram,max(x.align,2)); x.addr=ram; ram+=x.size
    dend=ram; bstart=ram
    for x in secs:
        if x.addr is None and (x.type==8 or x.name.startswith('.bss')):
            ram=al(ram,max(x.align,2)); x.addr=ram; ram+=x.size
    bend=ram
    # remaining writable progbits (e.g. .data.*) handled above; anything unplaced:
    for x in secs:
        if x.addr is None: raise SystemExit("unplaced section %s in %s"%(x.name,x.obj.path))
    # data init image placed after rom code
    dinit=al(rom_end,4); datasecs=[x for x in secs if x.type==1 and x.addr>=RAM]
    init_img=b''
    for x in sorted(datasecs,key=lambda s:s.addr):
        gap=x.addr-dstart-len(init_img); init_img+=b'\0'*gap+x.data
    rom_size=dinit+len(init_img)
    img=bytearray(rom_size)
    # symbols
    gsyms={'__data_load':dinit,'__data_start':dstart,'__data_end':dstart+len(init_img),'__bss_start':bstart,'__bss_end':bend,'__ram_end':bend}
    for o in objs:
        for (name,v,sz,bind,typ,shn) in o.syms:
            if shn==0 or not name or typ==4: continue
            if bind in (1,2):
                a=v if shn==0xFFF1 else o.secs[shn].addr+v
                if name in gsyms and bind==1 and gsyms[name]!=a and name in [n for (n,*_) in o.syms]: pass
                gsyms[name]=a
    if layout_in:
        for k,v in json.load(open(layout_in))['syms'].items(): gsyms[k]=v
    for o in objs:
        for rs in o.relas:
            tgt=o.secs[rs.info]
            if tgt.addr is None or not(tgt.flags&2): continue
            buf=bytearray(tgt.data)
            for k in range(len(rs.data)//12):
                off,info,add=struct.unpack('>IIi',rs.data[k*12:k*12+12]); si,ty=info>>8,info&255
                name,v,sz,bind,typ,shn=o.syms[si]
                if shn==0xFFF1: S=v
                elif shn==0:
                    if name not in gsyms: raise SystemExit("undefined symbol: "+name)
                    S=gsyms[name]
                else: S=o.secs[shn].addr+v
                P=tgt.addr+off
                if ty==R_32: buf[off:off+4]=struct.pack('>I',(S+add)&0xFFFFFFFF)
                elif ty==R_16: buf[off:off+2]=struct.pack('>H',(S+add)&0xFFFF)
                elif ty==R_8: buf[off:off+1]=bytes([(S+add)&0xFF])
                elif ty==R_PLT32 and off>=2 and buf[off-2:off] in (b'\x4e\xb9',b'\x4e\xf9'):
                    buf[off:off+4]=struct.pack('>I',(S+add)&0xFFFFFFFF)   # LLVM quirk: jsr/jmp abs.l tagged PLT32 => absolute
                elif ty in(R_PC32,R_PLT32): buf[off:off+4]=struct.pack('>i',S+add-P)
                elif ty in(R_PC16,R_PLT16):
                    r=S+add-P
                    if not -32768<=r<32768: raise SystemExit("PC16 out of range at %s+%x (%s) in %s: S=%x P=%x"%(tgt.name,off,name,getattr(o,"path",o),S+add,P))
                    buf[off:off+2]=struct.pack('>h',r)
                elif ty in(R_PC8,R_PLT8):
                    r=S+add-P
                    if not -128<=r<128: raise SystemExit("PC8 out of range")
                    buf[off:off+1]=struct.pack('>b',r)
                else: raise SystemExit("unsupported reloc type %d (%s)"%(ty,name))
            tgt.data=bytes(buf)
    for x in secs:
        if x.type==1 and x.addr<RAM: img[x.addr:x.addr+x.size]=x.data
    img[dinit:dinit+len(init_img)]=init_img
    if pad and len(img)%pad: img+=b'\0'*(pad-len(img)%pad)
    if len(img)>0x1A8: img[0x1A4:0x1A8]=struct.pack('>I',len(img)-1)   # header ROM end address
    if len(img)>0x200: img[0x18E:0x190]=struct.pack('>H',sum(struct.unpack('>%dH'%((len(img)-0x200)//2),bytes(img[0x200:len(img)&~1])))&0xFFFF)   # header checksum: sum of the 16-bit words from $200 to the end (byo/inject.py recomputes it after the data block is written)
    if layout_out:
        dsyms={}
        for nm in data_names:
            for o in objs:
                if o.path.split('/')[-1]==nm:
                    for (name,v,sz,bind,typ,shn) in o.syms:
                        if shn!=0 and name and typ!=4 and bind in (1,2) and shn!=0xFFF1: dsyms[name]=o.secs[shn].addr+v
        json.dump({'base':data_base,'end':data_end,'syms':dsyms},open(layout_out,'w'),indent=0,sort_keys=True)
        open(data_out,'wb').write(bytes(img[data_base:data_end]))
    open(out,'wb').write(img)
    if mapf:
        with open(mapf,'w') as m:
            for k,v in sorted(gsyms.items(),key=lambda kv:kv[1]): m.write("%08x %s\n"%(v,k))
    print("linked %d bytes, rom code end %x, data init %d bytes, ram %x-%x"%(len(img),rom_end,len(init_img),RAM,bend))
if __name__=="__main__":
    a=sys.argv[1:]; out='rom.bin'; mapf=None; pad=0; files=[]; kw={}
    i=0
    while i<len(a):
        if a[i]=='-o': out=a[i+1]; i+=2
        elif a[i]=='-m': mapf=a[i+1]; i+=2
        elif a[i]=='--pad': pad=int(a[i+1],0); i+=2
        elif a[i]=='--data-base': kw['data_base']=int(a[i+1],0); i+=2
        elif a[i]=='--data-objs': kw['data_names']=a[i+1].split(','); i+=2
        elif a[i]=='--layout-out': kw['layout_out']=a[i+1]; i+=2
        elif a[i]=='--data-out': kw['data_out']=a[i+1]; i+=2
        elif a[i]=='--layout-in': kw['layout_in']=a[i+1]; i+=2
        else: files.append(a[i]); i+=1
    link([Obj(f) for f in files],out,mapf,pad,**kw)
