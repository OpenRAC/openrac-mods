# SPDX-License-Identifier: MIT
"""Build RAC2 reward assets from the player's own extracted data; never distribute the output.

python ui/tools/reward_models/generate.py --levels <port/ntsc> --iso <disc.iso>
    --extractor <OpenRAC/extractor> --output <installed-mod>/reward-models

(from the installed mod's folder; in this repository it is tools/reward_models/generate.py)
"""
import argparse,colorsys,copy,json,math,os,shutil,struct,sys,zlib
from pathlib import Path
from gltf import load,save,accessor,add
from pose import bake
from ship import assemble
from packed_pose import packed_pose


def contained(root,path):
    candidate=path.resolve()
    if not candidate.is_relative_to(root.resolve()):raise ValueError('Asset path escapes its root: '+str(path))
    return candidate


def rewrite_images(document,source,out,levels,output):
    for image in document.get('images',[]):
        uri=image.get('uri')
        if not uri:continue
        if uri.startswith('data:'):raise ValueError('Embedded image URI is unsupported')
        texture=contained(levels,source.parent/uri)
        target=output/'game-assets'/texture.relative_to(levels)
        target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(texture,target)
        # A generated root model references the copied game-assets tree directly.
        image['uri']=target.relative_to(out.parent).as_posix()


def bounds(document,raw):
    points=[v for mesh in document['meshes'] for p in mesh['primitives'] for v in accessor(document,raw,p['attributes']['POSITION'])]
    return [min(v[k] for v in points) for k in range(3)],[max(v[k] for v in points) for k in range(3)]


def rigid(document):
    for node in document.get('nodes',[]):node.pop('skin',None)
    document.pop('skins',None);document.pop('animations',None)
    for mesh in document['meshes']:
        for p in mesh['primitives']:
            p['attributes'].pop('JOINTS_0',None);p['attributes'].pop('WEIGHTS_0',None)


def remove_box(document,raw):
    removed=0
    for mesh in document['meshes']:
        for p in mesh['primitives']:
            pts=accessor(document,raw,p['attributes']['POSITION']);idx=[v[0] for v in accessor(document,raw,p['indices'])];parent={}
            def find(x):
                parent.setdefault(x,x)
                if parent[x]!=x:parent[x]=find(parent[x])
                return parent[x]
            def key(i):return tuple(round(v,5) for v in pts[i])
            for k in range(0,len(idx),3):
                keys=[key(i) for i in idx[k:k+3]]
                for v in keys[1:]:parent[find(v)]=find(keys[0])
            groups={}
            for k in range(0,len(idx),3):groups.setdefault(find(key(idx[k])),[]).extend(idx[k:k+3])
            boxes=[ids for ids in groups.values() if len(ids)==36 and max(pts[i][1] for i in ids)<-1]
            if not boxes:continue
            if len(boxes)!=1:raise ValueError('Ambiguous Swingshot detached box')
            box=set(boxes[0]);kept=[(i,) for k in range(0,len(idx),3) if not all(v in box for v in idx[k:k+3]) for i in idx[k:k+3]]
            if len(idx)-len(kept)!=36:raise ValueError('Unexpected Swingshot component')
            p['indices']=add(document,raw,kept,'SCALAR',5125);removed+=12
    if removed!=12:raise ValueError('Expected exactly one detached Swingshot box')


def pair(source,out,levels,output):
    j,raw=load(source);lo,hi=bounds(j,raw);offset=(hi[1]-lo[1])*.65
    for mesh in j['meshes']:
        result=[]
        for p in mesh['primitives']:
            for sign in [-1,1]:
                part=copy.deepcopy(p);a=part['attributes'];a['POSITION']=add(j,raw,[[v[0],v[1]+sign*offset,v[2]] for v in accessor(j,raw,a['POSITION'])],'VEC3');result.append(part)
        mesh['primitives']=result
    rigid(j);rewrite_images(j,source,out,levels,output);save(j,raw,out)


