#!/usr/bin/env python3
"""Build the R36XX in Blender, beside the R36S and the R36 Ultra.

blender --background --python tools/build-r36xx-model.py -- [--render]

Source dimensions: src/device/r36xx_measures.h, which says how each was read
from pictures; this file reads them from there. No R36XX was measured with a
tape or calipers yet. What only the model needs (how the back swells, how
round an edge is) is below, marked GUESS. The pictures are reference only:
nothing is traced from them, and no maker's mark is on the model. This is a
visual reconstruction, not CAD or a printable part.

Its colour is the solid white one, with black keys and sticks.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36xx-model/; the
deployment asset goes in design/handhelds/models/r36xx.glb. --render also
draws the poster, its thumbnail and the music section's picture, in the other
handhelds' pose and scale.
"""
import math
import re
import sys
import os
from pathlib import Path
import bmesh
import bpy
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/r36xx-model'
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 0.001
# Nothing of the computer that draws them in the pictures' data (the .blend's path, the times)
for stamp in dir(scene.render):
    if stamp.startswith('use_stamp_'):
        setattr(scene.render, stamp, False)
objects = []
# The studio light's strength; the area lights below draw the clean highlights
STUDIO = float(os.environ.get('STUDIO', '1.0'))

def linear(c):
    return c / 12.92 if c < .04045 else ((c + .055) / 1.055) ** 2.4

def material(name, color, metal=0, rough=.4):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes.get('Principled BSDF')
    rgb = tuple(linear(int(color[i:i+2],16)/255) for i in (0,2,4))
    p.inputs['Base Color'].default_value = (*rgb,1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb,1)
    return m


def coated(m, weight=.6, rough=.12):
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Coat Weight'].default_value=weight
    p.inputs['Coat Roughness'].default_value=rough
    return m
# The white one: a white plastic shell with grey lines printed on it, black
# keys and sticks, the letters of A B X Y in four colours
shell = coated(material('White plastic shell', os.environ.get('R36XX_SHELL','e6e4df'), 0, .42), .3)
keys = coated(material('Black plastic keys', '1b1c1f', 0, .45), .25, .3)
rubber = material('Black stick caps', '17181a', 0, .6)
moulded = material('Words moulded in the shell', 'a19f9a', 0, .7)
marks = material('Words moulded in the keys', '3c3d41', 0, .7)
printed = material('Lines printed on the shell', '6f7982', 0, .8)
arrows = material('Arrows on the d-pad', '6f7277', 0, .7)
groove = material('Nicks', '8f8d88', 0, .7)
well_floor = material('Key wells', '6f6e6b', 0, .7)
dish_floor = material('Stick wells', '2a2b2e', 0, .8)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel screws', '9a9ba0', .9, .35)
glass = material('Black glass', '07080b', .05, .12)
light = material('Battery light', '08a9b8', 0, .5)
glow = light.node_tree.nodes.get('Principled BSDF')
glow.inputs['Emission Color'].default_value = (.05,.75,.8,1)
glow.inputs['Emission Strength'].default_value = .5
LETTER = {'X': material('X blue', '1d48c4', 0, .8), 'Y': material('Y green', '1c9143', 0, .8),
          'A': material('A red', 'b81824', 0, .8), 'B': material('B amber', 'cf960a', 0, .8)}
# Print is flat: with a plastic's shine the studio light washes it out
for m in list(LETTER.values())+[printed,arrows]: m.node_tree.nodes.get('Principled BSDF').inputs['Specular IOR Level'].default_value=.08

# Rounded rectangles in x/z, counterclockwise. Radii: one value or (upper, lower).
def outline(w,h,r,n=8):
    pts=[]
    top,bottom=r if isinstance(r,tuple) else (r,r)
    for cx,cz,start,radius in [(w/2-top,h/2-top,0,top),(-w/2+top,h/2-top,90,top),(-w/2+bottom,-h/2+bottom,180,bottom),(w/2-bottom,-h/2+bottom,270,bottom)]:
        for j in range(n+1):
            a=math.radians(start+j*90/n)
            pts.append((cx+radius*math.cos(a),cz+radius*math.sin(a)))
    return pts

def mesh(name, verts, faces, mat):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces); me.update()
    ob=bpy.data.objects.new(name,me); scene.collection.objects.link(ob)
    if mat: me.materials.append(mat)
    objects.append(ob)
    return ob

def consistent(ob):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT'); ob.select_set(False)

def normals(ob):
    bpy.context.view_layer.objects.active=ob
    ob.select_set(True)
    mod=ob.modifiers.new('Weighted corner normals','WEIGHTED_NORMAL')
    mod.keep_sharp=True; mod.weight=50
    bpy.ops.object.modifier_apply(modifier=mod.name)
    ob.select_set(False)

