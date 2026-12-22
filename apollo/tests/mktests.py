"""mktests.py OUTDIR [SAMPLES]: test archives for the clients, written from the
format descriptions in the client sources. The contents are made up here (fixed
seed), so every archive has a reference: SHA-256 of what must come out.
Writes OUTDIR/set3 (whole archives), OUTDIR/dmg3 (five damaged copies of most of
them), OUTDIR/manifest3.json and dmg3.json. SAMPLES: a drawer with more archives
to damage. Runs on a Mac or Linux with Python 3 and compress."""
# Kinds in the manifest: file = xadUnFile, image = xadUnFile DISKIMAGE, disk = xadUnDisk.
import sys,os,struct,zlib,json,hashlib,random,subprocess,shutil
B=os.path.join(sys.argv[1],''); SAMPLES=sys.argv[2] if len(sys.argv)>2 else None; S=B+'set3/'; DM=B+'dmg3/'
for d in (S,DM): shutil.rmtree(d,True); os.makedirs(d)
W=lambda *v:struct.pack('>%dH'%len(v),*[x&0xffff for x in v]); L=lambda *v:struct.pack('>%dI'%len(v),*[x&0xffffffff for x in v])
w=lambda *v:struct.pack('<%dH'%len(v),*v); l=lambda *v:struct.pack('<%dI'%len(v),*v)
sha=lambda b:hashlib.sha256(b).hexdigest()
def crcarc(b,c=0):
    for x in b:
        c^=x
        for _ in range(8): c=(c>>1)^0xA001 if c&1 else c>>1
    return c
T21=[]
for i in range(256):
    k=i<<8
    for _ in range(8): k=((k<<1)^0x1021 if k&0x8000 else k<<1)&0xffff
    T21.append(k)
def crc21(b,c=0):
    for x in b: c=T21[(c>>8)^x]^((c<<8)&0xffff)
    return c
def crcolaf(b): # CompDisk's own order: the byte goes in at the bottom
    c=0
    for x in b: c=T21[c>>8]^((c<<8)&0xffff)^x
    return c
TA=[]
for i in range(256): TA.append(crcarc(bytes([i])))
def crcarc(b,c=0):
    for x in b: c=TA[(c^x)&255]^(c>>8)
    return c
man={}
def add(n,data,kind,mod,files,note=''):
    open(S+n,'wb').write(data); man[n]=dict(kind=kind,module=mod,size=len(data),sha256=sha(data),files=files,note=note)
def adddisk(n,data,mod,img,note=''): add(n,data,'disk',mod,{'image':sha(img)},note)
R=random.Random(1313)
words=[bytes(R.choice(b'abcdefghijklmnopqrstuvwxyz') for _ in range(R.randint(2,9))) for _ in range(800)]
text=b' '.join(R.choice(words) for _ in range(9000))+b'\n'; rnd=bytes(R.getrandbits(8) for _ in range(20011)); runs=b''.join(bytes([R.choice(b'\x00\x90\xe5\x81A')])*R.randint(1,300) for _ in range(200))+b'end'
esc=bytes([0x90,0x81,0x82,0xE5,0x90,0x90,0x81,0x82,0x81,0x81,0x82,0])*40+b'x'
FI={'text.txt':text,'random.bin':rnd,'runs.bin':runs,'esc.bin':esc}
def lzw(b,bits): # Mac's compress, without its 3 byte header
    r=subprocess.run(['compress','-c','-f','-b',str(bits)],input=b,capture_output=True).stdout
    assert r[:2]==b'\x1f\x9d' and r[2]&31==bits and r[2]&128,(r[:3],bits); return r[3:]
def runsof(b):
    i=0
    while i<len(b):
        j=i
        while j<len(b) and b[j]==b[i]: j+=1
        yield b[i],j-i; i=j
# ---------------------------------------------------------------- disk images
def cks(b): return (-sum(struct.unpack('>128I',b)))&0xffffffff
def nhash(n):
    h=len(n)
    for c in n.upper(): h=(h*13+c)&0x7ff
    return h%72
