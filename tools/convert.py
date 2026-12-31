#!/usr/bin/env python3
"""Convierte los assets originales a formato DS. Uso: python3 tools/convert.py CARPETA_ORIGINAL
(no hace falta para compilar: los resultados ya están en source/ y data/)."""
import sys,os,glob,heapq,subprocess,struct,numpy as np
from PIL import Image,ImageDraw,ImageFont
sys.path.insert(0,os.path.dirname(__file__))
from gltf import load
from render import render
SRC=sys.argv[1];OUT=os.path.join(os.path.dirname(__file__),'..')
C=['#include "assets.h"'];H=['#pragma once','#include <nds.h>',
 'typedef struct{s16 x,y,z,u,v;u16 c;}Vtx;','typedef struct{const Vtx*v;int n;int tex;}Mesh;',
 'typedef struct{s16 x0,y0,z0,x1,y1,z1;u16 c;u8 type;}Box;','typedef struct{s16 x,y,z;}P3;',
 'typedef struct{P3 p[4];u16 c;s16 cx,cz;}Quad;']
def rgb(c): r,g,b=[int(max(0,min(255,x)))>>3 for x in c[:3]];return 0x8000|r|g<<5|b<<10
def q(x): return int(round(float(x)*64))
def raw(name,img):
    a=np.asarray(img.convert('RGBA')).astype(np.uint16)
    v=(a[...,0]>>3)|(a[...,1]>>3)<<5|(a[...,2]>>3)<<10|((a[...,3]>127).astype(np.uint16)<<15)
    v.astype('<u2')[:192].tofile(f'{OUT}/data/{name}.bin')
TEXS=[]
def texture(name,img,size=64):
    raw(name,img.convert('RGB').resize((size,size),Image.LANCZOS));TEXS.append((name,size));return len(TEXS)
def shade(P):
    n=np.cross(P[1]-P[0],P[2]-P[0]);n=n/(np.linalg.norm(n)+1e-12)
    return float(np.clip(.72+.28*(n@np.array([.35,.8,.48])),.5,1))
def mesh(name,tris,tex=0):
    """tris: (P3x3 en studs, UV3x2 0..1, rgb 0..255)"""
    size=TEXS[tex-1][1] if tex else 0
    rows=[]
    for P,UV,col in tris:
        U=UV-np.floor(UV.min(0))
        s=shade(P);c=rgb(np.array(col[:3])*s)
        for k in range(3):
            rows.append('{%d,%d,%d,%d,%d,%d}'%(*[q(x) for x in P[k]],*np.clip(U[k]*size*16,-32768,32767).astype(int),c))
    C.append(f'static const Vtx {name}_v[]={{{",".join(rows)}}};\nconst Mesh {name}={{{name}_v,{len(rows)},{tex}}};')
    H.append(f'extern const Mesh {name};')

