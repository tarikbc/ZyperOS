#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the site's R36 Ultra X (and the renders reviewed with it) in Blender.
Run by hand:
  blender -b --python tools/build-r36ultrax-model.py -- --render

A model of ours for the website's 3D viewer, not a CAD conversion and not a
manufacturing model. Its measures are src/device/r36ultrax_measures.h's, read
from there, so the tutorial's drawing and this model are one handheld; that
file says where each comes from: photos of a real one, front, back, both
sides, top and bottom, scaled by its 4.5 in screen. The photos themselves are
not in the repository. No maker's mark is modelled, and its label is blank.

Every number below marked GUESS was not measured: picked to look right. A
measured number replaces a GUESS here and in r36ultrax_measures.h.

Its colour is that unit's: a clear green shell, with white keys, sticks and
shoulders. A dark board and a battery, plain blocks, are what shows through
the plastic; its real boards and screw posts are not modelled. The light green
lines round A B X Y are part of its look.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36ultrax-model/; the
deployment asset goes in design/handhelds/models/r36ultrax.glb. --render also
draws the poster and its thumbnail in the Pixel 2 poster's pose and scale
(8.807 px a millimetre), with the R36 Ultra X's home
(res/readme/r36ultrax/systems.png) on its screen, or R36ULTRAX_SCREEN, and the
music section's picture, its Now Playing on the screen.
"""
import math
import re
import sys
import os
from pathlib import Path
import bpy
import numpy as np
from mathutils import Vector, Matrix
from mathutils.geometry import delaunay_2d_cdt

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/r36ultrax-model'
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
# The tester's unit: a clear green shell, white keys, sticks and shoulders, A B
# X Y's letters in four colours, SELECT, START and FN clear green as the shell.
SHELL = os.environ.get('R36ULTRAX_SHELL', '004a3a')
def shade(c, k): return ''.join('%02x' % min(255, round(int(c[i:i+2],16)*k)) for i in (0,2,4))
shell = coated(material('Green plastic shell', SHELL, 0, .4), .35)
seam = material('Seams', shade(SHELL,.45), 0, .6)
moulded = material('Moulded words', shade(SHELL,.7), 0, .5)
deepgreen = material('Stick bowls', shade(SHELL,.5), 0, .5)
clear = coated(material('Clear green keys', shade(SHELL,1.25), 0, .3), .6, .1)
lines = material('Light green lines', '18c79d', 0, .4)
plastic = coated(material('White plastic keys', os.environ.get('R36ULTRAX_KEYS','ecece9'), 0, .36), .4, .15)
rubber = material('Stick caps', os.environ.get('R36ULTRAX_KEYS','ecece9'), 0, .5)
sunk = material('Marks in the keys', 'bdbdb8', 0, .5)
black = material('Port and socket interiors', '0b0c10', 0, .75)
dial = material('Volume dial', '15161a', 0, .5)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
label = material('Label', 'e6e6e4', 0, .5)
screw = material('Screws', '8d8b85', .7, .4)
glass = material('Black glass', '07080b', .05, .12)
# Deeper than the photo's own values: the studio's front light lifts them to it
LETTER = {'X': material('X blue', '0f3590', 0, .7), 'Y': material('Y green', '568f15', 0, .7),
          'A': material('A red', '9c0a28', 0, .7), 'B': material('B yellow', 'b88405', 0, .7)}
for m in LETTER.values(): m.node_tree.nodes.get('Principled BSDF').inputs['Specular IOR Level'].default_value=.15
# The shell is see-through, as the tester's: the light goes through it, a little
# scattered, over a dark board and battery (at the end of the back).
# R36ULTRAX_CLEAR=0 makes it solid, in SHELL's green
CLEAR = os.environ.get('R36ULTRAX_CLEAR', '1') == '1'
if CLEAR:
    q=shell.node_tree.nodes.get('Principled BSDF')
    q.inputs['Base Color'].default_value=(*(linear(int('0a9a74'[i:i+2],16)/255) for i in (0,2,4)),1)
    q.inputs['Transmission Weight'].default_value=.85
    q.inputs['Roughness'].default_value=.3; q.inputs['IOR'].default_value=1.2
    q.inputs['Coat Roughness'].default_value=.35   # no hard squares of light on the grips
    # One side of it is enough on the web page, where each side is drawn again
    # for what shows through
    shell.use_backface_culling=True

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

def cut(ob,cutter):
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Cut','BOOLEAN'); mod.operation='DIFFERENCE'; mod.solver='EXACT'; mod.object=cutter
    # The cut takes the cutter's own colour, if it has one
    if cutter.data.materials: mod.material_mode='TRANSFER'
    bpy.ops.object.modifier_apply(modifier=mod.name)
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

def text(name,body,size,loc,mat,rot=(math.pi/2,0,0),heavier=0):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size
    curve.align_x='CENTER'; curve.align_y='CENTER'; curve.resolution_u=3; curve.offset=heavier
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

def polished(ob,degrees=32):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(degrees)); ob.select_set(False)

# The measures (src/device/r36ultrax_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36ULTRAX_(\w+)\s+(-?[\d.]+)f?\b',
                                    (ROOT/'src/device/r36ultrax_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FULL=30.9               # the grips at their fullest (r36ultrax_measures.h)
FRONT=-FULL/2           # the face; a depth below is behind it
PARTING=M['PARTING']
RT,RB=M['CORNER_TOP'],M['CORNER_BOT']

# ---- The body ----------------------------------------------------------------
# How deep it is, from the face. The two sides' photos, read along each grip's
# back 30 mm and 43 mm out from the middle: the thin part, the ramp the
# shoulders lie on, the grip's top edge, its waist and its fullest part. A
# photo sees the grip's bottom end round off, which edge_round() draws here,
# so the last two points are the back's own, before that round.
THIN=M['THIN']
def smoothed(xs,ys,sigma=1.5):
    t=np.arange(-95,95,.1); v=np.interp(t,xs,ys)
    k=np.exp(-.5*(np.arange(-80,81)*.1/sigma)**2); k/=k.sum()
    v=np.convolve(np.pad(v,80,mode='edge'),k,'valid')
    return lambda q: np.interp(q,t,v)
grip=smoothed([-73,-69.7,-66,-62.3,-58.5,-55.1,-50.9,-46.2,-41.5,-36.7,-32.7,-28.6,-24.6,-20.9,-17.1,-13.8,-10.4,-7.3,-5.9,-4.1,-2.7,-1.1,1.3,4.9,8.9,13,17],
              [30.0,30.2,30.5,30.8,30.9,30.6,29.9,28.6,27.1,25.9,25.3,25.0,25.0,25.4,26.4,27.4,28.8,28.9,28.5,27.6,26.1,24.1,21.8,18.8,16.5,15.8,THIN])
# Between the grips the back is one flat floor, 18.8 deep, that starts at the
# grips' tops (the back's and the bottom's photos)
floor=smoothed([-6.0,2.5],[18.8,THIN],1.2)
# The floor's half width: 7.9 at the grips' tops, 14.6 at the bottom edge, and
# wider again over their tops, where the grips' inner corners are cut away
wall=smoothed([-H/2,.8,4.0],[14.6,7.9,10.5],1.2)
# How wide the grips' inner sides are, floor to back (at their tops by the
# back's photo, where the light falls across the left one)
slope=smoothed([-H/2,0],[13.0,12.5])
# Each grip is a round pod, by its outline in the bottom's photo: it leaves the
# floor steeply and rounds over into its back (POD_IN: 1 a straight side,
# more a rounder one), and 15 mm out from the middle it begins to fall away,
# slowly and then fast, to meet the seam at the side (POD_N: 2 an ellipse, more
# a squarer one). With a camera fitted to that photo's ports, sticks and glass
# and the two widths taken as one, the outline lies within 1.3 mm of the real
# one, 0.5 on the average
POD_IN,POD_X,POD_N=2.6,15.0,4.3
# Towards their tops the inner sides are gentler, near a plain slope
pod_in=smoothed([-H/2,-45,-5],[POD_IN,POD_IN,1.5])
def on_grips(z):
    # 1 on the grips, 0 on the thin part over them
    t=np.clip((9-z)/14,0,1); return t*t*(3-2*t)
def deep(x,z):
    u=np.clip((np.abs(x)-wall(z))/slope(z),0,1)
    full=floor(z)+(grip(z)-floor(z))*(1-(1-u)**pod_in(z))
    v=np.clip((np.abs(x)-POD_X)/(W/2-POD_X),0,1)
    side=PARTING+(full-PARTING)*(1-v**POD_N)**(1/POD_N)
    return full+(side-full)*on_grips(z)
def edge_round(x,z):
    # How round the back's edge is: 1.4 on the thin part and on the floor, and
    # at the grips' bottom ends over half of what stands behind the seam, 9.8
    # at their fullest (GUESS, by the sides' photos); at the sides the pod is
    # round already, so never more than stands behind the seam there
    u=np.clip((np.abs(x)-wall(z))/slope(z),0,1); u=u*u*(3-2*u)
    return np.minimum(1.4+(.55*(grip(z)-PARTING)-1.4)*on_grips(z)*u,np.clip(deep(x,z)-PARTING,0,None))
def back(x,z,d):
    """The back's depth at (x, z), d in from the outline"""
    full=deep(x,z); r=edge_round(x,z); t=np.clip(r-d,0,None)
    return full-r+np.sqrt(np.clip(r*r-t*t,0,None))

