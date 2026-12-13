"""Static V022 bridge identity and shared mailbox adapters; no EXE hash."""
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import runtime_components

HERE = Path(__file__).resolve().parent
BRIDGE = HERE.parent/'ai-aidll-bridge-20261024'
SHARED = runtime_components.SHARED


def save_diagnostic(save, path, value, primary=None):
    """Report an I/O failure without replacing the cause or bypassing cleanup."""
    try:
        save(path, value)
    except OSError as exc:
        error=str(path)+': '+type(exc).__name__+': '+str(exc)
        if primary is not None:
            previous=getattr(primary,'diagnostic_write_error',None)
            primary.diagnostic_write_error=(previous+'\n' if previous else '')+error
        return error
    return None


def allocate_with_receipt(native, pid, ticks, size, module, out, save):
    """Keep a native STOP cancellation separate from a successful allocation."""
    out = Path(out)
    receipt = native.invoke('--allocate', pid, ticks, size, module)
    if receipt.get('scope') == 'NATIVE_AIDLL_ALLOCATION_CANCELLED':
        if (receipt.get('pid') != pid or receipt.get('creation_ticks') != ticks or
                receipt.get('module_base') != module):
            raise RuntimeError('native allocation cancellation target mismatch')
        save(out/'UNALLOCATED_STOP.json', receipt)
        error = RuntimeError('joint allocation cancelled by native STOP before CREATE_MAPPING')
        error.native_process_returned = True
        error.native_process_exit_code = 0
        raise error
    return receipt


def _free_uninstalled_reservation(native, pid, ticks, base, out, save):
    # --free validates the registered descriptor, inactive dispatch, zero pin,
    # no adoption/execution and quiescence even when the payload header is absent.
    receipt = native.invoke('--free', pid, ticks, base)
    if any(receipt.get(key) is not True for key in
            ('freed', 'static_dispatch_inactive', 'mapping_unmapped')):
        raise ValueError('uninstalled reservation free receipt incomplete')
    save(Path(out)/'UNINSTALLED_RESERVATION_RELEASED.json',
         dict(pid=pid, creation_ticks=ticks, allocation_base=base, **receipt))
    return receipt


def release_uninstalled_reservation(native, pid, ticks, base, child, out, save):
    """Only a never-launched/joined capture may try authoritative native free."""
    if child is not None and child.poll() is None:
        raise RuntimeError('uninstalled reservation child has not returned')
    receipt = _free_uninstalled_reservation(native, pid, ticks, base, out, save)
    result = dict(pid=pid, creation_ticks=ticks, allocation_base=base,
        child_returned=True, child_exit_code=None if child is None else child.returncode,
        cleanup_confirmed=True, cleanup_classification='uninstalled_reservation_released',
        scope='native free of a never-launched or joined uninstalled capture', free_receipt=receipt)
    save(Path(out)/'PREPARATION_CLEANUP.json', result)
    return result


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def manifest():
    return json.loads((BRIDGE/'output/ABI.json').read_text(encoding='utf-8'))


def expected_window(rva):
    for entry in manifest()['dispatch_entries']:
        if entry['rva'] == rva:
            return bytes.fromhex(entry['patched_hex'])
    raise ValueError('unknown static bridge window: '+hex(rva))


def check_windows(reader, base, sites):
    return all(reader.read(base+s['rva'], len(s['original'])) == expected_window(s['rva'])
               for s in sites.values())


