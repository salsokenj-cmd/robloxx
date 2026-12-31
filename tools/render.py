import numpy as np
from PIL import Image
def render(tris,yaw=0,pitch=0,size=400):
    """tris: list of (P3x3, UV3x2, rgb, tex)"""
    cy,sy,cp,sp=np.cos(yaw),np.sin(yaw),np.cos(pitch),np.sin(pitch)
    R=np.array([[1,0,0],[0,cp,-sp],[0,sp,cp]])@np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])
    A=np.array([t[0] for t in tris])@R.T
    mn=A.reshape(-1,3).min(0);mx=A.reshape(-1,3).max(0);c=(mn+mx)/2;s=(size-10)/max(mx[:2]-mn[:2])
    img=np.full((size,size,3),120,np.uint8);z=np.full((size,size),-1e18)
    for k,(P,UV,col,tex) in enumerate(tris):
        v=(A[k]-c)*s; x=v[:,0]+size/2;y=size/2-v[:,1]
        d=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2])
        if abs(d)<1e-9:continue
        x0,x1=max(int(x.min()),0),min(int(x.max())+1,size);y0,y1=max(int(y.min()),0),min(int(y.max())+1,size)
        if x0>=x1 or y0>=y1:continue
        X,Y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5)
        a=((y[1]-y[2])*(X-x[2])+(x[2]-x[1])*(Y-y[2]))/d;b=((y[2]-y[0])*(X-x[2])+(x[0]-x[2])*(Y-y[2]))/d;g=1-a-b
        D=a*v[0,2]+b*v[1,2]+g*v[2,2]
        m=(a>=-1e-3)&(b>=-1e-3)&(g>=-1e-3)&(D>z[y0:y1,x0:x1])
        if not m.any():continue
        z[y0:y1,x0:x1][m]=D[m]
        n=np.cross(P[1]-P[0],P[2]-P[0]);n=n/(np.linalg.norm(n)+1e-9);sh=.65+.35*abs(n@np.array([.3,.8,.5]))
        if tex is None: c3=np.tile(np.array(col[:3])*255,(m.sum(),1))
        else:
            T=np.asarray(tex.convert('RGB'));h,w=T.shape[:2]
            u=a[m]*UV[0,0]+b[m]*UV[1,0]+g[m]*UV[2,0];vv=a[m]*UV[0,1]+b[m]*UV[1,1]+g[m]*UV[2,1]
            c3=T[((vv%1)*h).astype(int)%h,((u%1)*w).astype(int)%w]*np.array(col[:3])
        img[y0:y1,x0:x1][m]=np.clip(c3*sh,0,255)
    return Image.fromarray(img)
def tl(parts):
    return [(p['P'][f],p['UV'][f],p['col'],p['tex']) for p in parts for f in p['F']]