def ring(d,corner=10,side=1.0):
    """The outline d in from the body's edge, counterclockwise from the top
    right corner's right end: as many points at every d, about a millimetre
    apart, so two rings join point to point"""
    pts=[]
    for sx,sz,start,r0 in [(1,1,0,RT),(-1,1,90,RT),(-1,-1,180,RB),(1,-1,270,RB)]:
        r=max(r0-d,.35); cx,cz=sx*(W/2-d-r),sz*(H/2-d-r)
        pts.append([(cx+r*math.cos(math.radians(start+j*90/corner)),cz+r*math.sin(math.radians(start+j*90/corner))) for j in range(corner+1)])
    out=[]
    for i,(length) in enumerate((W-2*RT,H-RT-RB,W-2*RB,H-RT-RB)):
        a,b=pts[i],pts[(i+1)%4]; n=round(length/side)
        out+=a+[(a[-1][0]+(b[0][0]-a[-1][0])*k/n,a[-1][1]+(b[0][1]-a[-1][1])*k/n) for k in range(1,n)]
    return np.array(out)
def within(x,z,d):
    """Is (x, z) d or more in from the outline"""
    r=RT if z>0 else RB
    qx,qz=abs(x)-(W/2-r),abs(z)-(H/2-r)
    return math.hypot(max(qx,0),max(qz,0))+min(max(qx,qz),0)-r<=-d

