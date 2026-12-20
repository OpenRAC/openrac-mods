# SPDX-License-Identifier: MIT
import copy,json,math,struct
from pathlib import Path
from gltf import accessor,add,save

def identity():return [[float(i==j) for j in range(4)] for i in range(4)]
def mul(a,b):return [[sum(a[i][k]*b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
def matrix(node):
    if 'matrix' in node:return [[node['matrix'][c*4+r] for c in range(4)] for r in range(4)]
    x,y,z,w=node.get('rotation',[0,0,0,1]);s=node.get('scale',[1,1,1]);t=node.get('translation',[0,0,0])
    m=[[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),t[0]],
       [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),t[1]],
       [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),t[2]],[0,0,0,1]]
    for r in range(3):
        for c in range(3):m[r][c]*=s[c]
    return m

def read_values(j,raw,i):
    a=j['accessors'][i]
    if a['type']!='MAT4':
        values=accessor(j,raw,i)
        if a.get('normalized'):
            denominator={5120:127,5121:255,5122:32767,5123:65535}[a['componentType']]
            values=[tuple(max(-1,v/denominator) for v in row) for row in values]
        return values
    v=j['bufferViews'][a['bufferView']];at=v.get('byteOffset',0)+a.get('byteOffset',0)
    return [struct.unpack_from('<16f',raw,at+k*v.get('byteStride',64)) for k in range(a['count'])]

def bake(source,path_out,pose=True,overrides=None,sequence=None):
    cls=int(source.stem.split("_")[-1])
    path=Path(source);data=path.read_bytes();n=struct.unpack_from('<I',data,12)[0]
    j=json.loads(data[20:20+n]);raw=bytearray(data[28+n:]);nodes=copy.deepcopy(j['nodes'])
    # Sequence 0 collapses the robots for spawning; sequence 1 is their full-sized idle.
    animation=j.get('animations',[])[sequence if sequence is not None else 1 if cls in (3250,2818) else 0] if pose and j.get('animations') else None
    if animation:
        for ch in animation['channels']:
            sampler=animation['samplers'][ch['sampler']];v=read_values(j,raw,sampler['output']);key=1 if sampler.get('interpolation')=='CUBICSPLINE' else 0
            nodes[ch['target']['node']][ch['target']['path']]=list(v[key])
    if overrides:
        for (joint,channel),value in overrides.items():
            if channel in ('rotation','translation','scale'):nodes[j['skins'][0]['joints'][joint]][channel]=list(value)
    parents={child:i for i,node in enumerate(nodes) for child in node.get('children',[])};world={}
    def global_matrix(i):
        if i not in world:world[i]=mul(global_matrix(parents[i]),matrix(nodes[i])) if i in parents else matrix(nodes[i])
        return world[i]
    bounds=[]
    for node in j['nodes']:
        if 'mesh' not in node:continue
        skin=j['skins'][node['skin']] if 'skin' in node else None
        palette=[]
        if skin:
            inv=read_values(j,raw,skin['inverseBindMatrices'])
            for joint,values in zip(skin['joints'],inv):palette.append(mul(global_matrix(joint),[[values[c*4+r] for c in range(4)] for r in range(4)]))
        for primitive in j['meshes'][node['mesh']]['primitives']:
            attrs=primitive['attributes'];points=read_values(j,raw,attrs['POSITION']);joint_values=read_values(j,raw,attrs['JOINTS_0']) if skin else None;weight_values=read_values(j,raw,attrs['WEIGHTS_0']) if skin else None
            for key in ['POSITION','NORMAL']:
                if key not in attrs:continue
                values=read_values(j,raw,attrs[key]);result=[]
                for i,value in enumerate(values):
                    if not skin:out=list(value)
                    else:
                        weights=weight_values[i];total=sum(weights);weights=[w/total for w in weights] if total else [1,0,0,0]
                        mat=[[sum(palette[int(joint)][r][c]*w for joint,w in zip(joint_values[i],weights) if w) for c in range(4)] for r in range(4)]
                        out=[sum(mat[r][c]*value[c] for c in range(3))+(mat[r][3] if key=='POSITION' else 0) for r in range(3)]
                        if key=='NORMAL':
                            length=math.sqrt(sum(v*v for v in out));out=[v/length for v in out] if length else [0,0,1]
                    result.append(out)
                attrs[key]=add(j,raw,result,'VEC3')
                if key=='POSITION':bounds.extend(result)
            attrs.pop('JOINTS_0',None);attrs.pop('WEIGHTS_0',None)
        node.pop('skin',None)
    j.pop('animations',None);j.pop('skins',None)
    for image in j.get('images',[]):image['uri']='game-assets/'+path.parent.parent.name+'/textures/'+Path(image['uri']).name
    save(j,raw,path_out)
    low=[min(v[c] for v in bounds) for c in range(3)];high=[max(v[c] for v in bounds) for c in range(3)]
    return {'oclass':cls,'path':str(path_out),'center':[(a+b)/2 for a,b in zip(low,high)],'scale':80/max(b-a for a,b in zip(low,high)), 'pose':animation.get('name') if animation else 'original armor mesh'}
