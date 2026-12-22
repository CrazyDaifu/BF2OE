#!/usr/bin/env python3
"""Exercise the production F6 CPU record/JSON, not Windows/D3D/GPU behavior."""
from pathlib import Path
import json
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'lens-mvp/source'
serializer = (SRC / 'performance_capture.hpp').read_text()
start = serializer.index('namespace bf2oe_perf {')
end = serializer.index('inline DWORD WINAPI writer(')
prefix = r'''
#include <array>
#include <cstdint>
#include <atomic>
#include <memory>
#include <sstream>
#include <cstring>
#include <vector>
#include <tuple>
#include <iostream>
#include <cassert>
using DWORD=unsigned;struct SYSTEMTIME{};struct LARGE_INTEGER{long long QuadPart=0;};
static void QueryPerformanceCounter(LARGE_INTEGER*p){p->QuadPart=1;}
namespace bf2oe_manual_capture {template<class T> void quoted(std::ostringstream&s,const T&v){s<<'"'<<v<<'"';}}
#define __cdecl
#include "fov_probe.hpp"
'''
# Same serialization types, with CPU-only clock and device stubs.
scene = (SRC / 'scene_receipt.hpp').read_text()
prefix += r"""
using HRESULT=int;
constexpr HRESULT S_OK=0,S_FALSE=1;
struct D3DVIEWPORT9 {DWORD X,Y,Width,Height;float MinZ,MaxZ;};
struct IDirect3DSurface9 {void Release(){}};
constexpr unsigned D3DBACKBUFFER_TYPE_MONO=0;
#define SUCCEEDED(hr) ((hr)>=0)
#define FAILED(hr) ((hr)<0)
static DWORD GetCurrentThreadId(){return 1;}
namespace bf2oe_scene {
inline uint64_t now(){return 1;}
inline uint64_t creation(){return 2;}
""" + scene[scene.index("struct Domain {"):]
main = r'''
}
int main(){
    // A busy intermediate scalar query returns zero even if both serial reads
    // succeed with the same value. Reject every such partial tuple.
    unsigned words[5]{1,2,3,4,5};
    assert(bf2oe_perf::complete_camera_words(3,3,words));
    assert(!bf2oe_perf::complete_camera_words(0,0,words));
    assert(!bf2oe_perf::complete_camera_words(3,4,words));
    for(unsigned i=0;i<5;++i){const auto saved=words[i];words[i]=0;
        assert(!bf2oe_perf::complete_camera_words(3,3,words));words[i]=saved;}
    bf2oe_perf::Job j;j.frames.resize(8);
    j.frames[0].diagnostic.summaryRowReadbacks=2;
    j.frames[1].diagnostic.gpuGlassDecisions=1;
    j.frames[1].diagnostic.k1GpuRetries=1;
    j.frames[1].diagnostic.summaryDirect=1;
    j.frames[2].diagnostic.independentCandidates=3;j.frames[2].diagnostic.independentAttempts=1;
    j.frames[2].diagnostic.pairedLodCandidates=2;j.frames[2].diagnostic.pairedLodAttempts=1;
    j.frames[2].diagnostic.hudPublished=1;j.frames[2].diagnostic.hudScoped=2;j.frames[2].diagnostic.hudSubmitted=1;j.frames[2].diagnostic.hudIndexMismatch=1;
    auto& coldHeat=j.frames[1].diagnostic.thermal;
    coldHeat.requested=coldHeat.maskReady=true;
    coldHeat.boundarySource="stock";coldHeat.boundaryOutcome="confirmed";coldHeat.maskState="cold";
    coldHeat.worldSoldierRejected=29;coldHeat.worldWornRejected=2;coldHeat.worldVehicleRejected=1;
    coldHeat.note_queue_rejection("world_heat_depth_shader_unproven");
    coldHeat.note_queue_rejection("later_rejection");
    coldHeat.note_consumer_denial("no_enemy_draw_queued");
    coldHeat.note_consumer_denial("later_denial");
    coldHeat.note_submission(true,false,true);
    auto& heat=j.frames[3].diagnostic.thermal;
    heat.highlightRequested=heat.maskReady=true;
    heat.boundarySource="v1";heat.boundaryOutcome="confirmed";heat.maskState="world";
    heat.wornQueued=3;heat.vehicleQueued=4;heat.worldSoldierQueued=5;
    heat.note_submission(false,true,false);
    auto& failedHeat=j.frames[4].diagnostic.thermal;
    failedHeat.highlightRequested=true;
    failedHeat.boundarySource="v1";failedHeat.boundaryOutcome="clear_failed";
    failedHeat.note_consumer_denial("world_boundary_unconfirmed");
    auto& replayFailed=j.frames[6].diagnostic.thermal;
    replayFailed.highlightRequested=true;
    replayFailed.boundarySource="v1";replayFailed.boundaryOutcome="confirmed";
    replayFailed.replayFailure="world_heat_depth_format_or_size";
    replayFailed.note_consumer_denial("world_heat_no_published_frame");
    auto& changedTarget=j.frames[5].diagnostic.thermal;
    changedTarget.requested=changedTarget.maskReady=true;
    changedTarget.boundarySource="stock";changedTarget.boundaryOutcome="confirmed";
    changedTarget.maskState="world";
    changedTarget.note_consumer_denial("world_heat_lens_color_target_changed");
    changedTarget.note_submission(true,false,true);
    j.frames[2].diagnostic.summaryReadTicks=765;
    j.frames[2].diagnostic.overlayRaster=432;
    bf2oe_fov_probe::Sample p{};p.player=100;p.actor=200;p.weapon=300;p.zoom=400;
    p.cameraCallSerial=17;p.receiverSerial=9;p.receiver=0x12340000;
    p.receiverVptr=0x21000000;p.receiverSlot18=0x21000018;p.receiverThread=15;
    p.nativeCurrent=50;p.nativeTarget=30;p.nativeDefault=90;p.receiverRawBits=0x42480000;
    std::array<std::uint32_t,37> k{};k[0]=p.player;k[11]=63;k[13]=76;
    auto begin=[&](unsigned n){auto& f=j.frames[n];f.serial=n+1;f.mode=1;
        f.diagnostic.submittedLensRatio=1.5f;f.diagnostic.lastComposite.begin(n,1,k,p);};
    auto& range=j.frames[0].diagnostic;
    range.rejectedDraw={10,0,18,42,16};
    range.rejectedRows={0,0,1065353216,0,0,0,1065353216,0};
    range.priorRangeChecks=6;range.priorRangePasses=2;range.priorRangeAlternateFirst=1;
    range.priorRangeRejects[bf2oe_perf::EarlyAlphaState]=3;
    // 0: no attempt, not S_OK/visible by default.
    // 1: composite helper returned without invoking/accepting a draw.
    begin(1);j.frames[1].diagnostic.lastComposite.complete(false,true,0,"not_drawn");
    j.frames[1].diagnostic.lastComposite.native_returned(1,1,0);
    // 2: helper failure before a draw, native draw retained.
    begin(2);j.frames[2].diagnostic.lastComposite.complete(false,true,0x80070057u,"settings");
    j.frames[2].diagnostic.lastComposite.native_returned(1,2,0);
    // 3: DrawPrimitiveUP accepted, later state restoration failed.
    begin(3);j.frames[3].diagnostic.lastComposite.complete(true,false,0x80004005u,"restore_failed");
    j.frames[3].diagnostic.lastComposite.native_returned(1,3,0);
    j.frames[3].mode=0; // Ending Off must not relabel the attempt's Normal mode.
    // 4: two attempts; only the last tuple/result survives in the bounded slot.
    begin(4);auto& multi=j.frames[4].diagnostic.lastComposite;
    multi.maskPath="live";multi.edgeReserve=.125f;multi.regionPercent=-5;
    multi.complete(false,true,0x80004005u,"first_failed");multi.native_returned(1,4,0x88760868u);
    k[11]=56;k[13]=52;p.receiverSerial=10;p.cameraCallSerial=18;
    multi.begin(4,2,k,p); // Force attempt, different candidate and receiver observation.
    assert(multi.attempts==2&&!multi.returned&&!multi.nativeReturned);
    multi.complete(true,true,0,"drawn");multi.native_returned(2,4,0);
    // 5: actual camera changes after the draw; finish_frame telemetry is separate.
    begin(5);auto& later=j.frames[5].diagnostic;
    later.lastComposite.maskPath="rows";later.lastComposite.edgeReserve=.125f;later.lastComposite.largeReserve=.2f;
    later.lastComposite.complete(true,true,0,"drawn");later.lastComposite.native_returned(1,5,0);
    later.actualCameraAttempt=99;later.actualCameraCurrentBits=0x42200000;
    later.actualCameraOutputBits=0x42300000;
    assert(later.lastComposite.candidateProbeWords[7]==18);
    assert(later.lastComposite.candidateProbeWords[23]==10);
    assert(later.lastComposite.candidateProbeWords[27]==0x42480000);
    // 6: unknown helper outcome (e.g. exception), unchanged native draw returns.
    begin(6);j.frames[6].diagnostic.lastComposite.native_returned(1,6,0);
    // 7: composite API accepted, native draw later fails. No visible assertion.
    begin(7);j.frames[7].diagnostic.lastComposite.complete(true,true,0,"drawn");
    j.frames[7].diagnostic.lastComposite.native_returned(1,7,0x88760868u);
    // Nested original/addon draw publishes a newer attempt: the outer wrapper
    // cannot replace the inner draw's HRESULT, or attach itself if it did not
    // attempt a composite at all. A new Present can reuse the ordinal, not epoch.
    bf2oe_perf::CompositeAttempt nested;
    nested.begin(10,1,k,p);const auto outer=nested.attempts;
    nested.begin(10,1,k,p);nested.native_returned(nested.attempts,10,7);
    nested.native_returned(outer,10,9);assert(nested.nativeHr==7);
    nested.native_returned(0,10,9);assert(nested.nativeHr==7);
    nested={};nested.begin(11,1,k,p);
    nested.native_returned(1,10,9);assert(!nested.nativeReturned);
    nested.native_returned(1,11,0);assert(nested.nativeReturned&&nested.nativeHr==0);
    std::cout<<bf2oe_perf::json(j);
}
'''
with tempfile.TemporaryDirectory(prefix='lens-frame-diagnostic-') as directory:
    source = Path(directory) / 'fixture.cpp'
    exe = Path(directory) / 'fixture'
    source.write_text(prefix + serializer[start:end] + main)
    subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-I' + str(SRC), str(source), '-o', str(exe)], check=True)
    document = json.loads(subprocess.check_output([str(exe)], text=True))

