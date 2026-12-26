#!/usr/bin/env python3
"""Build the R36 Pro in Blender, beside the R36S.

blender --background --python tools/build-r36pro-model.py -- [--render]

Source dimensions: src/device/r36pro_measures.h, from the maker's straight
views of its front, back and bottom and its size sheet; this file reads them
from there. No R36 Pro was measured with a tape or calipers yet. What only the
model needs (how the grips swell and narrow between those views, how deep a
dish is) is below, marked GUESS. The pictures are reference only: nothing is
traced from them, and no maker's mark is on the model. This is a visual
reconstruction, not CAD or a printable part.

Its colour is the white one of the maker's sheets, with black keys.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36pro-model/; the
deployment asset goes in design/handhelds/models/r36pro.glb. --render also draws
the poster, its thumbnail and the music section's picture, in the other
handhelds' pose and scale, with the R36S's home on its screen (the same
640x480 one), or R36PRO_SCREEN.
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
OUT = ROOT / 'build/r36pro-model'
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
# The maker's white one: a white plastic shell, black keys and sticks, the
# letters of A B X Y in four colours, a football of black and white panels.
# Plastic, so no metal: a satin finish under a light clear coat.
shell = coated(material('White plastic shell', os.environ.get('R36PRO_SHELL','ecece8'), 0, .38), .4)
plastic = coated(material('Black plastic keys', '17181a', 0, .5), .15, .3)
rubber = material('Stick caps', '121315', 0, .65)
panel_white = coated(material('Football panels', 'f4f4f0', 0, .3), .5)
moulded = material('Words moulded in the shell', 'c9c9c4', 0, .5)
printed = material('Words moulded in the keys', '3a3c40', 0, .5)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel rims and screws', '9fa5a7', .9, .42)
glass = material('Black glass', '07080b', .05, .12)
LETTER = {'X': material('X blue', '2f7fe6', 0, .4), 'Y': material('Y green', '55d430', 0, .4),
          'A': material('A red', 'e0242e', 0, .4), 'B': material('B yellow', 'f2e01c', 0, .4)}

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

def text(name,body,size,loc,mat,rot=(math.pi/2,0,0)):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size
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

# The measures (src/device/r36pro_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36PRO_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r36pro_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['GRIP_D']/2     # the face; a depth is behind it
THIN,VALLEY,CREST=M['THIN_D'],M['VALLEY_D'],M['GRIP_D']
EDGE=1.0                 # GUESS: the shell's round edges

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

# The shell: one skin of sections across the body from its foot to its top,
# each the flat face, the two sides with the seam between the two shells,
# and the back. The back is flat and thin above, with two round grips under
# the shoulders and a flat between them.
RIM=[(0,12.1),(4,12.1),(5.5,11.4),(10,7.9),(17,2.7),(25,.4),(33,-1.2),(37,-.6),(W/2,1.5)]
FLAT=[(-H/2,9.7),(-60,9.3),(-35,6.7),(-15.6,7.9),(0,5.6),(12,4.0)]
def half_width(z):
    r=M['CORNER_BOT'] if z<0 else M['CORNER_TOP']
    over=abs(z)-(H/2-r)
    return W/2-(r-math.sqrt(max(0,r*r-over*over)) if over>0 else 0)
def end_inset(z):
    over=abs(z)-(H/2-EDGE)
    return EDGE-math.sqrt(max(0,EDGE**2-over**2)) if over>0 else 0
def hump(z):
    # 1 under the shoulders, 0 at the waist, and a little again below it
    return max(1-ease((-2-z)/28),.3*(1-ease(abs(z+49)/17)))
def broad(u,h):
    # a grip's cross-section: broad over its crest at the waist, rounder at
    # the shoulders (h), where the triggers' feet need the room
    u=min(1,max(0,u)); return h*math.sin(u*math.pi/2)+(1-h)*(1-(1-u)**2.7)
def grip_back(x,z,w,flat):
    """The grips' back at x, for the section at z, w its half width, flat
    the middle strip's"""
    x=abs(x); h=hump(z); peak=M['GRIP_X']
    crest=M['WAIST_D']+(CREST-M['WAIST_D'])*min(1,h*1.6)
    if x<=flat: return VALLEY
    if x<=peak: return VALLEY+(crest-VALLEY)*broad((x-flat)/(peak-flat),h)
    side=THIN+(M['HUMP_D']-THIN)*h
    return side+(crest-side)*broad((w-x)/(w-peak),h)