def attach(metadata, reader, shared):
    if metadata.get('status') != 'ready' or not reader.alive():
        raise ValueError('process or required module unavailable')
    if reader.process_started_utc != metadata['process_started_utc']:
        raise ValueError('PID creation identity mismatch')
    abi = manifest()
    data = Path(metadata['aidll_path']).read_bytes()
    digest = hashlib.sha256(data).hexdigest().upper()
    if digest != abi['image_sha256'].upper():
        raise ValueError('load the new AIDLL bridge candidate before this test')
    exe = shared.Image(Path(metadata['exe_path']).read_bytes(), metadata['exe_base'])
    ai = shared.Image(data, metadata['aidll_base'])
    if exe.size != metadata['exe_size'] or ai.size != metadata['aidll_size'] or ai.size != abi['image_size']:
        raise ValueError('PE32 module extent mismatch')
    windows = [(metadata['aidll_base']+s['rva'], bytes.fromhex(s['patched_hex']))
               for s in abi['dispatch_entries']]
    for address, expected in windows:
        if ai.window(address-metadata['aidll_base'], len(expected)) != expected:
            raise ValueError('on-disk bridge window mismatch')
    shared.recheck(reader, windows)
    result = {k:metadata[k] for k in ('pid','process_started_utc','exe_path','exe_base','aidll_path','aidll_base')}
    result.update(profile_id='V022-native-bridge-v1', aidll_sha256=digest,
                  exe_image_size=exe.size, scope='Static AIDLL bridge; EXE checked by PE32/module extent only.')
    return result, windows


def shared_reader(backing, allocation_path):
    module = load('bridge_shared_reader', SHARED/'shared_mapping.py')
    return module.SharedProcessReader(backing, allocation_path=allocation_path)


def stop_unpublished_capture(native, pid, ticks, base, child, primary):
    """STOP/DONE handshake only before any event dispatch or publication.

    Header/PIN initialization may lag ALLOCATED.json. The caller must first
    close uncertain publisher transport. Idle workers remain separately owned;
    this does not retire workers, release a lease, or declare native cleanup.
    """
    result = dict(pid=pid, creation_ticks=ticks, allocation_base=base,
        stop_requested=False, publisher_done=False, child_returned=child is None,
        signal_attempts={}, last_signal_errors={})
    deadline = time.monotonic()+30
    if child is not None:
        while child.poll() is None and time.monotonic() < deadline:
            for command, key in (('--request-stop', 'stop_requested'),
                                 ('--publisher-done', 'publisher_done')):
                remaining = deadline-time.monotonic()
                if result[key] or child.poll() is not None or remaining <= 0:
                    continue
                result['signal_attempts'][command] = result['signal_attempts'].get(command, 0)+1
                try:
                    response = subprocess.run([str(native.NATIVE), command,
                        str(pid), str(ticks), str(base)], capture_output=True, text=True,
                        creationflags=subprocess.CREATE_NO_WINDOW, timeout=min(7, remaining))
                    if response.returncode:
                        raise RuntimeError(response.stderr.strip() or response.stdout.strip()
                            or 'native exit '+str(response.returncode))
                    receipt = json.loads(response.stdout)
                    if receipt.get(key) is not True:
                        raise ValueError('unpublished capture '+command+' receipt missing')
                    result[key] = True
                except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as cleanup:
                    result['last_signal_errors'][command] = str(cleanup)
            if child.poll() is None:
                time.sleep(min(.02, max(0, deadline-time.monotonic())))
        result['child_returned'] = child.poll() is not None
        if result['child_returned']:
            primary.native_process_returned = True
            primary.native_process_exit_code = child.returncode
            result['child_exit_code'] = child.returncode
        else:
            result['error'] = 'unpublished capture owner has not exited; mapping retained'
    return result


