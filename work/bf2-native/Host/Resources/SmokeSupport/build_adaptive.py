"""Build reviewable per-effect smoke overlay. Never writes the input archive."""
from __future__ import annotations
import argparse, json, math, pathlib, re, sys, zipfile
import effect_discovery, effect_ranges, scalable_mesh, smoke_filter

ROOT = pathlib.Path(__file__).resolve().parent
from size_policy import estimate_effect

DECL = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.activeSafe[ \t]+EffectBundle[ \t]+([^\s]+)[ \t]*(?=\r?$)')
NEXT = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(?:create|activeSafe)[ \t]+')
COLLISION = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(?:collisionMesh|setCollisionMesh|hasCollisionPhysics)[ \t]+')
TTL = re.compile(rb'(?im)^([ \t]*ObjectTemplate\.timeToLive[ \t]+)CRD_NONE/-1/0/0[ \t]*(?=\r?$)')


def fixed_effect_duration(effect):
    """Return an explicitly authored, finite, positive fixed effect TTL.

    An absent/negative TTL may inherit a parent or be adjusted at runtime;
    a single particle's lifespan cannot prove the overall effect duration.
    Other distributions and multiple declarations stay unknown.
    """
    values = effect.get('effect_ttl', [])
    if len(values) != 1:
        return None, 'effect TTL missing or multiply declared'
    pieces = values[0].strip().split('/')
    if len(pieces) != 4 or pieces[0].casefold() != 'crd_none':
        return None, 'effect TTL is not an explicit fixed distribution'
    try:
        seconds, extra_a, extra_b = (float(x) for x in pieces[1:])
    except (ValueError, OverflowError):
        return None, 'effect TTL has invalid parameters'
    if not all(math.isfinite(x) for x in (seconds, extra_a, extra_b)) or seconds <= 0 or extra_a != 0 or extra_b != 0:
        return None, 'effect TTL is nonpositive, unbounded, or otherwise ambiguous'
    return seconds, 'explicit fixed effect TTL; runtime override not observed'


def duration(effect, index):
    """Estimate end time only for complete, unambiguous, nonlooping particle layers."""
    ends = []
    for child in effect['children']:
        definitions = index.get(child['name'].casefold(), [])
        kinds = {d['type'].casefold() for d in definitions}
        if kinds and kinds <= {'sound'}:
            continue
        if len(definitions) != 1 or kinds != {'spriteparticlesystem'}:
            return None, 'child type or definition is missing/ambiguous/nested: ' + child['name']
        props = {}
        for p in definitions[0]['props']:
            name = p['key'].casefold()
            if name in props:
                return None, 'duplicate particle property: ' + child['name'] + '/' + name
            props[name] = p['value']
        fields = ('emittime','emitdelay','islooping','timetolive','randomtimetolive')
        try:
            vals = {f: float(props[f]) for f in fields}
        except (KeyError, ValueError, OverflowError):
            return None, 'missing or nonnumeric timing: ' + child['name']
        if not all(math.isfinite(v) and v >= 0 for v in vals.values()) or vals['islooping'] != 0:
            return None, 'looping or invalid timing: ' + child['name']
        # Zero emitTime together with positive frequency may continuously
        # produce particles; a single particle TTL is not the smoke lifetime.
        # Retain zero-frequency bursts only when the frequency is explicit.
        if vals['emittime'] == 0:
            try:
                frequency = float(props['emitfrequency'])
            except (KeyError, ValueError, OverflowError):
                return None, 'zero emitTime with unknown frequency: ' + child['name']
            if not math.isfinite(frequency) or frequency < 0:
                return None, 'zero emitTime with invalid frequency: ' + child['name']
            if frequency > 0:
                return None, 'zero emitTime with positive frequency; total duration unknown: ' + child['name']
        ends.append(vals['emittime'] + vals['emitdelay'] + vals['timetolive'] + vals['randomtimetolive'])
    if not ends:
        return None, 'no supported particle layers'
    return max(ends), 'estimated from authored emitter times, not observed lifetime'


def patch_effect(data, name, stem, computed_ttl):
    matches = [m for m in DECL.finditer(data) if m.group(1).decode('ascii').casefold() == name.casefold()]
    if len(matches) != 1:
        raise ValueError('expected one unique activeSafe effect declaration')
    m = matches[0]
    following = NEXT.search(data, m.end())
    end = following.start() if following else len(data)
    segment = data[m.start():end]
    if COLLISION.search(segment) or b'bf2oe_sm_' in segment.lower() or b'bf2oe_smoke_' in segment.lower():
        raise ValueError('existing collision or smoke candidate in effect')
    eol = b'\r\n' if b'\r\n' in data else b'\n'
    ttl_matches = list(TTL.finditer(segment))
    if len(ttl_matches) > 1:
        raise ValueError('duplicate negative effect TTL')
    # A parented EffectBundle with TTL=-1 may live as long as its parent.
    # Emitter particle age is not a safe substitute for effect lifetime.
    # Preserve all authored TTL fields exactly, regardless of estimated age.
    active = DECL.search(segment)
    addition = (eol + b'run /Objects/BF2OE_Smoke/' + stem.encode() + b'/init.con' + eol +
        b'ObjectTemplate.activeSafe EffectBundle ' + name.encode() + eol +
        b'ObjectTemplate.collisionMesh ' + stem.encode() + eol + b'ObjectTemplate.hasCollisionPhysics 1')
    segment = segment[:active.end()] + addition + segment[active.end():]
    return data[:m.start()] + segment + data[end:], False