def back_point(x,row,w,flat):
    """Depth and height of the back at x in a row; the row 0 is the grips'
    rim, which rises to the middle, the rows over it the slope up to the
    thin part"""
    rim=curve(RIM,abs(x)); reach=10+11*min(1,abs(x)/33)
    if row<=0:
        z=row+rim*ease(1+row/40)
        d=grip_back(x,z,w,flat)
        foot=8.0                 # GUESS: the grips' round foot
        low=-H/2+foot-z
        if low>0: d=THIN+(d-THIN)*math.sqrt(max(0,1-(low/foot)**2))
    else:
        z=rim+reach*row/21 if row<21 else rim+reach+(H/2-rim-reach)*(row-21)/(H/2-21)
        t=min(1,(z-rim)/reach)
        d=THIN+(grip_back(x,rim,w,flat)-THIN)*(1-t)**3
    return d-end_inset(z),z
rows=[-H/2+EDGE*(1-math.cos(a*math.pi/8)) for a in range(5)]
rows+=[-H/2+EDGE+(M['CORNER_BOT']-EDGE)*(1-math.cos(a*math.pi/16)) for a in range(1,9)]
rows+=[-H/2+M['CORNER_BOT']+(H/2-M['CORNER_BOT'])*a/26 for a in range(1,26)]+[-1.2,-.4,0]
rows+=[.25,.7]+[21*(a/12)**1.3 for a in range(2,13)]+[30,42,54,H/2-M['CORNER_TOP']]
rows+=[H/2-M['CORNER_TOP']+(M['CORNER_TOP'])*math.sin(a*math.pi/12) for a in range(1,7)]
def section(row):
    z=row; w=half_width(z); f=end_inset(z); flat=curve(FLAT,z); peak=M['GRIP_X']
    seam=M['SEAM_D']
    right=[(w-EDGE+EDGE*math.sin(a*math.pi/8),f+EDGE-EDGE*math.cos(a*math.pi/8),z) for a in range(5)]
    right+=[(w,seam-.2,z),(w-.3,seam-.1,z),(w-.3,seam+.1,z),(w,seam+.2,z)]
    xs=[w-(w-peak)*(1-math.cos(a*math.pi/20)) for a in range(11)]+[peak-(peak-flat)*a/12 for a in range(1,13)]+[flat/2]
    for x in xs:
        d,zz=back_point(x,row,w,flat); right.append((x,d,zz))
    d,zz=back_point(0,row,w,flat)
    return right+[(0,d,zz)]+[(-x,d,z) for x,d,z in reversed(right)]
rings=[section(row) for row in rows]
n=len(rings[0])
verts=[(x,FRONT+d,z) for ring in rings for x,d,z in ring]
faces=[tuple(range(n)),tuple(reversed(range((len(rings)-1)*n,len(rings)*n)))]
for k in range(len(rings)-1):
    for j in range(n):
        a=k*n+j; b=k*n+(j+1)%n
        faces.append((a,b,b+n,a+n))
body=mesh('Plastic shell',verts,faces,shell)
consistent(body)
for poly in body.data.polygons: poly.use_smooth=True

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
def grown(pts,by):
    # An outline round (0, 0), by larger all round
    return [(x+by*x/max(.01,math.hypot(x,z)),z+by*z/max(.01,math.hypot(x,z))) for x,z in pts]

