"""Replay the crawl camera merge against B420 and local first-person animations."""

import argparse
import hashlib
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from zipfile import ZipFile

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_FPCW

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests-495'))
from test_default_side_crosshair import vc_environment

B420_SHA = 'f34587e6975df383ff7e43ab30175f4e365d784ed79302e7fcf8a1fe3b8f1f0c'
SAMPLER = 0x7FCD10
DATA, OUTPUT, STOP, TRAP, STACK = 0x20000000, 0x20000040, 0x20000080, 0x200000c0, 0x21008000
HEADER_SIZE = 80
TRACK_SIZE = 16
SCAR_FOLDER = 'weapons/handheld/mw_scar/animations/1p/'
CRAWL_CLIPS = ROOT / 'work/resource-pack/r24-source/crawl/common/animations/crawl/1p'

FIXTURE = r'''
extern "C" int _fltused = 0;
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*, long, long);
#pragma intrinsic(_InterlockedCompareExchange)
using u32 = unsigned int;
using u8 = unsigned char;
template<class T> static T Field(void* p, u32 offset) {
    return *reinterpret_cast<T*>(static_cast<u8*>(p) + offset);
}
#include "crawl_camera.hpp"
extern "C" __declspec(dllexport) unsigned __cdecl storage_size() { return sizeof(CrawlCamera::Storage); }
extern "C" __declspec(dllexport) unsigned __cdecl merge_test(void* source, u32* replacement, CrawlCamera::Storage* storage) {
    return CrawlCamera::merge(source, replacement, *storage, reinterpret_cast<CrawlCamera::Sample>(0x7fcd10));
}
static u32 fixtureRecords[4][20];
static u32 fixtureEpoch = 1;
static u32 (*RecordsAt(u32))[20] { return fixtureRecords; }
static u32 EpochAt(u32) { return fixtureEpoch; }
static struct { u32 cloneFull, cloneCreated; } DirectionTelemetry;
'''

CLONE_FIXTURE = r'''
extern "C" __declspec(dllexport) unsigned __cdecl fixture_moving_parts(void* address, u32 mask) {
    for (auto& clone : clones) if (clone.bundle == address) return PreserveMovingParts(clone, mask);
    return 2;
}
extern "C" __declspec(dllexport) unsigned __cdecl set_fixture_arms(unsigned lane, const u32* source) {
    Copy(fixtureRecords[lane], source, 20);
    return 1;
}
extern "C" __declspec(dllexport) unsigned __cdecl advance_fixture_epoch() {
    return ++fixtureEpoch;
}
extern "C" __declspec(dllexport) unsigned __cdecl reload_fixture_source(void* source) {
    InvalidateCrawlClip(source);
    return 1;
}
extern "C" __declspec(dllexport) unsigned __cdecl make_fixture_clone(void* trigger, void* bundle, void* context) {
    Clone* clone = MakeClone(trigger, bundle, context);
    return clone ? (unsigned)clone->bundle : 0;
}
'''


def compile_fixture(folder):
    env, compiler = vc_environment()
    env.update(TEMP=str(folder), TMP=str(folder))
    directional = (ROOT / 'work/crawl/directional.cpp').read_text(encoding='utf-8')
    native_order = directional[directional.index('static const u32 NativeClipOrder[4]'):
                               directional.index('static void NoteOriginalAnimation(')]
    clone = directional[directional.index('struct ClipSource {'):directional.index('static bool PreserveMovingParts(')]
    grip = (ROOT / 'work/crawl/canonical_grip.hpp').read_text(encoding='utf-8')
    reader = grip[grip.index('static bool GripAssetFrame('):grip.index('static void* GripNamedTrigger(')]
    parts = '#include "plane_kernel.hpp"\n' + reader + '#include "crawl_parts.hpp"\n'
    (folder / 'fixture.cpp').write_text(FIXTURE + native_order + clone + parts + CLONE_FIXTURE, encoding='utf-8')
    subprocess.run([
        compiler, '/nologo', '/O2', '/GS-', '/Zl', '/LD', '/std:c++17',
        '/I' + str(ROOT / 'work/crawl'), 'fixture.cpp', '/link', '/MACHINE:X86',
        '/NODEFAULTLIB', '/NOENTRY', '/NOIMPLIB', '/FIXED', '/BASE:0x22000000',
    ], cwd=folder, env=env, check=True)
    return (folder / 'fixture.dll').read_bytes()


