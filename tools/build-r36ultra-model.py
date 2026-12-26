#!/usr/bin/env python3
"""Build the R36 Ultra in Blender, beside the R36S and the R36 Pro.

blender --background --python tools/build-r36ultra-model.py -- [--render]

Source dimensions: src/device/r36ultra_measures.h, which says how each was
read from pictures; this file reads them from there. No R36 Ultra was measured
with a tape or calipers yet. What only the model needs (how the hollows between
the shoulders run out, how round an edge is) is below, marked GUESS. The
pictures are reference only: nothing is traced from them, and no maker's mark
is on the model. This is a visual reconstruction, not CAD or a printable part.

Its colour is the white one, keys and sticks white too.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36ultra-model/; the
deployment asset goes in design/handhelds/models/r36ultra.glb. --render also
draws the poster, its thumbnail and the music section's picture, in the other
handhelds' pose and scale. Its screen is square, so the pictures on it are the
R36S Plus's captures, whose panel is 720x720 too (R36ULTRA_SCREEN and
R36ULTRA_MUSIC take others; a 4:3 one stands in the middle).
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
OUT = ROOT / 'build/r36ultra-model'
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
# The white one: a warm white plastic shell, keys and sticks, the letters of
# A B X Y in four colours, a ring of light round each stick. Plastic, so no
# metal: a satin finish under a light clear coat.
shell = coated(material('White plastic shell', os.environ.get('R36ULTRA_SHELL','e8e2d8'), 0, .42), .3)
keys = coated(material('White plastic keys', 'e6e0d5', 0, .4), .3, .2)
moulded = material('Words moulded in the shell', '9d9a94', 0, .7)
groove = material('Nicks', '8f8d88', 0, .7)
groove_tone = material('Groove floors', 'aeaaa2', 0, .8)
arrow_floor = material('Arrow floors', 'c4c0b7', 0, .8)
well_floor = material('Key wells', 'b9b7b1', 0, .7)
gap_floor = material('Gaps round the keys', 'a29e96', 0, .85)   # in deep shadow on a real one
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Dark steel screws', '55565a', .9, .45)
glass = material('Black glass', '07080b', .05, .12)
light = material('Ring of light', '08a8a6', 0, .6)
glow = light.node_tree.nodes.get('Principled BSDF')
glow.inputs['Emission Color'].default_value = (.04,.62,.6,1)
glow.inputs['Emission Strength'].default_value = .4
LETTER = {'X': material('X blue', '15509c', 0, .8), 'Y': material('Y green', '3f9420', 0, .8),
          'A': material('A red', 'b3142b', 0, .8), 'B': material('B amber', 'dd8f0e', 0, .8)}
# Print is flat: with a plastic's shine the studio light washes the letters out
for m in LETTER.values(): m.node_tree.nodes.get('Principled BSDF').inputs['Specular IOR Level'].default_value=.08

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

# The measures (src/device/r36ultra_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36ULTRA_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r36ultra_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['LOW_D']/2      # the face; a depth is behind it
THIN,CREST=M['THIN_D'],M['CREST_D']
EDGE,BACK_EDGE=1.0,2.2   # GUESS: the shell's round edges, front and back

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
# crest, and falls to the battery's door; between the shoulders three hollows
# are cut in the swell, narrow above, wide where they run out over the door.
CZ=M['CREST_Z']
PROFILE=[(-H/2,M['LOW_D']),(-25,M['LOW_D']),(-18,20.1),(-13,21.3),(-10.4,22.9),(-8.2,25.0),(CZ,CREST),(-5,25.1),(-2,22.8),(1.4,21.),(5,19.3),(8,THIN),(H/2,THIN)]
HOLLOWS=[(-21.7,.8,2.9),(0,2.7,3.6),(21.7,.8,2.9)]   # middle, half its width above, and how much wider at its end
END=-19.3                # where the hollows run out
def half_width(z):
    r=M['CORNER_BOT'] if z<0 else M['CORNER_TOP']
    over=abs(z)-(H/2-r)
    return W/2-(r-math.sqrt(max(0,r*r-over*over)) if over>0 else 0)
def inset(z,e):
    over=abs(z)-(H/2-e)
    return e-math.sqrt(max(0,e**2-over**2)) if over>0 else 0
def depth(x,z):
    d=curve(PROFILE,z)
    if END<z<9:
        base=THIN+(curve(PROFILE,END)-THIN)*ease((-1-z)/(-1-END))
        t=max(0,min(1,(-1-z)/(-1-END)))
        for mx,half,more in HOLLOWS:
            # GUESS: 1.3 mm from a hollow's floor to a shoulder's side
            d=min(d,base+(max(d,base)-base)*ease((abs(x-mx)-half-more*t)/1.3))
    return d
rows=[-H/2+EDGE*(1-math.cos(a*math.pi/8)) for a in range(5)]
rows+=[-H/2+EDGE+(M['CORNER_BOT']-EDGE)*(1-math.cos(a*math.pi/20)) for a in range(1,11)]
rows+=[-H/2+M['CORNER_BOT']+(-22+H/2-M['CORNER_BOT'])*a/10 for a in range(1,10)]+[-22+31*a/42 for a in range(43)]
rows+=[9+(H/2-M['CORNER_TOP']-9)*a/8 for a in range(1,9)]+[H/2-M['CORNER_TOP']+M['CORNER_TOP']*math.sin(a*math.pi/16) for a in range(1,9)]
def columns(z):
    """The back's points across a row: they follow the hollows' edges, so an
    edge that runs aslant stays one line of the mesh"""
    t=max(0,min(1,(-1-z)/(-1-END))); xs=[W/2-BACK_EDGE-.01]
    for mx,half,more in sorted(HOLLOWS,reverse=True)+[(-W/2+BACK_EDGE+.01,None,0)]:
        h=0 if half is None else half+more*t
        reach=0 if half is None else h+1.3
        last=xs[-1]; xs+=[last+(mx+reach-last)*k/9 for k in range(1,9)]
        if half is None: xs.append(mx); break
        side=[h+1.3*k/5 for k in range(5,-1,-1)]+[h*.5]
        xs+=[mx+v for v in side]+[mx]+[mx-v for v in side[::-1]]
    return xs
def section(z):
    w=half_width(z); f=inset(z,EDGE); g=inset(z,BACK_EDGE); seam=M['SEAM_D']; k=(w-BACK_EDGE)/(W/2-BACK_EDGE)
    right=[(w-EDGE+EDGE*math.sin(a*math.pi/8),f+EDGE-EDGE*math.cos(a*math.pi/8)) for a in range(5)]
    right+=[(w,seam-.2),(w-.25,seam-.1),(w-.25,seam+.1),(w,seam+.2)]
    rim=depth(W/2,z)-g-BACK_EDGE; rim=max(rim,seam+.25)
    back=depth(W/2,z)-g; e=back-rim
    right+=[(w-BACK_EDGE+BACK_EDGE*math.cos(a*math.pi/10),rim+e*math.sin(a*math.pi/10)) for a in range(5)]
    ring=[(x,FRONT+d,z) for x,d in right]
    ring+=[(x*k,FRONT+max(depth(x,z)-g,seam+.3),z) for x in columns(z)]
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

# The grooves moulded in the face: panels at its corners and in its middle, a
# ring round each key and each stick, joined by short necks
SX,SZ,SR=M['STICK_X'],M['STICK_Z'],M['STICK_RING']
fx,fz,fd,fr=M['FACE_X'],M['FACE_Z'],M['FACE_D'],M['FACE_RING']
left_top=arc(-SX,SZ,SR,72,52); left_side=arc(-SX,SZ,SR,115,245); left_low=arc(-SX,SZ,SR,258,363)
corner=arc(-SX,SZ,SR+1.4,205,236)+[(-35.4,-67.2),(-35.3,-69),(-37.4,-67),(-39,-63.8)]
lines=[([(-39.4,-10.2),(-33.7,-10.2),(-30.3,-13.5)],0),([(39.4,-10.2),(33.6,-10.2),(30.4,-13.4)],0),
 ([(-39.2,-12.4),(-34.6,-12.4),(-31.5,-15.6),(-31.5,-20.2),(-36.5,-20.2),(-39.2,-18)],1),
 ([(39.2,-12.4),(34.6,-12.4),(31.9,-15.1),(32.2,-18.6),(31.6,-20.4),(34,-20.2),(36.6,-20.7),(39.2,-18.4)],1),
 # round the d-pad, open towards its stick
 ([(-20.4,-38.4),(-20.4,-31.9),(-15.2,-31.9),(-12.9,-30.6),(-12.4,-28.6),(-12.4,-24.4),(-13.1,-22.2),(-15.4,-21.3),(-20.4,-21.3),(-20.4,-16),(-21.1,-14.1),(-23,-13.3),(-28.4,-13.3)],0),
 ([(-38.9,-22.8),(-38.9,-29.4),(-38.2,-31.3),(-36.4,-31.9),(-31,-31.9),(-31,-38.4)],0),
 (left_side,0),(mirrored(left_side),0),
 (left_top+[(-13.2,-34.1),(-14.6,-33)],0),(mirrored(left_top)+[(14.6,-32.6)],0),
 (left_low+[(-9.9,-49.8),(9.9,-49.8)]+mirrored(left_low[::-1]),0),
 ([(-12.2,-31.4),(-9.7,-32.6),(10.5,-32.6),(12.6,-31.4)],0),
 ([(-9,-34.8),(-9.9,-34.8),(-11.4,-34),(-16.7,-43.6),(-13.3,-48.9),(-10.4,-47.8),(-9,-47.8)],1),
 ([(9,-34.8),(10.8,-34.8),(12.4,-34),(17.4,-43.4),(13.6,-48.9),(11,-47.8),(9,-47.8)],1),
 ([(-7.1,-34.8),(7.1,-34.8),(6.7,-36.6),(1.7,-38.6),(1.9,-43.2),(7.1,-46),(6.7,-47.8),(-6.7,-47.8),(-7.1,-46),(-1.9,-43.2),(-1.7,-38.6),(-6.7,-36.6)],1),
 (corner,1),(mirrored(corner),1),([(-30.2,-66.9),(-32.2,-68.8),(-32.2,-71.2)],0),([(30.2,-66.9),(32.2,-68.8),(32.2,-71.2)],0),
 (arc(fx,fz+fd,fr,-20,200),0),(arc(fx+fd,fz,fr,-110,110),0),(arc(fx,fz-fd,fr,160,380),0),(arc(fx-fd,fz,fr,70,290),0),
 (arc(fx,fz+fd,fr,240,300)+arc(fx+fd,fz,fr,150,210)+arc(fx,fz-fd,fr,60,120)+arc(fx-fd,fz,fr,-30,30),1)]
for k,(pts,closed) in enumerate(lines): cut(body,line('Face groove %d'%k,pts,.6,-1,.55,bool(closed)))
for k,(pts,closed) in enumerate(lines):
    floor=line('Face groove floor %d'%k,pts,.58,.5,.6,bool(closed)); floor.data.materials.append(groove_tone)

# The glass and the lit screen, square. The screen is a separate named mesh,
# so site/pixel2.js can draw the launcher on it.
gw,gh,gz=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,M['GLASS_R']+.05,(0,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,M['GLASS_R'],(0,FRONT+.3,gz),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh,sz=M['SCREEN_W'],M['SCREEN_H'],M['SCREEN_Z']; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,sz-sh/2),(sw/2,sy,sz-sh/2),(sw/2,sy,sz+sh/2),(-sw/2,sy,sz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad: one cross, a dish in its middle, a sunk arrow in each arm
dx,dz,dh,da=M['DPAD_X'],M['DPAD_Z'],M['DPAD_SPAN']/2,M['DPAD_ARM']/2
OUT_KEY=M['KEY_OUT']
def cross(half,arm,r=1.):
    pts=[]
    for i in range(4):
        a=i*math.pi/2; turned=lambda x,z:(x*math.cos(a)-z*math.sin(a),x*math.sin(a)+z*math.cos(a))
        arm_end=arc(half-r,-arm+r,r,-90,0,30)+arc(half-r,arm-r,r,0,90,30)+arc(arm+r,arm+r,r,270,180,30)
        pts+=[turned(x,z) for x,z in arm_end]
    return pts
cut(body,poly('D-pad well cutter',cross(dh+.42,da+.42),-1,2.6,None,dx,dz))
poly('D-pad well',cross(dh+.4,da+.4),1.4,2.5,gap_floor,dx,dz)
pad=poly('D-pad',cross(dh,da),-OUT_KEY,2.4,keys,dx,dz,.55)
bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=6.2,location=(dx,FRONT-OUT_KEY-5.6,dz))
ball=bpy.context.object; objects.append(ball); ball.select_set(False)
for f in ball.data.polygons: f.use_smooth=True
cut(pad,ball)
for i in range(4):
    a=i*math.pi/2; tri=[(x*math.cos(a)-z*math.sin(a),x*math.sin(a)+z*math.cos(a)) for x,z in [(-1.8,6.1),(1.8,6.1),(0,9.2)]]
    cut(pad,poly('Arrow cutter',tri,-OUT_KEY-1,-OUT_KEY+.5,None,dx,dz))
    poly('Arrow floor',tri,-OUT_KEY+.44,-OUT_KEY+.6,arrow_floor,dx,dz)

# A B X Y about their middle, A right, B bottom, X top, Y left
kr=M['FACE_R']
for label,x,z in [('A',fx+fd,fz),('B',fx,fz-fd),('X',fx,fz+fd),('Y',fx-fd,fz)]:
    cut(body,cylinder(label+' bore',kr+.34,5,(x,FRONT,z),None,bevel=0))
    cylinder(label+' well',kr+.32,.3,(x,FRONT+1.5,z),gap_floor,bevel=0)
    cylinder(label+' key',kr,OUT_KEY+2.2,(x,FRONT+(2.2-OUT_KEY)/2,z),keys,bevel=.45)
    text(label+' marking',label,5.6,(x,FRONT-OUT_KEY-.03,z),LETTER[label],bold=.24 if label=='X' else .19)

# SELECT, START and FN, pills with their words moulded under them
pw,ph=M['PILL_W'],M['PILL_H']
for name,x,z,wz in (('SELECT',-M['SELSTART_X'],M['SELSTART_Z'],M['SEL_WORD_Z']),('START',M['SELSTART_X'],M['SELSTART_Z'],M['SEL_WORD_Z']),('FN',0,M['FN_Z'],M['FN_WORD_Z'])):
    cut(body,rounded(name+' bore',pw+.5,ph+.5,3,ph/2+.24,(x,FRONT,z),None))
    rounded(name+' well',pw+.46,ph+.46,.3,ph/2+.22,(x,FRONT+.8,z),well_floor)
    rounded(name+' key',pw,ph,2.8,ph/2-.01,(x,FRONT+.1,z),keys,.5)
    text(name+' word',name,2.3,(x,FRONT-.02,wz),moulded,bold=.05)

# The speaker: each row of holes in a slot, a dark floor under them
holes=[]; slots=[]
for k,count in ((-2,5),(-1,7),(0,9),(1,7),(2,5)):
    z=M['HOLES_Z']+k*M['HOLES_DZ']; dxh=M['HOLES_DX']
    slots.append(rounded('Hole slot',(count-1)*dxh+1.1,1.1,1.0,.54,(0,FRONT,z),None))
    holes+=[cylinder('Hole',.4,3,((i-(count-1)/2)*dxh,FRONT,z),None,bevel=0) for i in range(count)]
cut(body,joined('Slot cutter',slots)); cut(body,joined('Hole cutter',holes))
rounded('Speaker floor',14.4,9.6,.1,.5,(0,FRONT+1.3,M['HOLES_Z']),black)
cut(body,cylinder('Microphone hole',.4,3,(0,FRONT,M['MIC_Z']),None,bevel=0))
cylinder('Microphone floor',.4,.1,(0,FRONT+1.3,M['MIC_Z']),black,bevel=0)

# The sticks: a well with sloped sides, a ring of light on its floor, and a
# white cap with a dished top and four nicks. GUESS: the well's depth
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
WELL,LIT,DISH=M['STICK_WELL'],M['LIGHT_R'],2.6
for name,side in (('Left',-1),('Right',1)):
    x,z=side*SX,SZ; out,cap_r=M['STICK_OUT'],M['STICK_CAP']
    slope=(WELL-LIT)/DISH
    bpy.ops.mesh.primitive_cone_add(vertices=64,radius1=LIT,radius2=WELL+.5*slope,depth=DISH+.5,
                                    location=(x,FRONT+(DISH-.5)/2,z),rotation=(math.pi/2,0,0))
    dish=bpy.context.object; objects.append(dish); dish.select_set(False)
    for f in dish.data.polygons: f.use_smooth=len(f.vertices)==4
    bpy.context.view_layer.update(); cut(body,dish)
    cylinder(name+' ring of light',LIT-.05,.5,(x,FRONT+DISH-.2,z),light,bevel=.1)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+DISH-.4,z))
    collar=bpy.context.object; collar.name=name+' stick collar'; collar.scale=(6.9,3.6,6.9)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for f in collar.data.polygons: f.use_smooth=True
    collar.data.materials.append(keys); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.45,out,(x,FRONT-out/2+1.2,z),keys,bevel=0)
    cap=cap_shape(name+' stick cap',cap_r,3.0,M['STICK_DISH'],.45,(x,FRONT-out,z),keys)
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
cut(body,sidepiece('Card slit cutter',1.4,M['TF_L'],3,.6,1,7.6,M['TF_Z'],None,W/2))
sidepiece('Card slit floor',1.35,M['TF_L']-.1,.1,.55,1,7.6,M['TF_Z'],black,W/2-1.3)
# The face's grooves go on over the edge and down the sides
for side in (-1,1):
    for z in (-9.7,-57.4): cut(body,sidepiece('Side groove',15.5,.4,.6,.1,side,7.9,z,None,W/2))

# The shoulders: four curved triggers over the shell's crest, hollow for the
# finger, a lip at the foot
def trigger(name,side,x,w,top_out,top_in,crest,foot,deep):
    hang=THIN+.6
    # a flat bevel at the top, then the hollow, which starts proud of it
    start,shelf=top_in-3.2,hang+2.6
    back=[(hang,top_in+.4),(hang+.2,top_in-.2)]
    for i in range(13):
        t=i/12; back.append((shelf+(deep-shelf)*t**2.1,start+(crest-start)*t))
    lip=[(deep+.35,crest-1.2),(deep+.3,crest-2.6),(deep-.2,foot+1.2),(deep-1.2,foot)]
    # solid down to the shell, so no daylight shows from the side
    inside=[(23.6,foot+.4),(22,foot+3),(19.5,foot+7),(THIN-1,foot+11),(THIN-1,top_in+.4)]
    prof=back+lip+inside; k=len(prof); left,right=x-w/2-1,x+w/2+1
    ob=mesh(name,[(xx,FRONT+d,z) for xx in (left,right) for d,z in prof],
            [tuple(range(k)),tuple(reversed(range(k,2*k)))]+[(i,(i+1)%k,(i+1)%k+k,i+k) for i in range(k)],keys)
    consistent(ob)
    # Its outline from behind: a slanted top, a round foot
    outer,inner=side*w/2,-side*w/2
    foot_line=[(outer*math.cos(a),foot+4.6-4.6*math.sin(a)**.8) for a in [math.pi*i/14 for i in range(15)]]
    plan=poly(name+' plan',[(outer,top_out),(inner,top_in)]+[(px,pz) for px,pz in reversed(foot_line)],THIN-4,CREST+12,None,x,0)
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Plan','BOOLEAN'); mod.operation='INTERSECT'; mod.solver='EXACT'; mod.object=plan
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(plan); bpy.data.objects.remove(plan,do_unlink=True)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Round edges','BEVEL'); mod.width=.7; mod.segments=3
    mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    for f in ob.data.polygons: f.use_smooth=True
    # moulded to be read from above, so upside down from behind
    t=.38; z=start+(crest-start)*t; y=shelf+(deep-shelf)*t**2.1
    lean=math.atan2((deep-shelf)*2.1*t**1.1,start-crest)
    text(name+' marking',name,4.6,(x,FRONT+y+.2,z),moulded,(-math.pi/2+lean,0,0))
for prefix,side in (('L',-1),('R',1)):
    for n in '12':
        k='L'+n+'_'
        trigger(prefix+n,side,side*M[k+'X'],M[k+'W'],M['TRIG_TOP'],M['TRIG_TOP'],M['TRIG_FOOT']+5.6,M['TRIG_FOOT'],M['TRIG_D'])

# The back: the second speaker, the label's field with one corner cut, four
# screws in round holes
slots=[]; z0,sdz=M['SLOTS_Z'],M['SLOTS_DZ']
for z,places in ((z0+sdz,(-1,1)),(z0,(0,)),(z0-sdz,(-1,1))):
    slots+=[rounded('Slot',M['SLOT_W'],.95,4,.46,(k*M['SLOT_X'],FRONT+THIN,z),None) for k in places]
    slots+=[cylinder('Dot',.55,4,(x,FRONT+THIN,z),None,bevel=0) for x in ((0,) if len(places)>1 else (-6.7,6.7))]
cut(body,joined('Slots cutter',slots))
rounded('Back speaker floor',22,8.4,.1,.5,(0,FRONT+THIN-1.4,z0),black)
lw,lh,lz=M['LABEL_W']/2,M['LABEL_H']/2,M['LABEL_Z']
field=[(-lw+3.6,-lh),(lw-1.5,-lh),(lw,-lh+1.5),(lw,lh-1.5),(lw-1.5,lh),(-lw+1.5,lh),(-lw,lh-1.5),(-lw,-lh+3.6)]
cut(body,poly('Label field cutter',field,THIN-.45,THIN+1,None,0,lz))
for z in (M['SCREW_Z1'],M['SCREW_Z2']):
    for side in (-1,1):
        x=side*M['SCREW_X']; deep=THIN-1.6
        cut(body,cylinder('Screw hole',1.9,30,(x,FRONT+deep+15,z),None,bevel=0))
        head=cylinder('Screw',1.6,.8,(x,FRONT+deep+.3,z),silver,bevel=.25)
        for w,h in ((2.1,.5),(.5,2.1)): rounded('Screw cross',w,h,.04,.1,(x,FRONT+deep+.72,z),black)
# The battery's door: its outline, an arrow down, and five rows of raised
# bricks that go on over the shell beside it
LOW=M['LOW_D']; qx,qz=M['DOOR_X'],M['DOOR_TOP']
door=[(-qx,-H/2+1.2)]+arc(-qx+4.6,qz-4.6,4.6,180,90,15)+arc(qx-4.6,qz-4.6,4.6,90,0,15)+[(qx,-H/2+1.2)]
cut(body,line('Door outline',door,.35,LOW-.6,LOW+2))
for k,pts in enumerate([[(-4.1,-24.2),(4.1,-24.2)],[(-4.1,-26.5),(4.1,-26.5)],[(-5,-28.8),(5,-28.8)],[(-5,-30),(0,-33.2),(5,-30)]]): cut(body,line('Arrow line %d'%k,pts,.8,LOW-.45,LOW+2))
bw,bh=M['BRICK_W'],M['BRICK_H']
for row in range(5):
    z=M['BRICK_Z']-row*M['BRICK_DZ']; step=M['BRICK_DX']
    places=[(k*step,bw) for k in range(-3,4)] if row%2==0 else [((k+.5)*step,bw) for k in range(-3,3)]+[(-32.4,3.7),(32.4,3.7)]
    for x,w in places+[(-37.4,2.4),(37.4,2.4)]: rounded('Brick',w,bh,1.0,min(w,bh)/2-.02,(x,FRONT+LOW,z),shell,.3)

# The bottom edge: DC, the headphones, OTG, their words moulded behind them
def bottompiece(name,w,h,depth,r,x,d,mat,z=-H/2):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,FRONT+d,z)
    bpy.context.view_layer.update()
    return ob
pd=M['PORT_D']
for name,side in (('DC',-1),('OTG',1)):
    x=side*M['USB_X']
    cut(body,bottompiece(name+' cutter',9.4,3.4,3,1.65,x,pd,None))
    bottompiece(name+' interior',9.3,3.3,.1,1.6,x,pd,black,z=-H/2+1.35)
    bottompiece(name+' tongue',6.4,.7,.9,.3,x,pd,silver,z=-H/2+.9)
    text(name+' word',name,2.4,(x,FRONT+12.2,-H/2-.02),moulded,(math.pi,0,0))
cut(body,cylinder('Jack cutout',2.4,3,(0,FRONT+pd,-H/2),None,'Z',0))
cylinder('Jack interior',2.35,.1,(0,FRONT+pd,-H/2+1.35),black,'Z',0)

# Smooth over the shoulders, sharp where two faces meet at an edge
body.data.set_sharp_from_angle(angle=math.radians(38))
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36 Ultra',None); scene.collection.objects.link(root)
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
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36ultra.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36ultra.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=149
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=149
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1430 px
    # is 162.4 mm, room for its 145
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1430*109/960)
    scene.render.resolution_x=880; scene.render.resolution_y=1430
    scene.render.film_transparent=True
    picture=os.environ.get('R36ULTRA_SCREEN', str(ROOT/'res/readme/r36splus/systems.png'))
    nodes=display.node_tree.nodes; nodes.clear()
    image=nodes.new('ShaderNodeTexImage'); image.image=bpy.data.images.load(picture)
    emission=nodes.new('ShaderNodeEmission'); output=nodes.new('ShaderNodeOutputMaterial')
    # A 4:3 picture stands in the middle of the square screen, black round it
    image.extension='CLIP'
    place=nodes.new('ShaderNodeMapping'); where=nodes.new('ShaderNodeTexCoord')
    def fit():
        tall=image.image.size[0]/image.image.size[1]
        place.inputs['Scale'].default_value=(1,tall,1); place.inputs['Location'].default_value=(0,(1-tall)/2,0)
    fit()
    display.node_tree.links.new(where.outputs['UV'],place.inputs['Vector'])
    display.node_tree.links.new(place.outputs['Vector'],image.inputs['Vector'])
    display.node_tree.links.new(image.outputs['Color'],emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0],output.inputs['Surface'])
    scene.render.filepath=str(OUT/'hero.png')
    bpy.ops.render.render(write_still=True)
    # The poster as WebP, a twentieth of a PNG's bytes: its alpha lossless,
    # its colours at quality 90. The thumbnail and the music picture stay PNG
    settings=scene.render.image_settings; was=(settings.file_format,settings.color_mode,settings.quality)
    settings.file_format='WEBP'; settings.color_mode='RGBA'; settings.quality=90
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36ultra-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36ultra-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (the R36S Plus's, res/readme/r36splus/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(os.environ.get('R36ULTRA_MUSIC', str(ROOT/'res/readme/r36splus/nowplaying-cassette.png')))
    fit()
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36ultra-music.png'))
print('R36 Ultra asset:',ROOT/'design/handhelds/models/r36ultra.glb')