def decimate(tris,target):
    """colapso de aristas con métrica de error cuadrático, conserva UV"""
    P=np.array([t[0] for t in tris]).reshape(-1,3);UV=np.array([t[1] for t in tris]).reshape(-1,2)
    key={};V=[];idx=[]
    for p in P:
        k=tuple(np.round(p,4))
        if k not in key:key[k]=len(V);V.append(p)
        idx.append(key[k])
    V=np.array(V);F=np.array(idx).reshape(-1,3).tolist();T=UV.reshape(-1,3,2).copy()
    alive=[len(set(f))==3 for f in F];n=sum(alive)
    vf=[set() for _ in V];Q=[np.zeros((4,4)) for _ in V];edges={}
    for i,f in enumerate(F):
        if not alive[i]:continue
        nr=np.cross(V[f[1]]-V[f[0]],V[f[2]]-V[f[0]]);a=np.linalg.norm(nr);nr=nr/(a+1e-12)
        p=np.append(nr,-nr@V[f[0]])
        for j in range(3):
            v=f[j];vf[v].add(i);Q[v]+=np.outer(p,p)*(a+1e-6)
            e=tuple(sorted((v,f[(j+1)%3])));edges.setdefault(e,[]).append((i,nr,a))
    for (a,b),l in edges.items():  # bordes abiertos: penalizar
        if len(l)==1:
            d=V[b]-V[a];m=np.cross(d,l[0][1]);m/=np.linalg.norm(m)+1e-12;p=np.append(m,-m@V[a])
            for v in (a,b):Q[v]+=np.outer(p,p)*l[0][2]*10
    ver=[0]*len(V)
    def cost(a,b):
        h=np.append(V[b],1);return h@(Q[a]+Q[b])@h+1e-5*np.sum((V[a]-V[b])**2)
    heap=[]
    def push(a,b):heapq.heappush(heap,(cost(a,b),a,b,ver[a],ver[b]))
    for a,b in edges:push(a,b);push(b,a)
    while n>target and heap:
        _,a,b,va,vb=heapq.heappop(heap)
        if va!=ver[a] or vb!=ver[b] or not vf[a]:continue
        dead=[i for i in vf[a] if b in F[i]]
        if not dead:continue
        flip=False
        for i in vf[a]:
            if i in dead:continue
            o=[V[v] for v in F[i]];nw=[V[b] if v==a else V[v] for v in F[i]]
            n0=np.cross(o[1]-o[0],o[2]-o[0]);n1=np.cross(nw[1]-nw[0],nw[2]-nw[0])
            if n0@n1<=0.1*np.linalg.norm(n0)*np.linalg.norm(n1):flip=True;break
        if flip:continue
        uvmap=[(T[i][F[i].index(a)].copy(),T[i][F[i].index(b)].copy()) for i in dead]
        for i in list(vf[a]):
            if i in dead:
                alive[i]=False;n-=1
                for v in F[i]:vf[v].discard(i)
            else:
                k=F[i].index(a)
                best=min(uvmap,key=lambda m:np.sum((m[0]-T[i][k])**2))
                T[i][k]=best[1];F[i][k]=b;vf[b].add(i)
        vf[a]=set();Q[b]=Q[a]+Q[b];ver[a]+=1;ver[b]+=1
        for i in vf[b]:
            for v in F[i]:
                if v!=b:push(v,b);push(b,v)
    return [(V[F[i]],T[i],(255,255,255)) for i in range(len(F)) if alive[i]]

def box(mn,mx,col):
    x0,y0,z0=mn;x1,y1,z1=mx
    f=[[(x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)],[(x1,y0,z0),(x0,y0,z0),(x0,y1,z0),(x1,y1,z0)],
       [(x1,y0,z1),(x1,y0,z0),(x1,y1,z0),(x1,y1,z1)],[(x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0)],
       [(x0,y1,z1),(x1,y1,z1),(x1,y1,z0),(x0,y1,z0)],[(x0,y0,z0),(x1,y0,z0),(x1,y0,z1),(x0,y0,z1)]]
    return [(np.array([a[i] for i in t],float),np.zeros((3,2)),col) for a in f for t in ((0,1,2),(0,2,3))]

