"""Portable production-header/helper and stock-byte regression tests; not a game test."""
from pathlib import Path
import gzip, hashlib, json, struct, subprocess, tempfile, types, sys, unittest
ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native/custom_kit_p349'

class History495(unittest.TestCase):
    def test_native_subject_boundary_and_old_mutation(self):
        source = (NATIVE/'bot_candidate.hpp').read_text()
        # Compile the actual production receipt, storage and boundary helper,
        # not a separately reimplemented lifecycle model.
        helper = source[source.index('static SelectionHistory::Book'):source.index('extern "C" __declspec(dllexport,naked)')]
        fixture = '#define __cdecl\n#include <cassert>\n#include "' + str(NATIVE/'selection_history.hpp') + '"\ntypedef unsigned int U;\n' + helper + r'''
int main(){
 const U a=0x1000,b=0x2000,c=0x3000;
 BotHistory.clear();U revision=BotHistory.revision;
 BotHistory.commit(1,a,7,0,101);BotHistory.commit(1,a,7,27,102);
 BotHistory.commit(1,b,8,0,201);BotHistory.commit(1,b,8,27,202);
 BotHistoryPending.player=b;BotHistoryPending.playerKey=8;
 BotHistoryPending.historyRevision=revision;BotHistoryPending.targets[2]=203;
 BotHistoryPlayerBoundary(a);
 assert(!BotHistory.previous(1,a,7,0)&&!BotHistory.previous(1,a,7,27));
 assert(BotHistory.previous(1,b,8,0)==201&&BotHistory.previous(1,b,8,27)==202);
 assert(BotHistory.revision==revision&&BotHistoryPending.player==b);
 assert(BotHistoryPending.targets[2]==203&&BotHistoryPending.historyRevision==revision);
 // The unaffected in-flight receive may still commit its successfully carried slot.
 BotHistory.commit(1,b,8,0,BotHistoryPending.targets[2]);
 assert(BotHistory.previous(1,b,8,0)==203);
 // Duplicate/unknown/null disconnect never affects another Player.
 BotHistoryPlayerBoundary(a);BotHistoryPlayerBoundary(c);BotHistoryPlayerBoundary(0);
 assert(BotHistory.previous(1,b,8,0)==203&&BotHistoryPending.player==b);
 // Same-address reconnect (even same native key) must not inherit old history.
 BotHistory.commit(1,a,7,0,301);BotHistoryPending.player=a;
 BotHistoryPending.targets[2]=302;BotHistoryPlayerBoundary(a);
 assert(!BotHistory.previous(1,a,7,0)&&!BotHistoryPending.player&&!BotHistoryPending.targets[2]);
 assert(BotHistory.previous(1,b,8,0)==203&&BotHistory.revision==revision);
 // A fresh successful draw establishes new history, while other groups are empty.
 BotHistory.commit(1,a,7,0,401);assert(BotHistory.previous(1,a,7,0)==401);
 assert(!BotHistory.previous(1,a,7,27));
 // Failed receive has no commit; same player across Soldier replacement keeps it.
 assert(BotHistory.previous(1,a,7,0)==401);
 assert(!BotHistory.previous(2,a,7,0)&&!BotHistory.previous(1,a,99,0));
 // Bounded capacity and full session reset remain intact.
 for(U n=1;n<10000;n++)BotHistory.commit(1,n,n,0,n+50);
 assert(sizeof(BotHistory.entries)/sizeof(BotHistory.entries[0])==256);
 BotHistory.clear();assert(BotHistory.revision!=revision);
 assert(!BotHistory.previous(1,9999,9999,0));
 for(U count=1;count<300;count++)for(U old=0;old<=count;old++){
  U eligible=SelectionHistory::eligibleCount(count,old);
  assert(eligible==(count>1&&old<count?count-1:count));
  for(U i=0;i<eligible;i++){U pick=SelectionHistory::poolIndex(i,count,old);
   assert(pick<count);if(count>1&&old<count)assert(pick!=old);
  }
 }
}
'''
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder);cpp=p/'fixture.cpp';exe=p/'fixture'
            cpp.write_text(fixture)
            subprocess.run(['g++','-std=c++11','-Wall','-Wextra',str(cpp),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
            # Reproduce C2's global-clear behavior: this must fail the isolation test.
            cpp.write_text(fixture.replace('BotHistory.eraseSubject(player);','BotHistory.clear();'))
            subprocess.run(['g++','-std=c++11',str(cpp),'-o',str(exe)],check=True)
            result=subprocess.run([str(exe)],capture_output=True)
            self.assertNotEqual(result.returncode,0)
            self.assertIn(b'BotHistory.previous(1,b,8,0)==201', result.stderr)

    def test_python_does_not_clear_bots_on_disconnect(self):
        loader=(ROOT/'work/custom-kit/bf2oe_progression_loader.py').read_text()
        fragment=loader[loader.index('# History belongs'):loader.index('_bf2oe_files =')]
        handlers={};calls=[];modules={}
        env=dict(sys=types.SimpleNamespace(modules=modules),imp=types.SimpleNamespace(new_module=types.ModuleType),
                 host=types.SimpleNamespace(registerHandler=lambda e,f:handlers.setdefault(e,[]).append(f)),
                 bf2oe_native=types.SimpleNamespace(selection_history_reset=lambda s:calls.append(s)))
        exec(fragment,env);exec(fragment,env)
        self.assertEqual(set(handlers),{'PlayerDisconnect','Reset'})
        self.assertTrue(all(len(v)==1 for v in handlers.values()))
        player=lambda ai,remote:types.SimpleNamespace(isAIPlayer=lambda:ai,isRemote=lambda:remote)
        disconnect=handlers['PlayerDisconnect'][0]
        disconnect(player(True,False));disconnect(player(False,True));self.assertEqual(calls,[])
        disconnect(player(False,False));self.assertEqual(calls,[1])
        disconnect(object());self.assertEqual(calls,[1,1])
        handlers['Reset'][0](0);self.assertEqual(calls,[1,1,3])
        expected='// Generated from custom-kit/bf2oe_progression_loader.py.\nstatic const char ProgressionPythonLoaderSource[]='+json.dumps(loader)+';\n'
        self.assertEqual((NATIVE/'python_loader_source.h').read_text(),expected)

    def test_stock_identity_and_call_contract(self):
        image=gzip.open(ROOT/'work/inputs/stock-bf2-150.gz','rb').read()
        pe=struct.unpack_from('<I',image,0x3c)[0];n=struct.unpack_from('<H',image,pe+6)[0]
        table=pe+24+struct.unpack_from('<H',image,pe+20)[0]
        def read(va,count):
            rva=va-0x400000
            for i in range(n):
                off=table+i*40;size,start,rawsize,raw=struct.unpack_from('<4I',image,off+8)
                if start<=rva<start+max(size,rawsize):return image[raw+rva-start:raw+rva-start+count]
            raise AssertionError(hex(va))
        for site,event,raw in [(0x4c80e8,14,'e823dbffff'),(0x4ce55a,14,'e8b176ffff'),(0x4cce69,15,'e8a28dffff')]:
            self.assertEqual(read(site,5).hex(),raw)
            self.assertEqual(site+5+struct.unpack('<i',read(site+1,4))[0],0x4c5c10)
            self.assertEqual(read(site+5,5),bytes([0x8b,0,0x50,0x6a,event]))
        self.assertEqual(read(0x96f0a8,16),struct.pack('<4I',0x89deb0,14,0x89de9c,15))
        self.assertEqual(read(0x89deb0,14),b'PlayerConnect\0')
        self.assertEqual(read(0x89de9c,17),b'PlayerDisconnect\0')
        # Shared packer preserves incoming EDX in EBX, loads its Player*, and
        # passes precisely that pointer to the engine's IPlayer->Python converter.
        self.assertEqual(read(0x4c5c10,6).hex(),'53578bda8bf9')
        self.assertEqual(read(0x4c5c3a,12).hex(),'8b0b83c4048bf0e82a86f9ff')
        self.assertEqual(read(0x5049c0,7).hex(),'8b81b8000000c3')
        # The retained successful-receive admission is still in production code.
        source=(NATIVE/'bot_candidate.hpp').read_text()
        for token in ['(result&255)','BotHistoryPending.player==r.player','BotHistoryPending.historyRevision==BotHistory.revision','actorPlayer(actor)==r.player','BotHistoryPending.itemIds[slot]','UnlockPolicyStaticTicketCurrent(BotHistoryPending.policy)','owner&&field(owner,4)==r.player']:
            self.assertIn(token,source)

if __name__=='__main__':unittest.main(verbosity=2)
