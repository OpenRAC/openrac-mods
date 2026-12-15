# SPDX-License-Identifier: MIT
"""Small glTF binary readers/writers for player-local reward assets."""
import json, struct
from pathlib import Path

def load(path):
    data=Path(path).read_bytes()
    if len(data)<28 or data[:4]!=b'glTF':raise ValueError('Not a binary glTF: '+str(path))
    size=struct.unpack_from('<I',data,12)[0]
    return json.loads(data[20:20+size]),bytearray(data[28+size:])

def save(document,raw,path):
    while len(raw)%4:raw.append(0)
    document['buffers']=[{'byteLength':len(raw)}]
    data=json.dumps(document,separators=(',',':')).encode('utf-8');data+=b' '*(-len(data)%4)
    result=struct.pack('<III',0x46546C67,2,28+len(data)+len(raw))+struct.pack('<II',len(data),0x4E4F534A)+data+struct.pack('<II',len(raw),0x004E4942)+raw
    Path(path).parent.mkdir(parents=True,exist_ok=True);Path(path).write_bytes(result)

def accessor(j, raw, number):
    a = j['accessors'][number]
    view = j['bufferViews'][a['bufferView']]
    width = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4}[a['type']]
    fmt = {5120:'b',5121:'B',5122:'h',5123:'H',5125:'I',5126:'f'}[a['componentType']]
    stride = view.get('byteStride', struct.calcsize(fmt)*width)
    start = view.get('byteOffset',0)+a.get('byteOffset',0)
    return [struct.unpack_from('<'+fmt*width,raw,start+i*stride) for i in range(a['count'])]

def add(j, raw, values, kind, component=5126):
    while len(raw)%4: raw.append(0)
    start=len(raw)
    fmt={5123:'H',5125:'I',5126:'f'}[component]
    for row in values: raw.extend(struct.pack('<'+fmt*len(row),*row))
    view=len(j['bufferViews']);j['bufferViews'].append({'buffer':0,'byteOffset':start,'byteLength':len(raw)-start})
    a={'bufferView':view,'componentType':component,'count':len(values),'type':kind}
    if kind=='VEC3':
        a['min']=[min(v[c] for v in values) for c in range(3)]
        a['max']=[max(v[c] for v in values) for c in range(3)]
    index=len(j['accessors']);j['accessors'].append(a);return index