# The glass and the lit screen, 3.5 in at 4:3, in the middle of it. The
# screen is a separate named mesh, so site/pixel2.js can draw the launcher on it.
gw,gh,gz=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,1.0,(0,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,.95,(0,FRONT+.3,gz),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=M['SCREEN_W'],M['SCREEN_H']; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,gz-sh/2),(sw/2,sy,gz-sh/2),(sw/2,sy,gz+sh/2),(-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad, one cross with two creases over its middle
dx,dz,dh,da=M['DPAD_X'],M['DPAD_Z'],M['DPAD_SPAN']/2,M['DPAD_ARM']/2
OUT_KEY=M['KEY_OUT']
def cross(half,arm):
    return [(-arm,half),(-arm,arm),(-half,arm),(-half,-arm),(-arm,-arm),(-arm,-half),(arm,-half),(arm,-arm),(half,-arm),(half,arm),(arm,arm),(arm,half)]
cut(body,poly('D-pad socket cutter',cross(dh+.4,da+.4),-1,1.8,None,dx,dz))
poly('D-pad socket',cross(dh+.38,da+.38),1.4,1.7,black,dx,dz)
pad=poly('D-pad',cross(dh,da),-OUT_KEY,1.5,plastic,dx,dz,.6)
for turn in (-1,1):
    crease=rounded('Crease',da*2.75,.45,.7,.1,(0,0,0),None)
    crease.rotation_euler=(0,turn*math.pi/4,0); crease.location=(dx,FRONT-OUT_KEY,dz)
    bpy.context.view_layer.update(); cut(pad,crease)
for i in range(4):
    a=i*math.pi/2; tri=[(-1.2,6.6),(1.2,6.6),(0,8.6)]
    mesh('D-pad arrow %d'%i,[(dx+x*math.cos(a)-z*math.sin(a),FRONT-OUT_KEY-.02,dz+x*math.sin(a)+z*math.cos(a)) for x,z in tri],[(0,1,2)],printed)

# A B X Y: square caps with round corners, their letters in four colours
key,key_r=M['KEY'],M['KEY_R']
for label in 'ABXY':
    x,z=M[label+'_X'],M[label+'_Z']
    cut(body,rounded(label+' bore',key+.7,key+.7,3.6,key_r+.35,(x,FRONT,z),None))
    rounded(label+' socket',key+.66,key+.66,.3,key_r+.33,(x,FRONT+1.6,z),black)
    rounded(label+' key',key,key,OUT_KEY+1.4,key_r,(x,FRONT+(1.4-OUT_KEY)/2,z),plastic,.6)
    text(label+' marking',label,5.4,(x,FRONT-OUT_KEY-.03,z),LETTER[label])

# FN, a football: a black ball and its white panels, a black one in front
fz,fr=M['FN_Z'],M['FN_D']/2
cut(body,cylinder('FN bore',fr+.35,6,(0,FRONT,fz),None,bevel=0))
cylinder('FN socket',fr+.33,.3,(0,FRONT+2.8,fz),black,bevel=0)
fy=FRONT-M['FN_OUT']+fr
bpy.ops.mesh.primitive_uv_sphere_add(segments=40,ring_count=20,radius=fr,location=(0,fy,fz))
ball=bpy.context.object; ball.name='FN football'; ball.data.materials.append(plastic); objects.append(ball)
for f in ball.data.polygons: f.use_smooth=True
ball.select_set(False)
# The twenty white panels are the faces of an icosahedron with a corner in
# front, each cut to six sides; only those a hand can see are made
far=math.atan(2)
corners=[Vector((0,-1,0))]
corners+=[Vector((math.sin(far)*math.cos(math.radians(90+72*i)),-math.cos(far),math.sin(far)*math.sin(math.radians(90+72*i)))) for i in range(5)]
corners+=[-c for c in corners]
side_len=min((a-b).length for i,a in enumerate(corners) for b in corners[:i])
for i,a in enumerate(corners):
    for j,b in enumerate(corners[:i]):
        for c in corners[:j]:
            if max((a-b).length,(b-c).length,(a-c).length)>side_len*1.01: continue
            middle=(a+b+c)/3
            if middle.y>-.05: continue
            rim=[p+(q-p)/3 for p,q in ((a,b),(b,a),(b,c),(c,b),(c,a),(a,c))]
            rim=[middle+(p-middle)*.88 for p in rim]
            pts=[middle]; tris=[]
            for ring in (1,2,3):
                for s in range(6):
                    p,q=rim[s],rim[(s+1)%6]
                    for t in range(ring): pts.append(middle+((p+(q-p)*t/ring)-middle)*ring/3)
            def at(ring,k): return 0 if ring==0 else 1+3*ring*(ring-1)+k%(6*ring)
            for ring in (1,2,3):
                for s in range(6):
                    for t in range(ring):
                        tris.append((at(ring,s*ring+t),at(ring,s*ring+t+1),at(ring-1,s*(ring-1)+t)))
                        if t<ring-1: tris.append((at(ring,s*ring+t+1),at(ring-1,s*(ring-1)+t+1),at(ring-1,s*(ring-1)+t)))
            on=[p.normalized()*(fr+.06) for p in pts]
            up=(on[tris[0][1]]-on[tris[0][0]]).cross(on[tris[0][2]]-on[tris[0][0]]).dot(middle)>0
            panel=mesh('FN panel',[(p.x,p.y+fy,p.z+fz) for p in on],[t if up else tuple(reversed(t)) for t in tris],panel_white)
            for f in panel.data.polygons: f.use_smooth=True

# SELECT and START, two hearts
def heart(w,h,n=40):
    pts=[(16*math.sin(t)**3,13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t)) for t in (2*math.pi*i/n for i in range(n))]
    lo,hi=min(p[1] for p in pts),max(p[1] for p in pts)
    return [(-x/32*w,(z-(lo+hi)/2)/(hi-lo)*h) for x,z in pts]
