# SPDX-License-Identifier: MIT
"""Synthetic-only generator checks: no game files or animation samples in fixtures."""
import json,struct,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/reward_models'))
from gltf import load,save,add,accessor
from generate import contained,pair,rainbow,remove_box


def cube():
    j={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0}], 'meshes':[{'primitives':[]}],'materials':[{}],'bufferViews':[],'accessors':[]};raw=bytearray()
    vertices=[(x,y,z) for x in [-1,1] for y in [-3,-2] for z in [-1,1]]
    faces=[0,1,3,0,3,2,4,6,7,4,7,5,0,4,5,0,5,1,2,3,7,2,7,6,0,2,6,0,6,4,1,5,7,1,7,3]
    # A separate non-box triangle ensures removing the detached cube retains the main mesh.
    vertices.extend([(0,0,0),(1,0,0),(0,1,0)]);faces.extend([8,9,10])
    p={'attributes':{'POSITION':add(j,raw,vertices,'VEC3')},'indices':add(j,raw,[(i,) for i in faces],'SCALAR',5125),'material':0};j['meshes'][0]['primitives'].append(p);return j,raw


class GeneratorTests(unittest.TestCase):
    def test_paths_do_not_escape(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d).resolve();self.assertEqual(contained(root,root/'a'),root/'a')
            with self.assertRaises(ValueError):contained(root,root/'../outside')

    def test_gltf_roundtrip(self):
        with tempfile.TemporaryDirectory() as d:
            j,raw=cube();p=Path(d)/'a.glb';save(j,raw,p);a,b=load(p)
            self.assertEqual(len(accessor(a,b,a['meshes'][0]['primitives'][0]['attributes']['POSITION'])),11)

    def test_detached_box_only(self):
        j,raw=cube();remove_box(j,raw)
        self.assertEqual(accessor(j,raw,j['meshes'][0]['primitives'][0]['indices']),[(8,),(9,),(10,)])

    def test_paired_mesh_does_not_change_source(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);levels=root/'levels';levels.mkdir();j,raw=cube();source=levels/'boots.glb';save(j,raw,source);before=source.read_bytes()
            out=root/'generated/pair.glb';pair(source,out,levels,out.parent);a,b=load(out)
            self.assertEqual(len(a['meshes'][0]['primitives']),2);self.assertEqual(source.read_bytes(),before)

    def test_rainbow_is_generated_art(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);j,raw=cube();source=root/'source.glb';save(j,raw,source);rainbow(source,root)
            png=(root/'other-player-bolt.png').read_bytes();self.assertEqual(png[:8],b'\x89PNG\r\n\x1a\n');self.assertEqual(struct.unpack_from('>II',png,16),(128,128))

class PackageTests(unittest.TestCase):
    def test_the_generator_ships_in_the_assets_folder(self):
        # package_mod.py packs only the manifest, the plugin, the assets folder and the top-level
        # README/LICENSE: the generator must be copied into the assets folder to reach players.
        mod=Path(__file__).resolve().parents[1]
        assets=json.loads((mod/'openrac-mod.json').read_text(encoding='utf-8'))['assets']
        cmake=(mod/'CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('file(COPY tools/reward_models DESTINATION "${reward_package}/'+assets+'/tools"',cmake)
        where=assets+'/tools/reward_models/generate.py'
        self.assertIn(where,(mod/'src/reward_models/reward_models.h').read_text(encoding='utf-8'))
        self.assertIn(where,(mod/'README.md').read_text(encoding='utf-8'))

    def test_a_generated_set_lists_its_files_and_is_marked_last(self):
        # The mod keeps the set in its data folder for its updates (reward_store.c): it copies the
        # files files.txt lists, and takes a set as complete only with its generated.json.
        source=(Path(__file__).resolve().parents[1]/'tools/reward_models/generate.py').read_text(encoding='utf-8')
        start=source.index("for marker in ('generated.json','files.txt'):(output/marker).unlink(missing_ok=True)")
        listing=source.index("(output/'files.txt').write_text(")
        marker=source.index("(output/'generated.json').write_text(")
        self.assertLess(start,source.index('assemble(find_model,output)'))
        self.assertLess(listing,marker)
        self.assertIn("'id':os.urandom(8).hex()",source[marker:])


if __name__=='__main__':unittest.main()