def adf(files,ffs,label):
    img=bytearray(1760*512); used={0,1,880,881}; nxt=[882]
    def alloc():
        b=nxt[0]
        while b in used: b=b+1 if b+1<1760 else 2
        used.add(b); nxt[0]=b+1 if b+1<1760 else 2; return b
    blocks={}
    def head(own,name,parent,sec):
        x=bytearray(512); struct.pack_into('>II',x,0,2,own); x[432]=len(name); x[433:433+len(name)]=name
        struct.pack_into('>III',x,420,17887,720,0); struct.pack_into('>I',x,500,parent); struct.pack_into('>i',x,508,sec); return x
    root=head(0,label,0,1); struct.pack_into('>I',root,12,72); struct.pack_into('>iI',root,312,-1,881); struct.pack_into('>III',root,484,17887,720,0); blocks[880]=root
    def link(par,name,b):
        o=24+4*nhash(name); old=struct.unpack_from('>I',blocks[par],o)[0]; struct.pack_into('>I',blocks[b],496,old); struct.pack_into('>I',blocks[par],o,b)
    dirs={b'':880}
    for path,data in files.items():
        parts=path.encode('latin1').split(b'/'); par=b''
        for q in parts[:-1]:
            k=par+q+b'/'
            if k not in dirs: b=alloc(); blocks[b]=head(b,q,dirs[par],2); dirs[k]=b; link(dirs[par],q,b)
            par=k
        b=alloc(); h=head(b,parts[-1],dirs[par],-3); struct.pack_into('>I',h,324,len(data)); blocks[b]=h; link(dirs[par],parts[-1],b)
        step=512 if ffs else 488; ch=[data[i:i+step] for i in range(0,len(data),step)]; db=[]
        cur=b
        for i,c in enumerate(ch):
            if i and i%72==0:
                e=alloc(); x=bytearray(512); struct.pack_into('>II',x,0,16,e); struct.pack_into('>I',x,500,b); struct.pack_into('>i',x,508,-3); blocks[e]=x; struct.pack_into('>I',blocks[cur],504,e); cur=e
            d=alloc(); db.append(d); struct.pack_into('>I',blocks[cur],308-4*(i%72),d); struct.pack_into('>I',blocks[cur],8,i%72+1)
        for i,(c,d) in enumerate(zip(ch,db)):
            if ffs: img[d*512:d*512+len(c)]=c
            else:
                x=bytearray(512); struct.pack_into('>5I',x,0,8,b,i+1,len(c),db[i+1] if i+1<len(db) else 0); x[24:24+len(c)]=c; struct.pack_into('>I',x,20,cks(x)); img[d*512:d*512+512]=x
        if db: struct.pack_into('>I',blocks[b],16,db[0])
    for b,x in blocks.items(): struct.pack_into('>I',x,20,0); struct.pack_into('>I',x,20,cks(x)); img[b*512:b*512+512]=x
    bm=bytearray(512)
    for b in range(2,1760):
        if b not in used: o=4+4*((b-2)//32); struct.pack_into('>I',bm,o,struct.unpack_from('>I',bm,o)[0]|1<<((b-2)%32))
    struct.pack_into('>I',bm,0,cks(bm)); img[881*512:882*512]=bm
    img[:4]=b'DOS'+bytes([1 if ffs else 0]); return bytes(img),used
big=bytes(R.getrandbits(8) for _ in range(60000))+text*3
DF={'text.txt':text,'random.bin':rnd,'runs.bin':runs,'Sub/deep.txt':b'deep\n','Sub/In ner/x y.txt':b'xy\n'*50,'big.bin':big,'empty':b''}
FF,used=adf(DF,True,b'Test13'); OF,_=adf(DF,False,b'Test13O')
h=lambda f:{k:sha(v) for k,v in f.items()}
add('ffs.adf',FF,'image','(library) Amiga file system',h(DF)); add('ofs.adf',OF,'image','(library) Amiga file system',h(DF))
def fat():
    F={'TEXT.TXT':text,'RANDOM.BIN':rnd,'RUNS.BIN':runs}; spt,tot=9,1440
    bs=bytearray(512); bs[0:11]=b'\xeb\x3c\x90MSDOS5.0'; struct.pack_into('<HBHBHHBHHHI',bs,11,512,2,1,2,112,tot,0xF9,3,spt,2,0); bs[38]=0x29; bs[43:62]=b'TEST13     FAT12   '; bs[510:]=b'\x55\xaa'
    ft=[0xff9,0xfff]; data=b''; root=b''
    for n,d in F.items():
        k=-(-len(d)//1024); c=len(ft); ft+=[c+i+1 for i in range(k-1)]+[0xfff]; a,b=n.split('.'); data+=d.ljust(k*1024,b'\0')
        root+=(a.ljust(8)+b.ljust(3)).encode()+b'\x20'+bytes(10)+w(0x6000,(2026-1980)<<9|12<<5|22,c)+l(len(d))
    ft+=[0]*(1026-len(ft)); fb=bytearray()
    for i in range(0,len(ft),2): a,b=ft[i],ft[i+1]; fb+=bytes([a&255,(a>>8)|((b&15)<<4),b>>4])
    fb=bytes(fb[:1536]).ljust(1536,b'\0')
    return (bytes(bs)+fb*2+root.ljust(112*32,b'\0')+data).ljust(tot*512,b'\0'),F
AT,AF=fat(); add('fat12.img',AT,'image','(library) FAT file system',h(AF))
cyl=[FF[i*11264:(i+1)*11264] for i in range(80)]; trk=[FF[i*5632:(i+1)*5632] for i in range(160)]
def enc90dms(b):
    o=bytearray()
    for c,n in runsof(b):
        while n:
            k=min(n,65535)
            if k>3 or c==0x90 and k>1: o+=bytes([0x90,k,c]) if k<255 else bytes([0x90,0xff,c])+W(k)
            elif c==0x90: o+=b'\x90\0'
            else: o+=bytes([c])*k
            n-=k
    return bytes(o)
def dms(modes):
    out=b''; tr=[]
    for i,c in enumerate(cyl):
        m=modes[i%len(modes)]; p=c if not m else enc90dms(c); tr.append((i,m,p,c))
    note=b'Test disk for xadmaster 13\n'; tr.insert(0,(-1,0,note,note))
    for i,m,p,c in tr:
        t=b'TR'+W(i,0,len(p),len(p),len(c))+bytes([0,m])+W(sum(c),crcarc(p)); out+=t+W(crcarc(t))+p
    hd=b' PRO'+L(1<<3,1797940800)+W(0,79)+L(len(out),901120)+W(0,0,0,0,1,2,0)+L(0)+W(0x6f,0x6f,2,modes[0]); assert len(hd)==50,len(hd)
    return b'DMS!'+hd+W(crcarc(hd))+out
adddisk('stored.dms',dms([0]),'DMS',FF); adddisk('simple.dms',dms([1]),'DMS',FF); adddisk('mixed.dms',dms([1,0]),'DMS',FF)
def msa(img,spt):
    o=W(0x0E0F,spt,1,0,len(img)//(spt*1024)-1)
    for i in range(0,len(img),spt*512):
        t=img[i:i+spt*512]; p=bytearray()
        for c,n in runsof(t): p+=bytes([0xE5,c])+W(n) if n>4 or c==0xE5 else bytes([c])*n
        if len(p)>=len(t): p=t
        o+=W(len(p))+p
    return o
adddisk('fat12.msa',msa(AT,9),'MSA',AT); adddisk('ffs.msa',msa(FF,11),'MSA',FF)
LAB=bytes(range(16))
def packdev(known):
    o=b'PKD\x13'+L(1760,512,2,5632,5632,0,0,0,0,0,0)+W(0,1 if known else 0); assert len(o)==52
    clr=set()
    if known:
        bm=[0]*55
        for b in range(2,1760):
            if b not in used and FF[b*512:b*512+512]==bytes(512): clr.add(b); bm[(b-2)//32]|=1<<((b-2)%32)
        o+=L(*bm)
    for t in range(160):
        k=[b for b in range(t*11,t*11+11) if b not in clr]; o+=b''.join(FF[b*512:b*512+512] for b in k)+LAB*len(k)
    return o
adddisk('all.pkd13',packdev(0),'PackDev',FF); adddisk('used.pkd13',packdev(1),'PackDev',FF)
o=b'DISKPACK'+W(1,0)+b'Test13'.ljust(30,b'\0'); assert len(o)==42
adddisk('stored.pdsk',o+b''.join(W(11264)+L(42+960+i*11264,0)+b'\x01\0' for i in range(80))+FF,'PackDisk',FF)
def cop(mode,enc):
    o=b'COP0'+L(0x932AE3DB)+mode+L(0,79,2,512,2,11,0,80)
    for c in cyl:
        if mode==bytes(4): o+=L(len(c))+c
        else: p=enc(c); o+=L(len(p)+8,len(p),len(c))+p
    return o
def runl(b):
    o=bytearray(); lit=bytearray()
    def fl():
        nonlocal lit
        while lit: o.append(len(lit[:128])-1); o.extend(lit[:128]); lit=lit[128:]
    for c,n in runsof(b):
        while n>=3: fl(); k=min(n,130); o.extend([258-k,c]); n-=k
        lit+=bytes([c])*n
    fl(); return bytes(o) if len(o)!=len(b) else b
adddisk('stored.cop',cop(bytes(4),None),'COP',FF); adddisk('runl.cop',cop(b'runl',runl),'COP',FF)
def compdisk(pack):
    o=b'COMP'+L(5,0,0)
    for i,c in enumerate(cyl):
        p=lzw(c,12) if pack else b''
        if len(p)>=11264: p=b''
        o+=L(len(p))+W(crcolaf(c))+(p or c)
    return o
adddisk('stored.compdisk',compdisk(0),'AMPK (CompDisk)',FF); adddisk('lzw.compdisk',compdisk(1),'AMPK (CompDisk)',FF)
def enc90arc(b):
    o=bytearray()
    for c,n in runsof(b):
        while n:
            k=min(n,255)
            if c==0x90: o+=b'\x90\0'; k=1
            elif k>3: o+=bytes([c,0x90,k])
            else: o+=bytes([c])*k
            n-=k
    return bytes(o)
def warp(ty):
    o=b''
    for i,t in enumerate(trk):
        d=t+LAB*11; p=d if ty==0 else enc90arc(d) if ty==3 else b'\x0c'+lzw(enc90arc(d),12); y=ty
        if len(p)>=5808: p=d; y=0
        o+=b'Warp v1.1\0\0'+bytes([i>>1])+(b'BO' if i&1 else b'TO')+b'P\0\0\x01\0'+bytes([y])+W(crcarc(d))+L(len(p))+p
    return o
adddisk('stored.wrp',warp(0),'AMPK (Warp)',FF); adddisk('rle.wrp',warp(3),'AMPK (Warp)',FF); adddisk('lzw.wrp',warp(1),'AMPK (Warp)',FF)
adddisk('stored.zap',L(36)+b'ZAP V1.41'.ljust(36,b'\0')+L(0)+b''.join(L(90112)+FF[i*90112:(i+1)*90112] for i in range(10)),'ZAP',FF)
ck=lambda b:(sum(struct.unpack('>%dH'%(len(b)//2),b))+7)&0xffffffff
inf=W(0)+b'\xff'*10+bytes(56)+L(0,0,0)+L(*[(11264<<16)|(ck(c)&0xffff) for c in cyl]); assert len(inf)==400
adddisk('stored.dimp',b'DIMP'+L(404,ck(inf))+inf+FF,'DImp',FF)
# TR-DOS image
im=bytearray(655360); tf=[]; pos=16
for i,(n,d) in enumerate((('test',text[:5000]),('data',rnd[:700]))):
    k=-(-len(d)//256); e=n.ljust(8).encode()+b'C'+w(0x8000,len(d))+bytes([k,pos%16,pos//16]); im[i*16:i*16+16]=e; im[pos*256:pos*256+len(d)]=d
    hb=bytearray(e[:13])+b'\0'+bytes([k]); c=sum(x*257+j for j,x in enumerate(hb))&0xffff; tf.append((n.ljust(8)+'.!C',bytes(hb)+w(c)+bytes(im[pos*256:(pos+k)*256]))); pos+=k
im[2048+225]=pos%16; im[2048+226]=pos//16; im[2048+227]=0x16; im[2048+228]=2; struct.pack_into('<H',im,2048+229,2560-pos); im[2048+231]=0x10
add('two.trd',bytes(im),'image','TR-DOS',h(dict(tf)))
# ---------------------------------------------------------------- file archives
def arc(m):
    o=b''
    for n,d in FI.items():
        p={2:lambda:d,3:lambda:enc90arc(d),8:lambda:b'\x0c'+lzw(enc90arc(d),12)}[m]()
        o+=bytes([0x1a,m])+n.encode().ljust(13,b'\0')+l(len(p))+w((2026-1980)<<9|12<<5|22,0x6000,crcarc(d))+l(len(d))+p
    return o+b'\x1a\0'
for m,n in ((2,'stored'),(3,'packed'),(8,'lzw')): add(n+'.arc',arc(m),'file','AMPK (ARC)',h(FI))
z=subprocess.run(['compress','-c','-f'],input=text,capture_output=True).stdout; add('text.txt.Z',z,'file','AMPK (compress)',{'text.txt':sha(text)})
def cab(m):
    raw=b''.join(FI.values()); blk=[raw[i:i+32768] for i in range(0,len(raw),32768)]; dat=b''
    for i,b in enumerate(blk):
        if m:
            c=zlib.compressobj(9,zlib.DEFLATED,-15,zdict=blk[i-1]) if i else zlib.compressobj(9,zlib.DEFLATED,-15); p=b'CK'+c.compress(b)+c.flush()
        else: p=b
        dat+=l(0)+w(len(p),len(b))+p
    ff=b''; off=0
    for n,d in FI.items(): ff+=l(len(d),off)+w(0,(2026-1980)<<9|12<<5|22,0x6000,0x20)+n.encode()+b'\0'; off+=len(d)
    fo=36+8; do=fo+len(ff)
    return b'MSCF'+l(0,do+len(dat),0,fo,0)+bytes([3,1])+w(1,len(FI),0,1313,0)+l(do)+w(len(blk),m)+ff+dat
add('stored.cab',cab(0),'file','CAB',h(FI)); add('mszip.cab',cab(1),'file','CAB',h(FI))
hf={'Sub/'+n if n=='esc.bin' else n:d for n,d in FI.items()}; o=b'HA'+w(len(hf))
for n,d in hf.items():
    a,b=n.rsplit('/',1) if '/' in n else ('',n); o+=b'\x20'+l(len(d),len(d),zlib.crc32(d),1797940800)+(a+('\xff' if a else '')).encode('latin1')+b'\0'+b.encode()+b'\0\x02\x01\x20'+d
add('stored.ha',o,'file','HA (GPL)',h(hf))
o=b''
for n,d in FI.items(): e=n.encode()+b'\0'; e+=b'\0'*(len(e)&1); d2=d; o+=bytes([0,0])+W(len(e))+L(len(d),0,(2026-1976)<<20|12<<16|21<<11|12<<6<<0)+e+d2
add('stored.lhf',b'LhF\0'+L(len(o)+8)+o,'file','LhF',h(FI))
o=b''
for n,d in FI.items(): e=n.encode()+b'\0'; o+=b'FILE'+L(22+len(e))+bytes([0,0,1,0])+W(0x414D)+L(len(d))+bytes([126,12,22,12,0,0])+W(crcarc(d))+L(0)+e+b'\0'*(len(e)&1)+b'BODY'+L(len(d))+d+b'\0'*(len(d)&1)
o=b'CDAFNAME'+L(6)+b'shrink'+o; add('stored.shrink',b'FORM'+L(len(o))+o,'file','IFF-CDAF (Shrink)',h(FI))
def sit(m):
    o=b''
    for n,d in FI.items():
        if m==0: p=d
        elif m==1: p=enc90arc(d)
        else: p=lzw(d,14)
        e=bytes([0,m,len(n)])+n.encode().ljust(63,b'\0')+b'TEXTttxt'+W(0)+L(0xE7000000,0xE7000000,0,len(d),0,len(p))+W(0,crcarc(d))+bytes(6); assert len(e)==110; o+=e+W(crcarc(e))+p
    return b'SIT!'+W(len(FI))+L(len(o)+22)+b'rLau\x01'+bytes(7)+o
for m,n in ((0,'stored'),(1,'rle'),(2,'lzc')): add(n+'.sit',sit(m),'file','StuffIt',h(FI))
def mbin(n,d,r):
    e=bytearray(128); e[1]=len(n); e[2:2+len(n)]=n.encode(); e[65:73]=b'TEXTttxt'; struct.pack_into('>IIII',e,83,len(d),len(r),0xE7000000,0xE7000000); e[122]=e[123]=129; struct.pack_into('>H',e,124,crc21(e[:124])); p=lambda x:x+bytes(-len(x)%128); return bytes(e)+p(d)+p(r)
add('two-forks.bin',mbin('text.txt',text,rnd),'file','StuffIt (MacBinary)',{'text.txt':sha(text),'text.txt.rsrc':sha(rnd)})
e=bytes([8])+b'text.txt'.ljust(63,b'\0')+b'TEXTttxt'+W(0,0)+L(len(text),len(rnd),0xE7000000,0xE7000000); e+=W(crc21(e)); assert len(e)==94
add('stored.pit',b'PMag'+e+text+rnd+W(crc21(text+rnd))+b'PEnd','file','StuffIt (PackIt)',{'text.txt':sha(text),'text.txt.rsrc':sha(rnd)})
def enc8182(b):
    o=bytearray(); pr=0
    for c,n in runsof(b):
        if c==0x81: o+=b'\x81'*n
        elif c==0x82: 
            for k in range(n): o+=b'\x82\0' if (k==0 and pr==0x81) else b'\x82'
        else:
            while n: k=min(n,255); o+=bytes([c,0x81,0x82,k]) if k>4 else bytes([c])*k; n-=k
        pr=c
    return bytes(o)
def ddar():
    e=b'DDAR'+bytes(72); o=e+W(crc21(e))
    for i,(n,d) in enumerate(FI.items()):
        st=i&1
        x=bytearray(124); x[:4]=b'DDAR'; x[8]=len(n); x[9:9+len(n)]=n.encode(); struct.pack_into('>IIII',x,74,len(d),0,0xE7000000,0xE7000000); x[90:98]=b'TEXTttxt'; x[98]=0x20 if st else 0; struct.pack_into('>H',x,118,sum(d)&0xffff); struct.pack_into('>H',x,122,crc21(x[:122])); o+=bytes(x)
        if st: o+=d
        else:
            p=b'\1'+bytes(15)+enc8182(d); y=bytearray(84); y[:4]=b'\xab\xcd\0\x54'; struct.pack_into('>IIIIBB',y,4,len(d),len(p),0,0,8,0); y[32:40]=b'TEXTttxt'; struct.pack_into('>H',y,48,crcarc(d)); struct.pack_into('>H',y,82,crc21(y[:82])); o+=bytes(y)+p+bytes(84) # the client looks 84 bytes further on; no real sample to check that
    return o
add('rle.ddar',ddar(),'file','DiskDoubler 1',h(FI))
def cpt():
    dat=b''; ix=b''
    for n,d in FI.items():
        p=enc8182(d); ix+=bytes([len(n)])+n.encode()+b'\x01'+L(8+len(dat))+b'TEXTttxt'+L(0xE7000000,0xE7000000)+W(0)+L(zlib.crc32(d)^0xffffffff)+W(0)+L(0,len(d),0,len(p)); dat+=p
    ix=W(len(FI))+b'\0'+ix
    return b'\x01\x01'+W(0)+L(8+len(dat))+dat+L(zlib.crc32(ix)^0xffffffff)+ix
add('rle.cpt',cpt(),'image','DiskDoubler (Compactor)',h(FI))
def ar(gnu):
    F=dict(FI); F['a-long-name-for-ar-tests.txt']=b'long\n'; o=b'!<arch>\n'; names=b''
    if gnu:
        for n in F:
            if len(n)>15: names+=n.encode()+b'/\n'
        o+=b'//'.ljust(48)+str(len(names)).encode().ljust(10)+b'`\n'+names+b'\n'*(len(names)&1)
    for n,d in F.items():
        if len(n)>15: f=b'/0' if gnu else b'#1/%d'%len(n); d=d if gnu else n.encode()+d
        else: f=n.encode()+(b'/' if gnu else b'')
        o+=f.ljust(16)+b'1797940800  0     0     100644  '+str(len(d)).encode().ljust(10)+b'`\n'+d+b'\n'*(len(d)&1)
    return o,F
for g,n in ((1,'gnu.a'),(0,'bsd.a')): d,F=ar(g); add(n,d,'file','ar (GPL)',h(F))
o=b''; e=b''
for n,d in FI.items(): e+=n.encode().ljust(56,b'\0')+l(12+len(o),len(d)); o+=d
add('stored.pak',b'PACK'+l(12+len(o),len(e))+o+e,'file','id (PAK)',h(FI))
o=b''; e=b''
for n,d in FI.items(): e+=l(12+len(o),len(d),len(d))+b'\x40\0\0\0'+n.encode().ljust(16,b'\0'); o+=d
add('stored.wad2',b'WAD2'+l(len(FI),12+len(o))+o+e,'file','id (WAD2)',None,'the module adds its own endings')
o=bytearray(0x264)
for i,v in ((0,0x3F3),(15,0x4EAEFDD8),(17,0x4A806700),(19,0x01142E28),(20,0x00A07254),(21,0x2F410020)): struct.pack_into('>I',o,i*4,v)
for n,d in FI.items(): q=d+b'\0'*(len(d)&1); o+=L(24+len(q),len(d))+n.encode().ljust(16,b'\0')+q
add('stored.mxm',bytes(o)+bytes(24),'file','MXM-SimpleArc',h(FI))
# XPK inside: raw chunks in an XPKF stream
def xpk(b):
    def ch(t,d):
        q=d+bytes(-len(d)%4); c=0
        for i in range(0,len(q),2): c^=q[i]<<8|q[i+1]
        x=bytes([t,0])+W(c,len(d),len(d)); k=0
        for y in x: k^=y
        return bytes([t,k])+x[2:]+q
    body=b''.join(ch(0,b[i:i+16384]) for i in range(0,len(b),16384))+ch(15,b''); hd=b'XPKF'+L(28+len(body))+b'NONE'+L(len(b))+b[:16]+bytes([0,0,1,1]); k=0
    for y in hd: k^=y
    return hd[:33]+bytes([k])+hd[34:]+body
X=[xpk(c) for c in cyl]
adddisk('xpk.mdc',b'MDC\0'+W(0,79)+L(11264,0x15858)+b''.join(b'MDC'+bytes([i])+x[0:0]+x for i,x in enumerate(X)),'MDC (XPK)',FF,'xpk')
adddisk('xpk.msh',b'MSH'+b''.join(b'D'+bytes([i*2,2])+L(len(x))+x for i,x in enumerate(X)),'xMash (XPK)',FF,'xpk')
o=b'DISKPACK'+W(1,0)+b'Test13'.ljust(30,b'\0'); p=42+960
for x in X: o+=W(len(x))+L(p,0)+b'\0\0'; p+=len(x)
adddisk('xpk.pdsk',o+b''.join(X),'PackDisk (XPK)',FF,'xpk')
json.dump(man,open(B+'manifest3.json','w'),indent=1,sort_keys=True)
# ---------------------------------------------------------------- damaged
src=[(n,open(S+n,'rb').read()) for n in sorted(man) if not n.startswith(('mixed','bsd','rle.wrp','stored.compdisk','ofs'))]
if SAMPLES: src+=[(n,open(os.path.join(SAMPLES,n),'rb').read()) for n in sorted(os.listdir(SAMPLES))]
dl=[]
for n,d in src:
    k=man.get(n,{}).get('kind','file')
    def put(tag,x): open(DM+tag+'-'+n,'wb').write(x); dl.append((tag+'-'+n,k))
    put('cut',d[:len(d)*3//5]); put('short',d[:max(40,min(len(d)//20,900))])
    x=bytearray(d)
    for _ in range(3): x[R.randrange(len(d)//50+20,len(d))]^=R.randrange(1,256)
    put('data',bytes(x))
    x=bytearray(d); hi=min(len(d),160)
    for _ in range(3): x[R.randrange(5,hi)]=R.choice((0,0xff,0x7f,0x80))
    put('head',bytes(x))
    x=bytearray(d); q=R.randrange(16,min(len(d)-4,2000)); x[q:q+4]=b'\xff\xff\xff\xfc'; put('huge',bytes(x))
json.dump(dl,open(B+'dmg3.json','w'),indent=0); print(len(man),'archives,',len(dl),'damaged,',sum(os.path.getsize(DM+a) for a,_ in dl)//1024,'KB')
for n in sorted(man): print('%-18s %8d %s'%(n,man[n]['size'],man[n]['module']))