shape=heart(M['HEART_W'],M['HEART_H'])
for name,side in (('SELECT',-1),('START',1)):
    x,z=side*M['SELSTART_X'],M['SELSTART_Z']
    cut(body,poly(name+' bore',grown(shape,.35),-1,1.8,None,x,z))
    poly(name+' socket',grown(shape,.33),1.4,1.7,black,x,z)
    poly(name+' key',shape,-OUT_KEY,1.4,plastic,x,z,.5)
    text(name+' word',name,2.0,(x,FRONT-.02,M['SEL_WORD_Z']),moulded)
text('FN word','FN',2.0,(0,FRONT-.02,M['FN_WORD_Z']),moulded)

# The speaker: a football pitch. Its lines stand out of the face; the middle
# circle in two halves and the goals are the holes, a dark floor under them
pz,pw,ph=M['PITCH_Z'],M['PITCH_W'],M['PITCH_H']
for name,w,h,x,z in [('top',pw,.3,0,ph/2),('foot',pw,.3,0,-ph/2),('left',.3,ph,-pw/2,0),('right',.3,ph,pw/2,0),('halfway',.3,ph,0,0)]:
    rounded('Pitch '+name,w,h,.5,.1,(x,FRONT+.05,pz+z),shell)
ro,ri=M['CIRCLE_D']/2,M['CIRCLE_D']/2-M['CIRCLE_T']
holes=[]
for side in (-1,1):
    a0,a1=math.asin(.35/ro),math.asin(.35/ri)
    arc=[(side*ro*math.sin(a),ro*math.cos(a)) for a in [a0+(math.pi-2*a0)*i/20 for i in range(21)]]
    arc+=[(side*ri*math.sin(a),ri*math.cos(a)) for a in [math.pi-a1-(math.pi-2*a1)*i/20 for i in range(21)]]
    holes.append(poly('Circle hole',arc,-1,1.6,None,0,pz))
    gx,gww,ghh,gt=M['GOAL_X'],M['GOAL_W']/2,M['GOAL_H']/2,M['GOAL_T']
    goal=[(-gww,ghh),(-gww,-ghh),(gww,-ghh),(gww,-ghh+gt),(-gww+gt,-ghh+gt),(-gww+gt,ghh-gt),(gww,ghh-gt),(gww,ghh)]
    holes.append(poly('Goal hole',[(side*(x+gx),z) for x,z in goal],-1,1.6,None,0,pz))