def character(prefix,parts,R,scale_h,headtex):
    A=np.vstack([p['P'] for p in parts])@R.T;mn,mx=A.min(0),A.max(0)
    off=np.array([(mn[0]+mx[0])/2,mn[1],0]);s=scale_h/(mx[1]-mn[1])
    tr=[]
    for p in parts:
        for f in p['F']:
            P=(p['P'][f]@R.T-off)*s;tr.append((P,p['UV'][f],p['col'],p['tex'],p['name']))
    zc=np.mean([t[0] for t in tr if t[0][:,1].mean()<1.8],axis=(0,1))[2]
    tr=[(t[0]-[0,0,zc],)+t[1:] for t in tr]
    grp={k:[] for k in ['legl','legr','torso','arml','armr','head']}
    for t in tr:
        c=t[0].mean(0)
        k=('head' if c[1]>4.02 else ('legl' if c[0]>0 else 'legr') if c[1]<1.98 else
           ('arml' if c[0]>0 else 'armr') if abs(c[0])>1.02 else 'torso')
        grp[k].append(t)
    # cajas con medidas exactas R6; el color sale del interior de cada parte
    zarm=np.vstack([t[0] for t in tr if abs(t[0].mean(0)[0])>1.3 and t[0].mean(0)[1]<4])
    az0,az1=zarm[:,2].min(),zarm[:,2].max();ay0,ay1=zarm[:,1].min(),zarm[:,1].max()
    boxes={'legl':((0,0,-.5),(1,2,.5),(0,2,0)),'legr':((-1,0,-.5),(0,2,.5),(0,2,0)),'torso':((-1,2,-.5),(1,4,.5),(0,0,0)),
           'arml':((1,ay0,az0),(2,ay1,az1),(0,3.5,0)),'armr':((-2,ay0,az0),(-1,ay1,az1),(0,3.5,0))}
    for k,(lo,hi,piv) in boxes.items():
        cols=[]
        for P,UV,col,tex,_ in tr:
            c=P.mean(0)
            if not all(lo[i]+.15*(i<2)<c[i]<hi[i]-.15*(i<2) or (i==2 and lo[i]-.1<c[i]<hi[i]+.1) for i in range(3)):continue
            if tex is None:cols.append(np.array(col[:3])*255)
            else:
                for w in ((1/3,1/3,1/3),(.6,.2,.2),(.2,.6,.2),(.2,.2,.6)):
                    u=(np.array(w)@UV)%1;cols.append(np.array(tex.getpixel((int(u[0]*(tex.width-1)),int(u[1]*(tex.height-1))))[:3],float))
        assert cols,(prefix,k)
        med=np.median(cols,axis=0)
        if k=='arml':armcol=med
        mesh(f'{prefix}_{k}',box(np.array(lo)-piv,np.array(hi)-piv,med))
    hd=grp['head']
    if headtex=='uv':  # cabeza de color liso + cara como calcomanía transparente
        pts=np.vstack([h[0] for h in hd]);lo,hi=pts.min(0),pts.max(0)
        ar=np.asarray(render([(h[0],h[1],h[2],h[3]) for h in hd],0,0,256).convert('RGB')).astype(int)
        ys,xs=np.where(np.any(ar!=120,axis=2));ar=ar[ys.min():ys.max()+1,xs.min():xs.max()+1]
        h_,w_=ar.shape[:2];crop=ar[int(h_*.15):int(h_*.9),int(w_*.15):int(w_*.85)]
        dark=(crop.sum(2)<170).astype(np.uint8)*255
        dm=np.asarray(Image.fromarray(dark).resize((64,64),Image.BOX))
        fc=np.zeros((64,64,4),np.uint8);fc[dm>60]=(20,16,10,255)
        fim=Image.fromarray(fc);raw(prefix+'_tex',fim);TEXS.append((prefix+'_tex',64));t=len(TEXS)
        col=armcol
        low=decimate([(h[0]-[0,4,0],h[1],0) for h in hd],110)
        mesh(prefix+'_head',[(a_,np.zeros((3,2)),col) for a_,_,_ in low])
        w=(hi[0]-lo[0])*.7;cx=(hi[0]+lo[0])/2;y1=hi[1]-4-.15*(hi[1]-lo[1]);y0=hi[1]-4-.9*(hi[1]-lo[1])
        fq=box((cx-w/2,y0,hi[2]),(cx+w/2,y1,hi[2]+.06),col)[:2]
        mesh(prefix+'_face',[(P,np.array([[(v[0]-cx+w/2)/w,(y1-v[1])/(y1-y0)] for v in P])*.999,(255,255,255)) for P,_,_ in fq],t)
    else:  # hornea la cara (vista frontal) en la cara delantera de un cubo
        pts=np.vstack([h[0] for h in hd]);a,b=pts.min(0),pts.max(0)
        face=render([(h[0],h[1],h[2],h[3]) for h in hd],0,0,128)
        ar=np.asarray(face);m=np.any(ar!=120,axis=2);ys,xs=np.where(m)
        t=texture(prefix+'_tex',face.crop((xs.min()+3,ys.min()+3,xs.max()-2,ys.max()-2)))
        col=np.median(ar[m],axis=0)
        bx=box(a-[0,4,0],b-[0,4,0],col)
        mesh(prefix+'_head',bx[2:],0)
        front=[(P,np.array([[(v[0]-a[0])/(b[0]-a[0]),1-(v[1]+4-a[1])/(b[1]-a[1])] for v in P])*.999,(255,255,255)) for P,_,_ in bx[:2]]
        mesh(prefix+'_face',front,t)

