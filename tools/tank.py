# Reads Dungeon Siege resource files (.dsres, .dsmap)
#   python3 tank.py file.dsres 'pattern'           list the files that match, e.g. '*options_video*'
#   python3 tank.py file.dsres 'pattern' folder    extract them
import struct,zlib,sys,os,fnmatch,mmap
def nstr(d,o):
    n,=struct.unpack_from('<H',d,o); return d[o+2:o+2+n].decode('latin1'), o+((2+n+1+3)&~3)
def lst(path):
    f=open(path,'rb'); d=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
    ver,ds,fs,isz,dof=struct.unpack_from('<5I',d,8)
    names={}
    n,=struct.unpack_from('<I',d,ds)
    ent=struct.unpack_from('<%dI'%n,d,ds+4)
    for e in ent:
        p,c=struct.unpack_from('<II',d,ds+e); nm,_=nstr(d,ds+e+16)
        names[e]=(p,nm)
    def full(e):
        r=[]
        while e in names and names[e][1]: r.append(names[e][1]); e=names[e][0]
        return '/'.join(reversed(r))
    n,=struct.unpack_from('<I',d,fs)
    for e in struct.unpack_from('<%dI'%n,d,fs+4):
        p,size,off,crc=struct.unpack_from('<4I',d,fs+e); fmt,fl=struct.unpack_from('<HH',d,fs+e+24)
        nm,o=nstr(d,fs+e+28)
        yield d,(full(p)+'/'+nm).lower(),size,dof+off,fmt,fl,o
def read(t):
    d,nm,size,off,fmt,fl,o=t
    if fl&0x8000: return b''
    if fmt==0 or size==0: return d[off:off+size]
    cs,ch=struct.unpack_from('<II',d,o); o+=8
    if fmt!=1: raise Exception('fmt %d'%fmt)
    if ch==0: return zlib.decompress(d[off:off+cs])
    out=b''
    for i in range((size+ch-1)//ch):
        us,c,ex,of=struct.unpack_from('<4I',d,o); o+=16
        if us==c: out+=d[off+of:off+of+c+ex]
        else:
            out+=zlib.decompressobj().decompress(d[off+of:off+of+c+ex])+ (d[off+of+c:off+of+c+ex] if ex else b'')
    return out
def find(path,name): # one file by its full path inside the tank
    for t in lst(path):
        if t[1].lstrip('/')==name: return read(t)[:t[2]]
    raise SystemExit(f'{name} not found in {path}')
if __name__=='__main__':
    pat=sys.argv[2]; dst=sys.argv[3] if len(sys.argv)>3 else None
    for t in lst(sys.argv[1]):
        if fnmatch.fnmatch(t[1],pat):
            if dst:
                p=os.path.join(dst,t[1].lstrip('/')); os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(read(t)[:t[2]])
            else: print(t[2],t[4],hex(t[5]),t[1])