LAST=10.0    # the last ring in, past the grips' round
def shell_body():
    rings=[]
    f=1.2   # GUESS: the front edge's round
    for a in np.radians(np.linspace(0,90,5)):
        p=ring(f*(1-math.sin(a))); rings.append((p,np.full(len(p),f*(1-math.cos(a)))))
    p=ring(0); rings.append((p,np.full(len(p),PARTING-.6)))
    for d in (0,.02,.08,.2,.45,.85,1.4,2.0,2.8,3.7,4.7,5.9,7.3,8.7,LAST):
        p=ring(d); rings.append((p,back(p[:,0],p[:,1],d)))
    n=len(rings[0][0]); assert all(len(p)==n for p,_ in rings)
    verts=[(x,FRONT+y,z) for p,ys in rings for (x,z),y in zip(p,ys)]
    faces=[tuple(range(n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n; faces.append((a,a+n,b+n,b))
    # Inside the last ring: a grid of points, joined to it, closer together
    # where the back turns; a row's points follow the grips' inner sides
    last=len(rings)-1; loop=rings[last][0]
    grid=[]
    for z in np.concatenate([np.arange(-62,-14,1.8),np.arange(-13,18.1,.7),np.arange(22,66,5)]):
        if z>19: row=np.arange(2.5,46,2.5)
        else:
            w,e=float(wall(z)),float(wall(z)+slope(z)); row=np.concatenate([np.linspace(0,w,5)[1:],np.linspace(w,e,13)[1:],np.arange(e+2,46,2)])
        grid+=[(float(x),float(z)) for x in np.concatenate([-row[::-1],[0],row]) if within(x,z,LAST+.6)]
    flat=[Vector(q) for q in loop]+[Vector(q) for q in grid]
    vs,_,tris,_,_,_=delaunay_2d_cdt(flat,[],[tuple(range(n))],1,1e-5)
    assert len(vs)==len(flat),'the back: points merged'
    at=[last*n+j for j in range(n)]
    for x,z in grid:
        at.append(len(verts)); verts.append((x,FRONT+float(deep(x,z)),z))
    faces+=[tuple(at[i] for i in t) for t in tris]
    ob=mesh('Green plastic shell',verts,faces,shell); consistent(ob)
    return ob
body=shell_body()

# The seam where the two halves meet, a hairline round the sides
def seam_line():
    rows=[ring(-.32),ring(.45)]; n=len(rows[0])
    verts=[(p[j][0],FRONT+PARTING+dy,p[j][1]) for j in range(n) for p,dy in ((rows[1],-.14),(rows[1],.14),(rows[0],.14),(rows[0],-.14))]
    faces=[(4*j+a,4*j+(a+1)%4,4*((j+1)%n)+(a+1)%4,4*((j+1)%n)+a) for j in range(n) for a in range(4)]
    ob=mesh('Seam cutter',verts,faces,seam); consistent(ob); return ob
cut(body,seam_line())

def ribbon(name,pts,width,y0,y1,mat,closed=False):
    """A line of straight pieces on the face, mitred, as one solid `width`
    wide from depth y0 to y1"""
    pts=[Vector(p) for p in pts]; n=len(pts); left=[]; right=[]
    for i,p in enumerate(pts):
        a=(p-pts[i-1]).normalized() if closed or i else None
        b=(pts[(i+1)%n]-p).normalized() if closed or i<n-1 else None
        a=a or b; b=b or a
        m=Vector((-a.y-b.y,a.x+b.x)).normalized(); m*=width/2/max(.5,m.dot(Vector((-a.y,a.x))))
        left.append(p+m); right.append(p-m)
    verts=[(q.x,y,q.y) for i in range(n) for q,y in ((left[i],y0),(right[i],y0),(right[i],y1),(left[i],y1))]
    faces=[(4*i+a,4*i+(a+1)%4,4*((i+1)%n)+(a+1)%4,4*((i+1)%n)+a) for i in range(n if closed else n-1) for a in range(4)]
    if not closed: faces+=[(0,1,2,3),(4*n-1,4*n-2,4*n-3,4*n-4)]
    ob=mesh(name,verts,faces,mat); consistent(ob); return ob
def ringline(name,x,z,r,width,y0,y1,mat,start=0,end=360,n=72):
    full=end-start>=360
    ts=np.radians(np.linspace(start,end,n+1))[:n if full else n+1]
    return ribbon(name,[(x+r*math.cos(t),z+r*math.sin(t)) for t in ts],width,y0,y1,mat,full)

# The grooves of the front: the one under the glass, round the sides too, the
# lines that frame the keys, and those from the sticks' bowls to the edges.
# Their corners are read off the front's photo, to about half a millimetre.
GW,GD=.35,.35   # GUESS: a groove's width and depth
def face_groove(name,pts,closed=False): return ribbon(name,pts,GW,FRONT-1,FRONT+GD,seam,closed)
FRAME=[
    [(-49.6,-8.3),(-37.7,-8.3),(-34.5,-11.5),(-29.9,-11.5)],
    [(-43.7,-19.7),(-47.3,-16.0),(-47.3,-11.3),(-46.3,-10.8),(-40.3,-11.0),(-37.5,-13.7)],
    [(-50.0,-19.2),(-45.4,-22.9)],
    [(34.2,-11.6),(37.7,-8.3),(49.6,-8.3)],
    [(39.2,-11.5),(40.7,-10.5),(47.0,-10.5),(47.0,-15.0),(43.6,-18.4)],
    [(45.2,-22.2),(50.0,-18.0)],
    [(-48.2,-58.0),(-40.8,-55.3)],
    [(-47.8,-61.6),(-40.2,-58.4)],
    [(-37.6,-69.8),(-34.2,-64.6)],
    [(-35.2,-71.4),(-31.7,-66.2)],
    [(40.4,-55.2),(49.9,-58.3)],
    [(39.8,-57.4),(47.2,-60.8),(45.0,-68.2),(37.7,-70.0),(34.8,-64.0)],
    [(35.4,-71.4),(32.0,-65.6)],
    [(-19.4,-64.6),(-15.3,-69.0),(14.6,-69.0),(20.1,-63.9)],
    [(-16.9,-62.2),(-13.6,-66.0),(13.3,-66.0),(17.4,-61.9)]]
cut(body,joined('Face groove cutter',[face_groove('Face groove %d'%i,p) for i,p in enumerate(FRAME)]))
EDGE=W/2
def side_groove(side,z,to):
    return rounded('Side groove',.8,GW,to-.5,.1,(side*EDGE,FRONT+(to+.5)/2,z),seam)
cut(body,joined('Side groove cutter',[side_groove(s,z,PARTING-.5) for s in (-1,1) for z in (M['SEAM_Z'],M['GROOVE2_Z'],M['GROOVE3_Z'])]))
# The bottom edge has two either side: the ports' plate's, and one further out
cut(body,joined('Bottom groove cutter',[rounded('Bottom groove',GW,.8,PARTING-1.5,.1,(s*x,FRONT+(PARTING+.5)/2,-H/2),seam) for s in (-1,1) for x in (17.0,35.0)]))

# ---- The glass and the screen --------------------------------------------------
gw,gh,gz,go=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z'],M['GLASS_OUT']
cut(body,rounded('Glass recess cutter',gw+.2,gh+.2,1.6,1.6,(0,FRONT,gz),None))
rounded('Black glass',gw,gh,1.3,1.5,(0,FRONT-go+.65,gz),glass,.15)
# The lit screen, 4.5 in and 4:3, in the glass's middle. A separate named
# mesh, so site/pixel2.js can draw the launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=M['SCREEN_W'],M['SCREEN_H']; sy=FRONT-go-.01
screen=mesh('Screen',[(-sw/2,sy,gz-sh/2),(sw/2,sy,gz-sh/2),(sw/2,sy,gz+sh/2),(-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# ---- The keys --------------------------------------------------------------------
dx,dz,half,arm=-M['KEYS_X'],M['KEYS_Z'],M['DPAD_R'],M['DPAD_ARM']
DOUT=M['DPAD_OUT']
def crossmesh(name,half,arm,front,rear,mat,bevel=.35):
    pts=[(-arm,half),(arm,half),(arm,arm),(half,arm),(half,-arm),(arm,-arm),(arm,-half),(-arm,-half),(-arm,-arm),(-half,-arm),(-half,arm),(-arm,arm)]
    verts=[(dx+x,y,dz+z) for y in [front,rear] for x,z in pts]
    n=len(pts); faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
    for i in range(n): faces.append((i,(i+1)%n,(i+1)%n+n,i+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded cross','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
# The moulded frame round the d-pad, 1.7 out from it, its corners cut
a,b=arm+1.7,half+1.7; c=1.4
frame=[(-a+c,b),(a-c,b),(a,b-c),(a,a+c),(a+c,a),(b-c,a),(b,a-c),(b,-a+c),(b-c,-a),(a+c,-a),(a,-a-c),(a,-b+c),(a-c,-b),(-a+c,-b),(-a,-b+c),(-a,-a-c),(-a-c,-a),(-b+c,-a),(-b,-a+c),(-b,a-c),(-b+c,a),(-a-c,a),(-a,a+c),(-a,b-c)]
cut(body,face_groove('D-pad frame',[(dx+x,dz+z) for x,z in frame],True))
cut(body,crossmesh('D-pad socket cutter',half+.4,arm+.4,FRONT-1,FRONT+1.6,None))
crossmesh('D-pad socket',half+.38,arm+.38,FRONT+1.2,FRONT+1.5,deepgreen,.2)
pad=crossmesh('D-pad',half,arm,FRONT-DOUT,FRONT+1.3,plastic,.7)
# A small dish in its middle and an arrow sunk in each arm
bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=6.2,location=(dx,FRONT-DOUT-5.75,dz))
dish=bpy.context.object; objects.append(dish); dish.select_set(False)
for poly in dish.data.polygons: poly.use_smooth=True
cut(pad,dish); polished(pad,40)
for i in range(4):
    t=i*math.pi/2; pts=[(-1.7,6.4),(1.7,6.4),(0,9.6)]
    ribbon('D-pad arrow %d'%i,[(dx+x*math.cos(t)-z*math.sin(t),dz+x*math.sin(t)+z*math.cos(t)) for x,z in pts],.3,FRONT-DOUT-.02,FRONT-DOUT+.2,sunk,True)

# A B X Y, each in a round moulded frame, and the two light green lines that
# run from X to A and from Y to B under the face
bx,bz,fd,fr,fo=M['KEYS_X'],M['KEYS_Z'],M['FACE_D'],M['FACE_R'],M['FACE_OUT']
PLACE={'A':(bx+fd,bz),'B':(bx,bz-fd),'X':(bx,bz+fd),'Y':(bx-fd,bz)}
for name,cx,cz,r,start,end in [('X to A',37.3,-17.1,5.7,-25,112),('Y to B',22.4,-33.3,5.8,128,320)]:
    ringline('Light line, '+name,cx,cz,r,1.2,FRONT-.02,FRONT+.3,lines,start,end)
for name,(x,z) in PLACE.items():
    cut(body,ringline(name+' frame',x,z,fr+1.5,GW,FRONT-1,FRONT+GD,seam))
    cut(body,cylinder(name+' bore',fr+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',fr+.38,.3,(x,FRONT+1.4,z),deepgreen,bevel=.1)
    polished(cylinder(name+' key',fr,fo+1.2,(x,FRONT+(1.2-fo)/2,z),plastic,bevel=.6))
    text(name+' marking',name,6.4,(x,FRONT-fo-.02,z),LETTER[name],heavier=.16)

# SELECT, START and FN: clear green pills, their words moulded under them
pw,ph,po=2*M['PILL_R'],M['PILL_H'],M['PILL_OUT']
for name,x,z,wz in [('SELECT',-M['SELSTART_X'],M['SELSTART_Z'],-4.5),('START',M['SELSTART_X'],M['SELSTART_Z'],-4.5),('FN',0,M['FN_Z'],-4.4)]:
    cut(body,rounded(name+' bore',pw+.7,ph+.7,3,2.1,(x,FRONT,z),None))
    rounded(name+' socket',pw+.66,ph+.66,.3,2.08,(x,FRONT+1.4,z),deepgreen)
    polished(rounded(name+' key',pw,ph,po+1.2,1.9,(x,FRONT+(1.2-po)/2,z),clear,.5))
    text(name+' word',name,2.9,(x,FRONT-.02,z+wz),moulded)

# The football moulded in the face, a small hole in its middle
kz,kr=M['MIC_Z'],M['BALL_R']
star=[]
star.append(ringline('Ball',0,kz,kr,GW,FRONT-1,FRONT+GD,seam))
star.append(face_groove('Ball patch',[(2.5*math.cos(t),kz+2.5*math.sin(t)) for t in np.radians(np.arange(5)*72+90)],True))
for i in range(5):
    t=math.radians(90+72*i)
    at=lambda r,turn=0: (r*math.cos(t+math.radians(turn)),kz+r*math.sin(t+math.radians(turn)))
    star.append(face_groove('Ball stitch',[at(2.8),at(3.5)]))
    star.append(face_groove('Ball fork',[at(kr-.4,20),at(3.8),at(kr-.4,-20)]))
cut(body,joined('Ball cutter',star))
cut(body,cylinder('Ball hole',.5,3,(0,FRONT,kz),black,bevel=0))

# ---- The sticks -------------------------------------------------------------------
# A round bowl in the face, a white disc on its floor, a thin neck and a wide
# cap that stands 5.3 out of the face (the sides' and the bottom's photos)
def stick(name,x,z):
    well,disc,cap_r,out=M['STICK_WELL'],M['STICK_RING'],M['STICK_CAP'],M['STICK_OUT']
    cut(body,ringline(name+' frame',x,z,well+.5,GW,FRONT-1,FRONT+GD,seam))
    DEEP=3.0   # GUESS: the bowl's floor, behind the face
    bpy.ops.mesh.primitive_cone_add(vertices=72,radius1=disc+.5,radius2=well+(well-disc-.5)/DEEP,depth=DEEP+1,location=(x,FRONT+(DEEP-1)/2,z),rotation=(math.pi/2,0,0))
    bowl=bpy.context.object; bowl.name=name+' bowl'; bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    objects.append(bowl); bowl.select_set(False)
    v=bowl.data.vertices[0].co
    assert (v.y>0)==(math.hypot(v.x,v.z)<well),'the bowl: inside out'
    bowl.data.materials.append(deepgreen); cut(body,bowl)
    polished(cylinder(name+' disc',disc,1.6,(x,FRONT+DEEP-.75,z),plastic,bevel=.7))
    cylinder(name+' neck',2.9,out+DEEP-2,(x,FRONT+(DEEP-out)/2,z),plastic,bevel=0)
    cap=cylinder(name+' stick cap',cap_r,2.7,(x,FRONT-out+1.35,z),rubber,bevel=1.1)
    # A fine ring round its top and four marks at its edge
    cut(cap,ringline(name+' cap ring',x,z,5.9,.25,FRONT-out-1,FRONT-out+.2,sunk))
    marks=[ribbon(name+' cap mark',[(x+6.0*math.cos(t),z+6.0*math.sin(t)),(x+6.7*math.cos(t),z+6.7*math.sin(t))],.25,FRONT-out-1,FRONT-out+.2,sunk) for t in np.radians([0,90,180,270])]
    cut(cap,joined(name+' cap mark cutter',marks))
    polished(cap)
stick('Left',-M['STICK_X'],M['STICK_Z'])
stick('Right',M['STICK_X'],M['STICK_Z'])

# ---- The sides ----------------------------------------------------------------------
def sidepiece(name,w,h,depth,r,side,y,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.12,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,y,z)
    return ob
def on_side(name,body_text,size,side,y,z,mat,out=.02,turned=False):
    """A word on a side: its top towards the face, or towards the top edge"""
    ob=text(name,body_text,size,(0,0,0),mat,(0,0,0))
    up=Vector((0,0,1)) if turned else Vector((0,-1,0)); n=Vector((side,0,0)); r=up.cross(n)
    ob.matrix_world=Matrix.Translation((side*(EDGE+out),y,z))@Matrix((r,up,n)).transposed().to_4x4()
    return ob
# Right: POWER, a pill, the round reset key under it, and the card's slot, the
# only one, a finger's scoop before its middle and its word behind it
KEY_Y=FRONT+M['SIDE_IN']
for name,length,width,z in [('POWER',2*M['POWER_R'],M['POWER_W'],M['POWER_Z']),('Reset key',2*M['RESET_R'],2*M['RESET_R'],M['RESET_Z'])]:
    cut(body,sidepiece(name+' bore',width+.5,length+.5,3,width/2+.24,1,KEY_Y,z,None,EDGE))
    sidepiece(name+' socket',width+.45,length+.45,.2,width/2+.2,1,KEY_Y,z,deepgreen,EDGE-1.2)
    sidepiece(name,width,length,1.9,width/2-.01,1,KEY_Y,z,plastic,EDGE-.35)
on_side('Reset key mark','R',2.0,1,KEY_Y,M['RESET_Z'],sunk,.62)
# POWER's sign: a ring open towards the face, a bar in the gap
arc=[]
for r in (1.15,.85): arc.append([(r*math.sin(t),r*math.cos(t)) for t in np.radians(np.linspace(38,322,40))])
px=EDGE+.62; loop=arc[0]+arc[1][::-1]; n=len(arc[0])
mesh('POWER ring',[(px,KEY_Y-v,M['POWER_Z']-u) for u,v in loop],[(i,i+1,2*n-2-i,2*n-1-i) for i in range(n-1)],sunk)
mesh('POWER bar',[(px,KEY_Y-v,M['POWER_Z']-u) for u,v in ((-.15,.1),(.15,.1),(.15,1.35),(-.15,1.35))],[(0,1,2,3)],sunk)
SLOT_Y,SLOT_Z,SLOT_L=FRONT+M['TF_IN'],M['TF_Z'],M['TF_L']
cut(body,sidepiece('Card slot cutter',1.5,SLOT_L,3,.4,1,SLOT_Y,SLOT_Z,None,EDGE))
bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=4.4,location=(EDGE+3.1,SLOT_Y-1.0,SLOT_Z))
scoop=bpy.context.object; objects.append(scoop); scoop.data.materials.append(deepgreen); scoop.select_set(False); cut(body,scoop)
sidepiece('Card slot interior',1.4,SLOT_L-.1,.1,.35,1,SLOT_Y,SLOT_Z,black,EDGE-1.3)
on_side('Card slot word','TF1-OS',2.8,1,FRONT+9.2,SLOT_Z,moulded)
# Left: the volume's ridged dial in its slot, a nub in its middle, + and -
VY,VZ,VL,VW=FRONT+M['VOL_IN'],M['VOL_Z'],4*M['VOL_R'],M['VOL_W']
cut(body,sidepiece('Volume slot cutter',VW+.3,VL+.3,3.2,.3,-1,VY,VZ,None,EDGE))
sidepiece('Volume slot interior',VW+.25,VL+.25,.1,.28,-1,VY,VZ,black,EDGE-1.5)
DIAL=11.0   # GUESS: the dial's radius, most of it inside
wheel=[(-(EDGE-DIAL-.1)-(DIAL+(.18 if j%2 else 0))*math.cos(t),(DIAL+(.18 if j%2 else 0))*math.sin(t)) for j,t in enumerate(np.radians(np.linspace(-28,28,33)))]
wheel=[(-(EDGE-1.45),wheel[0][1])]+wheel+[(-(EDGE-1.45),wheel[-1][1])]
m=len(wheel)
rib=mesh('Volume dial',[(x,VY+s*VW/2,VZ+z) for s in (-1,1) for x,z in wheel],[tuple(range(m)),tuple(range(2*m-1,m-1,-1))]+[(j,(j+1)%m,(j+1)%m+m,j+m) for j in range(m)],dial); consistent(rib)
sidepiece('Volume nub',VW,1.6,1.4,.5,-1,VY,VZ,dial,EDGE+.2)
for z,sign in ((42.2,'+'),(24.8,'-')): on_side('Volume mark',sign,3.2,-1,VY,z,moulded,.02,True)

# ---- The shoulders --------------------------------------------------------------------
# White paddles on the ramp over the grips, four in one row: the outline of L1
# and R1 from the side, read off both sides' photos, (behind the face, height),
# from the top end down the back to the lip, and back up its inside. Each
# paddle is that outline as wide as the key, its lip a little nearer the
# middle on L1 and R1, and a short stem under the lip goes into the body.
CAP=[(16.3,18.0),(17.9,16.7),(18.6,13.7),(19.5,10.9),(21.2,7.7),(23.7,5.0),(26.3,2.9),(27.7,1.2),(28.0,-.2),(27.5,-1.2),(26.6,-1.4),
     (25.2,-1.0),(23.6,.4),(20.7,3.2),(18.0,6.0),(15.8,9.2),(14.0,12.3),(14.0,18.0)]
def smooth_cap(pts,steps=5):
    """The outside of the outline as a smooth curve through its points"""
    out=[]; k=10
    for i in range(k):
        p0,p1,p2,p3=[np.array(pts[max(0,min(k,j))]) for j in (i-1,i,i+1,i+2)]
        for s in range(steps):
            t=s/steps; out.append(tuple(.5*((2*p1)+(p2-p0)*t+(2*p0-5*p1+4*p2-p3)*t*t+(3*p1-p0-3*p2+p3)*t**3)))
    return out+[tuple(p) for p in pts[k:]]
PROFILE=smooth_cap(CAP)
def inset(pts,d):
    """The closed outline moved in by d, its corners mitred"""
    p=np.array(pts); a=p-np.roll(p,1,0); b=np.roll(p,-1,0)-p
    a/=np.linalg.norm(a,axis=1)[:,None]; b/=np.linalg.norm(b,axis=1)[:,None]
    area=np.sum(p[:,0]*np.roll(p[:,1],-1)-np.roll(p[:,0],-1)*p[:,1]); k=1 if area>0 else -1
    na=k*np.stack([-a[:,1],a[:,0]],1); nb=k*np.stack([-b[:,1],b[:,0]],1); m=na+nb
    m/=np.linalg.norm(m,axis=1)[:,None]
    return p+m*(d/np.clip(np.sum(m*na,axis=1),.6,None))[:,None]
CAP_EDGE,CAP_CORNER=.8,3.2   # its edges' round and its lip's two corners (the back's photo)
def paddle(name,x,w,lean):
    n=len(PROFILE)
    # lean: how much nearer the middle the lip is than the top end
    shift=lambda z: -math.copysign(lean*(1-(z+1.4)/19.4),x)
    low=min(z for _,z in PROFILE)
    def half(z):
        # Waisted a little over the lip, and round at the lip's two corners
        q=np.clip(CAP_CORNER-(z-low),0,CAP_CORNER)
        return w/2-.45*math.exp(-((z-9)/4.5)**2)-(CAP_CORNER-math.sqrt(CAP_CORNER**2-q*q))
    # Slices across the key: each edge's round is the outline moved in
    v=[]; slices=[]
    turn=np.radians([0,22.5,45,67.5,90])
    for t in turn: slices.append((-1,CAP_EDGE*(1-math.sin(t)),CAP_EDGE*(1-math.cos(t))))
    slices=[(-1,e,d) for _,d,e in slices]+[(1,e,d) for _,d,e in slices[::-1]]
    for s,e,d in slices:
        for (y,z),(_,z0) in zip(inset(PROFILE,d),PROFILE): v.append((x+s*(half(z0)-e)+shift(z),FRONT+y,z))
    k=len(slices)
    f=[tuple(reversed(range(n))),tuple(range((k-1)*n,k*n))]+[(c*n+i,c*n+(i+1)%n,(c+1)*n+(i+1)%n,(c+1)*n+i) for c in range(k-1) for i in range(n)]
    ob=mesh(name,v,f,plastic); consistent(ob)
    polished(ob,50)
    rounded(name+' stem',w-2.2,5.2,6.2,2.2,(x+shift(-1.5),FRONT+23.7,-1.6),plastic,.5)
    return ob
def cap_at(z):
    """The paddle's back at a height, and how far it leans there"""
    pts=sorted((q[1],q[0]) for q in PROFILE[:46]); zs,ys=zip(*pts)
    f=lambda q: float(np.interp(q,zs,ys))
    return f(z),math.atan2(f(z-.5)-f(z+.5),1.0)
for prefix,side in [('L',-1),('R',1)]:
    for num,lean in (('1',2.3),('2',.9)):
        name=prefix+num; w=2*M['L%s_R'%num]
        # Each measure is the key's middle: its top end is half the lean out
        x=side*(M['L%s_X'%num]+lean/2); paddle(name,x,w,lean)
        # Its name, read from the top edge (the back's photo), laid on the curve
        ob=text(name+' marking',name,4.2,(0,0,0),sunk,(0,0,0))
        mid=10.6; turn=cap_at(mid)[1]; xm=side*M['L%s_X'%num]
        for v in ob.data.vertices:
            z=mid-v.co.y*math.cos(turn)
            v.co=(xm+v.co.x,FRONT+cap_at(z)[0]+.04,z)
        consistent(ob)
        if sum(poly.normal.y*poly.area for poly in ob.data.polygons)<0: ob.data.flip_normals()

# ---- The back -----------------------------------------------------------------------------
# The two speakers: an oval plate in a raised rim, three rows of slots: two
# long ones with a dot between; a dot, a slot, a dot; two long ones again
BACK=FRONT+THIN
def backpiece(name,w,h,depth,r,x,y,z,mat,bevel=0): return rounded(name,w,h,depth,r,(x,y,z),mat,bevel)
for side in (-1,1):
    x,z=side*M['SPEAKER_X'],M['SPEAKER_Z']
    rim_=backpiece('Speaker rim',25.9,16.7,1.4,8.3,x,BACK-.2,z,shell,.4)
    cut(rim_,backpiece('Speaker rim hole',23.6,14.8,4,7.35,x,BACK,z,None))
    cut(body,backpiece('Speaker recess',23.6,14.8,.8,7.35,x,BACK,z,shell))
    plate=backpiece('Speaker plate',22.9,14.1,.8,7.0,x,BACK-.2,z,shell,.15)
    holes=[]
    for row,dzr in ((0,3.4),(1,0),(2,-3.4)):
        for w,ox in ([(7.0,-5.9),(1.0,0),(7.0,5.9)] if row!=1 else [(1.0,-5.9),(7.0,0),(1.0,5.9)]):
            holes.append(backpiece('Speaker slot',w,1.0,4,.49,x+ox,BACK,z+dzr,black))
    cut(plate,joined('Speaker slot cutter',holes))
    backpiece('Speaker floor',18.6,8.6,.05,.6,x,BACK-.36,z,black)
# The label, blank here, its lower corner towards the left side cut (the back's
# photo), in a shallow recess
pw_,pz,ph_=M['PANEL_W'],M['PANEL_Z'],M['PANEL_H']
def plate_(name,w,h,y0,y1,mat):
    c=3.0; pts=[(-w/2+c,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2),(-w/2,-h/2+c)]
    n=len(pts); verts=[(x,y,pz+z) for y in (y0,y1) for x,z in pts]
    ob=mesh(name,verts,[tuple(range(n)),tuple(reversed(range(n,2*n)))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)],mat); consistent(ob); return ob
cut(body,plate_('Label recess',pw_+.8,ph_+.8,BACK-.3,BACK+1,shell))
plate_('Label',pw_,ph_,BACK-.4,BACK-.12,label)
# Six screws: four in the thin part, two deep in the grips' bottom ends
for x,z in [(-44.4,65.4),(44.4,65.4),(-44.3,19.8),(44.3,19.8),(-41.9,-62.4),(41.9,-62.4)]:
    y=FRONT+float(deep(x,z)); low=z<0; far=8.0 if low else 1.0
    cut(body,cylinder('Screw well',2.5 if low else 2.1,2*far,(x,y,z),deepgreen if low else shell,bevel=0))
    cylinder('Screw',1.8,.6,(x,y-far+.3,z),screw,bevel=.15)
    cylinder('Screw socket',.8,.1,(x,y-far+.62,z),black,bevel=0)

if CLEAR:
    inside=material('Board inside','12382f',0,.6); cell=material('Battery inside','20262a',0,.6)
    rounded('Board',W-9,H-9,1.4,4,(0,FRONT+10.5,0),inside)
    rounded('Battery',70,36,5.0,2,(0,FRONT+14.2,-24),cell,.6)

# ---- The bottom edge --------------------------------------------------------------------------
# DC and OTG (USB-C) about the headphones' jack, a word behind each
LOW=-H/2
def bottompiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
UY,JY=FRONT+M['USB_IN'],FRONT+M['JACK_IN']
WORD_Y=FRONT+10.3
for name,x in [('DC',-M['USB_X']),('OTG',M['USB_X'])]:
    cut(body,bottompiece(name+' cutter',9.0,3.3,3,1.6,x,UY,None,LOW))
    usb=bottompiece(name+' rim',9.3,3.6,.22,1.75,x,UY,silver,LOW+.02)
    cut(usb,bottompiece(name+' rim hole',8.7,3.0,1,1.45,x,UY,None,LOW))
    bottompiece(name+' interior',8.8,3.1,.1,1.5,x,UY,black,LOW+1.2)
    bottompiece(name+' tongue',6.6,.7,.2,.2,x,UY,dial,LOW+.6)
    text(name+' word',name,2.9,(x,WORD_Y,LOW-.02),moulded,(math.pi,0,0))
cut(body,cylinder('Jack cutout',1.85,3,(0,JY,LOW),None,'Z',0))
jack=cylinder('Jack rim',2.65,.3,(0,JY,LOW-.02),black,'Z',.08)
cut(jack,cylinder('Jack rim hole',1.8,1,(0,JY,LOW),None,'Z',0))
cylinder('Jack interior',1.8,.1,(0,JY,LOW+1.3),black,'Z',0)
# The headphones' sign: a band and two cups
band=[(1.5*math.cos(t),WORD_Y+.4-1.5*math.sin(t)) for t in np.radians(np.linspace(0,180,25))]
inner=[(1.25*math.cos(t),WORD_Y+.4-1.25*math.sin(t)) for t in np.radians(np.linspace(0,180,25))]
mesh('Headphones band',[(x,y,LOW-.02) for x,y in band+inner],[(i,i+1,26+i,25+i) for i in range(24)],moulded)
for s in (-1,1): bottompiece('Headphones cup',.6,1.1,.04,.25,s*1.4,WORD_Y+.7,moulded,LOW-.01)

polished(body)

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36ULTRAX',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=165
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36ultrax.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36ultrax.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=165
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=115
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=165
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1370 px
    # is 155.6 mm, room for its 145.7
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1370*109/960)
    scene.render.resolution_x=960; scene.render.resolution_y=1370
    scene.render.film_transparent=True
    picture=os.environ.get('R36ULTRAX_SCREEN', str(ROOT/'res/readme/r36ultrax/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36ultrax-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36ultrax-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36ultrax/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36ultrax/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36ultrax-music.png'))
print('R36 Ultra X asset:',ROOT/'design/handhelds/models/r36ultrax.glb')
