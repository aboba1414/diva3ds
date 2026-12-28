"""Build a HOME Menu glTF from the local, posed PSP mesh and its materials."""
from pathlib import Path
import json, math
import numpy as np
from PIL import Image
root=Path("build")
f=(root/"actor.txt").open()
n,m,_=map(int,f.readline().split())
v=np.loadtxt(f,max_rows=n)
xyz=v[:,:3].copy()
xyz-=(xyz.min(0)+xyz.max(0))/2
xyz*=19/np.ptp(xyz[:,1])
xyz[:,1]+=1
faces={}
for _ in range(m):
    tex,count,*idx=map(int,f.readline().split())
    assert count==len(idx) and max(idx)<n
    faces.setdefault(tex,[]).extend(idx)
g=dict(asset=dict(version="2.0"),scene=0,scenes=[dict(nodes=[0])],
       nodes=[dict(name="world",children=[1]),dict(name="Diva",mesh=0)],
       buffers=[],bufferViews=[],accessors=[],images=[],materials=[],textures=[],
       meshes=[dict(name="Diva",primitives=[])])
buf=bytearray()
def acc(a,kind="VEC3",idx=False):
    while len(buf)%4: buf.append(0)
    data=np.asarray(a,dtype='<u2' if idx else '<f4')
    i=len(g["accessors"])
    g["bufferViews"].append(dict(buffer=0,byteOffset=len(buf),byteLength=data.nbytes))
    buf.extend(data.tobytes())
    g["accessors"].append(dict(bufferView=i,byteOffset=0,componentType=5123 if idx else 5126,
        count=len(data),type=kind,min=np.atleast_1d(data.min(0)).tolist(),max=np.atleast_1d(data.max(0)).tolist()))
    return i
for j,(tex,indices) in enumerate(faces.items()):
    with (root/f"tex{tex}.rgba").open("rb") as raw:
        size=tuple(map(int,raw.readline().split()))
        im=Image.frombytes("RGBA",size,raw.read())
    im.thumbnail((128,128))
    name=f"skin{j}"
    im.save(root/(name+".png"))
    g["images"].append(dict(uri=name+".png",name=name))
    g["textures"].append(dict(source=j))
    g["materials"].append(dict(name=name,alphaMode="MASK",alphaCutoff=.35,
        pbrMetallicRoughness=dict(baseColorTexture=dict(index=j,texCoord=0),roughnessFactor=1,metallicFactor=0)))
    ids,remap=np.unique(indices,return_inverse=True)
    points=xyz[ids]
    tri=remap.reshape(-1,3)
    a,b,c=points[tri].transpose(1,0,2)
    normal=np.zeros_like(points)
    for col in tri.T:np.add.at(normal,col,np.cross(b-a,c-a))
    norm=np.linalg.norm(normal,axis=1)
    normal[norm<1e-9]=[0,0,1]
    normal/=np.linalg.norm(normal,axis=1)[:,None]
    attrs=dict(POSITION=acc(points),NORMAL=acc(normal),TEXCOORD_0=acc(v[ids,3:],"VEC2"))
    g["meshes"][0]["primitives"].append(dict(attributes=attrs,material=j,indices=acc(remap,"SCALAR",True),mode=4))
q=[[0,math.sin(i*math.pi/8),0,math.cos(i*math.pi/8)] for i in range(9)]
g["animations"]=[dict(name="Spin",channels=[dict(sampler=0,target=dict(node=1,path="rotation"))],
    samplers=[dict(input=acc(np.arange(9),"SCALAR"),output=acc(q,"VEC4"),interpolation="LINEAR")])]
g["buffers"].append(dict(uri="actor.bin",byteLength=len(buf)))
(root/"actor.bin").write_bytes(buf)
(root/"actor.gltf").write_text(json.dumps(g))
