import struct,json,io,numpy as np
from PIL import Image
def load(path):
    d=open(path,'rb').read(); n=struct.unpack('<I',d[12:16])[0]; j=json.loads(d[20:20+n]); b=d[20+n+8:]
    def acc(i):
        a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]
        T={5126:'f4',5125:'u4',5123:'u2',5121:'u1'}[a['componentType']]; N={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        off=v.get('byteOffset',0)+a.get('byteOffset',0); sz=np.dtype(T).itemsize*N; st=v.get('byteStride',sz)
        raw=np.frombuffer(b,np.uint8,(a['count']-1)*st+sz,off)
        return np.stack([np.frombuffer(raw[k*st:k*st+sz].tobytes(),T) for k in range(a['count'])])
    imgs=[]
    for im in j.get('images',[]):
        v=j['bufferViews'][im['bufferView']];o=v.get('byteOffset',0)
        imgs.append(Image.open(io.BytesIO(b[o:o+v['byteLength']])).convert('RGBA'))
    def mat(i):
        m=j['materials'][i] if i is not None else {}
        e=m.get('extensions',{}).get('KHR_materials_pbrSpecularGlossiness')
        p=e or m.get('pbrMetallicRoughness',{})
        col=p.get('diffuseFactor' if e else 'baseColorFactor',[1,1,1,1])
        t=p.get('diffuseTexture' if e else 'baseColorTexture')
        return np.array(col),(imgs[j['textures'][t['index']]['source']] if t else None)
    parts=[]
    def walk(i,M):
        nd=j['nodes'][i]
        if 'matrix' in nd: L=np.array(nd['matrix']).reshape(4,4).T
        else:
            x,y,z,w=nd.get('rotation',[0,0,0,1]); R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
            L=np.eye(4);L[:3,:3]=R@np.diag(nd.get('scale',[1,1,1]));L[:3,3]=nd.get('translation',[0,0,0])
        M=M@L
        if 'mesh' in nd:
            for p in j['meshes'][nd['mesh']]['primitives']:
                A=p['attributes'];P=acc(A['POSITION']).astype(float)@M[:3,:3].T+M[:3,3]
                I=acc(p['indices']).reshape(-1) if 'indices' in p else np.arange(len(P))
                uv=acc(A['TEXCOORD_0']).astype(float) if 'TEXCOORD_0' in A else np.zeros((len(P),2))
                col,tex=mat(p.get('material'))
                F=I.reshape(-1,3).astype(int)
                parts.append(dict(name=nd.get('name',''),P=P,F=F,UV=uv,col=col,tex=tex,mi=p.get('material')))
        for c in nd.get('children',[]):walk(c,M)
    for r in j['scenes'][j.get('scene',0)]['nodes']:walk(r,np.eye(4))
    return parts