class NativeReplay:
    def __init__(self, baseline, crt, fixture):
        self.machine = Uc(UC_ARCH_X86, UC_MODE_32)
        image = baseline.read_bytes()
        assert hashlib.sha256(image).hexdigest() == B420_SHA, 'Expected exact B420 baseline'
        game, _ = self.map_pe(image)
        _, exports = self.map_pe(crt.read_bytes())
        for library in game.DIRECTORY_ENTRY_IMPORT:
            if library.dll.lower() == b'msvcr71.dll':
                for entry in library.imports:
                    name = (entry.name or b'').decode('ascii')
                    if name in {'modf', '_CIacos'}:
                        self.write(entry.address, 'I', exports[name])
        _, self.fixture = self.map_pe(fixture)
        self.machine.mem_map(DATA, 0x100000)
        self.machine.mem_map(STACK - 0x8000, 0x10000)
        self.write(0x87f5d8, 'I', TRAP)
        self.machine.mem_write(TRAP, b'\xcc')  # The off-line resampler must never call rand().
        self.machine.reg_write(UC_X86_REG_FPCW, 0x37f)
        self.cursor = DATA + 0x1000

    def map_pe(self, data):
        pe = pefile.PE(data=data)
        base = pe.OPTIONAL_HEADER.ImageBase
        self.machine.mem_map(base, (pe.OPTIONAL_HEADER.SizeOfImage + 4095) & ~4095)
        self.machine.mem_write(base, pe.get_memory_mapped_image())
        exports = {sym.name.decode('ascii'): base + sym.address
                   for sym in getattr(getattr(pe, 'DIRECTORY_ENTRY_EXPORT', None), 'symbols', ())
                   if sym.name and not getattr(sym, 'forwarder', None)}
        return pe, exports

    def write(self, address, fmt, *values):
        self.machine.mem_write(address, struct.pack('<' + fmt, *values))

    def read(self, address, fmt):
        fmt = '<' + fmt
        return struct.unpack(fmt, self.machine.mem_read(address, struct.calcsize(fmt)))

    def reserve(self, count):
        address = self.cursor
        self.cursor += (count + 15) & ~15
        assert self.cursor < DATA + 0x100000
        return address

    def call(self, address, receiver, args=(), native=False):
        self.write(STACK, 'I' * (len(args) + 1), STOP, *args)
        self.machine.reg_write(UC_X86_REG_ECX, receiver)
        self.machine.reg_write(UC_X86_REG_ESP, STACK)
        self.machine.emu_start(address, STOP, count=10000 if native else 1000000)
        stopped = self.machine.reg_read(UC_X86_REG_EIP)
        assert stopped == STOP, (hex(address), hex(stopped))
        assert self.machine.reg_read(UC_X86_REG_ESP) == STACK + 4 * (1 + len(args) * native)
        return self.machine.reg_read(UC_X86_REG_EAX)

    def load_baf(self, raw, length, loop):
        # Mirror the native loader's compressed storage, without invoking file I/O.
        version, count = struct.unpack_from('<IH', raw)
        assert version == 4 and 0 < count <= 255
        bones = struct.unpack_from('<' + 'H' * count, raw, 6)
        assert len(set(bones)) == count
        frames, precision = struct.unpack_from('<IB', raw, 6 + 2 * count)
        assert 1 <= frames <= 65535
        cursor = 11 + 2 * count
        track_data, indices, offsets = bytearray(), [], []
        for _ in bones:
            capacity, = struct.unpack_from('<H', raw, cursor)
            cursor += 2
            indices.append(len(track_data))
            boundaries = []
            position = 0
            for channel in range(7):
                words, = struct.unpack_from('<H', raw, cursor)
                cursor += 2
                if channel:
                    boundaries.append(position)
                track_data += raw[cursor:cursor + 2 * words]
                cursor += 2 * words
                position += words
            assert capacity == position
            offsets.append(boundaries)
        assert cursor == len(raw)
        asset = self.reserve(HEADER_SIZE)
        id_table = self.reserve(count * 2)
        mapping = self.reserve((max(bones) + 1) * 2)
        tracks = self.reserve(count * TRACK_SIZE)
        data = self.reserve(len(track_data))
        self.machine.mem_write(data, bytes(track_data))
        self.write(id_table, 'H' * count, *bones)
        inverse = {bone: ordinal for ordinal, bone in enumerate(bones)}
        self.write(mapping, 'H' * (max(bones) + 1), *(inverse.get(bone, 65535) for bone in range(max(bones) + 1)))
        for i, (bounds, offset) in enumerate(zip(offsets, indices, strict=True)):
            self.write(tracks + i * TRACK_SIZE, '6HI', *bounds, data + offset)
        self.write(asset, 'BB', 1, int(loop))
        self.write(asset + 8, 'ff', length, 1 / length)
        self.write(asset + 0x14, 'f', -2)
        self.write(asset + 0x24, 'IIIIII', 0xffffffff, count, id_table, mapping, max(bones), min(bones))
        self.write(asset + 0x3c, 'HBBI', frames, count, precision, tracks)
        return asset, bones, frames

    def sample(self, asset, bone, time):
        self.call(SAMPLER, asset, (bone, float_bits(time), OUTPUT, OUTPUT + 16, float_bits(1.0)), native=True)
        pose = self.read(OUTPUT, '7f')
        assert all(map(math.isfinite, pose))
        return pose

    def merge(self, source, replacement):
        return bool(self.call(self.fixture['merge_test'], 0, (source, replacement, self.storage)))

    def motion_list(self, clips):
        trigger = self.reserve(14 * 4)
        bundle = self.reserve(12 * 4)
        vector = self.reserve(4)
        root = self.reserve(16)
        nodes = [self.reserve(16) for _ in clips]
        self.write(vector, 'I', bundle)
        self.write(trigger + 8, 'III', vector, vector + 4, vector + 4)
        self.write(bundle + 4, 'II', root, len(nodes))
        self.write(root, 'II', nodes[0], nodes[-1])
        for i, (node, clip) in enumerate(zip(nodes, clips, strict=True)):
            self.write(node, 'IIII', nodes[i+1] if i+1 < len(nodes) else root,
                       nodes[i-1] if i else root, 0, clip)
        return trigger, bundle, self.reserve(4)

    def clone(self, inputs):
        return self.call(self.fixture['make_fixture_clone'], 0, inputs)


