from __future__ import annotations
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import tempfile

import pefile


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def b64(data: bytes) -> str:
    return base64.b64encode(data).decode('ascii')


def load_json(path: Path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def reconstruct_catalog_image(catalog, baseline: bytes) -> bytes:
    if len(baseline) != catalog['BaselineLength']:
        raise ValueError('catalog baseline length differs from frozen baseline')
    if sha(baseline) != catalog['BaselineSHA256'].lower():
        raise ValueError('catalog baseline SHA differs from frozen baseline')
    tail = base64.b64decode(catalog['Append'], validate=True)
    image = bytearray(baseline + tail)
    last_end = 0
    for edit in sorted(catalog['Edits'], key=lambda item: item['Offset']):
        offset = edit['Offset']
        before = base64.b64decode(edit['Before'], validate=True)
        after = base64.b64decode(edit['After'], validate=True)
        if len(before) != len(after) or offset < last_end or offset < 0 or offset > len(baseline) - len(before):
            raise ValueError('old catalog contains an invalid or overlapping edit')
        if bytes(image[offset:offset + len(before)]) != before:
            raise ValueError('old catalog edit no longer matches its declared baseline Before bytes')
        image[offset:offset + len(after)] = after
        last_end = offset + len(before)
    if sha(image) != catalog['TemplateSHA256'].lower():
        raise ValueError('old catalog cannot reproduce its own recorded template identity')
    return bytes(image)


def _actual_matches(image: bytes, row) -> bool:
    offset = row['Offset']
    before = bytes.fromhex(row['Before'])
    after = bytes.fromhex(row['After'])
    return (0 <= offset <= len(image) - len(before) and
            len(before) == len(after) and
            (image[offset:offset + len(before)] == before or image[offset:offset + len(after)] == after))


def reconcile(catalog, metadata, baseline: bytes, image: bytes, abi, contracts_path: Path, definition_path: Path):
    # Prove the old input is internally coherent before using it as a source of
    # preserved feature metadata. A fresh runtime.json is the frozen PE identity.
    reconstruct_catalog_image(catalog, baseline)
    if sha(baseline) != metadata['baseline_sha256'].lower():
        raise ValueError('runtime metadata baseline identity differs from the frozen baseline')
    actual_sha = sha(image)
    if actual_sha != metadata['template_sha256'].lower():
        raise ValueError('runtime metadata does not describe the frozen native image')
    if len(image) < len(baseline):
        raise ValueError('frozen native image is shorter than its baseline')
    if catalog['ChecksumOffset'] != metadata['checksum_offset']:
        raise ValueError('baseline checksum offset differs between catalog and native metadata')

    pe = pefile.PE(data=image, fast_load=False)
    if pe.FILE_HEADER.Machine != 0x14c or pe.OPTIONAL_HEADER.Magic != 0x10b:
        raise ValueError('frozen native image is not x86 PE32')
    if int(pe.FILE_HEADER.NumberOfSections) != len(pe.sections) or not pe.sections:
        raise ValueError('frozen native PE section table is malformed')
    for section in pe.sections:
        start = int(section.PointerToRawData)
        size = int(section.SizeOfRawData)
        if size and (start < 0 or start > len(image) - size):
            raise ValueError('frozen native section raw range exceeds the image')

    abi_version = abi['ConfigVersion']
    config_offset = metadata['config_offset']
    if type(config_offset) is not int or config_offset < 0 or config_offset + abi['ConfigBytes'] > len(image):
        raise ValueError('frozen native configuration range is invalid')
    if abi_version != catalog['ConfigVersion'] or abi_version != metadata['aiSettingsQuery']['configVersion']:
        raise ValueError('catalog/runtime/settings ABI versions do not agree')
    if abi['ConfigBytes'] != metadata['aiSettingsQuery']['configBytes']:
        raise ValueError('catalog/runtime/settings ABI byte lengths do not agree')

    # Require the known HUD-owned artifact reservation to be canonical and the
    # error-wrapper reservation to remain the reviewed, unused 449-byte slot.
    image_base = int(pe.OPTIONAL_HEADER.ImageBase)
    exports = metadata['exports']
    artifact_rva = exports['HudProductArtifacts'] - image_base
    artifact_raw = pe.get_offset_from_rva(artifact_rva)
    canonical_artifact = struct.pack('<5I', 0x31414448, 1, 84, 0, 0) + bytes(64)
    if image[artifact_raw:artifact_raw + 84] != canonical_artifact:
        raise ValueError('frozen HUD artifact slot is not the canonical empty 84-byte reservation')
    wrapper_rva = exports['NativeErrorWrapperReserve'] - image_base
    wrapper_raw = pe.get_offset_from_rva(wrapper_rva)
    if image[wrapper_raw:wrapper_raw + 449] != bytes([0x90]) * 449:
        raise ValueError('frozen native error-wrapper reservation is not the reviewed 449-byte NOP slot')

    metadata_rows = metadata['conditional']
    metadata_by_key = {}
    for row in metadata_rows:
        key = (row['Group'], row['Offset'])
        if key in metadata_by_key:
            raise ValueError('runtime metadata has duplicate native conditional key: ' + repr(key))
        if len(bytes.fromhex(row['Before'])) != len(bytes.fromhex(row['After'])):
            raise ValueError('runtime metadata conditional lengths disagree: ' + repr(key))
        if not _actual_matches(image, row):
            raise ValueError('runtime metadata conditional bytes do not match the frozen PE: ' + repr(key))
        metadata_by_key[key] = row

    old_rows = catalog['Conditional']
    result_rows = []
    seen = set()
    replaced = []
    relocated = []
    retained = []
    consumed = set()
    for old in old_rows:
        key = (old['Group'], old['Offset'])
        if key in seen:
            raise ValueError('old catalog has duplicate native conditional key: ' + repr(key))
        seen.add(key)
        current = metadata_by_key.get(key)
        if current is not None:
            if old != current:
                replaced.append({'group': old['Group'], 'offset': old['Offset'],
                                 'oldAfter': old['After'], 'newAfter': current['After']})
            result_rows.append(current)
            consumed.add(key)
            continue
        if _actual_matches(image, old):
            result_rows.append(old)
            retained.append(key)
            continue
        # Remove only an exact old row whose source/target bytes now appear at
        # one unique new offset in this frozen runtime's generated metadata.
        matches = [row for row in metadata_rows
                   if row['Group'] == old['Group'] and row['Before'] == old['Before']
                   and row['After'] == old['After'] and row['Offset'] != old['Offset']]
        if len(matches) != 1:
            raise ValueError('unexplained stale catalog conditional; refusing to drop or rewrite it: ' + repr(key))
        relocated.append({'group': old['Group'], 'oldOffset': old['Offset'], 'newOffset': matches[0]['Offset']})

    added = []
    for row in metadata_rows:
        key = (row['Group'], row['Offset'])
        if key not in consumed:
            result_rows.append(row)
            added.append(key)
    for row in result_rows:
        if not _actual_matches(image, row):
            raise ValueError('reconciled conditional is not applicable to either declared state: ' + repr((row['Group'], row['Offset'])))

    result = dict(catalog)
    result['Conditional'] = result_rows
    result['ConfigVersion'] = abi_version
    result['ConfigOffset'] = config_offset

    # Preserve every existing accepted owner pattern. Add only exact bytes from
    # the frozen baseline, current image, and generated conditional pairs.
    owners = result['OwnedSites']
    by_group_offset = {(row['Group'], row['Offset'], row['Length']): row for row in owners}
    for row in result_rows:
        if (row['Group'], row['Offset']) not in metadata_by_key:
            # Host-derived and custom integration gates already carry their
            # own contract, including declared shared-site aliases.
            continue
        offset = row['Offset']
        before = bytes.fromhex(row['Before'])
        after = bytes.fromhex(row['After'])
        if offset >= len(baseline):
            continue
        containing = [site for site in owners if
                      site['Offset'] <= offset and offset + len(before) <= site['Offset'] + site['Length']]
        if containing:
            continue
        overlaps = [site for site in owners if max(offset, site['Offset']) < min(offset + len(before), site['Offset'] + site['Length'])]
        if overlaps:
            raise ValueError('new conditional overlaps an unrelated owned site: ' + repr((row['Group'], offset)))
        site = {'Group': row['Group'], 'Offset': offset, 'Length': len(before), 'Patterns': []}
        owners.append(site)
        by_group_offset[(site['Group'], site['Offset'], site['Length'])] = site

    conditional_by_site = {}
    for row in result_rows:
        conditional_by_site.setdefault((row['Offset'], len(bytes.fromhex(row['Before']))), []).append(row)
    for site in owners:
        offset, length = site['Offset'], site['Length']
        if offset < 0 or length <= 0 or offset > len(baseline) - length:
            raise ValueError('owned site is outside the frozen baseline')
        patterns = site.setdefault('Patterns', [])
        for pattern in patterns:
            decoded = base64.b64decode(pattern, validate=True)
            if len(decoded) != length:
                raise ValueError('owned-site pattern length mismatch at ' + str(offset))
        additions = [baseline[offset:offset + length], image[offset:offset + length]]
        for row in conditional_by_site.get((offset, length), []):
            additions.extend((bytes.fromhex(row['Before']), bytes.fromhex(row['After'])))
        known = set(patterns)
        for raw in additions:
            encoded = b64(raw)
            if encoded not in known:
                patterns.append(encoded)
                known.add(encoded)
        current = image[offset:offset + length]
        if not any(base64.b64decode(pattern, validate=True) == current for pattern in patterns):
            raise ValueError('frozen native bytes are not covered by an exact owned-site pattern at ' + str(offset))

    edits = []
    i = 0
    while i < len(baseline):
        if baseline[i] == image[i]:
            i += 1
            continue
        start = i
        while i < len(baseline) and baseline[i] != image[i]:
            i += 1
        edits.append({'Offset': start, 'Before': b64(baseline[start:i]), 'After': b64(image[start:i])})
    result['Edits'] = edits
    result['Append'] = b64(image[len(baseline):])
    result['TemplateSHA256'] = actual_sha

    # Keep the existing feature/ownership contract intact and prove the new
    # packed representation is structurally encodable before touching disk.
    from verify_feature_contracts import validate as validate_contracts
    contracts = load_json(contracts_path)
    definition = load_json(definition_path)
    contracts = dict(contracts)
    host_only = definition.get('HostOnlyModules', [])
    contracts['FeatureIds'] = [module['Id'] for module in result['Modules']] + [module['Id'] for module in host_only]
    append_sites = [dict(Group=row['Group'], Offset=row['Offset'], Length=len(bytes.fromhex(row['Before'])))
                    for row in result_rows if row['Offset'] >= catalog['BaselineLength']]
    for patch in definition.get('HostStaticPatches', []):
        current = dict(patch)
        if current['Group'] == 'fullscreen-native-error':
            # integrate.py regenerates this relocation row from the frozen PE.
            continue
        if current['Group'] == 'first-person-transition':
            address = metadata['exports'].get('NativeFirstPersonTransitionMode')
            if type(address) is not int:
                raise ValueError('native first-person transition export is missing')
            rva = address - image_base
            current['Offset'] = pe.get_offset_from_rva(rva)
            current['Before'] = '00000000'
            current['After'] = '01000000'
        if current['Offset'] >= catalog['BaselineLength']:
            append_sites.append(dict(Group=current['Group'], Offset=current['Offset'],
                                     Length=len(bytes.fromhex(current['Before']))))
    contracts['AppendToggleSites'] = append_sites
    report = validate_contracts(result, contracts)
    rebuilt = reconstruct_catalog_image(result, baseline)
    if rebuilt != image:
        raise ValueError('rebased catalog does not reconstruct the exact frozen native image')

    return result, {
        'status': 'PASS_FROZEN_CATALOG_REBASE',
        'oldCatalogTemplateSHA256': catalog['TemplateSHA256'],
        'frozenTemplateSHA256': actual_sha,
        'replacedConditionals': replaced,
        'relocatedOldConditionalsRemoved': relocated,
        'newMetadataConditionalsAdded': [{'group': g, 'offset': o} for g, o in added],
        'retainedExternalConditionals': len(retained),
        'conditionals': len(result_rows),
        'ownedSites': len(owners),
        'edits': len(edits),
        'peSectionCount': int(pe.FILE_HEADER.NumberOfSections),
        'peSizeOfImage': int(pe.OPTIONAL_HEADER.SizeOfImage),
        'hudConfigOffset': config_offset,
        'hudArtifactRva': artifact_rva,
        'nativeWrapperReserveRva': wrapper_rva,
        'featureContract': report,
        'appendToggleContractRows': len(append_sites),
        'scope': 'catalog metadata rebase only; no native code changed'
    }, contracts


def run(work: Path, write: bool):
    work = work.resolve()
    source = work / 'bf2-native'
    artifacts = work / 'artifacts/bf2-native-v440'
    sys.path.insert(0, str(source))
    from catalog_codec import read_catalog, encode_catalog
    catalog_path = artifacts / 'features.json.gz'
    catalog = read_catalog(catalog_path)
    metadata = load_json(artifacts / 'runtime.json')
    baseline = (artifacts / 'baseline.exe').read_bytes()
    image = (artifacts / 'runtime-template.exe').read_bytes()
    abi = load_json(source / 'native-config-generated.json')
    contracts_path = source / 'feature-contracts.json'
    result, report, contract_result = reconcile(catalog, metadata, baseline, image, abi, contracts_path,
                                                source / 'current-catalog-definition.json')
    report['newCatalogTemplateSHA256'] = result['TemplateSHA256']
    if write:
        encoded = encode_catalog(result)
        temp = catalog_path.with_name(catalog_path.name + '.frozen-rebase.tmp')
        temp.write_bytes(encoded)
        contract_temp = contracts_path.with_name(contracts_path.name + '.frozen-rebase.tmp')
        contract_temp.write_text(json.dumps(contract_result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        os.replace(temp, catalog_path)
        os.replace(contract_temp, contracts_path)
        check = read_catalog(catalog_path)
        if check['TemplateSHA256'] != sha(image) or reconstruct_catalog_image(check, baseline) != image:
            raise AssertionError('catalog rebase readback differs from frozen image')
        report['written'] = True
        report['catalogBytes'] = len(encoded)
    else:
        report['written'] = False
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--write', action='store_true', help='write only features.json.gz after all checks pass')
    args = parser.parse_args()
    run(args.work, args.write)
