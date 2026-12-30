# The bar at the bottom of the screen is an 8 pixel wide gradient; stretched over a wide screen every pixel turns into a visible block.
# Makes a smooth 256 pixel wide version of it from the original in Objects.dsres
#   python3 mkstatusbar.py <game folder> <output folder>
import os,struct,sys
from tank import find
NAME='art/bitmaps/gui/in_game/menus/b_gui_ig_mnu_statusbar.raw'
d=find(os.path.join(sys.argv[1],'Resources','Objects.dsres'),NAME); w,h=struct.unpack_from('<HH',d,12); W=256
out=bytearray(d[:12]+struct.pack('<HH',W,h))
for y in range(h):
    a=[d[16+(y*w+x)*4+3] for x in range(w)] # black, only the transparency changes
    for x in range(W):
        u=min(w-1,max(0,(x+.5)*w/W-.5)); i=int(u); f=u-i; out+=bytes([0,0,0,int(a[i]*(1-f)+a[min(w-1,i+1)]*f+.5)])
p=os.path.join(sys.argv[2],NAME); os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(out)