holes.append(cylinder('Microphone hole',.4,3,(0,FRONT,M['MIC_Z']),None,bevel=0))
cut(body,joined('Grille cutter',holes))
rounded('Grille floor',pw+.6,ph,.1,.5,(0,FRONT+1.55,pz),black)
cylinder('Microphone floor',.4,.1,(0,FRONT+1.4,M['MIC_Z']),black,bevel=0)

# The sticks: a dish in the face, and in it the Smart Pro's kind of stick
# (design/tools/build-smartpro-model.py): a low black collar, and on its shaft
# the cap with a raised rim and a dished top. GUESS: the dish's depth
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
def stick(name,x,z,well_r,cap_r,out):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+2.4,z))
    collar=bpy.context.object; collar.name=name+' stick collar'
    collar.scale=(well_r,2.6,well_r)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for f in collar.data.polygons: f.use_smooth=True
    collar.data.materials.append(plastic); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.4,out+1,(x,FRONT-out/2+1.5,z),plastic,bevel=0)
    cap=cap_shape(name+' stick cap',cap_r,2.0,cap_r-1.3,.5,(x,FRONT-out,z),rubber)
    bpy.ops.mesh.primitive_torus_add(major_radius=cap_r-.55,minor_radius=.45,major_segments=64,minor_segments=12,
                                     location=(x,FRONT-out+.1,z),rotation=(math.pi/2,0,0))
    rim=bpy.context.object; rim.name=name+' cap rim'
    for f in rim.data.polygons: f.use_smooth=True
    rim.data.materials.append(rubber); objects.append(rim); rim.select_set(False)
WELL,HOLE,DISH=M['STICK_WELL']/2,8.9,2.4
for name,side in (('Left',-1),('Right',1)):
    x,z=side*M['STICK_X'],M['STICK_Z']
    # The dish's cone starts .5 before the face, so it is as wide there as measured
    slope=(WELL-HOLE)/DISH
    bpy.ops.mesh.primitive_cone_add(vertices=64,radius1=HOLE,radius2=WELL+.5*slope,depth=DISH+.5,
                                    location=(x,FRONT+(DISH-.5)/2,z),rotation=(math.pi/2,0,0))
    dish=bpy.context.object; objects.append(dish); dish.select_set(False)
    for f in dish.data.polygons: f.use_smooth=len(f.vertices)==4
    bpy.context.view_layer.update(); cut(body,dish)
    cut(body,cylinder(name+' stick bore',HOLE,8,(x,FRONT,z),None,bevel=0))
    cylinder(name+' stick floor',HOLE-.02,.2,(x,FRONT+3.8,z),black,bevel=0)
    stick(name,x,z,8.6,M['STICK_CAP']/2,M['STICK_OUT'])

# The sides. Left: POWER, reset, the games' card. Right: the volume rocker
# with its two ends, the system's card
def sidepiece(name,w,h,depth,r,side,d,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.25,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,FRONT+d,z)
    bpy.context.view_layer.update()
    return ob
def side_key(name,length,side,z):
    w,d=M['SIDE_W'],M['SIDE_D']
    cut(body,sidepiece(name+' bore',w+.5,length+.5,3,.85,side,d,z,None,W/2))
    sidepiece(name+' socket',w+.46,length+.46,.2,.83,side,d,z,black,W/2-1.3)
    return sidepiece(name,w,length,2.2,.6,side,d,z,plastic,W/2-.2)
