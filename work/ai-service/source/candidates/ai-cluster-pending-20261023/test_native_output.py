"""Run only the artificial mapped-V022 output/reset/release fixture."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seconds', type=float, default=4)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--vector-mode', choices=('normal', 'grow', 'empty'), default='normal')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='bf2-cluster-native-fixture-') as temp:
        raw = Path(temp)/'result.json'
        run = subprocess.run([str(HERE/'fixture_cluster.exe'), str(raw), str(args.seconds), args.vector_mode],
                             capture_output=True, text=True, timeout=args.seconds+10,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        if run.returncode:
            raise RuntimeError(f'fixture exit {run.returncode}: {run.stderr}')
        meta = json.loads(run.stdout.splitlines()[0])
        result = json.loads(raw.read_text())
        assert result['consumes'] == result['cycles']*2 > 0
        assert result['native_calls'] == result['consumes']
        assert result['adopted_cycles'] == 0
        for field in ('matched_releases', 'mismatched_releases', 'next_request_resets'):
            assert result[field] == result['consumes']
        assert result['ordered_rows'] == [0xffff0000, 1, 2]
        assert result['wrong_fp'] == 0
        if result['cycles'] >= 6:
            assert result['fp_config_mask'] == 63
        if args.vector_mode != 'normal':
            assert result['vector_growth_calls'] == result['consumes']
            assert result['output_relocations'] == result['consumes']
        assert all(result[k] is True for k in ('prefix_append', 'cost_poison_not_read', 'fake_not_in_pool', 'native_rows_equal'))
        report = {'scope': 'ARTIFICIAL_V022_CLUSTER_NATIVE_OUTPUT_RESET_RELEASE',
                  'metadata': meta, 'result': result, 'fixture_exit_code': 0,
                  'game_runtime': False, 'native_allocator_tested': False,
                  'output_and_release_bytes': 'frozen E896 V022, mapped private fixture image',
                  'substitutions': ['bounded resize_zero', 'bounded output growth/relocation', 'DWORD placement copy', 'open insertion no-op',
                                    'list insert/size/erase', 'native A* fallback advance']}
        if args.output:
            args.output.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
        print(json.dumps(report))


if __name__ == '__main__':
    main()