def profile(name,rings,mat,cx=0,cz=0):
    # Each ring is (depth y,width,height,corner radius).
    verts=[]
    for y,w,h,r in rings: verts.extend((x+cx,y,z+cz) for x,z in outline(w,h,r))
    n=len(verts)//len(rings)
    faces=[tuple(reversed(range(n))), tuple(range((len(rings)-1)*n,len(rings)*n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n
            faces.append((a,b,b+n,a+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    return ob

def rounded(name,w,h,depth,r,loc,mat,bevel=0):
    x,y,z=loc
    if bevel:
        b=min(bevel,depth/3,(min(r) if isinstance(r,tuple) else r)/2)
        inset=tuple(max(.05,radius-b) for radius in r) if isinstance(r,tuple) else max(.05,r-b)
        rings=[(-depth/2,w-2*b,h-2*b,inset),(-depth/2+b,w,h,r),(depth/2-b,w,h,r),(depth/2,w-2*b,h-2*b,inset)]
    else: rings=[(-depth/2,w,h,r),(depth/2,w,h,r)]
    return profile(name,[(yy+y,ww,hh,rr) for yy,ww,hh,rr in rings],mat,x,z)

def volume(ob):
    b=bmesh.new(); b.from_mesh(ob.data); v=abs(b.calc_volume()); b.free()
    return v
def cut(ob,cutter,own=False):
    # own: the cutter's parts lie over each other
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Cut','BOOLEAN'); mod.operation='DIFFERENCE'; mod.solver='EXACT'; mod.use_self=own; mod.object=cutter
    name=cutter.name; before=volume(ob)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    # A cutter that crosses itself can take the whole part away
    if volume(ob)<before*.05: raise RuntimeError('%s: the cut "%s" broke it'%(ob.name,name))
    objects.remove(cutter); bpy.data.objects.remove(cutter,do_unlink=True)

def joined(name,parts):
    # One cutter from many, so a row of holes is one boolean
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts: p.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    for p in parts[1:]:
        if p in objects: objects.remove(p)
    parts[0].name=name
    parts[0].select_set(False)
    return parts[0]

def text(name,body,size,loc,mat,rot=(math.pi/2,0,0),bold=0):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size; curve.offset=bold
    curve.align_x='CENTER'; curve.align_y='CENTER'; curve.resolution_u=3
    ob=bpy.data.objects.new(name,curve); scene.collection.objects.link(ob)
    ob.location=loc; ob.rotation_euler=rot; curve.materials.append(mat)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.convert(target='MESH'); ob.select_set(False); objects.append(ob)
    return ob

def cylinder(name,r,depth,loc,mat,axis='Y',bevel=.12):
    bpy.ops.mesh.primitive_cylinder_add(vertices=48,radius=r,depth=depth,location=loc)
    ob=bpy.context.object; ob.name=name
    if axis=='Y': ob.rotation_euler[0]=math.pi/2
    elif axis=='X': ob.rotation_euler[1]=math.pi/2
    bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    if mat: ob.data.materials.append(mat)
    objects.append(ob)
    if bevel:
        mod=ob.modifiers.new('Cap edge','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in ob.data.polygons: p.use_smooth=len(p.vertices)==4
    ob.select_set(False)
    return ob

# The measures (src/device/r36xx_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36XX_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r36xx_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['LOW_D']/2      # the face; a depth is behind it
THIN,CREST=M['THIN_D'],M['DOOR_D']
EDGE,BACK_EDGE=1.0,1.6   # GUESS: the shell's round edges, front and back

def curve(table,x):
    """A smooth curve through the table's points, level past its ends"""
    if x<=table[0][0]: return table[0][1]
    if x>=table[-1][0]: return table[-1][1]
    k=next(i for i in range(len(table)-1) if x<=table[i+1][0])
    def slope(i):
        if i in (0,len(table)-1): return 0
        (a,b),(c,d),(e,f)=table[i-1:i+2]; m,n=(d-b)/(c-a),(f-d)/(e-c)
        return 0 if m*n<=0 else 2*m*n/(m+n)
    (a,b),(c,d)=table[k:k+2]; w=c-a; t=(x-a)/w
    return ((1+2*t)*b+t*w*slope(k))*(1-t)**2+(t*t)*((3-2*t)*d-(1-t)*w*slope(k+1))
def ease(t):
    t=max(0.,min(1.,t)); return t*t*(3-2*t)

# The shell: one skin of sections across the body from its foot to its top.
# The back is flat and thin behind the screen, swells under the shoulders to a
# crest at the side's edge, and stands out further inside that edge, where the
# battery's door is; one hollow is cut in the swell between L2 and R2.
CZ=M['CREST_Z']
PROFILE=[(-H/2,16.6),(-50,17.4),(-4,M['LOW_D']),(-.8,18.5),(CZ,M['CREST_D']),(5.3,16.9),(9,15.2),(11,14.6),(13.2,THIN),(H/2,THIN)]
RISE=M['DOOR_D']-M['LOW_D']
HOLLOW,WIDER,END=2.6,4.2,-6.6   # half its width above, how much wider at its end, and where that is
def half_width(z):
    r=M['CORNER_BOT'] if z<0 else M['CORNER_TOP']
    over=abs(z)-(H/2-r)
    return W/2-(r-math.sqrt(max(0,r*r-over*over)) if over>0 else 0)
def inset(z,e):
    over=abs(z)-(H/2-e)
    return e-math.sqrt(max(0,e**2-over**2)) if over>0 else 0
def from_edge(x,z):
    """How far inside the body's outline a point is, its foot and its sides"""
    r=M['CORNER_BOT']; a,b=abs(x)-(W/2-r),-z-(H/2-r)
    return r-math.hypot(a,b) if a>0 and b>0 else min(W/2-abs(x),H/2+z)
def depth(x,z):
    # GUESS: 5 mm for the round step from the edge up to the door's height,
    # and an arch above it, under the shoulders' feet
    d=curve(PROFILE,z)
    up=RISE*ease((from_edge(x,z)-.8)/5)*ease((10-.09*abs(x)-z)/9)
    if END<z<14:
        t=max(0,min(1,(12-z)/(12-END)))
        base=THIN+(M['DOOR_D']-THIN)*ease(t)
        return min(d+up,base+max(0,d+up-base)*ease((abs(x)-HOLLOW-WIDER*t)/1.6))
    return d+up
rows=[-H/2+EDGE*(1-math.cos(a*math.pi/8)) for a in range(5)]
rows+=[-H/2+EDGE+(M['CORNER_BOT']-EDGE)*(1-math.cos(a*math.pi/32)) for a in range(1,17)]
rows+=[-H/2+M['CORNER_BOT']+(-12+H/2-M['CORNER_BOT'])*a/8 for a in range(1,8)]+[-12+27*a/40 for a in range(41)]
rows+=[15+(H/2-M['CORNER_TOP']-15)*a/8 for a in range(1,9)]+[H/2-M['CORNER_TOP']+M['CORNER_TOP']*math.sin(a*math.pi/16) for a in range(1,9)]
def columns(z):
    """The back's points across a row, close together at the sides' step and
    along the hollow's edges, so an edge that runs aslant stays one line"""
    t=max(0,min(1,(12-z)/(12-END))); h=HOLLOW+WIDER*t; x0=W/2-BACK_EDGE-.01; x1=W/2-7
    right=[x0+(x1-x0)*k/12 for k in range(13)]+[x1+(h+1.6-x1)*k/9 for k in range(1,9)]
    right+=[h+1.6*k/6 for k in range(6,-1,-1)]+[h*.5]
    return right+[0]+[-x for x in reversed(right)]
def section(z):
    w=half_width(z); f=inset(z,EDGE); g=inset(z,BACK_EDGE); seam=M['SEAM_D']; k=(w-BACK_EDGE)/(W/2-BACK_EDGE)
    right=[(w-EDGE+EDGE*math.sin(a*math.pi/8),f+EDGE-EDGE*math.cos(a*math.pi/8)) for a in range(5)]
    right+=[(w,seam-.2),(w-.25,seam-.1),(w-.25,seam+.1),(w,seam+.2)]
    rim=depth(W/2,z)-g-BACK_EDGE; rim=max(rim,seam+.25)
    back=depth(W/2,z)-g; e=back-rim
    right+=[(w-BACK_EDGE+BACK_EDGE*math.cos(a*math.pi/10),rim+e*math.sin(a*math.pi/10)) for a in range(5)]
    ring=[(x,FRONT+d,z) for x,d in right]
    ring+=[(x*k,FRONT+max(depth(x*k,z)-g,seam+.3),z) for x in columns(z)]
    return ring+[(-x,FRONT+d,z) for x,d in reversed(right)]
rings=[section(z) for z in rows]
n=len(rings[0])
faces=[tuple(range(n)),tuple(reversed(range((len(rings)-1)*n,len(rings)*n)))]
for k in range(len(rings)-1):
    for j in range(n):
        a=k*n+j; b=k*n+(j+1)%n
        faces.append((a,b,b+n,a+n))
body=mesh('Plastic shell',[v for ring in rings for v in ring],faces,shell)
consistent(body)
for f in body.data.polygons: f.use_smooth=True

def poly(name,pts,front,rear,mat,x=0,z=0,bevel=0):
    """An outline in x and z, extruded from the depth front to rear"""
    n=len(pts)
    verts=[(x+px,FRONT+d,z+pz) for d in (front,rear) for px,pz in pts]
    ob=mesh(name,verts,[tuple(range(n)),tuple(reversed(range(n,2*n)))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)],mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Round edge','BEVEL'); mod.width=bevel; mod.segments=3
        mod.limit_method='ANGLE'; mod.angle_limit=math.radians(50)
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob

def ribbon(pts,wide,closed):
    """The outline of a line of one width through the points"""
    n=len(pts); left=[]; right=[]
    for i,(x,z) in enumerate(pts):
        p=pts[i-1] if closed or i else None; q=pts[(i+1)%n] if closed or i<n-1 else None
        dirs=[]
        if p: l=math.hypot(x-p[0],z-p[1]); dirs.append(((x-p[0])/l,(z-p[1])/l))
        if q: l=math.hypot(q[0]-x,q[1]-z); dirs.append(((q[0]-x)/l,(q[1]-z)/l))
        tx,tz=(sum(d[k] for d in dirs) for k in (0,1)); l=math.hypot(tx,tz) or 1; tx/=l; tz/=l
        grow=wide/2/max(.5,abs(tx*dirs[0][0]+tz*dirs[0][1]))
        left.append((x-tz*grow,z+tx*grow)); right.append((x+tz*grow,z-tx*grow))
    return left,right
def line(name,pts,wide,front,rear,closed=False):
    """A cutter along a line in the face or the back"""
    left,right=ribbon(pts,wide,closed)
    if not closed: return poly(name,left+right[::-1],front,rear,None)
    n=len(pts); verts=[(x,FRONT+d,z) for d in (front,rear) for x,z in left+right]
    faces=[]
    for i in range(n):
        j=(i+1)%n; faces+=[(i,j,j+n,i+n),(i+2*n,i+3*n,j+3*n,j+2*n),(i,i+2*n,j+2*n,j),(i+n,j+n,j+3*n,i+3*n)]
    ob=mesh(name,verts,faces,None); consistent(ob); return ob
def arc(cx,cz,r,a0,a1,step=6):
    k=max(2,int(abs(a1-a0)/step)); return [(cx+r*math.cos(math.radians(a0+(a1-a0)*i/k)),cz+r*math.sin(math.radians(a0+(a1-a0)*i/k))) for i in range(k+1)]
def mirrored(pts): return [(-x,z) for x,z in pts]

# The glass and the lit screen. The screen is a separate named mesh,
# so site/pixel2.js can draw the launcher on it.
gw,gh,gz=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.7,gh+.7,1.2,M['GLASS_R']+.35,(0,FRONT,gz),None))
rounded('Glass gap',gw+.66,gh+.66,.1,M['GLASS_R']+.3,(0,FRONT+.55,gz),black)
rounded('Black glass',gw,gh,.5,M['GLASS_R'],(0,FRONT+.3,gz),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh,sz=M['SCREEN_W'],M['SCREEN_H'],M['SCREEN_Z']; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,sz-sh/2),(sw/2,sy,sz-sh/2),(sw/2,sy,sz+sh/2),(-sw/2,sy,sz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad: one cross, a diagonal cross and an arrow in each arm
dx,dz,dh,da=M['DPAD_X'],M['DPAD_Z'],M['DPAD_SPAN']/2,M['DPAD_ARM']/2
OUT_KEY=M['KEY_OUT']
def cross(half,arm,r=1.):
    pts=[]
    for i in range(4):
        a=i*math.pi/2; turned=lambda x,z:(x*math.cos(a)-z*math.sin(a),x*math.sin(a)+z*math.cos(a))
        arm_end=arc(half-r,-arm+r,r,-90,0,30)+arc(half-r,arm-r,r,0,90,30)+arc(arm+r,arm+r,r,270,180,30)
        pts+=[turned(x,z) for x,z in arm_end]
    return pts
def flat(name,pts,mat,front=0):
    """Print: a thin sheet on the plastic"""
    return poly(name,pts,front-.03,front+.12,mat)
def printed_line(name,pts,wide=.45):
    ob=line(name,pts,wide,-.03,.12); ob.data.materials.append(printed); return ob
cut(body,poly('D-pad well cutter',cross(dh+.35,da+.35),-1,1.6,None,dx,dz))
poly('D-pad well',cross(dh+.33,da+.33),1.2,1.5,well_floor,dx,dz)
poly('D-pad',cross(dh,da),-OUT_KEY,1.4,keys,dx,dz,.5)
for i in range(4):
    a=i*math.pi/2; spin=lambda pts:[(dx+x*math.cos(a)-z*math.sin(a),dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    flat('Arrow',spin([(-1.35,5.6),(1.35,5.6),(0,8.1)]),arrows,-OUT_KEY)
    b=line('Diagonal',spin([(.25,.25),(da+.2,da+.2)]),.4,-OUT_KEY-.03,-OUT_KEY+.1); b.data.materials.append(arrows)
    # the line printed round each arm
    printed_line('Line round an arm',spin([(-4.3,6.3),(-4.3,10.9),(-3.9,11.6),(-3.3,11.9),(3.3,11.9),(3.9,11.6),(4.3,10.9),(4.3,6.3)]))

# A B X Y about their middle, A right, B bottom, X top, Y left
kr=M['FACE_R']; fx,fz,fd=M['FACE_X'],M['FACE_Z'],M['FACE_D']
for label,x,z in [('A',fx+fd+.15,fz),('B',fx,fz-fd),('X',fx,fz+fd),('Y',fx-fd,fz)]:
    cut(body,cylinder(label+' bore',kr+.22,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' well',kr+.2,.3,(x,FRONT+1.2,z),well_floor,bevel=0)
    cylinder(label+' key',kr,OUT_KEY+1.2,(x,FRONT+(1.2-OUT_KEY)/2,z),keys,bevel=.45)
    text(label+' marking',label,5.0,(x,FRONT-OUT_KEY-.03,z),LETTER[label],bold=.24 if label=='X' else .19)

# Two rings printed at the keys' corners, and two dashes in their middle
for cx,cz,spans in ((31,-9,((6.2,128,-35),(5.3,123,-39))),(19,-22.4,((6.3,142,309),(5.4,146,305)))):
    for rad,a0,a1 in spans: printed_line('Ring at the keys',arc(cx,cz,rad,a0,a1))
for z in (fz+1.4,fz-1.4): printed_line('Dash',[(fx-1.15,z),(fx+1.15,z)],.6)
# The lines above the keys and over the ports
printed_line('Upper line',[(-33.7,-2.7),(-15.9,-2.7),(-14,-.8),(15.2,-.8),(16.8,-1.7),(24.7,-1.7)],.35)
for a,b in ((-28.4,-27.3),(-26.1,-20.4),(-19.9,-18.8),(-17.9,-16.8)): flat('Block',[(a,-2),(b,-2),(b+1,-.7),(a+1,-.7)],printed)
printed_line('Lower line',[(-17.5,-56.5),(-12.5,-56.5),(-10,-54.2),(16.5,-54.2)],.35)
for a in (8,9.9,11.8): flat('Slash',[(a,-55),(a+.6,-55),(a+1.7,-53.4),(a+1.1,-53.4)],printed,-.03)

# FN, round; SELECT and START, pills on a slant with the light between them
cut(body,cylinder('FN bore',M['FN_R']+.22,3,(0,FRONT,M['FN_Z']),None,bevel=0))
cylinder('FN well',M['FN_R']+.2,.3,(0,FRONT+1.2,M['FN_Z']),well_floor,bevel=0)
cylinder('FN key',M['FN_R'],2.4,(0,FRONT+.2,M['FN_Z']),keys,bevel=.35)
text('FN word','FN',2.5,(0,FRONT-.03,M['FN_WORD_Z']),printed,bold=.04)
turn=math.radians(M['PILL_TURN']); pl,pw=M['PILL_L'],M['PILL_W']
def pill(name,grow,front,rear,mat,x,bevel=0):
    r=pw/2+grow; half=pl/2-pw/2; c,q=math.cos(turn),math.sin(turn)
    pts=arc(half,0,r,-90,90,15)+arc(-half,0,r,90,270,15)
    return poly(name,[(px*c-pz*q,px*q+pz*c) for px,pz in pts],front,rear,mat,x,M['PILL_Z'],bevel)
for name,side,wx,wz in (('SELECT',-1,-4.8,-36.7),('START',1,10.1,-36.6)):
    x=side*M['PILL_X']
    cut(body,pill(name+' bore',.22,-1,1.6,None,x)); pill(name+' well',.2,1.2,1.5,well_floor,x)
    pill(name+' key',0,-1.1,1.4,keys,x,.4)
    text(name+' word',name,2.6,(wx,FRONT-.03,wz),printed,(math.pi/2,-turn,0),bold=.04)
cut(body,cylinder('Light bore',1.0,1,(M['LED_X'],FRONT,M['LED_Z']),None,bevel=0))
cylinder('Light',.98,.5,(M['LED_X'],FRONT+.22,M['LED_Z']),light,bevel=.1)

# The speaker: a pad in a step, five slots on a slant through it
pz_=M['PAD_Z']
cut(body,rounded('Speaker step',M['STEP_W'],M['STEP_H'],1.4,M['STEP_H']/2-.01,(0,FRONT,pz_),None))
rounded('Speaker pad',M['PAD_W'],M['PAD_H'],1.0,M['PAD_H']/2-.01,(0,FRONT+.35,pz_),shell,.3)
pad=objects[-1]
def slot(a,b,wide,front,rear,mat):
    (x0,z0),(x1,z1)=a,b; k=math.degrees(math.atan2(z1-z0,x1-x0))
    return poly('Speaker slot',arc(x1,z1,wide/2,k-90,k+90,15)+arc(x0,z0,wide/2,k+90,k+270,15),front,rear,mat)
for a,b in (((-6.2,-9.2),(-3.8,-6.8)),((-6.2,-13.3),(.3,-6.8)),((-4.4,-15.3),(4.2,-6.8)),((-.2,-15.3),(6.1,-9.3)),((3.9,-15.3),(6.1,-13.2))):
    cut(pad,slot(a,b,1.35,-1,2,None)); slot(a,b,1.3,.62,.68,black)

# The sticks: a well with sloped sides and a dark floor, and a black cap with a dished top and four nicks. GUESS: the well's depth
def cap_shape(name,cap_r,thick,dish_r,deep,loc,mat):
    """A stick's cap turned as one piece: a smooth hollow in its top, round
    edges. loc is the middle of its top edge"""
    x,y,z=loc; e=1.1
    prof=[(dish_r*i/10,deep*(1-(i/10)**2)) for i in range(1,11)]+[(cap_r-e,0)]
    prof+=[(cap_r-e+e*math.sin(a*math.pi/8),e-e*math.cos(a*math.pi/8)) for a in range(1,5)]
    prof+=[(cap_r-e+e*math.cos(a*math.pi/8),thick-e+e*math.sin(a*math.pi/8)) for a in range(0,5)]
    n=64; k=len(prof)
    verts=[(x+r*math.cos(2*math.pi*j/n),y+d,z+r*math.sin(2*math.pi*j/n)) for r,d in prof for j in range(n)]+[(x,y+deep,z)]
    faces=[(i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j) for i in range(k-1) for j in range(n)]
    faces+=[(k*n,(j+1)%n,j) for j in range(n)]+[tuple((k-1)*n+j for j in range(n))]
    ob=mesh(name,verts,faces,mat); consistent(ob)
    for f in ob.data.polygons: f.use_smooth=len(f.vertices)<5
    return ob
SX,SZ=M['STICK_X'],M['STICK_Z']
WELL,LIT,DISH=M['STICK_WELL'],M['STICK_WELL']-1.6,3.0
for name,side in (('Left',-1),('Right',1)):
    x,z=side*SX,SZ; out,cap_r=M['STICK_OUT'],M['STICK_CAP']
    slope=(WELL-LIT)/DISH
    bpy.ops.mesh.primitive_cone_add(vertices=64,radius1=LIT,radius2=WELL+.5*slope,depth=DISH+.5,
                                    location=(x,FRONT+(DISH-.5)/2,z),rotation=(math.pi/2,0,0))
    dish=bpy.context.object; objects.append(dish); dish.select_set(False)
    for f in dish.data.polygons: f.use_smooth=len(f.vertices)==4
    bpy.context.view_layer.update(); cut(body,dish)
    cylinder(name+' well floor',LIT-.05,.5,(x,FRONT+DISH-.2,z),dish_floor,bevel=.1)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+DISH-.4,z))
    collar=bpy.context.object; collar.name=name+' stick collar'; collar.scale=(6.9,3.6,6.9)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for f in collar.data.polygons: f.use_smooth=True
    collar.data.materials.append(rubber); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.45,out,(x,FRONT-out/2+1.2,z),rubber,bevel=0)
    cap=cap_shape(name+' stick cap',cap_r,3.0,M['STICK_DISH'],.45,(x,FRONT-out,z),rubber)
    cut(cap,line('Cap ring',arc(x,z,M['STICK_DISH']+.1,0,354),.4,-out-1,-out+.45,True))
    for k in range(4):
        a=k*math.pi/2; mid=(M['STICK_DISH']+cap_r)/2; long=cap_r-M['STICK_DISH']
        cut(cap,rounded('Nick',.32 if k%2 else long+.6,long+.6 if k%2 else .32,1.2,.1,(x+(mid+.3)*math.cos(a),FRONT-out,z+(mid+.3)*math.sin(a)),None))

# The sides. Left: POWER and reset. Right: the volume rocker, the card's slit
def sidepiece(name,w,h,depth,r,side,d,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.25,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,FRONT+d,z)
    bpy.context.view_layer.update()
    return ob
def side_key(name,length,side,z):
    w,d=M['SIDE_W'],M['SIDE_D']
    cut(body,sidepiece(name+' bore',w+.5,length+.5,3,w/2+.2,side,d,z,None,W/2))
    sidepiece(name+' well',w+.46,length+.46,.2,w/2+.18,side,d,z,well_floor,W/2-1.0)
    return sidepiece(name,w,length,2.2,w/2-.05,side,d,z,keys,W/2-.2)
side_key('POWER',M['POWER_L'],-1,M['POWER_Z'])
side_key('Reset',M['RESET_L'],-1,M['RESET_Z'])
rocker=side_key('Volume rocker',M['VOL_L'],1,M['VOL_Z'])
cut(rocker,sidepiece('Rocker middle',M['SIDE_W']+1,.5,1,.1,1,M['SIDE_D'],M['VOL_Z'],None,W/2+.9))
for side in (-1,1):
    cut(body,sidepiece('Card slit cutter',1.1,M['TF_L'],3,.5,side,M['TF_D'],M['TF_Z'],None,W/2))
    sidepiece('Card slit floor',1.05,M['TF_L']-.1,.1,.45,side,M['TF_D'],M['TF_Z'],black,W/2-1.3)
# The lanyard's loop: an ear at the right with a slot through it, front to back
lz_,ll,lo=M['LOOP_Z'],M['LOOP_L']/2,M['LOOP_OUT']
ear=poly('Lanyard loop',[(W/2-1,lz_-ll),(W/2+.4,lz_-ll+.2),(W/2+lo-.2,lz_-ll+1.9),(W/2+lo,lz_-ll+2.6),(W/2+lo,lz_+ll-2),(W/2+lo-.3,lz_+ll-1.2),(W/2+.6,lz_+ll-.1),(W/2-1,lz_+ll)],4,11,shell,bevel=.35)
cut(ear,rounded('Loop slot',1.1,5.2,30,.5,(W/2+.75,FRONT+8,lz_),None))
# The shoulders: four curved triggers over the shell's crest, hollow for the
# finger, a lip at the foot
def trigger(name,side,x,w,top_in,crest,foot,deep,lean):
    hang=THIN+.5
    # a flat bevel at the top, then the hollow, which starts proud of it
    start,shelf=top_in-2.4,hang+1.2
    back=[(hang,top_in+.4),(hang+.2,top_in-.2)]
    for i in range(13):
        t=i/12; back.append((shelf+(deep-shelf)*t**2.1,start+(crest-start)*t))
    lip=[(deep+.3,crest-.8),(deep+.2,crest-1.6),(deep-.5,foot+.4),(deep-1.6,foot)]
    # solid down to the shell, so no daylight shows from the side
    inside=[(THIN-1,foot),(THIN-1,top_in+.4)]
    prof=back+lip+inside; k=len(prof); left,right=x-w/2-1,x+w/2+1
    ob=mesh(name,[(xx,FRONT+d,z) for xx in (left,right) for d,z in prof],
            [tuple(range(k)),tuple(reversed(range(k,2*k)))]+[(i,(i+1)%k,(i+1)%k+k,i+k) for i in range(k)],keys)
    consistent(ob)
    # Its outline from behind, then the lean: the outer end is lower
    corner=lambda cx,cz,a:arc(cx,cz,1.3,a,a+90,15)
    plan=poly(name+' plan',corner(w/2-1.3,top_in-1.3,0)+corner(-w/2+1.3,top_in-1.3,90)+corner(-w/2+1.3,foot+1.3,180)+corner(w/2-1.3,foot+1.3,270),THIN-4,CREST+12,None,x,0)
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Plan','BOOLEAN'); mod.operation='INTERSECT'; mod.solver='EXACT'; mod.object=plan
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(plan); bpy.data.objects.remove(plan,do_unlink=True)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Round edges','BEVEL'); mod.width=.7; mod.segments=3
    mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    for v in ob.data.vertices: v.co.z-=(v.co.x-x)*side*lean
    for f in ob.data.polygons: f.use_smooth=True
    # moulded to be read from above, so upside down from behind
    t=.38; z=start+(crest-start)*t; y=shelf+(deep-shelf)*t**2.1
    slant=math.atan2((deep-shelf)*2.1*t**1.1,start-crest)
    text(name+' marking',name,4.6,(x,FRONT+y+.12,z),marks,(-math.pi/2+slant,side*math.atan(lean),0))
for prefix,side in (('L',-1),('R',1)):
    for n in '12':
        k='L'+n+'_'
        trigger(prefix+n,side,side*M[k+'X'],M[k+'W'],M[k+'TOP'],M[k+'FOOT']+3.2,M[k+'FOOT'],M['TRIG_D'],M[k+'LEAN'])

# The back: four screws in round holes
def screw(name,x,z,surface):
    deep=surface-1.4
    cut(body,cylinder(name+' hole',2.0,30,(x,FRONT+deep+15,z),None,bevel=0))
    cylinder(name,1.7,.8,(x,FRONT+deep+.3,z),silver,bevel=.25)
    for w,h in ((2.1,.5),(.5,2.1)): rounded(name+' cross',w,h,.04,.1,(x,FRONT+deep+.72,z),black)
for z in (M['SCREW_Z1'],M['SCREW_Z2']):
    for side in (-1,1): screw('Screw',side*M['SCREW_X'],z,THIN)
# The battery's door: its outline, stepped up round its screw, and five bars
DOOR=M['DOOR_D']; qx,qt,qs,qf=M['DOOR_X'],M['DOOR_TOP'],M['DOOR_STEP'],M['DOOR_FOOT']
door=arc(-qx+4,qf+4,4,270,180,15)+arc(-qx+2,qt-2,2,180,90,15)+[(-10.2,qt),(-4.8,qs),(4.8,qs),(10.2,qt)]+arc(qx-2,qt-2,2,90,0,15)+arc(qx-4,qf+4,4,0,-90,15)
cut(body,line('Door outline',door,.4,DOOR-1.6,DOOR+2,True))
for k in range(5): rounded('Bar',M['BAR_W'],M['BAR_H'],1.6,M['BAR_H']/2-.02,(0,FRONT+DOOR,M['BAR_Z']-k*M['BAR_DZ']),shell,.5)
screw('Door screw',0,M['DOOR_SCREW_Z'],DOOR)

# The bottom edge: DC, the headphones, OTG, their words moulded behind them
def bottompiece(name,w,h,depth,r,x,d,mat,z=-H/2):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,FRONT+d,z)
    bpy.context.view_layer.update()
    return ob
pd=M['PORT_D']
for name in ('DC','OTG'):
    x=M[name+'_X']
    cut(body,bottompiece(name+' cutter',9.4,3.4,3,1.65,x,pd,None))
    bottompiece(name+' interior',9.3,3.3,.1,1.6,x,pd,black,z=-H/2+1.35)
    bottompiece(name+' tongue',6.4,.7,.9,.3,x,pd,silver,z=-H/2+.9)
    text(name+' word',name,2.4,(x,FRONT+M['WORD_D'],-H/2-.02),moulded,(math.pi,0,0))
cut(body,cylinder('Jack cutout',2.4,3,(0,FRONT+pd,-H/2),None,'Z',0))
cylinder('Jack interior',2.35,.1,(0,FRONT+pd,-H/2+1.35),black,'Z',0)
vents=[side*(M['VENT_X']+k*M['VENT_DX']) for side in (-1,1) for k in range(4)]
cut(body,joined('Bottom holes',[cylinder('Hole',.55,4,(x,FRONT+pd,-H/2),None,'Z',0) for x in vents]))
for x in vents: cylinder('Hole floor',.55,.1,(x,FRONT+pd,-H/2+1.4),black,'Z',0)

# Smooth over the shoulders, sharp where two faces meet at an edge
body.data.set_sharp_from_angle(angle=math.radians(38))
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36XX',None); scene.collection.objects.link(root)
for ob in objects: ob.parent=root
# The Pixel 2's studio, unchanged, so the posters match
scene.render.engine='CYCLES'; scene.cycles.samples=32
scene.cycles.use_denoising=True
scene.render.image_settings.file_format='PNG'
scene.render.film_transparent=False
# A real studio around the product, for its reflections: Blender's own
# studio light (Poly Haven's studio_small_01, CC0), the same one the web page
# lights the 3D model with (design/handhelds/models/studio.hdr)
scene.world.use_nodes=True
world_nodes=scene.world.node_tree.nodes; world_nodes.clear()
studio_image=world_nodes.new('ShaderNodeTexEnvironment')
studio_image.image=bpy.data.images.load(str(Path(bpy.utils.system_resource('DATAFILES'))/'studiolights/world/studio.exr'))
background=world_nodes.new('ShaderNodeBackground'); background.inputs[1].default_value=STUDIO
world_out=world_nodes.new('ShaderNodeOutputWorld')
scene.world.node_tree.links.new(studio_image.outputs['Color'],background.inputs['Color'])
scene.world.node_tree.links.new(background.outputs[0],world_out.inputs['Surface'])
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'

def area(name,loc,power,size,scale=1):
    data=bpy.data.lights.new(name,'AREA'); data.energy=power; data.shape='RECTANGLE'; data.size=size; data.size_y=size*scale
    ob=bpy.data.objects.new(name,data); scene.collection.objects.link(ob); ob.location=loc
    ob.rotation_euler=(Vector((0,0,0))-ob.location).to_track_quat('-Z','Y').to_euler()
    return ob
area('Large softbox',(-80,-100,110),220000,90,1.5)
area('Right strip',(85,-35,35),160000,20,5)
area('Rear rim',(30,70,90),240000,65,1.5)
area('Front fill',(0,-110,-40),55000,70)
# Behind the camera: what a satin metal face mirrors back at the viewer
area('Front softbox',(0,-300,25),float(os.environ.get('FRONT','400000')),700,.45)
camdata=bpy.data.cameras.new('Review camera'); camera=bpy.data.objects.new('Review camera',camdata); scene.collection.objects.link(camera); scene.camera=camera
camdata.type='ORTHO'; camdata.ortho_scale=150
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36xx.blend'))
# The deployment geometry as material primitives, the screen apart
bpy.ops.object.select_all(action='DESELECT')
for ob in objects:
    if ob != screen: ob.select_set(True)
bpy.context.view_layer.objects.active=body
bpy.ops.object.join()
body.name='Housing and controls'
bpy.ops.object.select_all(action='DESELECT')
root.select_set(True); body.select_set(True); screen.select_set(True)
root.scale=(.001,)*3
(ROOT/'design/handhelds/models').mkdir(parents=True,exist_ok=True)
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36xx.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
root.scale=(1,1,1)
# The site's camera (site/pixel2.js), for the poster and the music picture:
# in perspective, EYE_LONG times the handheld's longest side from the middle
# of what the GLB holds (the page turns it about that middle), seeing `frame`
# mm across the picture's longer side there, so the poster is the page's
# first frame of the model (DESIGN.md 11.10)
EYE_LONG=3.7
def perspective(frame):
    turn=root.rotation_euler.copy(); root.rotation_euler=(0,0,0); bpy.context.view_layer.update()
    corners=[ob.matrix_world@Vector(c) for ob in (body,screen) for c in ob.bound_box]
    lo=Vector([min(c[i] for c in corners) for i in range(3)]); hi=Vector([max(c[i] for c in corners) for i in range(3)])
    middle=root.matrix_world.inverted()@((lo+hi)/2); eye=EYE_LONG*max(hi.x-lo.x,hi.z-lo.z)
    root.rotation_euler=turn; bpy.context.view_layer.update()
    middle=root.matrix_world@middle
    camdata.type='PERSP'; camdata.sensor_fit='AUTO'; camdata.angle=2*math.atan(frame/2/eye)
    camdata.clip_start=eye/10; camdata.clip_end=eye*3
    camera.location=middle+Vector((0,-eye,0))
    camera.rotation_euler=(middle-camera.location).to_track_quat('-Z','Y').to_euler()
if '--render' in sys.argv:
    inspection=area('Inspection fill',(0,-100,0),65000,90)
    for name,loc in [('front',(0,-220,0)),('back',(0,220,0)),('left',(-220,0,0)),('right',(220,0,0)),('top',(0,0,220)),('bottom',(0,0,-220))]:
        camera.location=loc
        inspection.location=Vector(loc).normalized()*110
        inspection.rotation_euler=(-inspection.location).to_track_quat('-Z','Y').to_euler()
        camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
        if name in ('left','right'):
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=129
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=129
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1250 px
    # is 141.9 mm, room for its 125
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1250*109/960)
    scene.render.resolution_x=880; scene.render.resolution_y=1250
    scene.render.film_transparent=True
    picture=os.environ.get('R36XX_SCREEN', str(ROOT/'res/readme/r36s/systems.png'))
    nodes=display.node_tree.nodes; nodes.clear()
    image=nodes.new('ShaderNodeTexImage'); image.image=bpy.data.images.load(picture)
    emission=nodes.new('ShaderNodeEmission'); output=nodes.new('ShaderNodeOutputMaterial')
    display.node_tree.links.new(image.outputs['Color'],emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0],output.inputs['Surface'])
    scene.render.filepath=str(OUT/'hero.png')
    bpy.ops.render.render(write_still=True)
    # The poster as WebP, a twentieth of a PNG's bytes: its alpha lossless,
    # its colours at quality 90. The thumbnail and the music picture stay PNG
    settings=scene.render.image_settings; was=(settings.file_format,settings.color_mode,settings.quality)
    settings.file_format='WEBP'; settings.color_mode='RGBA'; settings.quality=90
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36xx-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36xx-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36s/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36s/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36xx-music.png'))
print('R36XX asset:',ROOT/'design/handhelds/models/r36xx.glb')