def side_slot(name,side,z):
    d=M['TF_D']
    cut(body,sidepiece(name+' cutter',1.2,M['TF_L'],3,.55,side,d,z,None,W/2))
    sidepiece(name+' interior',1.15,M['TF_L']-.1,.1,.5,side,d,z,black,W/2-1.3)
    # The thumb's hollow beside the slit
    thumb=cylinder(name+' thumb',4.0,1.6,(side*W/2,FRONT+d+3.0,z),None,'X',0)
    thumb.scale=(1,.75,1); thumb.rotation_euler=(0,0,side*.32); thumb.location.x=side*(W/2+.55)
    bpy.context.view_layer.update(); cut(body,thumb)
side_key('POWER',M['POWER_L'],-1,M['POWER_Z'])
side_key('Reset',M['RESET_L'],-1,M['RESET_Z'])
side_slot('TF2 slot',-1,M['TF2_Z'])
rocker=side_key('Volume rocker',M['VOL_L'],1,M['VOL_Z'])
cut(rocker,sidepiece('Rocker middle',M['SIDE_W']+1,.5,1,.1,1,M['SIDE_D'],M['VOL_Z'],None,W/2+.9))
side_slot('TF1 slot',1,M['TF1_Z'])

# The shoulders: four curved triggers over the grips' rim, each hollow for
# the finger, with a lip at its foot; the outer ones lower
def trigger(name,side,x,w,top_out,top_in,crest,foot,deep):
    hang=THIN+.6
    # a flat bevel at the top, then the hollow, which starts proud of it
    start,shelf=top_in-3.2,hang+2.6
    back=[(hang,top_in+.4),(hang+.2,top_in-.2)]
    for i in range(13):
        t=i/12; back.append((shelf+(deep-shelf)*t**2.1,start+(crest-start)*t))
    lip=[(deep+.35,crest-1.2),(deep+.3,crest-2.6),(deep-.2,foot+1.2),(deep-1.2,foot)]
    inside=[(deep-3.6,foot+.4),(deep-4.0,crest-2.5),(hang+(deep-hang)*.38,crest+2.5),(THIN-1,crest+5),(THIN-1,top_in+.4)]
    prof=back+lip+inside; k=len(prof); left,right=x-w/2-1,x+w/2+1
    ob=mesh(name,[(xx,FRONT+d,z) for xx in (left,right) for d,z in prof],
            [tuple(range(k)),tuple(reversed(range(k,2*k)))]+[(i,(i+1)%k,(i+1)%k+k,i+k) for i in range(k)],plastic)
    consistent(ob)
    # Its outline from behind: a slanted top, a round foot
    outer,inner=side*w/2,-side*w/2
    foot_line=[(outer*math.cos(a),foot+4.2-4.2*math.sin(a)**.8+(1.6 if math.cos(a)<0 else 0)*-math.cos(a)) for a in [math.pi*i/14 for i in range(15)]]
    plan=poly(name+' plan',[(outer,top_out),(inner,top_in)]+[(px,pz) for px,pz in reversed(foot_line)],THIN-4,CREST+8,None,x,0)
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
    text(name+' marking',name,3.2,(x,FRONT+y+.2,z),printed,(-math.pi/2+lean,0,0))
for prefix,side in (('L',-1),('R',1)):
    for n in '12':
        k='L'+n+'_'
        trigger(prefix+n,side,side*M[k+'X'],M[k+'W'],M[k+'TOP_OUT'],M[k+'TOP_IN'],M[k+'CREST'],M[k+'FOOT'],M[k+'D'])