def build(archive, output, namespace, chosen=None, all_matches=False, *,
          optional_effects=(), mesh_cache=None,
          min_duration=smoke_filter.MIN_DURATION, max_duration=smoke_filter.MAX_DURATION,
          min_axis_size=smoke_filter.MIN_AXIS_SIZE):
    archive, output = pathlib.Path(archive), pathlib.Path(output)
    if archive.resolve() == output.resolve():
        raise ValueError('output must not overwrite input')
    if output.exists():
        raise ValueError('output already exists; choose a new name')
    if not re.fullmatch(r'[A-Za-z0-9_]{1,14}', namespace):
        raise ValueError('namespace must be 1-14 ASCII letters, digits, or underscore')
    if bool(chosen) == bool(all_matches):
        raise ValueError('select --all-matches or at least one --effect')
    thresholds={'min_duration':min_duration,'max_duration':max_duration,
                'min_axis_size':min_axis_size}
    # Validate even when the archive has no smoke effects.
    smoke_filter.classify('', None, None, **thresholds)
    requested={x.casefold() for x in chosen or []}
    with zipfile.ZipFile(archive) as source:
        entry_counts={}
        for n in source.namelist():
            entry_counts[n.casefold()] = entry_counts.get(n.casefold(), 0) + 1
        entries=set(entry_counts)
        discoveries=effect_discovery.discover(source, requested)
        blocks=effect_ranges.blocks(source)
        reports=effect_ranges.report_blocks(blocks, requested)
        index={}
        for b in blocks:
            index.setdefault(b['name'].casefold(), []).append(b)
        rmap={(x['path'].casefold(),x['effect'].casefold()):x for x in reports}
        available={x['effect'].casefold() for x in discoveries}
        missing=requested-available-{name.casefold() for name in optional_effects}
        if missing:
            raise ValueError('requested effects not found: ' + ', '.join(sorted(missing)))
        # Duplicate active declarations across files are ambiguous, not silently deduped.
        active_counts={}
        for x in discoveries:
            if x['kind'].casefold() == 'activesafe':
                k=x['effect'].casefold()
                active_counts[k]=active_counts.get(k,0)+1
        prepared, assets, skipped, ordinal = {}, {}, [], 0
        selected=[x for x in discoveries if all_matches or x['effect'].casefold() in requested]
        for item in selected:
            key=item['effect'].casefold()
            if entry_counts[item['path'].casefold()] != 1:
                skipped.append({**item,'reason':'ambiguous case-insensitive source path; no entry selected'})
                continue
            if item['kind'].casefold() != 'activesafe':
                skipped.append({**item,'reason':'create-only declaration; companion tweak required'})
                continue
            if active_counts[key] != 1 or item['status'].startswith('conflict'):
                skipped.append({**item,'reason':'duplicate or existing collision fields'})
                continue
            effect=rmap.get((item['path'].casefold(),key))
            if effect is None:
                skipped.append({**item,'reason':'effect parameters unavailable or ambiguous'})
                continue
            estimate=estimate_effect(effect)
            if estimate.get('status') != 'estimated' or not estimate.get('half_extents'):
                skipped.append({**item,'reason':'size not estimated','estimate':estimate})
                continue
            half=[float(x) for x in estimate['half_extents']]
            center=estimate['center']
            if len(half)!=3 or not all(math.isfinite(x) and 0.01 <= x <= 100 for x in half):
                skipped.append({**item,'reason':'invalid mesh dimensions','estimate':estimate})
                continue
            ttl, ttl_note = duration(effect,index)
            effect_ttl, effect_ttl_note = fixed_effect_duration(effect)
            # The user chose a particle-based estimate. A known, positive
            # authored effect TTL is an additional constraint: e.g. a 60s
            # effect is not eligible merely because each particle lasts 7s.
            filter_result = smoke_filter.classify(item['effect'], half, ttl, **thresholds)
            filter_result['effect_ttl_seconds'] = effect_ttl
            filter_result['effect_ttl_note'] = effect_ttl_note
            if effect_ttl is not None:
                effect_check = smoke_filter.classify(item['effect'], half, effect_ttl, **thresholds)
                filter_result['effect_ttl_status'] = effect_check['checks']['duration']
                if effect_check['checks']['duration'] == 'fail':
                    filter_result['decision'] = 'exclude'
                    filter_result['failed'].append('effect_ttl')
            else:
                filter_result['effect_ttl_status'] = 'unknown; particle timing is only an estimate'
            if filter_result['decision'] != 'include':
                skipped.append({**item,'reason':'filter '+filter_result['decision'],
                    'filter':filter_result,'ttl_note':ttl_note,'effect_ttl_note':effect_ttl_note,'estimate':estimate})
                continue
            ordinal += 1
            stem='bf2oe_sm_' + namespace.lower() + '_' + str(ordinal).zfill(4)
            directory='BF2OE_Smoke/'+stem+'/'
            script=directory+'init.con'
            mesh=directory+'Meshes/'+stem+'.collisionmesh'
            if script.casefold() in entries or mesh.casefold() in entries:
                skipped.append({**item,'reason':'candidate asset path already exists'})
                continue
            original=source.read(item['path'])
            current=prepared.get(item['path'],{}).get('patched',original)
            try:
                patched, changed_ttl=patch_effect(current,item['effect'],stem,ttl)
                geometry=scalable_mesh.generate_bytes(half,scratch_root=ROOT/'scratch',cache=mesh_cache,center=center)
            except (ValueError, OverflowError) as exc:
                skipped.append({**item,'reason':'unsupported candidate: '+str(exc),'estimate':estimate})
                continue
            record=prepared.setdefault(item['path'],{'original':original,'effects':[]})
            record['patched']=patched
            record['effects'].append({'effect':item['effect'],'half_extents':half,'center':center,'estimate':estimate,
              'ttl_estimate':ttl,'ttl_changed':changed_ttl,'ttl_note':ttl_note + '; original effect TTL retained, estimate is informational only',
              'effect_ttl':effect_ttl,'effect_ttl_note':effect_ttl_note,'filter':filter_result,'stem':stem})
            assets[script]=('rem Experimental smoke collision template\r\nCollisionManager.createTemplate '+stem+'\r\n').encode('ascii')
            assets[mesh]=geometry
        changes=[{'path':p,'effects':v['effects']} for p,v in prepared.items()]
        manifest={'schema':1,'source_name':archive.name,'namespace':namespace,'changes':changes,
            'assets':list(assets),'skipped':skipped,'status':'experimental, not gameplay validated',
            'selection':'name contains smoke; actual usage may differ',
            'sizing':'empirical estimate, not measured smoke bounds',
            'filter_policy':{'thresholds':thresholds,'exclude_name_rule':'wheel/track tokens or recognized smoke/dust/spray and ground-effect compounds',
                'unknown':'skip unknown particle timing; absent/nonpositive effect TTL reported as unknown','time':'particle estimate plus explicit positive fixed effect TTL constraint; runtime override remains unverified'},
            'lifetime_policy':'original effect TTL is unchanged; an unparented effect with TTL=-1 can end before independently living visible particles (possibly around 0.5 s); actual BF2 runtime must be tested'}
        if not changes:
            return manifest
        with zipfile.ZipFile(output,'x',zipfile.ZIP_DEFLATED) as dest:
            for path,data in prepared.items():
                dest.writestr('original/'+path,data['original'])
                dest.writestr('patched/'+path,data['patched'])
            for name,data in assets.items():
                dest.writestr('new/'+name,data)
            dest.writestr('manifest.json',json.dumps(manifest,ensure_ascii=False,indent=2))
        return manifest


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('archive',type=pathlib.Path)
    p.add_argument('output',type=pathlib.Path)
    p.add_argument('--namespace',required=True,help='unique identifier for the source archive; 1-14 ASCII letters/digits/_')
    p.add_argument('--min-duration',type=float,default=smoke_filter.MIN_DURATION,help='minimum estimated duration in seconds (exclusive; default 4)')
    p.add_argument('--max-duration',type=float,default=smoke_filter.MAX_DURATION,help='maximum estimated duration in seconds (inclusive; default 30)')
    p.add_argument('--min-axis-size',type=float,default=smoke_filter.MIN_AXIS_SIZE,help='minimum of full width, height and depth (inclusive; default 3)')
    s=p.add_mutually_exclusive_group(required=True)
    s.add_argument('--all-matches',action='store_true')
    s.add_argument('--effect',action='append')
    a=p.parse_args()
    result=build(a.archive,a.output,a.namespace,a.effect,a.all_matches,
        min_duration=a.min_duration,max_duration=a.max_duration,min_axis_size=a.min_axis_size)
    print(json.dumps(result,ensure_ascii=False,indent=2))
    if not result['changes']:
        raise SystemExit('No candidate generated; inspect skipped reasons above')

if __name__=='__main__': main()