def glow(source,out,levels,output,colour):
    j,raw=load(source);material=len(j['materials']);j['materials'].append({'name':'reward_glow','doubleSided':True,'alphaMode':'OPAQUE','pbrMetallicRoughness':{'baseColorFactor':[*colour,1],'metallicFactor':0,'roughnessFactor':1},'emissiveFactor':colour})
    for mesh in j['meshes']:
        result=[]
        for p in mesh['primitives']:
            marker=p['attributes'].pop('_LIGHT_SLOT',None)
            if marker is None:result.append(p);continue
            slots=accessor(j,raw,marker);indices=[v[0] for v in accessor(j,raw,p['indices'])];normal=[];emission=[]
            for k in range(0,len(indices),3):
                triangle=indices[k:k+3];(emission if any(slots[v][0]<-1.5 for v in triangle) else normal).extend(triangle)
            for faces,mat in [(normal,p.get('material',0)),(emission,material)]:
                if faces:
                    part=copy.deepcopy(p);part['indices']=add(j,raw,[(v,) for v in faces],'SCALAR',5125);part['material']=mat;result.append(part)
        mesh['primitives']=result
    rewrite_images(j,source,out,levels,output);save(j,raw,out)


def rainbow(source,output):
    j,raw=load(source)
    for image in j.get('images',[]):image['uri']='other-player-bolt.png'
    save(j,raw,output/'other-player-bolt.glb')
    # Original procedural art, not a copy of any game texture.
    width=height=128;rows=bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):rows.extend((*[int(c*255) for c in colorsys.hsv_to_rgb((x+y)/(width+height-2),.85,.95)],255))
    def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data)&0xffffffff)
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',width,height,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')
    (output/'other-player-bolt.png').write_bytes(png)


def armor(source,output,iso,extractor):
    # Native armor-vendor sequence zero comes from the player's disc. The OpenRAC extractor is
    # a separately installed source tool, not copied into the mod or downloaded by this script.
    if not (extractor/'wads.py').is_file():raise ValueError('--extractor must name OpenRAC/extractor')
    sys.path.insert(0,str(extractor.resolve()))
    from disc import Disc
    from wads import WadDisc,identify
    from level import load_wad_level
    from moby_anim import ratchet_sequences
    j,_=load(source);rest=[tuple(j['nodes'][i].get('translation',[0,0,0])) for i in j['skins'][0]['joints']]
    with Disc(iso) as disc:
        version=identify(disc)
        if version is None or version.game!='rac2':raise ValueError('--iso must be a supported RAC2 disc')
        wad=WadDisc(disc,version);level=load_wad_level(wad,next(e for e in wad.levels() if e['id']==1));seq=next(s for s in ratchet_sequences(level) if s[0]=='ratchet_seq_000');pose=packed_pose(seq[1],rest)
    out=output/'duraplate-armor.glb';result=bake(source,out,False,pose);j,raw=load(out);old=[-1.643554687,0,4.860351562]
    for mesh in j['meshes']:
        for p in mesh['primitives']:
            a=p['attributes'];a['POSITION']=add(j,raw,[[v[k]-result['center'][k]+old[k] for k in range(3)] for v in accessor(j,raw,a['POSITION'])],'VEC3')
    save(j,raw,out)