# The back: the label's field, one corner cut, and six screws in round holes
lw,lh,lz=M['LABEL_W']/2,M['LABEL_H']/2,M['LABEL_Z']
field=[(-lw+3.4,-lh),(lw-1.5,-lh),(lw,-lh+1.5),(lw,lh-1.5),(lw-1.5,lh),(-lw+1.5,lh),(-lw,lh-1.5),(-lw,-lh+3.4)]
cut(body,poly('Label field cutter',field,THIN-.55,THIN+1,None,0,lz))
for z,deep in ((M['SCREW_Z1'],THIN-1.2),(M['SCREW_Z2'],THIN-1.2),(M['SCREW_Z3'],THIN+1.5)):
    for side in (-1,1):
        x=side*M['SCREW_X']
        cut(body,cylinder('Screw hole',2.1,30,(x,FRONT+deep+15,z),None,bevel=0))
        head=cylinder('Screw',1.75,.8,(x,FRONT+deep+.3,z),silver,bevel=.25)
        slots=[rounded('Screw slot',w,h,1,.1,(x,FRONT+deep+.9,z),None) for w,h in ((2.4,.6),(.6,2.4))]
        cut(head,slots[0]); cut(head,slots[1])
        for w,h in ((2.3,.5),(.5,2.3)): rounded('Screw cross',w,h,.04,.1,(x,FRONT+deep+.42,z),black)

# The bottom edge: DC, the headphones, OTG, and the sound slits either side
def bottompiece(name,w,h,depth,r,x,d,mat,z=-H/2):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,FRONT+d,z)
    bpy.context.view_layer.update()
    return ob
pd=M['PORT_D']
for name,side in (('DC',-1),('OTG',1)):
    x=side*M['USB_X']
    cut(body,bottompiece(name+' cutter',9.0,3.3,3,1.6,x,pd,None))
    usb=bottompiece(name+' rim',9.4,3.7,.22,1.8,x,pd,silver)
    cut(usb,bottompiece(name+' rim hole',8.8,3.1,1,1.5,x,pd,None))
    bottompiece(name+' interior',8.9,3.2,.1,1.55,x,pd,black,z=-H/2+1.3)
    bottompiece(name+' tongue',6.4,.7,1.0,.3,x,pd,plastic,z=-H/2+.8)
    text(name+' word',name,2.0,(x,FRONT+9.4,-H/2-.02),moulded,(math.pi,0,0))
cut(body,cylinder('Jack cutout',1.9,3,(0,FRONT+pd,-H/2),None,'Z',0))
jack=cylinder('Jack rim',2.6,.22,(0,FRONT+pd,-H/2-.02),plastic,'Z',.08)
cut(jack,cylinder('Jack rim hole',1.8,1,(0,FRONT+pd,-H/2),None,'Z',0))
cylinder('Jack interior',1.85,.1,(0,FRONT+pd,-H/2+1.4),black,'Z',0)
slits=[]; floors=M['SLIT_D']
for side in (-1,1):
    slits.append(cylinder('Sound dot',.75,3,(side*M['SLIT_X1'],FRONT+floors,-H/2),None,'Z',0))
    for k in ('SLIT_X2','SLIT_X3'):
        slits.append(bottompiece('Sound slit',M['SLIT_W'],1.5,3,.7,side*M[k],floors,None))
for ob in slits:
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); ob.select_set(False)
cut(body,joined('Slit cutter',slits))
for side in (-1,1):
    bottompiece('Sound floor',14,1.45,.1,.6,side*23.4,floors,black,z=-H/2+1.35)

# Smooth over the grips, sharp where two faces meet at an edge
body.data.set_sharp_from_angle(angle=math.radians(32))
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36 Pro',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=135
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36pro.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36pro.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=135.2
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=135.2
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1320 px
    # is 149.9 mm, room for its 131.6
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1320*109/960)
    scene.render.resolution_x=880; scene.render.resolution_y=1320
    scene.render.film_transparent=True
    picture=os.environ.get('R36PRO_SCREEN', str(ROOT/'res/readme/r36s/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36pro-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36pro-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36s/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36s/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36pro-music.png'))
print('R36 Pro asset:',ROOT/'design/handhelds/models/r36pro.glb')
