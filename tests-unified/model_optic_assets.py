"""Test-only BF2 BundledMesh reader. Never copies original assets to the repository."""
import re
import struct
import zipfile
from pathlib import Path


def meshes(mod):
    seen=set()
    lines=[line for file in ('ServerArchives.con','ClientArchives.con')
           for line in (mod/file).read_text('latin1').splitlines()]
    for line in lines:
        mount=re.match(r'(?i)^\s*filemanager.mountarchive\s+(.*?)\s+objects\s*$',line)
        if not mount:
            continue
        file=mount[1].replace('\\','/')
        path=mod.parent/file[5:] if file.lower().startswith('mods/') else mod/file
        if not path.is_file():
            continue
        with zipfile.ZipFile(path) as archive:
            for item in archive.namelist():
                key=item.lower().replace('\\','/')
                if not key.endswith('.bundledmesh') or 'handheld' not in key or key in seen:
                    continue
                seen.add(key)
                yield Path(key).stem,archive.read(item)


def layers(data,opaque=False):
    def u(at):
        return struct.unpack_from('<I',data,at)[0]
    version=u(4)
    groups=u(21)
    if not 1<=groups<=32:
        return
    lods=struct.unpack_from('<%dI'%groups,data,25)
    pos=25+4*groups
    pos+=4+8*u(pos)
    _,stride,nv=struct.unpack_from('<3I',data,pos)
    if stride!=48:
        return
    vb=pos+12
    ib=vb+stride*nv+4
    ni=u(ib-4)
    pos=ib+4+2*ni+sum(lods)*(28+12*(version<=6))
    def next_u():
        nonlocal pos
        n=u(pos)
        pos+=4
        return n
    def string():
        nonlocal pos
        n=next_u()
        pos+=n
        return data[pos-n:pos].strip(b'\0')
    for lod in range(lods[0]):
        blobs=[]
        count=next_u()
        if count>128:
            return
        for slot in range(count):
            alpha=next_u()
            string()
            technique=string()
            for _ in range(next_u()):
                string()
            start,first,n,vertices,_,_=struct.unpack_from('<6I',data,pos)
            pos+=24
            if alpha or opaque:
                if start+vertices>nv or first+n>ni or n%3:
                    raise ValueError('invalid material range')
                blobs.append((slot,alpha,technique,data[vb+48*start:vb+48*(start+vertices)],data[ib+2*first:ib+2*(first+n)]))
        yield lod,count,blobs


