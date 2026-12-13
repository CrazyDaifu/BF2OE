"""Stage matching generated binding into a NEW source-only service closure.
No compiler, loader, game process, deployment, or command execution is invoked.
Call AFTER materialize_sources.py and produce_binding.py. Never use old helpers.
"""
from pathlib import Path
import argparse, hashlib, json, shutil
from produce_binding import header, SCHEMA
HERE=Path(__file__).resolve().parent

def stage(closure, generated):
    closure,generated=Path(closure),Path(generated)
    owner=closure/'ai-bridge-owner-20261024'
    controller=closure/'ai-joint-snapshot-20261024'
    if not (owner/'owner_main.cpp').is_file() or not (controller/'product_live_adapter.py').is_file():
        raise ValueError('materialize current service overlay first')
    raw=(generated/'live_binding.json').read_bytes(); metadata=json.loads(raw)
    digest=hashlib.sha256(raw).hexdigest()
    if metadata['schema']!=SCHEMA or (generated/'live_binding.sha256').read_text().strip()!=digest:
        raise ValueError('generated metadata digest mismatch')
    expected=header(metadata)
    if (generated/'live_binding.generated.hpp').read_text()!=expected:raise ValueError('generated native/Python binding disagreement')
    dest=owner/'product-binding'
    if dest.exists():raise ValueError('binding destination exists; use a fresh closure')
    if (controller/'product_binding_identity.py').exists():raise ValueError('launcher identity already exists')
    dest.mkdir()
    for name in ('product_parent_adapter.hpp','live_binding_core.hpp','live_binding_windows.hpp','ail2_owner_snapshot.hpp','ail2_owner_snapshot_windows.hpp','ail2_claimed_rpc.hpp'):
        shutil.copyfile(HERE/name,dest/name)
    (dest/'live_binding.generated.hpp').write_text(expected)
    shutil.copyfile(generated/'live_binding.json',controller/'live_binding.json')
    (controller/'product_binding_identity.py').write_text('# Packaging trust input: include in signed/protected product closure, never take from CLI.\nLIVE_BINDING_SHA256 = '+repr(digest)+'\n')
    plan=dict(source_only=True,windows_build_executed=False,
        owner_defines=['BF2OE_PRODUCT_PARENT_ADAPTER_HEADER="product-binding/product_parent_adapter.hpp"','BF2OE_AI_BINDING_HEADER="live_binding.generated.hpp"'],
        owner_include='ai-bridge-owner-20261024',mingw_link=['-lbcrypt'],msvc_link=['bcrypt.lib'],
        controller='Construct ProductAdapter with product_binding_identity.LIVE_BINDING_SHA256; supply retained target PID/creation, exact AIL2 MapReady generation/module/session/lease tokens and protected exclusive recovery root; pass to run.execute.',
        lifecycle='Binding V3 requires same-build BF2OEAiSessionBindVerified and BF2OEAiSessionSnapshot function windows, AIL2 ABI v2/policy 2/96-byte snapshot, and the private verified initDll anchor. The owner must obtain the snapshot through a completed synchronous main-image RPC; a raw ReadProcessMemory copy is never accepted. A snapshot observation alone does not replace lease/execution ticket admission or owner GEN/current-word/consume/release retirement proof.',
        metadata_sha256=digest)
    (closure/'AI_PRODUCT_BINDING_BUILD_INPUT.json').write_text(json.dumps(plan,indent=2)+'\n')
    return plan
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('closure');p.add_argument('generated');a=p.parse_args()
    print(json.dumps(stage(a.closure,a.generated),indent=2))