frames = document['frames']
assert frames[0]['sceneReceipt']['waterPhase']=='unknown'
assert frames[0]['sceneReceipt']['lastClearHr'] is None
reject=frames[0]['diagnostic']['firstProjectionReject']
assert reject['draw']==[10,0,18,42,16] and reject['projectionWords']==[0,0,1065353216,0,0,0,1065353216,0]
assert 'firstProjectionReject' not in frames[1]['diagnostic']
heat=frames[3]['diagnostic']['thermal']
assert heat['highlightRequested'] and heat['highlightSubmitted'] and heat['maskReady']
assert heat['worldWornQueued']==3 and heat['worldVehicleQueued']==4 and heat['worldSoldierQueued']==5
assert heat['boundarySource']=='v1' and heat['boundaryOutcome']=='confirmed' and heat['maskState']=='world'
assert heat['worldMaskSubmitted'] and not heat['paletteOnlySubmitted'] and heat['consumerDenial'] is None
idle = frames[0]['diagnostic']['thermal']
assert not idle['highlightRequested'] and not idle['maskReady']
assert idle['boundarySource']=='none' and idle['boundaryOutcome']=='not_entered' and idle['maskState']=='none'
assert idle['firstQueueRejection'] is None and idle['replayFailure'] is None and idle['consumerDenial'] is None
cold = frames[1]['diagnostic']['thermal']
assert cold['requested'] and cold['maskReady'] and cold['maskState']=='cold'
assert cold['boundarySource']=='stock' and cold['boundaryOutcome']=='confirmed'
assert cold['worldSoldierRejected']==29 and cold['worldWornRejected']==2 and cold['worldVehicleRejected']==1
assert cold['firstQueueRejection']=='world_heat_depth_shader_unproven' and cold['consumerDenial']=='no_enemy_draw_queued'
assert cold['compositeSubmitted'] and cold['paletteOnlySubmitted'] and not cold['worldMaskSubmitted']
failed = frames[4]['diagnostic']['thermal']
assert failed['boundarySource']=='v1' and failed['boundaryOutcome']=='clear_failed'
assert failed['maskState']=='none' and not failed['maskReady'] and not failed['highlightSubmitted']
assert failed['replayFailure'] is None and failed['consumerDenial']=='world_boundary_unconfirmed'
replay_failed = frames[6]['diagnostic']['thermal']
assert replay_failed['boundaryOutcome']=='confirmed' and replay_failed['maskState']=='none'
assert replay_failed['replayFailure']=='world_heat_depth_format_or_size'
assert replay_failed['consumerDenial']=='world_heat_no_published_frame'
changed = frames[5]['diagnostic']['thermal']
assert changed['maskReady'] and changed['maskState']=='world' and changed['paletteOnlySubmitted']
assert changed['consumerDenial']=='world_heat_lens_color_target_changed' and not changed['worldMaskSubmitted']
assert frames[0]['diagnostic']['summaryRowReadbacks'] == 2
assert frames[1]['diagnostic']['gpuGlassDecisions'] == 1
assert frames[1]['diagnostic']['summaryRowReadbacks'] == 0
assert frames[1]['diagnostic']['k1GpuRetries'] == 1
assert frames[2]['diagnostic']['wholeGlassDiscs'] == 0
assert frames[2]['diagnostic']['independentCandidates']==3 and frames[2]['diagnostic']['independentAttempts']==1
assert frames[2]['diagnostic']['pairedLodCandidates']==2 and frames[2]['diagnostic']['pairedLodAttempts']==1
assert frames[2]['diagnostic']['hudClip'] == dict(published=1, scoped=2, noMask=0, ownerMismatch=0, indexMismatch=1, submitted=1, bypass=0, failed=0)
assert frames[1]['diagnostic']['summaryPath']['direct'] == 1
assert frames[2]['diagnostic']['summaryTicks']['read'] == 765
assert frames[2]['diagnostic']['overlayTicks']['raster'] == 432
records = [f['diagnostic']['lastComposite'] for f in frames]
assert records[0] == {'version': 1, 'attempts': 0}
assert records[1]['returned'] and not records[1]['drawApiAccepted'] and records[1]['resultHRESULT'] == 0
assert records[2]['resultHRESULT'] == 0x80070057 and not records[2]['drawApiAccepted']
assert records[3]['drawApiAccepted'] and not records[3]['stateRestored']
assert frames[3]['mode'] == 0 and records[3]['mode'] == 1
assert records[4]['attempts'] == 2 and records[4]['mode'] == 2
assert records[4]['maskKey'][11:14:2] == [56, 52]
assert records[4]['nativeDrawHRESULT'] == 0 and records[4]['resultHRESULT'] == 0
assert 'maskPath' not in records[4]
assert abs(records[5]['largeEdgeReserveFraction']-.2)<1e-6
assert records[5]['maskPath']=='rows' and records[5]['edgeReserveFraction']==.125 and records[5]['regionScalePercent']==0
assert records[5]['candidateProbeWords'][7] == 18
assert records[5]['candidateProbeWords'][23] == 10
assert frames[5]['diagnostic']['actualCameraAttempt'] == 99
assert frames[5]['diagnostic']['actualCameraCurrentBits'] != records[5]['candidateProbeWords'][27]
assert records[6]['returned'] is False
for key in ['drawApiAccepted', 'stateRestored', 'resultHRESULT']:
    assert records[6][key] is None