def float_bits(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def angle_error(a, b):
    dot = math.fsum(x * y for x, y in zip(a[:4], b[:4])) / (math.hypot(*a[:4]) * math.hypot(*b[:4]))
    return math.degrees(2 * math.acos(min(1.0, abs(dot))))


def check_direction(vm, source_bytes, replacement_bytes, loop):
    source_length, replacement_length = 1.3, 0.8
    source, source_bones, source_frames = vm.load_baf(source_bytes, source_length, loop)
    before, arm_bones, arm_frames = vm.load_baf(replacement_bytes, replacement_length, loop)
    candidate, _, _ = vm.load_baf(replacement_bytes, replacement_length, loop)
    assert 0 in source_bones and source_frames == 101
    assert arm_bones == tuple(range(1, 54)) and arm_frames == 60
    snapshot = bytes(vm.machine.mem_read(source, HEADER_SIZE))
    arm_tracks, = vm.read(candidate + 0x40, 'I')
    descriptors = bytes(vm.machine.mem_read(arm_tracks, len(arm_bones) * TRACK_SIZE))
    vm.storage = vm.reserve(vm.call(vm.fixture['storage_size'], 0))
    assert vm.merge(source, candidate), 'Valid camera-bearing source was rejected'
    assert snapshot == vm.machine.mem_read(source, HEADER_SIZE), 'Native source header changed'
    merged_tracks, = vm.read(candidate + 0x40, 'I')
    assert merged_tracks != arm_tracks
    assert descriptors == vm.machine.mem_read(merged_tracks + TRACK_SIZE, len(descriptors)), 'Arm descriptors changed'
    assert vm.read(candidate + 8, 'ff') == vm.read(before + 8, 'ff')
    assert vm.read(candidate + 0x3c, 'H') == (arm_frames,)
    sampled = [p / 512 for p in range(513)] + [-0.021, -0.001, 1.001, 1.021, 2.6]
    sampled_arms = (0.0, 0.039, 0.21, 0.62, 0.899, 0.999, 1.0, 1.001)
    max_angle = max_translation = max_motion = 0.0
    first = vm.sample(candidate, 0, 0)
    for phase in sampled:
        wanted = vm.sample(source, 0, phase * source_length)
        actual = vm.sample(candidate, 0, phase * replacement_length)
        max_angle = max(max_angle, angle_error(wanted, actual))
        max_translation = max(max_translation, math.dist(wanted[4:], actual[4:]))
        max_motion = max(max_motion, angle_error(first, actual))
    assert max_motion > 5.0, max_motion
    for bone in arm_bones:
        for phase in sampled_arms:
            time = phase * replacement_length
            assert vm.sample(before, bone, time) == vm.sample(candidate, bone, time), (bone, time)
    if loop:
        for source_asset, length in ((source, source_length), (candidate, replacement_length)):
            first = vm.sample(source_asset, 0, 0)
            assert angle_error(first, vm.sample(source_asset, 0, length)) < 0.01
    return max_angle, max_translation, len(sampled) + len(sampled_arms) * len(arm_bones)


def check_fallbacks(vm, with_camera, without_camera):
    absent, _, _ = vm.load_baf(without_camera, 1.3, True)
    candidate, _, _ = vm.load_baf(without_camera, 0.8, True)
    snapshot = bytes(vm.machine.mem_read(candidate, HEADER_SIZE))
    vm.storage = vm.reserve(vm.call(vm.fixture['storage_size'], 0))
    assert vm.merge(absent, candidate), 'A source with no camera must retain the replacement'
    assert snapshot == vm.machine.mem_read(candidate, HEADER_SIZE)
    assert vm.sample(candidate, 0, 0.2) == (0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0)
    bad, bones, _ = vm.load_baf(with_camera, 1.3, True)
    mapping, = vm.read(bad + 0x30, 'I')
    vm.write(mapping, 'H', len(bones))
    snapshot = bytes(vm.machine.mem_read(candidate, HEADER_SIZE))
    assert not vm.merge(bad, candidate), 'Out-of-range camera mapping was accepted'
    vm.write(mapping, 'H', 65535)
    assert not vm.merge(bad, candidate), 'Missing camera map conflicts with an authored camera ID'
    assert snapshot == vm.machine.mem_read(candidate, HEADER_SIZE)
    tall_source, _, _ = vm.load_baf(with_camera, 1.3, True)
    vm.write(candidate + 0x3f, 'B', 15)
    snapshot = bytes(vm.machine.mem_read(candidate, HEADER_SIZE))
    assert not vm.merge(tall_source, candidate), 'Unrepresentable camera translation was accepted'
    assert snapshot == vm.machine.mem_read(candidate, HEADER_SIZE)
    vm.write(candidate + 0x3f, 'B', 14)
    snapshot = bytes(vm.machine.mem_read(candidate, HEADER_SIZE))
    vm.write(tall_source + 0x24, 'I', 1)
    assert vm.merge(tall_source, candidate), 'A lower bound above camera must preserve the missing-track path'
    assert snapshot == vm.machine.mem_read(candidate, HEADER_SIZE)
    vm.write(tall_source + 0x24, 'I', 0xffffffff)
    vm.write(tall_source + 0x3c, 'H', 1)
    assert not vm.merge(tall_source, candidate), 'Singleton camera asset must fall back safely'
    vm.write(tall_source + 0x3c, 'H', 101)
    vm.write(tall_source + 1, 'B', 0)
    assert not vm.merge(tall_source, candidate), 'Loop/nonloop mismatch must fall back'
    assert snapshot == vm.machine.mem_read(candidate, HEADER_SIZE)
    vm.write(tall_source + 1, 'B', 1)
    vm.write(tall_source + 0x44, 'If', 10, 0.1)
    original = bytes(vm.machine.mem_read(tall_source, HEADER_SIZE))
    destination_noise = vm.read(candidate + 0x44, 'II')
    assert vm.merge(tall_source, candidate), 'Authored track with native noise metadata was rejected'
    assert vm.read(candidate + 0x44, 'II') == destination_noise
    assert original == vm.machine.mem_read(tall_source, HEADER_SIZE)


def check_clone_wiring(vm, sources, arms):
    # The native list order verified for MovementTrigger is F/B/R/L.
    ordered = ('forward', 'backward', 'right', 'left')
    native = [vm.load_baf(sources[direction], 1.3, True)[0] for direction in ordered]
    private = {direction: vm.load_baf(data, 1.3, True)[0] for direction, data in arms.items()}
    for index, direction in enumerate(reversed(ordered)):
        assert vm.call(vm.fixture['set_fixture_arms'], 0, (index, private[direction]))

    def inspect(bundle, original):
        head, count = vm.read(bundle + 4, 'II')
        assert count == 4
        node, = vm.read(head, 'I')
        for i, direction in enumerate(ordered):
            nxt, _, _, candidate = vm.read(node, 'IIII')
            assert vm.read(candidate + 8, 'ff') == vm.read(original[0] + 8, 'ff')
            for phase in (0.0, 0.129, 0.476, 0.748, 0.998, 1.002):
                time = 1.3 * phase
                wanted = vm.sample(original[i], 0, time)
                actual = vm.sample(candidate, 0, time)
                assert angle_error(wanted, actual) < 0.3, (direction, phase)
                assert vm.sample(private[direction], 33, time) == vm.sample(candidate, 33, time)
            node = nxt
        assert node == head

    inputs = vm.motion_list(native)
    four = vm.clone(inputs)
    assert four and vm.clone(inputs) == four, 'Unchanged source must reuse the existing clone'
    inspect(four, native)
    moving = vm.fixture['fixture_moving_parts']
    assert vm.call(moving, 0, (four, 0x7fff)) == 0, 'SCAR rigid followers must keep replacement'
    # Same header and descriptor allocation with a different camera data block.
    changed = vm.load_baf(sources['forward'], 1.3, True)[0]
    changed_inputs = vm.motion_list([changed])
    initial = vm.clone(changed_inputs)
    assert initial
    tracks, = vm.read(changed + 0x40, 'I')
    other_tracks, = vm.read(native[1] + 0x40, 'I')
    def descriptor(asset, tracks, bone):
        mapping, = vm.read(asset + 0x30, 'I')
        index, = vm.read(mapping + 2 * bone, 'H')
        assert index != 65535
        return tracks + index * TRACK_SIZE

    vm.machine.mem_write(descriptor(changed, tracks, 0),
                         bytes(vm.machine.mem_read(descriptor(native[1], other_tracks, 0), TRACK_SIZE)))
    renewed = vm.clone(changed_inputs)
    assert renewed and renewed != initial
    # Replace one accessory with a hand track to model independent motion.
    # The clone falls back only for the observed dynamic part, not a rigid slot.
    vm.machine.mem_write(descriptor(changed, tracks, 55),
                         bytes(vm.machine.mem_read(descriptor(changed, tracks, 7), TRACK_SIZE)))
    assert vm.call(moving, 0, (renewed, 0)) == 0
    assert vm.call(moving, 0, (renewed, 2)) == 0
    assert vm.call(moving, 0, (renewed, 1)) == 1
    assert vm.call(moving, 0, (renewed, 2)) == 0
    assert vm.call(moving, 0, (renewed, 3)) == 1
    vm.call(vm.fixture['reload_fixture_source'], 0, (changed,))
    assert vm.call(moving, 0, (renewed, 0)) == 1
    one = vm.clone(vm.motion_list(native[:1]))
    assert one
    inspect(one, [native[0]] * 4)
    absent = private['forward']
    no_camera = vm.clone(vm.motion_list([absent] * 4))
    assert no_camera, 'Ordinary arm-only replacement must survive all-absent camera tracks'
    head, = vm.read(no_camera + 4, 'I')
    first, = vm.read(head, 'I')
    first_asset, = vm.read(first + 12, 'I')
    assert vm.read(first_asset + 0x28, 'I') == (53,)
    assert not vm.clone(vm.motion_list([native[0], absent, *native[2:]])), 'Mixed camera presence must use native movement'
    malformed = vm.motion_list(native)
    head, = vm.read(malformed[1] + 4, 'I')
    vm.write(head + 4, 'I', 0)
    assert not vm.clone(malformed), 'Malformed native motion list must use native movement'
    assert vm.call(vm.fixture['reload_fixture_source'], 0, (absent,))
    assert vm.clone(inputs) == four, 'Unrelated reload should keep the selected clone'
    assert vm.call(vm.fixture['reload_fixture_source'], 0, (native[2],))
    reloaded = vm.clone(inputs)
    assert reloaded and reloaded != four, 'Reloaded direction must not reuse the baked camera'
    inspect(reloaded, native)
    inspect(four, native)  # Earlier native instances may still own this clone.
    assert vm.call(vm.fixture['advance_fixture_epoch'], 0) == 2
    replacement = vm.clone(inputs)
    assert replacement and replacement != reloaded, 'Changed resource epoch must not reuse a baked camera'
    inspect(replacement, native)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, required=True, help='BF2 folder for offline replay only')
    parser.add_argument('--baseline', type=Path, default=ROOT / 'work/artifacts/bf2-native-v440/baseline.exe')
    args = parser.parse_args()
    task_temp = ROOT.parents[3] / 'temp' if ROOT.parent.name == 'BF2OE-5.2.0' else ROOT / 'temp'
    task_temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=task_temp, prefix='crawl-camera-') as temp:
        fixture = compile_fixture(Path(temp))
        vm = NativeReplay(args.baseline, args.game / 'msvcr71.dll', fixture)
        with ZipFile(args.game / 'mods/bf2/Objects_server.zip') as archive:
            names = {name.lower(): name for name in archive.namelist()}
            checks = 0
            source_assets, arm_assets = {}, {}
            for direction in ('forward', 'backward', 'left', 'right'):
                source = archive.read(names[SCAR_FOLDER + f'1p_m4_prone{direction}.baf'])
                suffix = 'arms' if direction == 'forward' else direction
                arms = (CRAWL_CLIPS / f'bf2nm_crawl_m249_scar_{suffix}_a1.baf').read_bytes()
                source_assets[direction], arm_assets[direction] = source, arms
                for loop in (True, False):
                    degrees, metres, count = check_direction(vm, source, arms, loop)
                    assert degrees < 0.3 and metres < 0.0001, (direction, loop, degrees, metres)
                    checks += count
                    print(f'{direction:8} loop={int(loop)} camera residual {degrees:.4f} deg / {metres*1000:.3f} mm')
            check_fallbacks(vm, source, arms)
            check_clone_wiring(vm, source_assets, arm_assets)
        print(f'CRAWL_CAMERA_PASS B420_PAIR_CHECKS={checks} plus sparse, malformed, clock, RNG and clone wiring')


if __name__ == '__main__':
    main()
