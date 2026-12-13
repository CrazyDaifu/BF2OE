"""Build shared 2 m grids and a matching native catalog, without accessing game files."""
import sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]/'bf2-native/Host/Resources/SmokeSupport'))
import scalable_mesh

# Full axes, metres. No per-mod names in the archive.
SIZES = [(4,4,4),(6,5,6),(8,5,8),(10,8,10),(13,13.5,13),(16,14,16),(20,20,20)]

def fnv(data):
    n = 2166136261
    for byte in data:
        n = ((n ^ byte)*16777619)&0xffffffff
    return n

def build(folder, scratch):
    assets=folder/'assets'
    (assets/'Meshes').mkdir(parents=True,exist_ok=True)
    header=['#pragma once','namespace SmokeOcclusion {',
            'struct Grid {const char* name; Vec size; Id bytes[3],hash[3];};',
            'static const Grid grids[]={']
    for i,size in enumerate(SIZES):
        name=f'bf2oe_fog_v1_{i}'
        files={
            name+'.con':f'ObjectTemplate.create SimpleObject {name}\r\n'.encode(),
            name+'_bind.con':(f'CollisionManager.createTemplate {name}\r\n'
                f'ObjectTemplate.collisionMesh {name}\r\nObjectTemplate.hasMobilePhysics 0\r\n'
                'ObjectTemplate.hasCollisionPhysics 1\r\n').encode(),
            'Meshes/'+name+'.collisionmesh':scalable_mesh.generate_bytes(tuple(v/2 for v in size),scratch)
        }
        for relative,body in files.items():
            (assets/relative).write_bytes(body)
        dimensions=','.join(f'{v:.1f}f' for v in size)
        lengths=','.join(str(len(b)) for b in files.values())
        hashes=','.join(f'0x{fnv(b):08x}u' for b in files.values())
        header.append(f'    {{"{name}",{{{dimensions}}},{{{lengths}}},{{{hashes}}}}},')
    header+=['};','constexpr Id gridCount=sizeof(grids)/sizeof(Grid);','}']
    (folder/'catalog.hpp').write_text('\n'.join(header)+'\n',encoding='ascii')

if __name__=='__main__':
    build(HERE,Path(sys.argv[1]))
