"""Local capture child: exact existing payload, joint owner and native start barrier."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import bridge_support
import runtime_components
from process_policy import require_owner_read_policy
from session_mode import owner_path,capture_command,payload_debug

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent/'ai-path-expanded-20261023'
sys.path.insert(0, str(SOURCE))
import observe
payload = bridge_support.load('capture_local_snapshot_payload',runtime_components.path('local','payload'))
observe.payload = payload


def main():
    session = Path(sys.argv[1])
    config = json.loads((session/'SESSION.json').read_text(encoding='utf-8'))
    m = config['metadata']['local']
    payload.DEBUG_ENABLED=payload_debug(config)
    out = session/'local/capture'
    out.mkdir(parents=True, exist_ok=True)
    print('Results: ' + str(out), flush=True)
    observe.NATIVE = owner_path('local')
    args = (m['pid'],) if config['fixture'] else (m['pid'], m['process_started_utc'])
    allocation = None
    started = False
    primary_error = None
    with observe.helper.ProcessReader(*args) as reader:
        try:
            if reader.creation_ticks != config['creation_ticks']:
                raise ValueError('joint local process changed')
            if config['fixture']:
                identity = dict(aidll_base=m['module_base'])
            else:
                identity, _ = bridge_support.attach(m, reader, observe.helper.runtime_gate)
            module = identity['aidll_base']
            observe.save(out/'OWNER_READ_POLICY.json',require_owner_read_policy(m['pid'],reader.creation_ticks))
            observe.save(out/'EXPECTATION.json', dict(identity=identity, joint=True,
                candidate_identity=observe.identity(), execution_identity=config['identity'],
                scope='Joint owner; local negative-goal terminal and qualified fresh cost batch reads'))
            observe.save(out/'CLOCK.json', observe.helper.probe_clock())
            allocation = bridge_support.allocate_with_receipt(observe, m['pid'], reader.creation_ticks,
                payload.SIZE, module, out, observe.save)
            observe.save(out/'ALLOCATED.json', allocation)
            data = bytearray(payload.build(allocation['allocation_base'], module))
            struct.pack_into('<I', data, 0x58, 1)
            hold=bridge_support.load('capture_local_hold',runtime_components.path('local','hold'))
            prepared=json.loads((session/'local/before/SNAPSHOT.json').read_text(encoding='utf-8'))
            available={}
            for e in prepared['maps']:
                entry=(e['tree'],e['cost_object'],e['counts']['polygons'],e['polygon_array'],e['neighbor_array'])
                if entry in available:raise ValueError('duplicate prepared local hold identity')
                available[entry]=entry
            policy_path=session/'local/ASYNC_MAP_POLICY.json'
            native_fallbacks=[]
            if policy_path.exists():
                policy=json.loads(policy_path.read_text(encoding='utf-8'))
                if policy.get('schemaVersion')!=1 or not isinstance(policy.get('allowlist'),list):
                    raise ValueError('local async map policy schema')
                entries=[];seen=set()
                for raw in policy['allowlist']:
                    if not isinstance(raw,list) or len(raw)!=5 or any(type(value) is not int for value in raw):
                        raise ValueError('local async map policy identity')
                    entry=tuple(raw)
                    if entry in seen:raise ValueError('duplicate local async map policy identity')
                    if entry not in available:raise ValueError('local async map policy is not in the fresh snapshot')
                    seen.add(entry);entries.append(entry)
                native_fallbacks=policy.get('nativeFallbacks',[])
                if not isinstance(native_fallbacks,list):raise ValueError('local async map fallback policy')
            else:
                entries=list(available)
            hold.configure_hold(data,entries)
            observe.save(out/'LOCAL_PENDING_POLICY.json',dict(enabled=bool(entries),allowlist=entries,
                nativeFallbacks=native_fallbacks,
                provenCaller=True,gameThreadWait=False,timeoutNativeFallback=False,
                scope='Selected prepared contexts only; original owner retains status, cancellation, consumer and release authority.'))
            binary = out/'payload.bin'
            binary.write_bytes(data)
            common = (m['pid'], reader.creation_ticks,
                module, allocation['allocation_base'], payload.ENTRY_RVA, payload.EXIT_RVA_ARGUMENT,
                payload.ENTRY_ORIGINAL.hex(), payload.EXIT_HEX_ARGUMENT, binary, out)
            publisher=json.loads((session/'local/PUBLISHER_IDENTITY.json').read_text(encoding='utf-8'))
            command=capture_command(observe.NATIVE,common,config['seconds'],config,publisher)
            process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True,creationflags=subprocess.CREATE_NO_WINDOW)
            started = True
            stdout, stderr = process.communicate(timeout=None if config.get('resident') else config['seconds'] + 45)
            (out/'native.stdout.txt').write_text(stdout, encoding='utf-8')
            (out/'native.stderr.txt').write_text(stderr, encoding='utf-8')
            cap = json.loads((out/'CAPTURE.json').read_text())
            if process.returncode or not cap['restored'] or not cap['freed']:
                raise RuntimeError('joint local cleanup not confirmed: ' + str(cap))
            matches = bridge_support.check_windows(reader, module, payload.SITES)
            observe.save(out/'RESTORE_READBACK.json', dict(original_windows_match=matches,
                hook_windows=len(payload.SITES)))
            if not matches:
                raise ValueError('joint local restore readback mismatch')
            if payload_debug(config):observe.analyze(out)
        except BaseException as exc:
            primary_error = exc
            raise
        finally:
            if allocation and not started:
                try:
                    bridge_support.release_uninstalled_reservation(observe, m['pid'], reader.creation_ticks,
                        allocation['allocation_base'], None, out, observe.save)
                except (OSError,ValueError,RuntimeError) as cleanup:
                    if primary_error is None:raise
                    bridge_support.save_diagnostic(observe.save,out/'RESERVATION_CLEANUP_ERROR.json',dict(error=str(cleanup)),primary_error)
            elif allocation and started and process.poll() is not None and not (out/'CAPTURE.json').exists():
                # New resident process guards can reject before installation.
                # --free checks reservation/inactive state; it cannot free an
                # installed or uncertain owner image just because this child died.
                try:
                    bridge_support.release_uninstalled_reservation(observe,m['pid'],reader.creation_ticks,
                        allocation['allocation_base'],process,out,observe.save)
                except (OSError,ValueError,RuntimeError) as cleanup:
                    bridge_support.save_diagnostic(observe.save,out/'RESERVATION_CLEANUP_ERROR.json',dict(error=str(cleanup)),primary_error)


if __name__ == '__main__':
    main()
