"""Offline B420 pose sampling differential. Builds only a temporary x86 test DLL."""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

B420_SHA = 'f34587e6975df383ff7e43ab30175f4e365d784ed79302e7fcf8a1fe3b8f1f0c'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def clip_records(data):
    """Pack validated BAF v4 streams into the test fixture's 16-bit offsets."""
    version, bones = struct.unpack_from('<IH', data)
    at = 6 + 2 * bones
    frames, precision = struct.unpack_from('<IB', data, at)
    at += 5
    require(version == 4 and 1 < frames <= 1024 and 0 < precision <= 16
            and 0 < bones <= 256, 'Unsupported clip')
    yield struct.pack('<3I', bones, frames, precision)
    for _ in range(bones):
        size, = struct.unpack_from('<H', data, at)
        at += 2
        words = bytearray()
        offsets = []
        for _ in range(7):
            n, = struct.unpack_from('<H', data, at)
            at += 2
            end = at + n * 2
            require(end <= len(data), 'Truncated component')
            seen = 0
            while at < end:
                head, step = data[at:at+2]
                count = head & 127
                require(count and step == (2 if head & 128 else count + 1), 'Invalid RLE')
                seen += count
                words.extend(data[at:at+2*step])
                at += 2 * step
            require(at == end and seen == frames, 'Component length mismatch')
            offsets.append(len(words) // 2)
        require(len(words) == size * 2, 'Bone length mismatch')
        yield struct.pack('<7H', *offsets) + words
    require(at == len(data), 'Unexpected trailing data')


def stage(source, target, digest):
    data = source.read_bytes()
    require(hashlib.sha256(data).hexdigest() == digest, 'Unexpected reference: ' + str(source))
    target.write_bytes(data)

def reference_image(repo):
    """Reuse the build's B420 normalization without creating a game executable."""
    imported = repo / 'work/inputs/stock-bf2-150.gz'
    if imported.is_file():
        sys.path.insert(0, str(repo / 'build-tools'))
        try:
            from build import read_bundled_baseline, read_json
            definition = read_json(repo / 'work/bf2-native/current-catalog-definition.json')
            data = read_bundled_baseline(definition)
        finally:
            sys.path.pop(0)
    else:
        data = (repo / 'work/artifacts/bf2-native-v440/baseline.exe').read_bytes()
    require(hashlib.sha256(data).hexdigest() == B420_SHA, 'Unexpected B420 reference')
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--scratch', type=Path, required=True)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--preload', action='store_true', help='Test load-time background BAF decoding and retirement')
    modes.add_argument('--parallel', action='store_true', help='Run the mixed native jobs fixture with PW Aoppo')
    parser.add_argument('--library', action='store_true', help='With --preload, verify every bf2 3p BAF in groups')
    parser.add_argument('--karkand', action='store_true', help='Use the BF2 Karkand house mesh for --parallel')
    args = parser.parse_args()
    if args.karkand and not args.parallel:
        parser.error('--karkand requires --parallel')
    if args.library and not args.preload:
        parser.error('--library requires --preload')
    repo = Path(__file__).resolve().parents[2]
    sys.path.insert(0, str(repo / 'tests-495'))
    from test_default_side_crosshair import vc_environment
    with tempfile.TemporaryDirectory(dir=args.scratch.resolve()) as tmp:
        wd = Path(tmp)
        os.environ['TMP'] = os.environ['TEMP'] = tmp
        env, compiler = vc_environment()
        (wd / 'reference.bin').write_bytes(reference_image(repo))
        stage(args.game / 'msvcr71.dll', wd / 'msvcr71.dll',
              '8094af5ee310714caebccaeee7769ffb08048503ba478b879edfef5f1a24fefe')
        total = 0
        raw_clips = []
        with zipfile.ZipFile(args.game / 'mods/bf2/Objects_client.zip') as z, (wd / 'clips').open('wb') as out:
            for key in ('runforward', 'reload', 'walkforward', 'prone'):
                names = sorted(x for x in z.namelist() if '/3p/' in x.lower() and x.lower().endswith(key+'.baf'))
                require(len(names) >= 3, 'Missing clips: ' + key)
                for name in names[:3]:
                    require(z.getinfo(name).file_size <= 4000000, 'Oversized clip')
                    print(name)
                    raw = z.read(name)
                    if args.preload:
                        raw_clips.append(raw)
                    packed = b''.join(clip_records(raw))
                    bones, frames = struct.unpack_from('<II', packed)
                    total += bones * frames * 5
                    require(total <= 500000, 'Fixture budget exceeded')
                    out.write(packed)
        if args.parallel:
            from replay_sight_bounds import replay
            replay(args.game, wd, wd / "bounds", karkand=args.karkand)
        flags = ['/DBF2OE_JOB_TRIAL'] if args.parallel else []
        if args.preload:
            flags.append('/DBF2OE_PRELOAD_TRIAL')
            with (wd/'raw').open('wb') as stream:
                for raw in raw_clips:
                    stream.write(struct.pack('<I', len(raw)))
                    stream.write(raw)
        if args.library:
            with zipfile.ZipFile(args.game / 'mods/bf2/Objects_client.zip') as z, (wd/'library').open('wb') as out:
                files = sorted(n for n in z.namelist() if '/3p/' in n.lower() and n.lower().endswith('.baf'))
                require(0 < len(files) <= 20000, 'Invalid library count')
                out.write(struct.pack('<I', len(files)))
                for name in files:
                    require(z.getinfo(name).file_size <= 4000000, 'Oversized library input')
                    raw = z.read(name)
                    packed = b''.join(clip_records(raw))
                    require(struct.unpack_from('<I', packed)[0] <= 255, 'Track count not representable')
                    out.write(struct.pack('<I', len(raw)) + raw + packed)
        subprocess.run([compiler, *flags, '/nologo', '/LD', '/O2', '/MT', '/EHsc', '/fp:strict',
                        '/std:c++17', str(Path(__file__).resolve().with_name('sight_shadow.cpp')),
                        '/Fe:shadow.dll', '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=wd, env=env, check=True)
        subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe', 'shadow.dll,Run'],
                       cwd=wd, timeout=75, check=True)
        result = (wd / 'result').read_text()
        print(result)
        if args.preload:
            import re
            checks = re.findall(r'preload exact (\d+) root excluded=(\d+)', result)
            require(len(checks) == 3 and all(int(n) > 0 and int(n)+int(m) == total for n,m in checks),
                    'Missing animation comparisons')
            require(result.endswith('PASS\n') and result.count('preload exact') == 3,
                    'Incomplete load lifecycle test')
            if args.library:
                require(f'library clips={len(files)} ' in result, 'Missing library results')
            import pefile
            from replay_pose_lifetime import compare, check_loader
            image = pefile.PE(data=(wd/'reference.bin').read_bytes(), fast_load=True).get_memory_mapped_image()
            check_loader(image, raw_clips)
            with (wd/'tables').open('rb') as stream:
                for control in (0x7f, 0x27f, 0x37f):
                    dense = [stream.read(8 * 2 * 28) for _ in range(3)]
                    clips = [b''.join(clip_records(raw)) for raw in raw_clips[:3]]
                    compare(image, clips, control, dense)
                require(not stream.read(1), 'Trailing samples')
            print('PASS: worker tables through B420 per-bone replay')
            return
        if args.parallel:
            require(result.endswith('PASS\n') and result.count('parallel exact ' + str(total)) == 3
                    and result.count('ordered 2048 rays') == 3 and 'lifecycle PASS' in result
                    and result.count('policy=split') == 24,
                    'Incomplete mixed-job replay')
            return
        require(result.count('fullSWDifferences=0,0,0') == 12 and
                result.count('first pass ready=') == 3, 'Incomplete pose reuse study')
        require(result.endswith('PASS\n') and result.count(f'poses {total} exact') == 3,
                'Incomplete or inconsistent native replay')


if __name__ == '__main__':
    main()
