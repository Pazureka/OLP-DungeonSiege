# Packs a folder into a Dungeon Siege resource file (.dsres)
#   python3 mktank.py folder out.dsres title priority
# 0x4000 is the usual priority of a mod: higher than the files of the game
import struct,os,sys,zlib,time
src,out,title,prio=sys.argv[1],sys.argv[2],sys.argv[3],int(sys.argv[4],0)
def nstr(s):
    b=s.encode('latin1'); r=struct.pack('<H',len(b))+b+b'\0'; return r+b'\0'*(-len(r)%4)
FT=133474848000000000
dirs=['']; files=[]
for r,ds,fs in os.walk(src):
    ds.sort(); rel=os.path.relpath(r,src).replace(os.sep,'/'); rel='' if rel=='.' else rel
    for d in ds: dirs.append((rel+'/'+d).lstrip('/'))
    for f in sorted(fs): files.append((rel,f,open(os.path.join(r,f),'rb').read()))
dirs=sorted(set(dirs)); DATA=0x1000
data=b''; ent=[]
for rel,f,b in files:
    ent.append((rel,f,len(data),len(b),zlib.crc32(b))); data+=b+b'\0'*(-len(b)%8)
def par(d): return d.rsplit('/',1)[0] if '/' in d else ''
kids={d:[] for d in dirs}
for d in dirs:
    if d: kids[par(d)].append(('d',d))
for i,e in enumerate(ent): kids[e[0]].append(('f',i))
# sizes
dsz={d:4+4+8+len(nstr(d.rsplit('/',1)[-1]))+4*len(kids[d]) for d in dirs}
o=4+4*len(dirs); doff={}
for d in dirs: doff[d]=o; o+=dsz[d]
dirset_len=o
o=4+4*len(ent); foff=[]
for e in ent: foff.append(o); o+=16+8+4+len(nstr(e[1]))
fileset_len=o
ds=struct.pack('<I',len(dirs))+b''.join(struct.pack('<I',doff[d]) for d in dirs)
for d in dirs:
    k=sorted(kids[d],key=lambda x:(x[1] if x[0]=='d' else ent[x[1]][1]).rsplit('/',1)[-1].lower())
    ds+=struct.pack('<IIQ',doff[par(d)] if d else 0,len(k),FT)+nstr(d.rsplit('/',1)[-1])+b''.join(struct.pack('<I',doff[x[1]] if x[0]=='d' else foff[x[1]]+dirset_len) for x in k)
fs=struct.pack('<I',len(ent))+b''.join(struct.pack('<I',x) for x in foff)
for e in ent: fs+=struct.pack('<IIIIQHH',doff[e[0]],e[3],e[2],e[4],FT,0,0)+nstr(e[1])
data+=b'\0'*(-len(data)%0x1000)
dofs=DATA+len(data); fofs=dofs+len(ds)
def w(s,n): return s.encode('utf-16le').ljust(n*2,b'\0')
head=lambda ic,dc: b'DSigTank'+struct.pack('<5I',0x10002,dofs,fofs,len(ds)+len(fs),DATA)+struct.pack('<3I',0x50000,0,0)+struct.pack('<3I',0x50000,0,0)+struct.pack('<III',prio,0,0x55534552)+zlib.crc32(title.encode()).to_bytes(4,'little')*4+struct.pack('<II',ic,dc)+struct.pack('<8H',2026,12,2,22,12,0,0,0)+w('',100)+w('',100)+w(title,100)+w('OLP-DungeonSiege',40)+struct.pack('<HH',0,0)
h=head(zlib.crc32(ds+fs),zlib.crc32(data)); open(out,'wb').write(h+b'\0'*(DATA-len(h))+data+ds+fs)
print(out,len(h),len(dirs),len(ent))
