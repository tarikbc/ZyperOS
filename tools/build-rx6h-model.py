#!/usr/bin/env python3
"""Build the RX6H in Blender, beside the R46H.

blender --background --python tools/build-rx6h-model.py -- [--render]

Source dimensions: src/device/rx6h_measures.h, from the maker's straight views
of its front and back and a frame of an owner's video, its depth computed from
the maker's picture of the same shell's bottom edge; this file reads them from
there. No RX6H was measured with a tape or calipers yet. What only the model
needs (its outline, the triggers, how round the back's edges are) is below,
marked GUESS where no picture showed it. The pictures are reference only: no
maker's mark is on the model, and the label on its back is left out. This is a
visual reconstruction, not CAD or a printable part.

Its colour is the white one, the only one the maker sells that is not clear:
white keys, black sticks, a green light on each grip.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/rx6h-model/; the
deployment asset goes in design/handhelds/models/rx6h.glb. --render also draws
the poster, its thumbnail and the music section's picture, in the other
handhelds' pose and scale, with the R36S's home on its screen (the same
640x480 one), or RX6H_SCREEN.
"""
import math
import re
import sys
import os
from pathlib import Path
import bmesh
import bpy
import numpy as np
from mathutils import Vector, Matrix
from mathutils.geometry import delaunay_2d_cdt

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/rx6h-model'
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
# The white one: a white plastic shell and keys, black sticks, letters in
# four quiet colours, and the grips' green lights. Plastic, so no metal: a
# satin finish under a light clear coat.
shell = coated(material('White plastic shell', os.environ.get('RX6H_SHELL','e9e9ec'), 0, .42), .3)
keys = coated(material('White plastic keys', os.environ.get('RX6H_KEYS','dfe0e3'), 0, .36), .4, .15)
plastic = coated(material('Black plastic, the sticks', '1c1d20', 0, .36), .4, .15)
rubber = material('Stick caps', '191a1c', 0, .62)
sunk = material('Sunk marks', 'b4b6bb', 0, .6)
moulded = material('Moulded words', 'b4b6bc', 0, .5)
seam = material('Seams', 'a9aab2', 0, .6)
light = material('Green light', '12cc00', 0, .4)
glow_node = light.node_tree.nodes.get('Principled BSDF')
glow_node.inputs['Emission Color'].default_value = (.04,.75,.02,1)
glow_node.inputs['Emission Strength'].default_value = .4
marks = {'A': material('A letter','1c1d1f',0,.8), 'B': material('B letter','84701c',0,.8),
         'X': material('X letter','1c1d1f',0,.8), 'Y': material('Y letter','2c5c28',0,.8)}
# Print is flat: with a plastic's shine the studio light washes the letters out
for m in marks.values(): m.node_tree.nodes.get('Principled BSDF').inputs['Specular IOR Level'].default_value=.08
# The floor of the wells round the keys: the shell's own plastic, in shadow
well_floor = material('Key wells', 'c9cace', 0, .6)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
glass = material('Black glass', '07080b', .05, .12)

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
def cut(ob,cutter):
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Cut','BOOLEAN'); mod.operation='DIFFERENCE'; mod.solver='EXACT'; mod.object=cutter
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

def polished(ob,degrees=32):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(degrees)); ob.select_set(False)

# The measures (src/device/rx6h_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define RX6H_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/rx6h_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['GRIP_D']/2     # the face; a depth below is behind it
TOP,LOW=H/2,M['LOW_Z']
KEYS_Y=PORTS_Y=FRONT+M['PORT_D']

