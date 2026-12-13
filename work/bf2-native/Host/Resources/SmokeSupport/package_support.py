"""Build the embedded private-only smoke support ZIP, without game access."""
from pathlib import Path
import os
import zipfile

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[2] / 'Assets' / 'SmokeSupport.zip'
MODULES = ('smoke_service.py', 'build_adaptive.py', 'build_proxy.py',
           'effect_discovery.py', 'effect_ranges.py', 'scalable_mesh.py',
           'size_policy.py', 'smoke_filter.py', 'vendor/LICENSE')


def smoke_archive():
    import hashlib,io
    folder=HERE.parents[3]/'native/smoke_occlusion'
    entries={}
    for i in range(7):
        stem=f'bf2oe_fog_v1_{i}'
        for key in (stem+'.con',stem+'_bind.con','Meshes/'+stem+'.collisionMesh'):
            entries[key]=(folder/'assets'/key.replace('.collisionMesh','.collisionmesh')).read_bytes()
    identity=hashlib.sha256()
    for key,data in sorted(entries.items()):
        identity.update(key.encode()+b'\0'+hashlib.sha256(data).digest())
    entries['meta/native.identity']=b'FOG1'+identity.digest()
    result=io.BytesIO()
    with zipfile.ZipFile(result,'w',allowZip64=False) as archive:
        for key,data in sorted(entries.items()):
            info=zipfile.ZipInfo(key,(2020,1,1,0,0,0))
            info.create_system=0
            archive.writestr(info,data,compress_type=zipfile.ZIP_STORED)
    data=result.getvalue()
    if hashlib.sha256(data).hexdigest()!='b16c7d58efff2ecd2fc05989f93b9661d365012cd1226af20b5d330baf5425ff':
        raise ValueError('Shared smoke ZIP changed. Refresh native mount identity and grid catalog together.')
    return data

def build():
    shared=smoke_archive()
    files = [HERE / name for name in MODULES]
    files.extend(path for path in (HERE / 'vendor/core/bf2').rglob('*.py') if path.is_file())
    if any(not path.is_file() for path in files):
        raise FileNotFoundError('A required smoke support input is missing.')
    names = [path.relative_to(HERE).as_posix() for path in files]
    if len({name.casefold() for name in names}) != len(names):
        raise ValueError('Smoke support paths differ only by case.')
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    temp = OUTPUT.with_name(OUTPUT.name + '.tmp')
    with zipfile.ZipFile(temp, 'w', zipfile.ZIP_DEFLATED, allowZip64=False) as archive:
        for name, path in sorted(zip(names, files)):
            info = zipfile.ZipInfo(name, (2020, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, path.read_bytes())
        name='shared/Smoke.zip'
        names.append(name)
        info=zipfile.ZipInfo(name,(2020,1,1,0,0,0))
        archive.writestr(info,shared,compress_type=zipfile.ZIP_DEFLATED)
    try:
        with zipfile.ZipFile(temp) as archive:
            if archive.testzip() is not None or set(archive.namelist()) != set(names):
                raise ValueError('Smoke support package is incomplete or corrupt.')
        os.replace(temp, OUTPUT)
    finally:
        if temp.exists():
            temp.unlink()
    print('SMOKE_PRIVATE_SUPPORT_PACKAGED', len(names), OUTPUT.stat().st_size)


if __name__ == '__main__':
    build()