def prepare(mod,dest):
    # Labels are ground truth for regression only, never sent into the classifier.
    positive={'bf4_ak12_pkas'}|{'bf4_m16a4_'+a+b for a in ('acog','m145','reflex') for b in ('','_s')}
    negative={'bf4_scarh_m26_ironsight','bf4_m26_scarh_ironsight','bf4_m16a4','bf4_ak12',
              'usrif_m16a2ironugl','kni_knife','usrif_m24'}
    # R174 F7 range checks (base vertex, vertices, first index, primitive count).
    draws={'m24_pro':(1,19172,53,50412,52),'bocw_xm4_holoscout':(1,80917,16,206565,12),
           'bf4_g18_delta':(0,4396,50,15204,48),'bf4_m16a4_m145':(1,18011,43,51081,60)}
    draws['mw_scare']=(0,69196,119,210846,128)
    required=positive|negative|{'mw_scarse'}|set(draws)
    found=set()
    with (dest/'models.bin').open('wb') as out:
        for name,data in meshes(mod):
            if name not in required:
                continue
            for lod,count,parts in layers(data):
                if name in draws and lod==draws[name][0]:
                    found.add(name)
                    with (dest/(name+'.bin')).open('wb') as test:
                        test.write(struct.pack('<6I',*draws[name],len(parts)))
                        for slot,alpha,_,v,i in parts:
                            test.write(struct.pack('<4I',slot,alpha,len(v)//48,len(i)//6))
                            test.write(v+i)
                if name in draws and name not in positive:
                    continue
                role=3 if name in positive and lod==1 else 1 if name=='mw_scarse' and lod==1 else 0 if name in negative else 4
                if role!=4:
                    found.add(name)
                glass=[slot for slot,_,tech,_,_ in parts if tech.lower()==b'alphaenvmap']
                if role==3 and len(glass)!=1:
                    raise ValueError((name,glass))
                out.write(struct.pack('<6I',role,lod,count,len(parts),glass[0] if role==3 else 0,len(name)))
                out.write(name.encode('ascii'))
                for slot,alpha,_,v,i in parts:
                    out.write(struct.pack('<4I',slot,alpha,len(v)//48,len(i)//6))
                    out.write(v+i)
    if found!=required:
        raise ValueError(sorted(required-found))

def write_opaque(mod,dest):
    with (dest/'opaque.bin').open('wb') as out:
        for name,data in meshes(mod):
            for lod,count,parts in layers(data,opaque=True):
                stripped=any(a for _,a,*_ in parts)
                if stripped and name not in ('mw_scarse','bf4_ak12_pkas','bf4_m16a4_acog','bf4_m16a4_m145'):
                    continue
                full_reticle=name=='mw_scarse' and stripped and lod==1
                if not full_reticle:
                    parts=[item for item in parts if item[1]==0]
                if not parts or len(parts)>128 or sum(len(v)//48+len(i)//6 for _,_,_,v,i in parts)>100000:
                    continue
                out.write(struct.pack('<4I',lod,len(parts),2 if full_reticle else int(stripped),len(name)))
                out.write(name.encode('ascii'))
                for _,alpha,_,v,i in parts:
                    out.write(struct.pack('<3I',len(v)//48,len(i)//6,alpha))
                    out.write(v+i)


def prepare_aatw(archive,dest):
    # First-person F7 tuples. Asset names are confined to the test inputs.
    cases={'usrif_m4eotech':(0,32851,8,90708,6),'insrg_sig552_okp':(0,14461,367,38670,476),
           'insrg_nagantzf':(1,29031,217,108327,396)}
    with zipfile.ZipFile(archive) as src:
        for name,draw in cases.items():
            mesh=src.read(f'weapons/handheld/{name}/Meshes/{name}.bundledmesh')
            lod,_,parts=next(x for x in layers(mesh) if x[0]==draw[0])
            with (dest/(name+'.bin')).open('wb') as test:
                test.write(struct.pack('<6I',*draw,len(parts)))
                for slot,alpha,_,v,i in parts:
                    test.write(struct.pack('<4I',slot,alpha,len(v)//48,len(i)//6))
                    test.write(v+i)


def prepare_feedback(folder,mod,dest):
    # 20261221 F7 asset replay only. No paths or draw tuples in runtime code.
    import json
    captures=sorted(folder.glob('20261221-*pid*-*/summary.json'))
    cases=[('bf4_m249_eotech',1,1),('mw_hk416',0,1),('mw_hk416',0,1),
           ('rif_mcx_multi',0,0),('rif_mcx_multi',0,1),('bf4_scarh_m26_coyote',0,0),
           ('usrif_mk47',0,0),('bfh_aks_74u',0,0),('mr_bf5m1a1',1,0),('mr_mp5a5',1,1),
           ('mr_akm',1,1),('mr_uzis',1,0)]
    names={name for name,_,_ in cases}
    assets={n:b for n,b in meshes(mod) if n in names}
    with zipfile.ZipFile(mod.parent/'cnd/content/wep_c.zip') as z:
        for item in z.namelist():
            if item.lower().endswith('.bundledmesh') and Path(item).stem.lower() in names:
                assets[Path(item).stem.lower()]=z.read(item)
    with (dest/'feedback.bin').open('wb') as out:
        for i,(name,lod,order) in enumerate(cases):
            j=json.loads(captures[i].read_text())
            if j['pid']!=(19308 if i<8 else 14760):
                raise ValueError('Expected the December 21 reference batch')
            d=[x for x in j['draws'] if x['alphaBlend'] and x['projectionConstantsMatch']
               and x['material']['technique']][order]
            _,base,_,nv,start,nf=d['tuple']
            _,_,parts=next(x for x in layers(assets[name]) if x[0]==lod)
            if not any((len(v)//48,len(ix)//6)==(nv,nf) for _,_,_,v,ix in parts):
                raise ValueError((name,nv,nf))
            ps=(captures[i].parent/f"draw-{d['ordinal']}-ps.bin").read_bytes()
            out.write(struct.pack('<6I',i+1,lod,nv,nf,len(parts),len(ps)))
            out.write(ps)
            for slot,alpha,_,v,ix in parts:
                out.write(struct.pack('<4I',slot,alpha,len(v)//48,len(ix)//6))
                out.write(v+ix)


def prepare_conflict(mod,dest):
    # PID 40192 F6/F7. Only tests know the weapon names or draw ranges.
    cases={'rif_m4a1sop':(0,51369,56,136068,52),
           'rif_m1aebr':(1,94216,105,241761,176),
           'rif_m1aebrs':(1,95105,105,245775,176)}
    for name,data in meshes(mod):
        if name not in cases:
            continue
        draw=cases.pop(name)
        _,_,parts=next(x for x in layers(data) if x[0]==draw[0])
        with (dest/(name+'.bin')).open('wb') as test:
            test.write(struct.pack('<6I',*draw,len(parts)))
            for slot,alpha,_,v,i in parts:
                test.write(struct.pack('<4I',slot,alpha,len(v)//48,len(i)//6))
                test.write(v+i)
    if cases:
        raise ValueError(sorted(cases))


def prepare_panes(archive,dest):
    # R179 captures, in draw order. Only fixtures know the archive names.
    cases={'aimpoint2':(0,1970,34,4470,32),'uslmg_m249saw_elcan':(1,20798,150,52200,70),
           'xm8c_eotech':(1,15770,32,37905,30),'rurif_ak74u_pk-a':(1,11413,18,24636,16),
           'compm2':(0,0,2471,0,1657)}
    with zipfile.ZipFile(archive) as src:
        paths={Path(n).stem.lower():n for n in src.namelist() if n.lower().endswith('.bundledmesh')}
        for name,draw in cases.items():
            _,_,parts=next(x for x in layers(src.read(paths[name]),True) if x[0]==draw[0])
            with (dest/(name+'.bin')).open('wb') as test:
                test.write(struct.pack('<6I',*draw,len(parts)))
                for slot,alpha,_,v,i in parts:
                    test.write(struct.pack('<4I',slot,alpha,len(v)//48,len(i)//6))
                    test.write(v+i)


def prepare_windows(folder,dest):
    # F7 PID 7828: use source LOD data plus the observed range of each
    # selected draw. Names and numbers are test inputs only.
    windows=[
        ('US','usrif_sig_spear',1,11,155170,396345),
        ('US','m6ic_dm',0,18,121083,175686),
        ('US','yun_cod16m4a1',1,7,115484,348426),
        ('US','apc9r2_mwmv',0,8,78907,193929),
        ('RU','rurif_aks47a6',0,26,108740,266076),
        ('CN','ch_qbz191sq',1,6,85010,393276),
        ('CN','ch_qjs201qmk',1,7,95040,237171)]
    with (dest/'windows.bin').open('wb') as out:
        for nation,name,level,slot,base,start in windows:
            with zipfile.ZipFile(folder/(nation+'_Weapons.zip')) as z:
                path=next(n for n in z.namelist() if n.lower().endswith('/'+name+'.bundledmesh'))
                _,count,parts=next(q for q in layers(z.read(path),True) if q[0]==level)
                assert count==len(parts)
                out.write(struct.pack('<5I',level,count,slot,base,start))
                for _,alpha,_,v,i in parts:
                    out.write(struct.pack('<3I',alpha,len(v)//48,len(i)//6))
                    out.write(v+i)