# ---------- personajes ----------
B=SRC
ry=lambda d:np.array([[np.cos(d),0,np.sin(d)],[0,1,0],[-np.sin(d),0,np.cos(d)]])
character('noob',load(f'{B}/charater/roblox-noob.glb'),ry(np.pi/2),5.2,'uv')
character('zombie',load(f'{B}/zombie-game/roblox_retro_zombie.glb'),ry(np.pi),5.2,'bake')

# ---------- cabezas / accesorios ----------
def obj(path):
    V=[];T=[];F=[]
    for l in open(path):
        a=l.split()
        if not a:continue
        if a[0]=='v':V.append([float(x) for x in a[1:4]])
        elif a[0]=='vt':T.append([float(a[1]),1-float(a[2])])
        elif a[0]=='f':
            c=[x.split('/') for x in a[1:]]
            for i in range(1,len(c)-1):F.append([c[0],c[i],c[i+1]])
    V=np.array(V);T=np.array(T)
    tex=Image.open(glob.glob(glob.escape(os.path.dirname(path))+'/*.png')[0]).convert('RGBA')
    return [(V[[int(c[0])-1 for c in f]],T[[int(c[1])-1 for c in f]],0) for f in F],tex
for name,d,turn,width,n in [('doge','dogue',np.pi,2.2,260),('bird',"Angry Birds Red's Mask",0,2.2,260),
                            ('snow','swoman',np.pi,2.1,260),('minion','Minion',0,2.1,300)]:
    tris,tex=obj(glob.glob(glob.escape(f'{B}/charater/heads/{d}')+'/*.obj')[0])
    if name=='minion':tris=[t for t in tris if t[0][:,1].mean()>1.25 and abs(t[0][:,0].mean()-.44)<.75]
    tris=[(P@ry(turn).T,u,c) for P,u,c in tris]
    pts=np.vstack([t[0] for t in tris]);a,b=pts.min(0),pts.max(0)
    off=np.array([(a[0]+b[0])/2,a[1],(a[2]+b[2])/2]);s=width/(b[0]-a[0])
    ti=texture(name+'_tex',tex,128)
    low=decimate([((P-off)*s,u,c) for P,u,c in tris],n);print(name,len(tris),'->',len(low))
    mesh('acc_'+name,low,ti)

# ---------- arma ----------
g=load(f'{B}/zombie-game/default_gun__roblox_murder_mystery_2_aka_mm2.glb')[0]
P=g['P'];c=P.mean(0);top=P[P[:,1]>np.percentile(P[:,1],70)]
f=np.linalg.svd(top-top.mean(0))[2][0];f*=np.sign(f[1])
d=P[P[:,1]<np.percentile(P[:,1],10)].mean(0)-c;d-=f*(d@f);d/=np.linalg.norm(d)
up=-d;R=np.array([np.cross(up,f),up,f])
L=(P-c)@R.T;s=2.4/np.ptp(L[:,2]);L*=s
gt=texture('gun_tex',g['tex'])
full=[(L[t],g['UV'][t],(255,255,255)) for t in g['F']]
low=decimate(full,220);print('gun',len(full),'->',len(low));mesh('gun_model',low,gt)
gunicon=render([(np.array(t[0]),t[1],(1,1,1),g['tex']) for t in full],np.pi/2,0,128)
ga=np.asarray(gunicon.convert('RGBA')).copy();ga[np.all(ga[...,:3]==120,axis=2),3]=0
gunicon=Image.fromarray(ga);gunicon=gunicon.crop(gunicon.getbbox());gunicon.thumbnail((34,34))