def _observer_recovery_identity(native, pid, ticks, base, out, child, discovery, capture):
    """Return the exact current producer identity only for the pre-worker observer stage."""
    if discovery is None or child is None or child.poll() is None:
        raise RuntimeError('observer recovery requires a returned preparation owner')
    config=getattr(discovery,'config',None)
    if (not isinstance(config,dict) or config.get('service_mode') is not True or
            config.get('pid')!=pid or config.get('creation_ticks')!=ticks):
        raise RuntimeError('observer recovery service identity mismatch')
    folder=Path(out)
    if folder.name!='preparation' or folder.parent!=Path(discovery.out):
        raise RuntimeError('observer recovery is outside the preparation folder')
    if (Path(discovery.out)/'FORMAL_START').exists() or (Path(discovery.session)/'FORMAL').exists():
        raise RuntimeError('formal stage already exists; preparation owner is not alone')
    lifecycle=config.get('native_lifecycle')
    if (not isinstance(lifecycle,dict) or not isinstance(lifecycle.get('session'),list) or
            len(lifecycle['session'])!=4 or not isinstance(lifecycle.get('lease'),list) or
            len(lifecycle['lease'])!=2):
        raise RuntimeError('observer recovery lacks generation lease identity')
    publisher=getattr(discovery,'publisher',None)
    from process_guard import current_identity
    current=current_identity()
    if publisher!=current:
        raise RuntimeError('current process is not the exact designated preparation publisher')
    if (capture.get('publisher_pid')!=publisher['pid'] or
            capture.get('publisher_creation_ticks')!=publisher['creation_ticks']):
        raise RuntimeError('capture publisher identity differs from the current preparation owner')
    if (capture.get('pid')!=pid or capture.get('creation_ticks')!=ticks or
            capture.get('allocation_base')!=base or capture.get('resident') is not True or
            capture.get('capture_mode')!='RESIDENT_SHARED_BRIDGE_CONSUMER_PINNED' or
            capture.get('stop_reason')!='explicit_stop' or
            capture.get('cleanup_status') not in ('HOOKS_AND_ALLOCATION_RETAINED','restored_allocation_retained') or
            capture.get('installation_state') not in ('installed_cleanup_failed','partial_install_unverified')):
        raise RuntimeError('capture is not a recoverable stopped preparation attempt')
    requested=json.loads((folder/'STOP_REQUESTED.json').read_text(encoding='utf-8'))
    if (requested.get('pid')!=pid or requested.get('creation_ticks')!=ticks or
            requested.get('allocation_base')!=base or requested.get('stop_requested') is not True or
            requested.get('any_adopted') is not False):
        raise RuntimeError('native STOP receipt does not prove this allocation has no adopted result')
    return publisher,dict(session=lifecycle['session'],lease=lifecycle['lease'])


def _recover_stopped_preparation(native, pid, ticks, base, out, publisher):
    allocation=json.loads((Path(out)/'ALLOCATED.json').read_text(encoding='utf-8'))
    if (allocation.get('pid')!=pid or allocation.get('creation_ticks')!=ticks or
            allocation.get('allocation_base')!=base or type(allocation.get('module_base')) is not int):
        raise RuntimeError('preparation allocation identity mismatch')
    stop=native.invoke('--request-stop',pid,ticks,base)
    if stop.get('stop_requested') is not True:
        raise RuntimeError('native STOP receipt missing during observer recovery')
    done=native.invoke('--publisher-done',pid,ticks,base)
    if done.get('publisher_done') is not True:
        raise RuntimeError('publisher completion receipt missing during observer recovery')
    payload=native.payload
    invocation=native.invoke('--recover',pid,ticks,allocation['module_base'],base,
        payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),
        payload.EXIT_HEX_ARGUMENT,Path(out))
    recovery=json.loads((Path(out)/'RECOVERY_RESULT.json').read_text(encoding='utf-8'))
    if (recovery.get('pid')!=pid or recovery.get('creation_ticks')!=ticks or
            recovery.get('allocation_base')!=base or
            any(recovery.get(key) is not True for key in
                ('restored','freed','static_dispatch_inactive','mapping_unmapped')) or
            recovery.get('cleanup_error') or recovery.get('target_exited_confirmed') is True or
            invocation.get('cleanup_status')!='restored_and_freed' or
            invocation.get('restored') is not True or invocation.get('freed') is not True):
        raise RuntimeError('native preparation recovery did not prove dispatch retirement and unmap')
    return dict(publisher=publisher,publisher_done=done,recovery=recovery)


