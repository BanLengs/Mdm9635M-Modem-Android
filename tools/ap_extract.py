#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Read files out of system.img inside a Samsung AP .tar(.md5) WITHOUT extracting it (no extra disk space).
Usage:
  python3 ap_extract.py AP.tar.md5 find REGEX            # list matching file names (full walk)
  python3 ap_extract.py AP.tar.md5 ls /system/bin
  python3 ap_extract.py AP.tar.md5 get OUTDIR /system/bin/mdm_helper [more paths ...]
Handles Android sparse images and ext4 (extents or block maps). Read-only."""
import sys, os, re, struct, tarfile, bisect, stat
class Sparse:
    def __init__(s,f,base):
        s.f=f; s.base=base
        f.seek(base); h=f.read(28)
        magic,major,minor,fh,ch,bs,tb,tc,crc=struct.unpack('<I4H4I',h)
        s.raw = magic!=0xed26ff3a
        if s.raw:
            s.bs=4096; s.chunks=[]; return
        s.bs=bs; s.total=tb; pos=base+fh; out=0; s.chunks=[]
        f.seek(pos)
        for _ in range(tc):
            t,_r,csz,tsz=struct.unpack('<2H2I',f.read(ch)[:12]); dlen=tsz-ch
            n=csz*bs
            if t==0xCAC1: s.chunks.append((out,n,'raw',f.tell())); f.seek(dlen,1)
            elif t==0xCAC2: s.chunks.append((out,n,'fill',f.read(4))); 
            elif t==0xCAC3: s.chunks.append((out,n,'zero',None))
            elif t==0xCAC4: f.seek(dlen,1)
            out+=n
        s.starts=[c[0] for c in s.chunks]
    def read(s,off,ln):
        if s.raw: s.f.seek(s.base+off); return s.f.read(ln)
        res=bytearray()
        while ln>0:
            i=bisect.bisect_right(s.starts,off)-1
            if i<0: res+=b'\0'*ln; break
            st,n,k,x=s.chunks[i]; rel=off-st
            if rel>=n: res+=b'\0'*ln; break
            take=min(ln,n-rel)
            if k=='raw': s.f.seek(x+rel); res+=s.f.read(take)
            elif k=='fill': res+=(x*((take+3)//4))[:take]
            else: res+=b'\0'*take
            off+=take; ln-=take
        return bytes(res)
class Ext4:
    def __init__(s,sp):
        s.sp=sp; sb=sp.read(1024,1024)
        s.inodes_per_group=struct.unpack_from('<I',sb,0x28)[0]
        s.bs=1024<<struct.unpack_from('<I',sb,0x18)[0]
        s.first_data=struct.unpack_from('<I',sb,0x14)[0]
        s.isz=struct.unpack_from('<H',sb,0x58)[0]
        feat_incompat=struct.unpack_from('<I',sb,0x60)[0]
        s.ds=struct.unpack_from('<H',sb,0xFE)[0] if feat_incompat&0x80 else 32
        if s.ds<32: s.ds=32
        assert struct.unpack_from('<H',sb,0x38)[0]==0xEF53,'not ext4'
        s.gdt=(s.first_data+1)*s.bs
    def inode(s,n):
        g=(n-1)//s.inodes_per_group; idx=(n-1)%s.inodes_per_group
        gd=s.sp.read(s.gdt+g*s.ds,s.ds)
        lo=struct.unpack_from('<I',gd,8)[0]; hi=struct.unpack_from('<I',gd,0x28)[0] if s.ds>=64 else 0
        itab=(hi<<32|lo)*s.bs
        d=s.sp.read(itab+idx*s.isz,s.isz)
        mode,_u,size_lo=struct.unpack_from('<HHI',d,0); flags=struct.unpack_from('<I',d,0x20)[0]
        size=size_lo|(struct.unpack_from('<I',d,0x6C)[0]<<32)
        return dict(mode=mode,size=size,flags=flags,iblock=d[0x28:0x28+60])
    def blocks(s,ino):
        fl=ino['flags']; ib=ino['iblock']
        if fl&0x10000000: raise Exception('inline data unsupported')
        if fl&0x80000: yield from s._ext(ib)
        else:
            ptr=struct.unpack('<15I',ib)
            for p in ptr[:12]: yield p
            def ind(b,lvl):
                if b==0:
                    return
                data=s.sp.read(b*s.bs,s.bs)
                for p in struct.unpack('<%dI'%(s.bs//4),data):
                    if lvl==1: yield p
                    else: yield from ind(p,lvl-1)
            for lvl,b in ((1,ptr[12]),(2,ptr[13]),(3,ptr[14])):
                if b==0: 
                    n=(s.bs//4)**lvl
                    for _ in range(n): yield 0
                else: yield from ind(b,lvl)
    def _ext(s,node):
        magic,ents,mx,depth=struct.unpack_from('<HHHH',node,0)
        assert magic==0xF30A
        pos=0
        if depth==0:
            for i in range(ents):
                lb,ln,hi,lo=struct.unpack_from('<IHHI',node,12+i*12)
                if ln>32768: ln-=32768
                while pos<lb: yield 0; pos+=1
                for k in range(ln): yield (hi<<32|lo)+k
                pos=lb+ln
        else:
            for i in range(ents):
                lb,lo,hi,_u=struct.unpack_from('<IIHH',node,12+i*12)
                child=s.sp.read((hi<<32|lo)*s.bs,s.bs)
                sub=s._ext(child)
                for b in sub: yield b
    def read_file(s,ino):
        size=ino['size']; out=bytearray(); 
        for b in s.blocks(ino):
            if len(out)>=size: break
            out+= s.sp.read(b*s.bs,s.bs) if b else b'\0'*s.bs
        return bytes(out[:size])
    def listdir(s,ino):
        data=s.read_file(ino); p=0; res=[]
        while p+8<=len(data):
            i,rl,nl,ft=struct.unpack_from('<IHBB',data,p)
            if rl<8: break
            if i and nl: res.append((data[p+8:p+8+nl].decode('latin1'),i))
            p+=rl
        return res
    def lookup(s,path):
        n=2; ino=s.inode(2)
        for part in [x for x in path.split('/') if x]:
            if not stat.S_ISDIR(ino['mode']): raise FileNotFoundError(path)
            for nm,i in s.listdir(ino):
                if nm==part: n=i; ino=s.inode(i); break
            else: raise FileNotFoundError(path)
        return n,ino
    def walk(s,path='/',ino=None,depth=0):
        if ino is None: _,ino=s.lookup(path)
        for nm,i in s.listdir(ino):
            if nm in('.','..'): continue
            sub=s.inode(i); full=path.rstrip('/')+'/'+nm
            yield full,sub
            if stat.S_ISDIR(sub['mode']) and depth<12: yield from s.walk(full,sub,depth+1)
def main():
    ap=sys.argv[1]; cmd=sys.argv[2]
    tf=tarfile.open(ap,'r:'); m=tf.getmember('system.img')
    f=open(ap,'rb'); sp=Sparse(f,m.offset_data); fs=Ext4(sp)
    if cmd=='ls':
        _,ino=fs.lookup(sys.argv[3])
        for nm,i in sorted(fs.listdir(ino)): 
            x=fs.inode(i); print(('d' if stat.S_ISDIR(x['mode']) else 'l' if stat.S_ISLNK(x['mode']) else '-'),x['size'],nm)
    elif cmd=='find':
        rx=re.compile(sys.argv[3],re.I)
        for full,x in fs.walk('/'):
            if rx.search(full.rsplit('/',1)[-1]): print(('d' if stat.S_ISDIR(x['mode']) else 'l' if stat.S_ISLNK(x['mode']) else '-'),x['size'],full)
    elif cmd=='get':
        out=sys.argv[3]
        for p in sys.argv[4:]:
            _,x=fs.lookup(p)
            dst=os.path.join(out,p.lstrip('/')); os.makedirs(os.path.dirname(dst),exist_ok=True)
            if stat.S_ISLNK(x['mode']):
                tgt=fs.read_file(x)[:x['size']] if x['size']>=60 else x['iblock'][:x['size']]
                open(dst+'.symlink','w').write(tgt.decode('latin1')); print('symlink',p,'->',tgt.decode('latin1'))
            elif stat.S_ISDIR(x['mode']): print('dir (skipped)',p)
            else:
                open(dst,'wb').write(fs.read_file(x)); print('ok',p,x['size'])
if __name__=='__main__': main()