# ---------- obby ----------
parts=load(f'{B}/obby-game/classic_obby_template_roblox.glb')
boxes=[];marks=[]
for p in parts:
    a,b=p['P'].min(0),p['P'].max(0)
    if p['mi']==3:marks.append((a+b)/2);continue
    ty={2:1,0:3}.get(p['mi'],0)
    col=np.array(p['col'][:3])*255
    if p['mi']==5:col=np.array((60,150,60))
    boxes.append([a,b,col,ty])
allp=np.array([[bx[0],bx[1]] for bx in boxes]);center=np.array([(allp[:,0,0].min()+allp[:,1,0].max())/2,0,(allp[:,0,2].min()+allp[:,1,2].max())/2])
for m in marks:boxes.append([m-[1.2,.1,1.2],m+[1.2,.08,1.2],np.array((40,40,40)),2])
C.append('const Box obby_boxes[]={'+','.join('{%d,%d,%d,%d,%d,%d,%d,%d}'%(*[q(x) for x in a-center],*[q(x) for x in b-center],rgb(c),t) for a,b,c,t in boxes)+'};')
C.append(f'const int obby_count={len(boxes)};')
H+=['extern const Box obby_boxes[];','extern const int obby_count;']
sp=-center
H+=[f'#define OBBY_SX {sp[0]:.2f}f',f'#define OBBY_SZ {sp[2]:.2f}f']

# ---------- mapa zombie (voxelizado: celdas de 8 studs) ----------
N=50;CELL=8;X0,Z0=487.0,-233.0;S=3
hs=np.zeros((N*S,N*S));cs=np.zeros((N*S,N*S,3))
step=CELL/S
for p in load(f'{B}/zombie-game/3d_roblox_battle_map.glb'):
    a,b=p['P'].min(0),p['P'].max(0)
    col=255*np.clip(p['col'][:3],0,1)**(1/1.9)
    if b[0]-a[0]>800 or b[0]<X0:continue
    for f in p['F']:
        T=p['P'][f];x=(T[:,0]-X0)/step-.5;z=(T[:,2]-Z0)/step-.5
        dn=(z[1]-z[2])*(x[0]-x[2])+(x[2]-x[1])*(z[0]-z[2])
        if abs(dn)<1e-9:continue
        i0,i1=max(int(np.ceil(x.min())),0),min(int(x.max()),N*S-1);j0,j1=max(int(np.ceil(z.min())),0),min(int(z.max()),N*S-1)
        if i0>i1 or j0>j1:continue
        I,J=np.meshgrid(np.arange(i0,i1+1),np.arange(j0,j1+1))
        l0=((z[1]-z[2])*(I-x[2])+(x[2]-x[1])*(J-z[2]))/dn;l1=((z[2]-z[0])*(I-x[2])+(x[0]-x[2])*(J-z[2]))/dn;l2=1-l0-l1
        y=l0*T[0,1]+l1*T[1,1]+l2*T[2,1]
        m=(l0>=-1e-6)&(l1>=-1e-6)&(l2>=-1e-6)&(y>hs[J,I])
        hs[J[m],I[m]]=y[m];cs[J[m],I[m]]=col