# Two outlines from the straight view, read every few millimetres, the right
# half of each from the top's middle to the bottom's: the body's, and the
# flat plate's in its face, from which the edges slope down to the sides
BODY=[(0,TOP),(20,TOP),(40,TOP),(52,TOP),(60,41.2),(66.5,39.2),(71,36.6),(74.1,33.6),(76.2,30.2),(77.5,26.6),(78.2,22.4),
      (78.7,17),(79.2,11),(79.8,4),(80.4,-3),(80.9,-10),(81.5,-16.5),(81.8,-21.5),(81.6,-25),(80.8,-28.5),(79.2,-32),(76.6,-35.2),
      (73,-38.2),(69,-40.6),(65.8,-41.8),(63.4,-41.7),(60.6,-40.2),(57,-37.7),(53.5,-35.4),(50.5,-34.2),(47,LOW),(38,LOW),(20,LOW),(0,LOW)]
PLATE=[(0,39.2),(25,39.2),(45,39.2),(51.5,38.8),(59,36.8),(65.2,33.8),(69.6,30),(72.2,25.4),(73.6,19.5),(74.3,12),(74.8,2),(74.9,-8),
       (74.1,-15),(71.8,-20.6),(67.6,-25),(61.5,-28.3),(54.5,-30),(47,-30.4),(25,-30.4),(0,-30.4)]
def dense(pts,step):
    """A smooth curve through the points (a cubic by the run between them),
    even steps along it"""
    p=np.array(pts,float); u=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))])
    d=np.diff(p,axis=0)/np.diff(u)[:,None]; m=np.zeros_like(p); m[0]=[1,0]; m[-1]=[-1,0]
    a=np.diff(u); m[1:-1]=(d[:-1]*a[1:,None]+d[1:]*a[:-1,None])/(a[1:]+a[:-1])[:,None]
    out=[]
    for i in range(len(a)):
        for t in np.linspace(0,1,max(1,round(a[i]/step))+1)[:-1]:
            out.append((2*t**3-3*t**2+1)*p[i]+(t**3-2*t**2+t)*a[i]*m[i]+(3*t**2-2*t**3)*p[i+1]+(t**3-t**2)*a[i]*m[i+1])
    return np.array(out+[p[-1]])
half=dense(BODY,1.5); plate=dense(PLATE,.25)
def whole(h): return np.concatenate([h,(h*[-1,1])[-2:0:-1]])[::-1]   # counterclockwise
rim=whole(half)
step=np.roll(rim,-1,0)-np.roll(rim,1,0); step/=np.linalg.norm(step,axis=1)[:,None]
inward=np.stack([-step[:,1],step[:,0]],1)
def on_plate(p):
    q=plate*[1 if p[0]>=0 else -1,1]; return q[np.argmin(np.linalg.norm(q-p,axis=1))]
flat=np.array([on_plate(p) for p in rim])
def ease(t): t=np.clip(t,0,1); return t*t*(3-2*t)
wide=ease((np.linalg.norm(rim-flat,axis=1)-3.6)/3.6)
drop=M['SLOPE_MID']+(M['SLOPE_GRIP']-M['SLOPE_MID'])*wide
# The flat of the back reaches this far out (the grooves lie on it)
at_grip=lambda x: ease((np.abs(x)-54)/9)
edge=whole(dense(BODY,.12))     # the outline in fine steps: with the rim's own, the pod shows its points
def deep(x,z):
    """How deep the back is there. At the grips it is a round pod: deepest
    from 16 mm in from the edge. GUESS: how round"""
    p=np.stack(np.broadcast_arrays(np.asarray(x,float),np.asarray(z,float)),-1)
    far=np.min(np.linalg.norm(p[...,None,:]-edge,axis=-1),axis=-1)
    pod=.45+.55*ease((far-4)/12)     # level where the round edge ends, so no kink there
    return M['MID_D']+(M['GRIP_D']-M['MID_D'])*at_grip(x)*pod
