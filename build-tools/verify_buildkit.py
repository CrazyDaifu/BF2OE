"""Read-only verification for the active source tree."""
import json
import runpy
import sys

def main():
    if sys.flags.optimize:
        raise RuntimeError('Use normal Python, not -O/-OO.')
    from build import ART, SRC, BUILD_ROUND, BUILD_LABEL, PROGRAM_VERSION, check_current_sources
    from build import read_bundled_baseline, read_json, require_baseline_identity

    from verify_resource_pack import check as check_resources
    checks = check_current_sources()
    pack_revision = check_resources()
    service = SRC.parent / 'ai-service'
    ai = runpy.run_path(str(service / 'prepare_product_runtime.py'))
    ai['verified_inputs'](service)
    definition = read_json(SRC / 'current-catalog-definition.json')
    read_bundled_baseline(definition)
    local_baseline = ART / 'baseline.exe'
    has_baseline = local_baseline.exists()
    if has_baseline:
        require_baseline_identity(local_baseline.read_bytes(), definition)
    print(json.dumps({
        'status': 'CURRENT_SOURCE_INPUTS_VERIFIED',
        'version': PROGRAM_VERSION,
        'round': BUILD_ROUND,
        'buildLabel': BUILD_LABEL,
        'resourceRevision': pack_revision,
        'aiRuntimeHelpers': len(ai['RUNTIME_REQUIRED_SOURCES']),
        'sourceChecks': len(checks['checks']),
        'resourceAssets': checks['relations']['resourceAssets'],
        'stockBaselineSha256': definition['BaselineSHA256'],
        'existingBaselineChecked': has_baseline,
        'warnings': checks['warnings'],
    }, indent=2))


if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print('BUILD_KIT_VERIFICATION_FAILED: ' + str(error), file=sys.stderr)
        raise SystemExit(1)