hm=np.zeros((N,N),int);cm=np.zeros((N,N),int)
for j in range(N):
    for i in range(N):
        h=hs[j*S:j*S+S,i*S:i*S+S].ravel();c=cs[j*S:j*S+S,i*S:i*S+S].reshape(-1,3)
        k=np.argsort(h)[4];hm[j,i]=int(min(round(h[k]/2)*2,40))
        col=c[k] if c[k].any() else np.array((80,110,85))
        cm[j,i]=rgb((col//24)*24+12)
C.append('const u8 zmap[%d][%d]={'%(N,N)+','.join('{'+','.join(map(str,r))+'}' for r in hm)+'};')
H+=[f'#define ZN {N}',f'#define ZCELL {CELL}',f'extern const u8 zmap[{N}][{N}];']
quads=[];half=N*CELL/2
wx=lambda i:i*CELL-half
def quad(pts,c):
    pts=np.array(pts,float);m=pts.mean(0)
    quads.append('{{%s},%d,%d,%d}'%(','.join('{%d,%d,%d}'%tuple(q(v) for v in p) for p in pts),c,int(m[0]),int(m[2])))
done=np.zeros((N,N),bool)
for j in range(N):
    for i in range(N):
        if done[j,i]:continue
        same=lambda J,I:not done[J,I] and hm[J,I]==hm[j,i] and cm[J,I]==cm[j,i]
        w=1
        while w<4 and i+w<N and same(j,i+w):w+=1
        d=1
        while d<4 and j+d<N and all(same(j+d,i+k) for k in range(w)):d+=1
        done[j:j+d,i:i+w]=True;y=hm[j,i]
        quad([(wx(i),y,wx(j+d)),(wx(i+w),y,wx(j+d)),(wx(i+w),y,wx(j)),(wx(i),y,wx(j))],cm[j,i])
def dark(c,f): return 0x8000|int((c&31)*f)|int((c>>5&31)*f)<<5|int((c>>10&31)*f)<<10
for di,dj,f in [(1,0,.75),(-1,0,.7),(0,1,.85),(0,-1,.6)]:
    for a in range(N):
        run=None
        for b in range(N+1):
            cur=None
            if b<N:
                i,j=(a,b) if di else (b,a);ni,nj=i+di,j+dj
                if 0<=ni<N and 0<=nj<N and hm[j,i]>hm[nj,ni]:cur=(hm[j,i],hm[nj,ni],cm[j,i])
            if run and (cur!=run[0] or b-run[1]>=4):
                (top,bot,c),s=run;c=dark(c,f)
                if di:
                    x=wx(a+(di>0));z0,z1=wx(s),wx(b)
                    pts=[(x,bot,z1),(x,bot,z0),(x,top,z0),(x,top,z1)]
                    if di<0:pts=pts[::-1]
                else:
                    z=wx(a+(dj>0));x0,x1=wx(s),wx(b)
                    pts=[(x0,bot,z),(x1,bot,z),(x1,top,z),(x0,top,z)]
                    if dj<0:pts=pts[::-1]
                quad(pts,c);run=None
            if cur and not run:run=(cur,b)
print('quads zombie',len(quads),'cajas obby',len(boxes))
C.append('const Quad zquads[]={'+','.join(quads)+'};');C.append(f'const int zquad_count={len(quads)};')
H+=['extern const Quad zquads[];','extern const int zquad_count;']
road=[(i,j) for j in range(N) for i in range(N) if hm[j,i]<=2]
start=min(road,key=lambda p:(p[0]-N*.4)**2+(p[1]-N*.5)**2)
# zonas alcanzables desde el inicio (subiendo como mucho 2 studs)
reach={start:0};cola=[start]
for i,j in cola:
    for n in ((i+1,j),(i-1,j),(i,j+1),(i,j-1)):
        if 0<=n[0]<N and 0<=n[1]<N and n not in reach and hm[n[1],n[0]]-hm[j,i]<=2 and abs(hm[j,i]-hm[n[1],n[0]])<=2:
            reach[n]=reach[(i,j)]+1;cola.append(n)
cand=[p for p,d in reach.items() if 8<=d<=18]
spawns=[cand[len(cand)*k//6] for k in range(6)];print('celdas alcanzables',len(reach),spawns)
C.append('const s16 zspawn[6][2]={'+','.join('{%d,%d}'%(wx(i)+4,wx(j)+4) for i,j in spawns)+'};')
H+=['extern const s16 zspawn[6][2];',f'#define ZSTART_X {wx(start[0])+4:.1f}f',f'#define ZSTART_Z {wx(start[1])+4:.1f}f']

# ---------- pantallas 2D ----------
def op(p):return Image.open(f'{B}/{p}').convert('RGBA')
def scr():return Image.new('RGBA',(256,256),(0,0,0,0))
def paste(dst,img,xy):dst.alpha_composite(img,xy)
def cut(img):return img.crop(img.getbbox())
top=scr();paste(top,op('menu/menu pantalla de arriba.png'),(0,0));raw('bg_logo',top)
city=op('menu/menu back ground de pantalla de abajo.png')
def header():
    s=scr();paste(s,city,(0,0));ImageDraw.Draw(s).rectangle((0,0,255,27),fill=(0,0,16,255))
    paste(s,cut(op('menu/home option.png')),(0,0));paste(s,cut(op('menu/avatar option.png')),(94,1));return s
m=header();d=ImageDraw.Draw(m);d.rectangle((228,0,255,191),fill=(34,0,170,255))
d.line([(234,75),(248,95),(234,115)],fill=(255,255,255,255),width=6)
for f,y in [('zombie',35),('obby',109)]:paste(m,op(f'menu/{f} icon.png').resize((70,70),Image.LANCZOS),(153,y))
raw('bg_menu',m)
av=header()
for f,xy in [('192616',(5,34)),('192628',(174,37)),('192720',(8,113)),('192645',(180,115))]:
    paste(av,op(f'charater/heads menu/154 sin título_20261229{f}.png'),(xy[0],xy[1]))
raw('bg_avatar',av)
def gui(gun):
    s=scr();paste(s,city,(0,0));paste(s,op('gui/150 sin título_20261229194156.png'),(0,0))
    paste(s,op('gui/150 sin título_20261229203812.png'),(0,0));paste(s,op('gui/150 sin título_20261229203546.png'),(0,0))
    if gun:paste(s,gunicon,(73-gunicon.width//2,21-gunicon.height//2))
    return s
raw('bg_gui',gui(False));raw('bg_gui_gun',gui(True))
p=gui(False);d=ImageDraw.Draw(p)
try:font=ImageFont.truetype('DejaVuSans-Bold.ttf',18)
except OSError:font=ImageFont.load_default()
d.rectangle((38,45,218,175),fill=(10,0,40,255),outline=(255,255,255,255),width=2)
for y,t,c in [(58,'Reaparecer',(40,120,220)),(98,'Salir al menú',(200,40,40)),(138,'Continuar',(80,80,80))]:
    d.rectangle((52,y,204,y+30),fill=c+(255,));d.text((128,y+15),t,font=font,fill='white',anchor='mm')
raw('bg_popup',p)
cross=cut(op('zombie-game/mira.png'));raw('crosshair',cross);H+=[f'#define CROSS_W {cross.width}',f'#define CROSS_H {cross.height}']

# ---------- música: IMA ADPCM de DS, 9600 Hz mono ----------
STEP=[7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
ADJ=[-1,-1,-1,-1,2,4,6,8]
def adpcm(pcm):
    pred=int(pcm[0]);ix=0;out=bytearray(struct.pack('<hBB',pred,0,0));nib=None
    for s in pcm.tolist():
        st=STEP[ix];diff=s-pred;code=0
        if diff<0:code=8;diff=-diff
        delta=st>>3
        for bit,v in ((4,st),(2,st>>1),(1,st>>2)):
            if diff>=v:code|=bit;diff-=v;delta+=v
        pred=max(-32767,min(32767,pred-delta if code&8 else pred+delta))
        ix=max(0,min(88,ix+ADJ[code&7]))
        if nib is None:nib=code
        else:out.append(nib|code<<4);nib=None
    if nib is not None:out.append(nib)
    while len(out)%4:out.append(0)
    return out
for n,f in [('music_menu','menus music'),('music_obby','obby music'),('music_zombie','zombie music')]:
    pcm=np.frombuffer(subprocess.check_output(['ffmpeg','-v','error','-i',f'{B}/music/{f}.mp3','-ac','1','-ar','9600','-f','s16le','-']),'<i2')
    open(f'{OUT}/data/{n}.bin','wb').write(adpcm(pcm))
H+=[f'#define NTEX {len(TEXS)}','typedef struct{const void*data;int size;}Tex;','extern const Tex textures[NTEX];']
for n,_ in TEXS:C.insert(1,f'#include "{n}_bin.h"')
C.append('const Tex textures[NTEX]={'+','.join(f'{{{n}_bin,{s}}}' for n,s in TEXS)+'};')
open(f'{OUT}/source/assets.c','w').write('\n'.join(C)+'\n');open(f'{OUT}/source/assets.h','w').write('\n'.join(H)+'\n')