ROUND=4+at_grip(rim[:,0])       # GUESS: how round the back's edges are
STEP=.35                          # the plate stands this far over the slope
SLOPE=[0,.12,.25,.4,.55,.7,.82,.92,1]
def slope_depth(f,k): return STEP+(drop[k]-STEP)*f**(1+.7*wide[k])
def shell_rings():
    rings=[(flat+(rim-flat)*-.02,np.zeros(len(rim))),(flat,np.full(len(rim),.02)),(flat+(rim-flat)*.015,np.full(len(rim),STEP))]
    rings+=[(flat+(rim-flat)*max(f,.03),slope_depth(f,slice(None))) for f in SLOPE]
    rings.append((rim,np.maximum(drop+1.2,M['SEAM_D']-1)))
    for a in np.radians(np.linspace(0,90,12)):
        p=rim+inward*(ROUND*(1-math.cos(a)))[:,None]
        rings.append((p,deep(p[:,0],p[:,1])-ROUND*(1-math.sin(a))))
    return rings
rings=shell_rings()
def shell_body():
    n=len(rim)
    verts=[(x,FRONT+y,z) for p,ys in rings for (x,z),y in zip(p,ys)]
    faces=[tuple(range(n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n; faces.append((a,a+n,b+n,b))
    # Inside the last ring: a grid of points, joined to it
    last=len(rings)-1; loop=rings[last][0]
    def inside(q):
        away=np.linalg.norm(loop-np.array(q),axis=1); i=np.argmin(away)
        return away[i]>1.0 and np.dot(np.array(q)-loop[i],inward[i])>0
    # finer over the grips, where the back is round
    xs=np.concatenate([np.arange(-78,-51,1.25),np.arange(-50,50.1,2.5),np.arange(51.75,78.1,1.25)])
    grid=[q for q in ((x,z) for x in xs for z in np.arange(-39,39.1,1.5 if abs(x)>51 else 3.0)) if inside(q)]
    flat_pts=[Vector(q) for q in loop]+[Vector(q) for q in grid]
    vs,_,tris,_,_,_=delaunay_2d_cdt(flat_pts,[],[tuple(range(n))],1,1e-5)
    assert len(vs)==len(flat_pts),'the back: points merged'
    at=[last*n+j for j in range(n)]
    for x,z in grid:
        at.append(len(verts)); verts.append((x,FRONT+float(deep(x,z)),z))
    faces+=[tuple(at[i] for i in t) for t in tris]
    ob=mesh('Plastic shell',verts,faces,shell); consistent(ob)
    return ob
body=shell_body()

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
def groove(pts,front,rear,width=.35):
    """A cutter for a fine line along the points"""
    p=np.array(pts,float); d=np.diff(p,axis=0); d/=np.linalg.norm(d,axis=1)[:,None]
    t=np.concatenate([d[:1],d[:-1]+d[1:],d[-1:]]); t/=np.linalg.norm(t,axis=1)[:,None]
    s=np.stack([-t[:,1],t[:,0]],1)*width/2
    return poly('Line cutter',[tuple(q) for q in np.concatenate([p+s,(p-s)[::-1]])],front,rear,None)

# A path along the outline, for what wraps round a corner: a point at arc
# length s from the top's middle, going round the right side, and the way in
run=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(half,axis=0),axis=1))])
def on_rim(s,side=1):
    at=lambda q: np.array([np.interp(q,run,half[:,0]),np.interp(q,run,half[:,1])])
    p,a,b=at(s),at(s-.6),at(s+.6)
    t=(b-a)/np.linalg.norm(b-a); q=np.array([t[1],-t[0]])   # in
    return np.array([side*p[0],p[1]]),np.array([side*q[0],q[1]])
def sweep(name,section,mat,s0,s1,side=1,n=30,bevel=.5):
    """A bar round a corner: section(s) its loop of (out of the edge, depth)"""
    verts=[]
    for s in np.linspace(s0,s1,n+1):
        p,q=on_rim(s,side)
        for out,y in section(s): verts.append((p[0]-q[0]*out,FRONT+y,p[1]-q[1]*out))
    m=len(verts)//(n+1)
    faces=[tuple(range(m)),tuple(reversed(range(n*m,n*m+m)))]
    for k in range(n):
        for j in range(m):
            a=k*m+j; b=k*m+(j+1)%m; faces.append((a,b,b+m,a+m))
    ob=mesh(name,verts,faces,mat); consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded','BEVEL'); mod.width=bevel; mod.segments=3
        mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob

# What is on the edges: a flat piece lying on the top or the bottom one
def edgepiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.3,depth/3) if mat else 0)
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob

# L1 and R1 wrap round the top corners; behind each a trigger, L2 and R2,
# that swells out in its middle and hooks back past the shell. GUESS: how far
# they stand out and where one ends and the other starts
S=lambda i,v: float(np.interp(v,half[:60,0],run[:60])) if i==0 else float(run[np.argmax((half[:,0]>60)&(half[:,1]<v))])
K0,K1,K2=4.6,11.2,11.9
for prefix,side in [('L',-1),('R',1)]:
    a0,a1,b0,b1=S(0,M['L1_X0']),S(1,M['L1_Z1']),S(0,M['L2_X0']),S(1,M['L2_Z1'])
    cut(body,sweep('Shoulder pocket',lambda s:[(5,K0-.2),(5,K1+.3),(-3.4,K1+.3),(-3.4,K0-.2)],None,a0-.3,a1+.3,side,n=40,bevel=0))
    cut(body,sweep('Trigger pocket',lambda s:[(5,K1+.2),(5,30),(-5.0,30),(-5.0,K1+.2)],None,b0-.4,b1+.4,side,n=40,bevel=0))
    polished(sweep(prefix+'1',lambda s:[(.6,K0),(1.1,K0+1.2),(1.1,K1),(-3.2,K1),(-3.2,K0)],keys,a0,a1,side,n=32))
    def hook(s):
        b=math.sin(math.pi*min(1,max(0,(s-b0)/(b1-b0))))**.6
        return [(.5,K2),(.9+.6*b,K2+2),(1.0+2.0*b,17),(.8+2.0*b,20+2.5*b),(-.6+1.0*b,21.4+3.8*b),(-2.6,21.2+3.4*b),(-4.8,20),(-4.8,K2)]
    polished(sweep(prefix+'2',hook,keys,b0,b1,side,n=32,bevel=.4),50)
    for n,s0,out,y in [('1',(a0+a1)/2,1.12,(K0+K1)/2+.6),('2',(b0+b1)/2,2.55,15.2)]:
        ob=text(prefix+n+' marking',prefix+n,3.6,(0,0,0),moulded,(0,0,0))
        for v in ob.data.vertices:
            p,q=on_rim(s0+side*v.co.x,side); lean=0 if n=='1' else -v.co.y*.45
            v.co=(p[0]-q[0]*(out+lean),FRONT+y+v.co.y,p[1]-q[1]*(out+lean))

# The seam between the two shells, a hairline; not across the shoulders
def seam_line():
    verts=[]; n=len(rim)
    for x,z in rim+inward*-.012:
        verts+=[(x,FRONT+M['SEAM_D']-.09,z),(x,FRONT+M['SEAM_D']+.09,z)]
    faces=[]
    for j in range(n):
        k=(j+1)%n; mx,mz=(rim[j]+rim[k])/2
        if mz>M['L2_Z1']-1 and abs(mx)>M['L1_X0']-1: continue
        faces.append((2*j,2*k,2*k+1,2*j+1))
    ob=mesh('Seam',verts,faces,seam); consistent(ob)
seam_line()

# The fine lines in the face: a bracket either side of the glass, one across
# each corner over the keys, one at each low side, one under the glass
lines=[]
for side in (-1,1):
    for pts in ([(39,19.2),(42.1,18.5),(43.7,16.6),(43.7,-1.6),(42.1,-3.4),(39,-4.1)],
                [(51.2,39.0),(52.6,35.4),(59,32.6),(65.1,31.2),(70.2,28.2)],
                [(74.6,1.5),(72.6,1.4),(70,-.6),(70,-15.8),(71.0,-21.4)],
                [(53.6,-30.1),(50.7,-24.8),(39,-24.4)]):
        lines.append(groove([(side*x,z) for x,z in pts],-1,.4))
