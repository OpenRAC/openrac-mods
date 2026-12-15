# SPDX-License-Identifier: MIT
import json,struct
from pathlib import Path

def assemble(find_model,output):
    out={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[]}], **{k:[] for k in ['nodes','meshes','accessors','bufferViews','materials','textures','images','samplers','skins']}}
    binary=bytearray()
    bounds=[]
    def append(data):
        while len(binary)%4: binary.append(0)
        offset=len(binary); binary.extend(data); return offset
    # Original default ship equipment and its mirrored attachments, plus cockpit glass.
    for cls,mirror in [(4305,False),(4308,False),(4308,True),(4311,False),(4314,False),(4314,True),(4318,False),(4318,True),(4325,False),(4325,True),(4742,False),(4323,False)]:
        path=find_model(cls); data=path.read_bytes(); length=struct.unpack_from('<I',data,12)[0]
        src=json.loads(data[20:20+length]); raw=data[28+length:]; base=append(raw)
        native=json.loads((path.parent.parent/'manifest.json').read_text())['classes']['moby'][str(cls)]
        scale=native['scale']
        if cls==4323:
            # The ship vendor patches this streamed piece's texture at runtime. Its extracted
            # placeholder points into a hull atlas; use the game's actual glass reflection map.
            src['images'][0]['uri']='../textures/metal_glass.png'
            for material in src['materials']:
                material['name']='cockpit_glass'
                material['alphaMode']='BLEND'
                material['pbrMetallicRoughness']['baseColorFactor']=[0.55,0.75,1.0,0.6]
        for mesh in src['meshes']:
            for primitive in mesh['primitives']:
                accessor=src['accessors'][primitive['attributes']['POSITION']]
                for corner in [accessor['min'],accessor['max']]:
                    bounds.append([corner[0]*scale,corner[1]*scale*(-1 if mirror else 1),corner[2]*scale])
        offsets={k:len(out[k]) for k in out if isinstance(out[k],list) and k!='scenes'}
        for view in src.get('bufferViews',[]): view['buffer']=0;view['byteOffset']=view.get('byteOffset',0)+base
        for acc in src.get('accessors',[]):
            if 'bufferView' in acc: acc['bufferView']+=offsets['bufferViews']
        for im in src.get('images',[]):
            if 'uri' in im:
                # OpenRAC's mesh loader reads external PNGs, not embedded glTF images.
                im['uri']='game-assets/'+path.parent.parent.name+'/textures/'+Path(im['uri']).name
            elif 'bufferView' in im: im['bufferView']+=offsets['bufferViews']
        for tex in src.get('textures',[]):
            for k,group in [('source','images'),('sampler','samplers')]:
                if k in tex:tex[k]+=offsets[group]
        def remap_textures(obj):
            if isinstance(obj,dict):
                for k,v in obj.items():
                    if k.endswith('Texture') and isinstance(v,dict) and 'index' in v:v['index']+=offsets['textures']
                    else:remap_textures(v)
            elif isinstance(obj,list):
                for v in obj:remap_textures(v)
        for mat in src.get('materials',[]):remap_textures(mat)
        for mesh in src.get('meshes',[]):
            for p in mesh['primitives']:
                p['attributes']={k:v+offsets['accessors'] for k,v in p['attributes'].items()}
                if 'indices' in p:p['indices']+=offsets['accessors']
                if 'material' in p:p['material']+=offsets['materials']
        for skin in src.get('skins',[]):
            skin['joints']=[v+offsets['nodes'] for v in skin['joints']]
            if 'skeleton' in skin:skin['skeleton']+=offsets['nodes']
            if 'inverseBindMatrices' in skin:skin['inverseBindMatrices']+=offsets['accessors']
        for node in src.get('nodes',[]):
            # Rigid replacement models do not use a skin palette. Removing the skin lets the
            # loader apply the parent part scale and reflection, just as the native ship vendor.
            node.pop('skin',None)
            for k,group in [('mesh','meshes'),('skin','skins')]:
                if k in node:node[k]+=offsets[group]
            if 'children' in node:node['children']=[v+offsets['nodes'] for v in node['children']]
        roots=[v+offsets['nodes'] for v in src['scenes'][src.get('scene',0)]['nodes']]
        for k in offsets:out[k].extend(src.get(k,[]))
        wrapper=len(out['nodes']);out['nodes'].append({'name':f'ship_part_{cls}', 'children':roots,'scale':[scale,-scale if mirror else scale,scale]});out['scenes'][0]['nodes'].append(wrapper)
    out['buffers']=[{'byteLength':len(binary)}]
    j=json.dumps(out,separators=(',',':')).encode();j+=b' '*((-len(j))%4);binary.extend(b'\0'*((-len(binary))%4))
    target=output/'complete-ship.glb'
    target.write_bytes(struct.pack('<III',0x46546c67,2,12+8+len(j)+8+len(binary))+struct.pack('<II',len(j),0x4e4f534a)+j+struct.pack('<II',len(binary),0x004e4942)+binary)
    print(target)
    lo=[min(p[i] for p in bounds) for i in range(3)];hi=[max(p[i] for p in bounds) for i in range(3)]
    center=[(x+y)/2 for x,y in zip(lo,hi)];fit=80/max(y-x for x,y in zip(lo,hi))