def cleanup_preparation(native, pid, ticks, base, child, out, save, primary, discovery=None):
    """Retire an observer-only preparation after failure; never use for workers.

    A launched owner can still be validating its input when SharedView fails.
    Its formal payload header is not ready yet, so STOP/DONE must be retried.
    The owner remains responsible for detach; only a joined, uninstalled
    reservation may reach --free, whose native state checks remain authoritative.
    """
    out = Path(out)
    result = stop_unpublished_capture(native, pid, ticks, base, child, primary)
    result.update(scope='observer-only preparation; no workers or publications',cleanup_confirmed=False,
                  cleanup_classification='unknown_or_partial')
    if child is not None and result['child_returned']:
        try:
            stdout, stderr = child.communicate(timeout=2)
            (out/'native.stdout.txt').write_text(stdout, encoding='utf-8')
            (out/'native.stderr.txt').write_text(stderr, encoding='utf-8')
        except (OSError, subprocess.TimeoutExpired) as cleanup:
            result['output_error'] = str(cleanup)
    if result['child_returned']:
        capture = out/'CAPTURE.json'
        try:
            captured = capture.exists()
        except OSError as cleanup:
            captured = None
            result['error'] = 'preparation cleanup receipt unavailable: '+str(cleanup)
        if captured:
            try:
                receipt = json.loads(capture.read_text(encoding='utf-8'))
                result['capture'] = receipt
                result['cleanup_confirmed'] = (receipt.get('pid') == pid
                    and receipt.get('creation_ticks') == ticks
                    and all(receipt.get(key) is True for key in
                        ('restored', 'freed', 'static_dispatch_inactive', 'mapping_unmapped'))
                    and not receipt.get('cleanup_error'))
                if result['cleanup_confirmed']:
                    result['cleanup_classification']='installed_and_retired'
                elif (receipt.get('pid')==pid and receipt.get('creation_ticks')==ticks and
                      receipt.get('allocation_base')==base and
                      receipt.get('target_exited_confirmed') is True and
                      receipt.get('cleanup_status')=='process_exited' and
                      result.get('child_exit_code')==0):
                    result['cleanup_confirmed']=True
                    result['cleanup_classification']='target_process_exited'
                    result['target_exit_confirmed']=True
                else:
                    try:
                        publisher, generation=_observer_recovery_identity(
                            native,pid,ticks,base,out,child,discovery,receipt)
                        if not getattr(discovery,'stop_requested',False):discovery.stopped()
                        recovered=_recover_stopped_preparation(native,pid,ticks,base,out,publisher)
                        result.update(cleanup_confirmed=True,
                            cleanup_classification=('partial_install_recovered' if
                                receipt.get('installation_state')=='partial_install_unverified' else
                                'installed_failure_recovered'),
                            generation=generation,recovery=recovered)
                    except BaseException as cleanup:
                        result['error']='preparation owner did not confirm cleanup: '+str(cleanup)
            except (OSError, ValueError) as cleanup:
                result['error'] = 'preparation cleanup receipt: '+str(cleanup)
        elif captured is False:
            # No capture is still running. --free independently rejects an
            # installed, pinned, adopted, executing or nonquiescent allocation.
            # Do not time-kill this helper: it may briefly suspend target threads.
            try:
                receipt = _free_uninstalled_reservation(native, pid, ticks, base, out, save)
                result['free_receipt'] = receipt
                result['cleanup_confirmed'] = all(receipt.get(key) is True for key in
                    ('freed', 'static_dispatch_inactive', 'mapping_unmapped'))
                if result['cleanup_confirmed']:
                    result['cleanup_classification']='uninstalled_reservation_released'
                if not result['cleanup_confirmed']:
                    raise ValueError('preparation free receipt incomplete')
            except (OSError, ValueError, RuntimeError) as cleanup:
                result['cleanup_classification']='uninstalled_or_partial_unknown'
                result['error'] = 'preparation reservation cleanup: '+str(cleanup)
    primary.preparation_cleanup_result = result
    save_diagnostic(save, out/'PREPARATION_CLEANUP.json', result, primary)
    return result