def generate(levels,output,iso,extractor):
    levels=levels.resolve();output=output.resolve()
    if not (levels/'level_00/manifest.json').is_file():raise ValueError('--levels must be the extracted RAC2 port/<region> folder')
    if output==levels or output.is_relative_to(levels):raise ValueError('Output must be separate from the original level pack')
    output.mkdir(parents=True,exist_ok=True)
    # generated.json marks a complete set (the mod keeps a copy of it for its updates): it goes first and comes back last.
    for marker in ('generated.json','files.txt'):(output/marker).unlink(missing_ok=True)
    paths={}
    for path in sorted(levels.glob('level_*/mobys/moby_*.glb')):paths.setdefault(int(path.stem.split('_')[-1]),path)
    def find_model(cls):
        if cls not in paths:raise ValueError('Extracted model missing: '+str(cls))
        return paths[cls]
    manifest=json.loads(Path(__file__).with_name('sources.json').read_text(encoding='utf-8'))
    for rel in manifest['native_models']:
        source=contained(levels,levels/Path(rel).relative_to('game-assets'));out=contained(output,output/rel);out.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(source,out)
        j,_=load(source)
        for image in j.get('images',[]):
            if 'uri' not in image:continue
            src=contained(levels,source.parent/image['uri']);dst=contained(output,out.parent/image['uri']);dst.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(src,dst)
    assemble(find_model,output)
    for cls,name in [(601,'clank-zapper-preview.glb'),(3250,'synthenoid-idle.glb'),(2818,'kilonoid-idle.glb')]:bake(find_model(cls),output/name)
    # The vendors show the Bomb and Decoy Gloves in their second sequence's held pose.
    for cls,name in [(192,'bomb-glove-vendor.glb'),(562,'decoy-glove-vendor.glb')]:bake(find_model(cls),output/name,sequence=1)
    for cls in [1490,3077]:glow(find_model(cls),output/f'glow-{cls}.glb',levels,output,[1,.36,.035])
    glow(levels/'level_06/mobys/moby_4548.glb',output/'nanotech-native.glb',levels,output,[1,1,1])
    source=find_model(208);j,raw=load(source);remove_box(j,raw);rewrite_images(j,source,output/'swingshot-clean.glb',levels,output);save(j,raw,output/'swingshot-clean.glb')
    source=levels/'level_03/mobys/moby_3543.glb';j,raw=load(source);lo,hi=bounds(j,raw);center=[(a+b)/2 for a,b in zip(lo,hi)];old=[.042968750,-.594238281,.609863281];factor=(80/33.615100533)/max(b-a for a,b in zip(lo,hi))
    for mesh in j['meshes']:
        for p in mesh['primitives']:
            a=p['attributes'];a['POSITION']=add(j,raw,[[(v[k]-center[k])*factor+old[k] for k in range(3)] for v in accessor(j,raw,a['POSITION'])],'VEC3')
    rigid(j);remove_box(j,raw);rewrite_images(j,source,output/'apartment-swingshot.glb',levels,output);save(j,raw,output/'apartment-swingshot.glb')
    for cls in [173,195,3696]:pair(find_model(cls),output/f'apartment-boots-{cls}-pair.glb',levels,output)
    rainbow(levels/'level_01/mobys/moby_1134.glb',output)
    armor(find_model(6002),output,iso,extractor)
    # Root recipes use game-assets paths. Copy all referenced original textures, including those
    # of the ship's glass and baked pose models, after every recipe has completed.
    for glb in output.glob('*.glb'):
        j,_=load(glb)
        for image in j.get('images',[]):
            uri=image.get('uri','')
            if not uri.startswith('game-assets/'):continue
            src=contained(levels,levels/Path(uri).relative_to('game-assets'));dst=contained(output,output/uri);dst.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(src,dst)
    for glb in output.rglob('*.glb'):
        j,_=load(glb)
        for image in j.get('images',[]):
            if 'uri' in image:
                texture=contained(output,glb.parent/image['uri'])
                if not texture.is_file():raise ValueError('Missing generated texture: '+str(texture))
    names=sorted(p.relative_to(output).as_posix() for p in output.rglob('*') if p.is_file() and p.relative_to(output).as_posix() not in ('generated.json','files.txt'))
    (output/'files.txt').write_text(''.join(n+'\n' for n in names),encoding='utf-8')
    (output/'generated.json').write_text(json.dumps({'format':1,'generated_locally':True,'distributable':False,'id':os.urandom(8).hex()})+'\n',encoding='utf-8')
    print('Generated player-local reward models in '+str(output)+'. Do not upload this folder.')


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--levels',type=Path,required=True);parser.add_argument('--output',type=Path,required=True);parser.add_argument('--iso',type=Path,required=True);parser.add_argument('--extractor',type=Path,required=True);args=parser.parse_args()
    try:generate(args.levels,args.output,args.iso,args.extractor)
    except (ValueError,OSError,KeyError,StopIteration) as error:parser.exit(1,'Reward asset generation failed: '+str(error)+'\n')
if __name__=='__main__':main()