cut(body,joined('Face lines cutter',lines))

# The green lights: a curved strip on each grip's slope, wide at its inner end
bpy.context.view_layer.update()
def on_face(x,z):
    """How deep the shell's face is at x, z: a ray from the front onto it"""
    hit,at,_,_=body.ray_cast((x,FRONT-5,z),(0,1,0)); return at.y if hit else None
glow=dense([(75.2,-26.9),(70.1,-30.8),(65.7,-33.7),(61.4,-35.9),(57.2,-37.4)],.6)[1:-1]
for side in (-1,1):
    t=np.gradient(glow,axis=0); t/=np.linalg.norm(t,axis=1)[:,None]; s=np.stack([-t[:,1],t[:,0]],1)
    verts=[]; n=len(glow)
    for i,p in enumerate(glow):
        w=.25+.75*min(1,1.4*i/n)
        for a in (-1,-.5,0,.5,1):
            q=p+s[i]*w*a; y=on_face(side*q[0],q[1])
            # Past the shell's edge there is no face: the depth beside it
            verts.append((side*q[0],verts[-1][1] if y is None else y-.12,q[1]))
    ob=mesh('Light strip',verts,[(5*i+j,5*i+j+1,5*i+j+6,5*i+j+5) for i in range(n-1) for j in range(4)],light)
    # faced to the front, where it is seen from
    if ob.data.polygons[0].normal.y>0: ob.data.flip_normals()

# SELECT and START, upright pills, their words over them
for name,side in [('SELECT',-1),('START',1)]:
    x,z,w,h=side*M['SELSTART_X'],M['SELSTART_Z'],M['SELSTART_W'],M['SELSTART_H']
    cut(body,rounded(name+' bore',w+.5,h+.5,3,w/2+.24,(x,FRONT,z),None))
    rounded(name+' socket',w+.46,h+.46,.3,w/2+.22,(x,FRONT+.75,z),well_floor)
    polished(rounded(name+' key',w,h,2.6,w/2-.01,(x,FRONT,z),keys,.5),40)
    text(name+' word',name,2.0,(x-side*.4,FRONT-.01,M['WORD_Z']),moulded)