def prepare_local(native, payload, metadata, reader, seconds, out, save, discovery=None):
    """Observe the same permanent dispatch with offload disabled; no old hooks."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    pid, ticks, base = metadata['pid'], reader.creation_ticks, metadata['aidll_base']
    allocation = allocate_with_receipt(native, pid, ticks, payload.SIZE, base, out, save)
    child = None
    try:
        save(out/'ALLOCATED.json', allocation)
        save(out/'CLOCK.json', native.helper.probe_clock())
        save(out/'EXPECTATION.json', dict(identity=dict(aidll_base=base),
            scope='Observe through permanent bridge with no prepared-map offload.'))
        binary = out/'payload.bin'
        binary.write_bytes(payload.build(allocation['allocation_base'], base))
        common=(pid,ticks,base,allocation['allocation_base'],payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,
            payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,out)
        if discovery is None:
            command=[str(native.NATIVE),'--capture',*map(str,common),str(seconds)]
        else:
            from session_mode import capture_command
            command=capture_command(native.NATIVE,common,seconds,discovery.config,discovery.publisher)
        child = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        acknowledged = False
        with shared_reader(reader, out/'ALLOCATED.json') as view:
            start = time.monotonic()
            while child.poll() is None:
                header = view.read(allocation['allocation_base'], 0x54)
                if discovery is not None and discovery.observe(view,allocation['allocation_base'],header):
                    stop=native.invoke('--request-stop',pid,ticks,allocation['allocation_base'])
                    if stop.get('stop_requested') is not True:raise RuntimeError('preparation STOP receipt missing')
                    discovery.stopped()
                if (header is not None and header[:8] == b'BF2HSP01' and struct.unpack_from('<I', header, 0x50)[0]
                        and not acknowledged):
                    native.invoke('--publisher-done', pid, ticks, allocation['allocation_base'])
                    acknowledged = True
                elapsed=time.monotonic()-start
                if ((discovery is None and elapsed>seconds+35) or
                        (discovery is not None and discovery.installed_at is None and elapsed>35) or
                        (discovery is not None and discovery.stop_started is not None and time.monotonic()-discovery.stop_started>35)):
                    raise TimeoutError('bridge preparation owner did not retire or install')
                time.sleep(.005)
        stdout, stderr = child.communicate(timeout=2)
        (out/'native.stdout.txt').write_text(stdout, encoding='utf-8')
        (out/'native.stderr.txt').write_text(stderr, encoding='utf-8')
        if child.returncode:
            error=RuntimeError('bridge preparation helper exited with code '+str(child.returncode)+': '+str(out))
            error.native_process_returned=True
            error.native_process_exit_code=child.returncode
            raise error
        cap = json.loads((out/'CAPTURE.json').read_text())
        if (cap.get('pid')!=pid or cap.get('creation_ticks')!=ticks or
                any(cap.get(k) is not True for k in ('restored','freed','static_dispatch_inactive','mapping_unmapped')) or cap.get('cleanup_error')):
            error=RuntimeError('bridge preparation cleanup failed: '+str(out))
            error.native_process_returned=child.returncode is not None
            error.native_process_exit_code=child.returncode
            raise error
        matched = check_windows(reader, base, payload.SITES)
        save(out/'RESTORE_READBACK.json', dict(original_windows_match=matched,
            meaning='Permanent bridge windows remain installed, lane dispatch is inactive.'))
        if not matched:
            raise ValueError('bridge preparation windows changed')
        if discovery is not None:
            save(out/'REQUESTS.json',list(discovery.requests.values()))
            discovery.finish(clean=True)
        elif getattr(payload,'DEBUG_ENABLED',True):native.analyze(out)
        else:
            from product_preparation import analyze_local_requests
            analyze_local_requests(out)
        return out
    except BaseException as primary:
        cleanup_preparation(native, pid, ticks, allocation['allocation_base'], child, out, save, primary,
                             discovery=discovery)
        if discovery is not None:
            try:discovery.finish(clean=False)
            except OSError as diagnostic:
                primary.discovery_status_error=str(diagnostic)
        raise
