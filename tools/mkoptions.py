# Makes the Options > Video page of the patch from the original one in the game's Logic.dsres
#   python3 mkoptions.py <game folder> <output folder>
import os,re,sys
from tank import find
NAME='ui/interfaces/backend/options_video/options_video.gas'
s=find(os.path.join(sys.argv[1],'Resources','Logic.dsres'),NAME).decode('latin1').replace('\r\n','\n')
s=s.replace('max_visible_elements = 4;','max_visible_elements = 9;',1)
ROW=lambda i:90+19*i # twelve rows between the tabs and the Defaults button
SH={}
for names,old,i in((('text_screen_res','button_screen_res','combo_screen_res'),100,0),(('text_shadows','button_shadows','combo_shadows'),130,2),(('text_filtering','button_texture_filtering'),160,4),
    (('text_gamma','text_gamma_minus','text_gamma_plus','slider_gamma'),190,9),(('text_objectdetail','text_objectdetail_minus','text_objectdetail_plus','slider_objectdetail'),220,10)):
    for n in names: SH[n]=ROW(i)-old
out='';i=0;seen=set()
for m in re.finditer(r'^\t\[t:(\w+),n:(\w+)\]',s,re.M):
    if m.start()<i or m.group(2) not in SH: continue
    j=s.index('{',m.end());d=0;k=j
    while True:
        d+={'{':1,'}':-1}.get(s[k],0); k+=1
        if d==0: break
    dy=SH[m.group(2)]; seen.add(m.group(2))
    b=re.sub(r'rect = (\d+),(\d+),(\d+),(\d+);',lambda r:'rect = %s,%d,%s,%d;'%(r[1],int(r[2])+dy,r[3],int(r[4])+dy),s[m.start():k])
    out+=s[i:m.start()]+b; i=k
s=out+s[i:]; assert seen==set(SH),set(SH)-seen
def text(n,rect,txt,just,font='b_gui_fnt_12p_copperplate-light',order=78,ind='\t'):
    return f'''
{ind}[t:text,n:{n}]
{ind}{{
{ind}	alpha = 1.000000;
{ind}	common_control = false;
{ind}	common_template = ;
{ind}	draw_order = {order};
{ind}	font_color = -1;
{ind}	font_size = 12;
{ind}	font_type = {font};
{ind}	justify = {just};
{ind}	rect = {rect};
{ind}	text = "{txt}";
{ind}	uvcoords = 0.000000,0.000000,1.000000,1.000000;
{ind}	wrap_mode = clamp;
{ind}}}'''
def button(n,y,msg):
    return f'''
	[t:button,n:{n}]
	{{
		alpha = 1.000000;
		common_control = true;
		common_template = button_4;
		draw_order = 15;
		rect = 340,{y},490,{y+16};
		uvcoords = 0.000000,0.000000,1.000000,1.000000;
		wrap_mode = clamp;'''+text(n+'_text',f'392,{y+1},490,{y+16}','-','center',order=68,ind='\t\t')+f'''
		[messages] {{ onbuttonpress=notify({msg}) & playsound(s_e_frontend_tiny_button); }}
	}}'''
F14='b_gui_fnt_14p_copperplate-light'
def slider(n,i,label,mn,mx):
    y=ROW(i); return text('text_'+n,f'125,{y},320,{y+16}',label,'right')+text(f'text_{n}_minus',f'327,{y},343,{y+16}','-','right',F14)+text(f'text_{n}_plus',f'487,{y},503,{y+16}','+','left',F14)+f"""
	[t:slider,n:slider_{n}]
	{{
		alpha = 1.000000;
		common_control = true;
		common_template = track;
		draw_order = 20;
		rect = 343,{y},487,{y+16};
		uvcoords = 0.000000,0.000000,1.000000,1.000000;
		wrap_mode = clamp;
		slide_axis = horizontal;
		min_value = {mn};
		max_value = {mx};
		step_value = 1;
		[messages] {{ onbuttonpress = playsound(s_e_IH_select_char); }}
	}}"""
def label(n,i,t): return text('text_'+n,f'125,{ROW(i)},320,{ROW(i)+16}',t,'right')
box=f'340,{ROW(6)},356,{ROW(6)+16}'
add =label('dispmode',1,'Display Mode')+button('button_dispmode',ROW(1),'dx9_dispmode')
add+=label('shadowtex',3,'Shadow Texture')+button('button_shadowtex',ROW(3),'dx9_shadowtex')
add+=label('aa',5,'Anti-Aliasing')+button('button_aa',ROW(5),'dx9_aa')
add+=label('vsync',6,'Vertical Sync')+'''
	[t:window,n:check_vsync_frame]
	{
		alpha = 1.000000;
		common_control = false;
		common_template = ;
		draw_order = 19;
		pass_through = true;
		rect = BOX;
		texture = b_gui_cmn_checkbox;
		uvcoords = 0.000000,0.000000,1.000000,1.000000;
		wrap_mode = clamp;
	}
	[t:checkbox,n:check_vsync]
	{
		alpha = 1.000000;
		common_control = false;
		common_template = ;
		draw_order = 20;
		rect = BOX;
		texture = b_gui_cmn_checkbox;
		uvcoords = 0.000000,0.000000,1.000000,1.000000;
		wrap_mode = clamp;
		[messages]
		{
			oncheck = loadtexture(b_gui_cmn_checkbox_x);
			onuncheck = loadtexture(b_gui_cmn_checkbox);
			onlbuttondown = playsound(s_e_frontend_tiny_button);
		}
	}'''
add=add.replace('BOX',box)+slider('fps',7,'FPS Limit',0,16)+slider('fpsmenu',8,'Menu FPS Limit',0,16)+slider('uiscale',11,'Interface Size',20,45)+'\n'
i=s.rstrip().rfind('}'); s=s[:i]+add+'}\n'
out=os.path.join(sys.argv[2],NAME); os.makedirs(os.path.dirname(out),exist_ok=True); open(out,'w',encoding='latin1',newline='').write(s)
