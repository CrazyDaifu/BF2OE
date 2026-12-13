"""Source-contract checks only; not Windows loader or process execution."""
from pathlib import Path
import unittest
S = (Path(__file__).resolve().parents[1] / 'src/loader.cpp').read_text()
class LoaderContract(unittest.TestCase):
    def test_user_targets_use_local_contract_not_full_file_hash(self):
        body=S.split('DWORD Run(',1)[1]
        for forbidden in ('exe_hash_allowlist','renderer_hash_allowlist','HashFile(mods[0].path','HashFile(renderer->path','hud_manifest::images[0]->sha256'):
            self.assertNotIn(forbidden,body)
        self.assertIn('ValidateImage(process.h,mods[0].base,hud_preflight::ImageKind::Executable)',body)
        self.assertIn('ValidateImage(process.h,renderer->base,rendererKind)',body)
        self.assertIn('hud_preflight::ImageKind::ProductRenderer',body)
        # These hashes identify BF2OE-owned artifacts and remain package-integrity checks.
        self.assertIn('HashFile(dll,hash)',S)
        self.assertIn('SameHash(dll,diagnostic.path.c_str())',body)
    def test_local_preflight_checks_pe_sections_and_hook_bytes(self):
        root=Path(__file__).resolve().parents[1]
        preflight=(root/'src/preflight.hpp').read_text()
        for proof in ('IMAGE_FILE_MACHINE_I386','IMAGE_NT_OPTIONAL_HDR32_MAGIC','IMAGE_FILE_DLL',
                      'IMAGE_SCN_MEM_EXECUTE','SizeOfImage','hook_window_bytes','ReadProcessMemory'):
            self.assertIn(proof,preflight)
        for forbidden in ('HashFile(path','sha256','file_hash_allowlist','TimeDateStamp'):
            self.assertNotIn(forbidden,preflight)
    def test_no_lifetime_or_game_shortcuts(self):
        for forbidden in ('FreeLibrary(', 'TerminateProcess(', 'CreateProcess', 'LoadLibraryEx', 'SuspendThread('):
            self.assertNotIn(forbidden, S.replace('// Strict bounded PE32 parser. Never LoadLibraryEx the diagnostic DLL locally.', ''))
    def test_lock_and_preflight_order(self):
        body=S.split('DWORD Run(',1)[1]
        self.assertLess(body.index('lock.Acquire(pid)'), body.index('OpenProcess('))
        self.assertLess(body.index('ValidateImage('),body.index('RemoteCall(process.h,load,'))
        self.assertIn('while(e==ERROR_IO_PENDING)',body)
    def test_explicit_pid_and_disabled_apply(self):
        self.assertIn('if(!pid||!dll||',S)
        self.assertIn('L"--apply"',S)
        self.assertIn('No runtime APPLY switch.',S)
        self.assertIn('int command=0;',S)
    def test_pe_export_and_system_provider_proof(self):
        self.assertIn('IMAGE_REL_BASED_HIGHLOW',S)
        self.assertIn('SameHash(path,remote->path.c_str())',S)
        self.assertIn('pe.Match(GetCurrentProcess()',S)
        self.assertIn('pe.Match(process,remote->base,rva)',S)
    def test_bounded_telemetry_and_wait(self):
        self.assertIn('count=stream==2?s.otherDrawCount:stream?s.drawCount:s.scopeCount',S)
        self.assertIn('(next+capacity-count+i)%capacity',S)
        for guard in ('snapshot.scopeCount>hud_log::ScopeCapacity','snapshot.drawCount>hud_log::DrawCapacity','snapshot.ringNext>=hud_log::ScopeCapacity','snapshot.drawRingNext>=hud_log::DrawCapacity','snapshot.otherDrawCount>hud_log::OtherDrawCapacity','snapshot.otherDrawRingNext>=hud_log::OtherDrawCapacity'):
            self.assertIn(guard,S)
        self.assertIn('WaitForSingleObject(thread.h,5000)',S)
        self.assertIn('retaining its argument memory',S)
        self.assertIn('snapshot.size!=sizeof snapshot',S)
    def test_production_uses_shared_recorder_and_v4(self):
        root=Path(__file__).resolve().parents[1]
        dll=(root/'src/diagnostic_dll.cpp').read_text()
        api=(root/'src/diagnostic_api.hpp').read_text()
        self.assertIn('hud_log::Record(logData,state,exeBase,rendererBase,event,node,caller,f,tid,ReadWord,ReadByte)',dll)
        self.assertNotIn('static void Record(',dll)
        self.assertIn('Version=6',api)
        self.assertIn('using Snapshot=hud_log::SnapshotT<DWORD>',api)
    def test_partial_highlow_uses_full_image_helper_and_exact_bytes(self):
        body=S.split('bool Match(',1)[1].split('DWORD RemoteCall(',1)[0]
        self.assertIn('ApplyHighlowSlice(image.data(),image.size(),rva,length,p,delta,expected.data(),expected.size())',body)
        self.assertIn('MatchBytes(expected.data(),expected.size(),actual.data(),actual.size())',body)
        self.assertIn('type!=IMAGE_REL_BASED_HIGHLOW',body)
        self.assertIn('p<b.VirtualAddress||!Range(p,4)',body)
        self.assertNotIn('p<rva||p+4>rva+length',body)
    def test_existing_module_recovery_is_narrow_and_no_duplicate_load(self):
        body=S.split('if(command==0){',1)[1].split('hud_api::InstallArgs args=',1)[0]
        existing=body.split('if(existing){',1)[1].split('}else{',1)[0]
        self.assertIn('diagnostic=*existing;',existing)
        self.assertNotIn('RemoteCall(',existing)
        self.assertIn('ValidateImage(',body)
        for proof in ('_wcsicmp(dll,diagnostic.path.c_str())','SameHash(dll,diagnostic.path.c_str())',
                      'diagnostic.size!=pe.nt.OptionalHeader.SizeOfImage','pe.MatchLoadedHeaders(process.h,diagnostic.base)',
                      '"HudInstall","HudInstallProduct","HudStatus","HudSnapshot","HudStop","HudApply"',
                      'BYTE virgin[sizeof(hudtx::Status)]', 'ReadExact(process.h,statusAddress,virgin,sizeof virgin)',
                      'VirginStatus(virgin,sizeof virgin,statusAddress,diagnostic.base,diagnostic.size)'):
            self.assertIn(proof,body)
        self.assertIn('return ERROR_ALREADY_EXISTS;',body)
    def test_module_snapshot_retry_is_shared_and_load_is_single(self):
        body=S.split('DWORD Run(',1)[1]
        helper=(Path(__file__).resolve().parents[1]/'src/loader_modules.hpp').read_text()
        self.assertIn('Modules(pid,mods,"initial-module-snapshot")',body)
        self.assertIn('loadOnceAndSnapshot(pid,now,loaded,loadOnce,api)',body)
        self.assertEqual(body.count('RemoteCall(process.h,load,'),1)
        self.assertIn('if(!got||got->base!=loaded)return Mismatch("Run.loaded_module_identity")',body)
        self.assertNotIn('if(!Modules(pid,now))return ERROR_MOD_NOT_FOUND',body)
        self.assertIn('attempt<=8',helper)
        self.assertIn('result.error!=ERROR_BAD_LENGTH||attempt==8',helper)
        self.assertIn('Sleep(20)',helper)
        self.assertIn('out.swap(complete)',helper)
        for stage in ('initial-module-snapshot','post-load-module-snapshot','loaded-DLL-verified',
                      'HudStatus','HudInstallProduct','transaction-begin','transaction-result'):
            self.assertIn('"'+stage+'"',body)
    def test_loaded_header_normalization_is_bounded_and_code_default_unchanged(self):
        self.assertIn('DWORD length=64,bool loadedHeaders=false',S)
        self.assertIn('rva!=0||length!=nt.OptionalHeader.SizeOfHeaders',S)
        self.assertIn('HeaderImageBaseOffset(image.data(),image.size(),length,imageBaseOffset)',S)
        self.assertIn('if(loadedHeaders)memcpy(expected.data()+imageBaseOffset,&base,sizeof base)',S)
        self.assertIn('DWORD delta=base-nt.OptionalHeader.ImageBase',S)
        self.assertIn('return Match(process,base,0,nt.OptionalHeader.SizeOfHeaders,true)',S)
        header=(Path(__file__).resolve().parents[1]/'src/loader_header_checks.hpp').read_text()
        self.assertIn('offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,ImageBase)',header)
        self.assertNotIn('0x144',header)
    def test_installed_status_skips_snapshot_and_returns_success(self):
        body=S.split('DWORD Run(',1)[1]
        guard=body.index('if(status.installed ||')
        allocation=body.index('RemoteBuffer out(')
        call=body.index('ExportCall(process.h,diagnostic,pe,"HudSnapshot"')
        self.assertLess(guard,allocation)
        self.assertLess(allocation,call)
        self.assertIn('return ERROR_SUCCESS;',body[guard:allocation])
        self.assertIn('status.completedEpoch!=status.epoch',body[guard:allocation])
        self.assertIn('completed --stop/uninstall',body[guard:allocation])
    def test_target_snapshot_rejects_running_before_core_gate(self):
        dll=(Path(__file__).resolve().parents[1]/'src/diagnostic_dll.cpp').read_text()
        body=dll.split('static DWORD SnapshotImpl(',1)[1].split('// Export counters',1)[0]
        gate=body.index('InterlockedCompareExchange(&gate,1,0)')
        for condition in ('tx->installed', 'hudtx::State::Idle', 'tx->completedEpoch!=tx->epoch',
                          'InterlockedCompareExchange(&authority,0,0)',
                          'InterlockedCompareExchange(&HudStubActive,0,0)', 'if(!state.stopped)'):
            self.assertLess(body.index(condition),gate)
        self.assertIn('return ERROR_NOT_READY;',body[:gate])
        self.assertLess(gate,body.index('hud_log::SealStopped('))
        self.assertLess(body.index('hud_log::SealStopped('),body.index('*static_cast<hud_api::Snapshot*>(out)=logData'))
        export=dll.split('DWORD WINAPI HudSnapshot(',1)[1].split('DWORD WINAPI HudStatus(',1)[0]
        self.assertLess(export.index('InterlockedCompareExchange(&setupGate,1,0)'),export.index('SnapshotImpl(p)'))
    def test_not_ready_snapshot_is_informational_not_install_failure(self):
        body=S.split('if(result==ERROR_NOT_READY)',1)[1].split('if(result)return result;',1)[0]
        self.assertIn('return ERROR_SUCCESS;',body)
        self.assertIn('global_tree_sync=unknown',S)
if __name__=='__main__':unittest.main()
