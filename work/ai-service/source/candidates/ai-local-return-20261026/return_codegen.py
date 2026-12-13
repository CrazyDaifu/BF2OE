"""Owner-thread generation-bound return; emitted into existing private image."""
import runpy
from pathlib import Path
g=runpy.run_path(str(Path(__file__).with_name('hold_codegen.py')))
globals().update({k:v for k,v in g.items() if not k.startswith('_')})
TAG=0x31544E52 # RNT1
HELPER=0xEC00
RETURNED=GEN_NATIVE_RETURNED # GEN eligibility tombstone; reset by ready_generation; release invalidates ready_sequence
ACCEPTED=0x100
DUPLICATE=0x101
REJECTED=0x102

def emit(c,allocation):
    c.emit('60');load(c,BX,SI,0x18);imm(c,DI,allocation+0x410000)
    c.label('r_scan');load(c,AX,DI);cmpi(c,AX,2);c.branch('0f85','r_next')
    load(c,AX,DI,0xC4);cmpi(c,AX,TAG);c.branch('0f85','r_next')
    load(c,AX,DI,8);cmp(c,AX,BX);c.branch('0f85','r_next')
    c.emit('64a124000000');load(c,CX,DI,12);cmp(c,AX,CX);c.branch('0f85','r_next')
    imm(c,AX,2);imm(c,CX,3);c.emit('f00fb10f');c.branch('0f84','r_claim')
    c.label('r_next');add(c,DI,0x10000);cmpi(c,DI,allocation+0x490000);c.branch('0f82','r_scan');c.branch('e9','r_none')
    c.label('r_claim')
    for off,value in ((0x4C,0),(12,1),(0x44,2),(FAULT,0)):
        load(c,AX,BP,off);cmpi(c,AX,value);c.branch('0f85','r_reject')
    load(c,AX,DI,0xC8);cmpi(c,AX,1);c.branch('0f85','r_reject')
    load(c,AX,DI,4);cmpi(c,AX,0);c.branch('0f84','r_reject')
    imm(c,DX,allocation+GEN);imm(c,CX,GEN_COUNT)
    c.label('r_gen');load(c,AX,DX);cmp(c,AX,BX);c.branch('0f84','r_found')
    add(c,DX,GEN_STRIDE);c.emit('49');c.branch('0f85','r_gen');c.branch('e9','r_reject')
    c.label('r_found')
    for off,packet in ((4,12),(8,16),(12,20),(16,0x54),(20,0x58),(24,24)):
        load(c,AX,DX,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','r_reject')
    load(c,AX,DX,8);cmpi(c,AX,0);c.branch('0f84','r_reject')
    load(c,AX,DX,28);cmpi(c,AX,RETURNED);c.branch('0f84','r_duplicate')
    cmpi(c,AX,1);c.branch('0f85','r_reject')
    # The outer pending precheck already validates raw state, map and thread.
    # Repeat identity/held/fresh checks at the commit point, using owner pointers.
    for off,value in ((0,1),(0x10,0),(8,0),(12,0xffffffff)):
        load(c,AX,BX,off);cmpi(c,AX,value);c.branch('0f85','r_reject')
    for off,genoff in ((0x1C,12),(0x20,24)):
        load(c,AX,BX,off);load(c,CX,DX,genoff);cmp(c,AX,CX);c.branch('0f85','r_reject')
    held_address(c,allocation,DX,SI)
    for off,genoff in ((0,8),(4,4),(8,0),(12,24)):
        load(c,AX,SI,off);load(c,CX,DX,genoff);cmp(c,AX,CX);c.branch('0f85','r_reject')
    # Commit ownership before opening the normal native continuation.
    mset(c,DX,28,RETURNED);mset(c,SI,0,0)
    mset(c,DI,0x9C,ACCEPTED);mset(c,DI,0,5);imm(c,AX,1);c.branch('e9','r_done')
    c.label('r_duplicate');mset(c,DI,0x9C,DUPLICATE);mset(c,DI,0,5);imm(c,AX,1);c.branch('e9','r_done')
    c.label('r_reject');mset(c,DI,0x9C,REJECTED);mset(c,DI,0,5)
    c.label('r_none');imm(c,AX,0)
    c.label('r_done');store(c,SP,28,AX);c.emit('61c3')