assert records[6]['nativeDrawHRESULT'] == 0
assert records[7]['drawApiAccepted'] and records[7]['nativeDrawHRESULT'] == 0x88760868
for n in range(1, 8):
    assert records[n]['rendererPresentInterval'] == n
    assert len(records[n]['maskKey']) == 37 and len(records[n]['candidateProbeWords']) == 29
    assert frames[n]['diagnostic']['submittedLensRatio'] == 1.5
semantics = document['evidenceSemantics']
assert semantics['submittedLensRatio'] == 'CPU_compositor_attempt_input_not_draw_success'
assert semantics['actualCamera'] == 'last_verified_CPU_camera_at_finish_frame_not_selected_draw'
assert semantics['commonRenderFrameKnown'] is False
assert semantics['angleUnitKnown'] is False and semantics['projectionAxisKnown'] is False
assert semantics['firstLatchSeed'] == 'not_instrumented'
assert semantics['finalVisiblePixels'] == 'not_read_back'
assert len(document['stageNames']) == 20 and document['stageNames'][19] == 'legacyCropReadback'
assert len(document['counterNames']) == 15 and document['counterNames'][14] == 'legacyCroppedReadbacks'
prior = frames[0]['diagnostic']['priorDrawRange']
assert (prior['testedDraws'], prior['passed'], prior['alternateFirst']) == (6, 2, 1)
assert prior['rejected']['alpha_state'] == sum(prior['rejected'].values()) == 3
assert frames[1]['diagnostic']['priorDrawRange']['testedDraws'] == 0
assert all(f['diagnostic']['version'] == 63 for f in frames)

