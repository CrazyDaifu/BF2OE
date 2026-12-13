#!/usr/bin/env python3
"""Actual production prune/identity/refcount; native tree erase is an explicit double."""
from pathlib import Path
import runpy, subprocess,tempfile,json
R=Path(__file__).resolve().parents[1]
g=runpy.run_path(str(R/'tests-kit-round495/test_extra_lifetime.py'))
S,fn=g['S'],g['fn'];code=g['code'].replace('U dropped,erased;', 'U dropped,erased,checks,rejected,stale,lastKit,lastOldId,lastNewId,lastItem,lastNode;')
p=fn(S,'pruneExtras').replace('*(B*)(node+0x15)','byteField(node,0x15)').replace('((Erase)0x63ab30)(kit+0x16c,&output,node)','erase(kit+0x16c,&output,node)')
# Exact DIAG1 order, including native proxy release/clear during renewal.
scenario=r'''
 U a=kit(),oldItem=makeExtra(a,77,600,8),oldProxy=field(a,0x7c);
 Extra original=Extras[0];cell(original.node,0xc)=oldItem;cell(original.node,0x10)=0;rebuildTree(a);
 cell(oldProxy,4)=0;--cell(oldProxy,0);cell(a,0x7c)=0;cell(a,0x10)=0x1d0f0;
 dead.insert(oldItem); // item body is inaccessible: exact-key prune must never read it.
 U b=kit();ck(makeExtra(b,77,601,8)!=0,"B creation after A renewal");
 ck(ExtraCount==2,"A provenance survives B global prune");
 U before=eraseCalls;ck(pruneExtras(a),"A trusted reuse prune succeeds");
 ck(eraseCalls==before+1&&ExtraCount==1&&!mem[original.node+0xc],"A exact old node erased before directItem");
 ck(!mem.count(oldProxy),"renewed canonical proxy released exactly once");
 destroy(a);destroy(b);inventory.clear();
 // Owner mismatch in an otherwise exact tree node must not erase a native-owned entry.
 a=kit();oldItem=makeExtra(a,77,602,8);original=Extras[0];cell(original.node,0xc)=oldItem;cell(original.node,0x10)=123;rebuildTree(a);
 ++cell(a,0x10);before=eraseCalls;ck(!pruneExtras(a)&&eraseCalls==before&&ExtraCount==1,"nonzero native owner protected");
 destroy(a);ck(!ExtraCount,"destructor clears retained rejection record without reading tree");inventory.clear();
 // Changed head and template mean the new tree is unrelated: ledger only, no erase.
 for(U mismatch=0;mismatch<2;++mismatch){a=kit();oldItem=makeExtra(a,77,603+mismatch,8);original=Extras[0];cell(original.node,0xc)=oldItem;rebuildTree(a);++cell(a,0x10);if(mismatch)++cell(a,0x14);else cell(a,0x170)=0;before=eraseCalls;ck(pruneExtras(a)&&eraseCalls==before&&!ExtraCount,"unrelated tree retained");destroy(a);inventory.clear();}
 // Same item key at a different node must not be mistaken for the recorded Extra node.
 a=kit();oldItem=makeExtra(a,77,606,8);original=Extras[0];U alien=next;next+=0x400;cell(field(a,0x170),4)=alien;cell(alien,0xc)=oldItem;cell(alien,0x10)=0;cell(alien,0x15)=0;
 ++cell(a,0x10);before=eraseCalls;ck(pruneExtras(a)&&eraseCalls==before&&cell(alien,0xc)==oldItem,"non-Extra node identity protected");destroy(a);inventory.clear();
 // Duplicate concrete destruction is harmless and does not read poisoned object storage.
 a=kit();makeExtra(a,77,605,8);destroy(a);U f=freed;CustomKitP349OnKitDestruct(a);ck(freed==f&&!ExtraCount,"duplicate destruction notification harmless");inventory.clear();
'''
scenario+='\n freed=0;\n'
code=code.replace('int main(){using namespace Kit;','namespace Kit {\n'+p+'\n}\nint main(){using namespace Kit;\n'+scenario)
old='''static void pruneDestroyedExtras(){for(U i=0;i<ExtraCount;){Extra* e=&Extras[i];void* observed=e->owner.proxy?::field<void*>(e->owner.proxy,4):0;if(e->owner.proxy&&observed!=(void*)e->kit)eraseExtraRecord(i);else ++i;}}'''
results=[]
with tempfile.TemporaryDirectory() as t:
 for label,src,wanted in [('fixed',code,0),('old-owner-invalidation',code.replace(fn(S,'pruneDestroyedExtras'),old),2)]:
  path=Path(t)/'test.cpp';path.write_text(src);exe=Path(t)/'test';subprocess.run(['g++','-std=c++17','-O0',str(path),'-o',str(exe)],check=True)
  r=subprocess.run([str(exe)],capture_output=True,text=True);assert r.returncode==wanted,r.stdout+r.stderr;print(label,r.stdout.strip());results.append({'case':label,'output':r.stdout.strip(),'exit':r.returncode})
(Path(__file__).parent/'result.json').write_text(json.dumps(results,indent=2)+'\n')