# The glass, and the lit screen. The screen is a separate named mesh, so
# site/pixel2.js can draw the launcher on it.
gw,gh,gz=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,M['GLASS_R']+.05,(0,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,M['GLASS_R'],(0,FRONT+.3,gz),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh,gz=M['SCREEN_W'],M['SCREEN_H'],M['SCREEN_Z']; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,gz-sh/2),(sw/2,sy,gz-sh/2),(sw/2,sy,gz+sh/2),(-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad: a disc with a cross standing on it, an arrowhead in each arm
dx,dz,dr,da,out=M['DPAD_X'],M['DPAD_Z'],M['DPAD_R'],M['DPAD_ARM'],M['DPAD_OUT']
cut(body,cylinder('D-pad bore',M['DPAD_WELL'],4,(dx,FRONT,dz),None,bevel=0))
cylinder('D-pad socket',M['DPAD_WELL']-.02,.3,(dx,FRONT+1.0,dz),well_floor,bevel=0)
cylinder('D-pad disc',dr,3.0,(dx,FRONT+1.5-(out-.7),dz),keys,bevel=.5)
arms=[]
rr=dr-.25; q0=math.asin(da/rr)
for i in range(4):
    a=i*math.pi/2; arms+=[(rr*math.cos(a+b),rr*math.sin(a+b)) for b in np.linspace(-q0,q0,7)]+[(da*math.sqrt(2)*math.cos(a+math.pi/4),da*math.sqrt(2)*math.sin(a+math.pi/4))]
pad=poly('D-pad cross',arms,-out,1.0,keys,dx,dz,.5)
heads=[]
for i in range(4):
    a=i*math.pi/2; turned=lambda x,z:(dx+x*math.cos(a)-z*math.sin(a),dz+x*math.sin(a)+z*math.cos(a))
    pts=[turned(x,z) for x,z in [(0,10.2),(2.0,6.8),(1.45,6.6),(0,7.6),(-1.45,6.6),(-2.0,6.8)]]
    heads.append(poly('Arrow cutter',pts,-out-1,-out+.3,None))
    n=len(pts); mesh('D-pad arrow %d'%i,[(x,FRONT-out+.28,z) for x,z in pts],[tuple(range(n))],sunk)
cut(pad,joined('Arrow cutters',heads)); polished(pad,40)

# A B X Y about their middle, A right, B bottom, X top, Y left
kx,kz,kd,kr=M['FACE_X'],M['FACE_Z'],M['FACE_D'],M['FACE_R']
for label,x,z in [('A',kx+kd,kz),('B',kx,kz-kd),('X',kx,kz+kd),('Y',kx-kd,kz)]:
    cut(body,cylinder(label+' bore',M['FACE_WELL'],3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',M['FACE_WELL']-.02,.3,(x,FRONT+.85,z),well_floor,bevel=0)
    cylinder(label+' key',kr,3.3,(x,FRONT-.4,z),keys,bevel=.6)
    text(label+' marking',label,4.8,(x,FRONT-2.06,z),marks[label],bold=.17 if label=='X' else .11)

# The sticks: a well with a lip round it, a low dome in it, and a cap with a
# raised rim, four nicks in the rim and a flat dished top. GUESS: how far the
# cap stands out, the well's depth, the dome and the dish.
def cap_shape(name,cap_r,thick,dish_r,deep,loc,mat):
    """A stick's cap turned as one piece: a smooth hollow in its top, round
    edges. loc is the middle of its top edge"""
    x,y,z=loc; e=.5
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
def stick(name,x,z,well,cap_r,out):
    cut(body,cylinder('Stick well',well-1.0,3.4,(x,FRONT,z),None,bevel=0))
    bpy.ops.mesh.primitive_torus_add(major_radius=well-.75,minor_radius=.42,major_segments=72,minor_segments=12,
                                     location=(x,FRONT+.12,z),rotation=(math.pi/2,0,0))
    lip=bpy.context.object; lip.name=name+' well lip'
    for poly in lip.data.polygons: poly.use_smooth=True
    lip.data.materials.append(shell); objects.append(lip); lip.select_set(False)
    cylinder(name+' stick base',well-1.02,.3,(x,FRONT+1.5,z),shell,bevel=.05)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.9,z))
    dome=bpy.context.object; dome.name=name+' stick dome'
    dome.scale=(cap_r-.6,out*.62,cap_r-.6)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in dome.data.polygons: poly.use_smooth=True
    dome.data.materials.append(plastic); objects.append(dome); dome.select_set(False)
    cylinder(name+' stick shaft',cap_r*.45,out-1,(x,FRONT-out/2+.5,z),plastic,bevel=0)
    cap=cap_shape(name+' stick cap',cap_r,1.7,cap_r-1.2,.45,(x,FRONT-out,z),rubber)
    nicks=[]
    for a in range(4):
        q=a*math.pi/2
        ob=rounded('Nick',.45,1.5,1.0,.1,(0,0,0),None); ob.rotation_euler=(0,-q,0)
        ob.location=(x+math.sin(-q)*(cap_r-.55),FRONT-out,z+math.cos(q)*(cap_r-.55)); nicks.append(ob)
    cut(cap,joined('Nick cutter',nicks)); polished(cap,35)
for name,x,z in [('Left',M['LSTICK_X'],M['LSTICK_Z']),('Right',M['RSTICK_X'],M['RSTICK_Z'])]:
    stick(name,x,z,M['STICK_WELL'],M['STICK_CAP'],M['STICK_OUT'])

# The top edge: VOL+, VOL- and POWER, three pills
RISE=.8
for name,x in [('VOL+',M['VOLUP_X']),('VOL-',M['VOLDN_X']),('POWER',M['POWER_X'])]:
    w,h=M['TOPKEY_W'],3.2
    cut(body,edgepiece(name+' bore',w+.4,h+.4,3,h/2+.19,x,KEYS_Y+.6,None,TOP))
    edgepiece(name+' socket',w+.38,h+.38,.2,h/2+.17,x,KEYS_Y+.6,black,TOP-1.3)
    edgepiece(name,w,h,1.3+RISE,h/2-.01,x,KEYS_Y+.6,keys,TOP+(RISE-1.3)/2)
mz=TOP+RISE+.02
def bar(name,x,w,h): mesh(name,[(x-w/2,KEYS_Y+.6-h/2,mz),(x+w/2,KEYS_Y+.6-h/2,mz),(x+w/2,KEYS_Y+.6+h/2,mz),(x-w/2,KEYS_Y+.6+h/2,mz)],[(0,1,2,3)],moulded)
bar('VOL- mark',M['VOLDN_X'],1.6,.3); bar('VOL+ mark',M['VOLUP_X'],1.6,.3); bar('VOL+ upright',M['VOLUP_X'],.3,1.6)

# The bottom edge: reset, the card, DC/OTG, the headphones, OTG, their words
# moulded under them
x=M['RESET_X']
cut(body,cylinder('Reset bore',2.2,3,(x,PORTS_Y,LOW),None,'Z',0))
cylinder('Reset socket',2.18,.2,(x,PORTS_Y,LOW+1.3),black,'Z',0)
cylinder('Reset key',1.9,1.7,(x,PORTS_Y,LOW+.6),keys,'Z',.2)
cut(body,edgepiece('Card cutter',11.8,1.4,3,.3,M['TF_X'],PORTS_Y,None,LOW))
edgepiece('Card interior',11.7,1.3,.1,.25,M['TF_X'],PORTS_Y,black,LOW+1.2)
for name,x in [('DC',M['DC_X']),('OTG',M['OTG_X'])]:
    w,h=9.4,3.7
    cut(body,edgepiece(name+' cutter',w-.1,h,3.4,h/2-.05,x,PORTS_Y,None,LOW))
    port=edgepiece(name+' rim',w,h,.22,h/2-.02,x,PORTS_Y,silver,LOW+.1)
    cut(port,edgepiece(name+' rim hole',w-.7,h-.7,1,h/2-.36,x,PORTS_Y,None,LOW))
    edgepiece(name+' interior',w-.6,h-.6,.1,h/2-.33,x,PORTS_Y,black,LOW+1.4)
    edgepiece(name+' tongue',w-3.0,.6,.2,.2,x,PORTS_Y,silver,LOW+.8)
x=M['JACK_X']
cut(body,cylinder('Jack cutout',2.7,3,(x,PORTS_Y,LOW),None,'Z',0))
jack=cylinder('Jack rim',2.68,.5,(x,PORTS_Y,LOW+.27),black,'Z',.06)
cut(jack,cylinder('Jack rim hole',1.75,1,(x,PORTS_Y,LOW),None,'Z',0))
cylinder('Jack interior',1.75,.1,(x,PORTS_Y,LOW+1.3),black,'Z',0)
for word,x in [('R',M['RESET_X']),('TF-GAME',M['TF_X']),('DC/OTG',M['DC_X']),('OTG',M['OTG_X'])]:
    text(word+' word',word,1.8,(x,PORTS_Y+(3.7 if word!='R' else 0),LOW-(.01 if word!='R' else .27)),moulded,(math.pi,0,0))

# The back: the speakers' slanted slits, the grooves beside the grips, the
# label's field, and eight screws in deep holes. Seen from behind, x runs left
slits=[]
gx,gz,gh2,lean=M['GRILLE_X'],M['GRILLE_Z'],M['GRILLE_H']/2,M['GRILLE_LEAN']/2
for side in (-1,1):
    # At i, its middle line at the top and the bottom; the first and the last
    # one go only half the way
    for i in range(6):
        x=side*gx+(i-2.5)*M['GRILLE_DX']; e=.6
        a,b=(1,-1) if 0<i<5 else ((1,.12) if i==0 else (-.12,-1))
        slits.append(poly('Slit cutter',[(x+lean*a-e,gz+gh2*a),(x+lean*b-e,gz+gh2*b),(x+lean*b+e,gz+gh2*b),(x+lean*a+e,gz+gh2*a)],M['MID_D']-1.2,M['MID_D']+3,None))
grooves=[]
for side in (-1,1):
    for i in range(10):
        near,far=(M['VENT_MID1'],M['VENT_OUT']) if i<4 else (M['VENT_IN'],M['VENT_OUT']) if i<6 else (M['VENT_IN'],M['VENT_MID2'])
        z=lambda x: M['VENT_Z']-i*M['VENT_DZ']-(x-M['VENT_IN'])*M['VENT_SLANT']
        grooves.append(poly('Groove cutter',[(side*near,z(near)),(side*far,z(far)),(side*far,z(far)-M['VENT_T']),(side*near,z(near)-M['VENT_T'])],M['MID_D']-.6,M['MID_D']+3,None))
lw,lh=M['LABEL_W']/2,M['LABEL_H']/2
field=[(-lw+3,-lh),(lw-1.5,-lh),(lw,-lh+1.5),(lw,lh-1.5),(lw-1.5,lh),(-lw+1.5,lh),(-lw,lh-1.5),(-lw,-lh+3)]
cut(body,joined('Slits cutter',slits)); cut(body,joined('Grooves cutter',grooves))
cut(body,poly('Label field cutter',field,M['MID_D']-.45,M['MID_D']+3,None,M['LABEL_X'],M['LABEL_Z']))
for side in (-1,1): rounded('Speaker floor',21,11,.1,.5,(side*gx,FRONT+M['MID_D']-1.15,gz),black)
for x,z in [(41.6,36.0),(74.2,21.4),(75.6,-22.6),(45.5,-27.6)]:
    for side in (-1,1):
        y=FRONT+float(deep(x,z))-3.2
        cut(body,cylinder('Screw recess',2.2,20,(side*x,y+10,z),None,bevel=0))
        cylinder('Screw',1.8,.5,(side*x,y+.2,z),silver,bevel=.15)
        cylinder('Screw socket',.8,.1,(side*x,y+.46,z),black,bevel=0)

polished(body)
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('RX6H',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=194
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'rx6h.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/rx6h.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
    for name,loc in [('front',(0,-260,0)),('back',(0,260,0)),('left',(-260,0,0)),('right',(260,0,0)),('top',(0,0,260)),('bottom',(0,0,-260))]:
        camera.location=loc
        inspection.location=Vector(loc).normalized()*110
        inspection.rotation_euler=(-inspection.location).to_track_quat('-Z','Y').to_euler()
        camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
        if name in ('left','right'):
            scene.render.resolution_x=300; scene.render.resolution_y=900; camdata.ortho_scale=102
        elif name in ('top','bottom'):
            scene.render.resolution_x=1800; scene.render.resolution_y=300; camdata.ortho_scale=194
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=1800; scene.render.resolution_y=900; camdata.ortho_scale=194
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1640 px is 186.2 mm across and 880 px 99.9 high
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1640*109/960)
    scene.render.resolution_x=1640; scene.render.resolution_y=880
    scene.render.film_transparent=True
    picture=os.environ.get('RX6H_SCREEN', str(ROOT/'res/readme/r36s/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rx6h-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/rx6h-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36s/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36s/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rx6h-music.png'))
print('RX6H asset:',ROOT/'design/handhelds/models/rx6h.glb')