# Production-wiring checks, not an emulation of the D3D device.
component = (SRC / 'component.cpp').read_text()
lens = component[component.index('bool Device::consume_aperture('):component.index('HRESULT Device::try_lens(')]
assert 'if(!failed&&bf2oe_perf::complete_camera_words(before,after,values))' in component
assert lens.index('diag.lastComposite.begin(') < lens.index('masked_zoom::render_gpu_data(')
assert lens.index('diag.lastComposite.complete(') < lens.index('if(!result.restored){')
wrapper = component[component.index('HRESULT Device::DrawIndexedPrimitive('):]
assert wrapper.index('const auto compositeAttemptsBefore=') < wrapper.index('composedThisDraw=try_lens(')
assert 'const auto compositeAttempt=!replacing&&wrapperDiag.lastComposite.attempts!=compositeAttemptsBefore?' in wrapper
assert wrapper.index('const auto compositeAttempt=') < wrapper.index('const HRESULT hr=')
assert 'native_returned(compositeAttempt,compositeInterval,uint32_t(hr))' in wrapper
assert wrapper.index('const HRESULT hr=') < wrapper.index('wrapperDiag.lastComposite.native_returned(')
assert wrapper.count('return real->DrawIndexedPrimitive(type,base,minimum,vertices,first,primitives);') == 2
assert 'static constexpr size_t History=120,Post=60;' in serializer
assert 'imageReadbacksByF6\\":0' in serializer
# Every new runtime operation is a bounded local copy/result recording, not a
# callback, GPU read/query/flush, log write, pointer dereference or allocation.
for fragment in ['diag.lastComposite.begin(frameSerial,unsigned(mode),key,current);',
                 'diag.lastComposite.complete(result.drawn,result.restored,uint32_t(result.hr),result.stage);']:
    assert component.count(fragment) == 1

print('PASS: production F6 serializer + Sample116; 8 result/provenance scenarios; 20 stages, 15 counters and prior-draw diagnostics; no D3D/game execution')
