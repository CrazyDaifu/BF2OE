"""Install/restore this test DLL only while BF2 is stopped."""
import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import bridge_support

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# User chose root deployment and will disable BF2OE's private AI DLL route.
TARGET = Path('G:/BF2/AIDLL.dll')
STATE = ROOT/'temp/deployment/ai-joint-bridge-20261024'


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest().upper()


def stopped():
    result = subprocess.run(['tasklist','/FI','IMAGENAME eq BF2.exe','/FO','CSV','/NH'],
                            capture_output=True, text=True, check=True)
    if any(row and row[0].lower() == 'bf2.exe' for row in csv.reader(io.StringIO(result.stdout))):
        raise RuntimeError('请先退出 BF2，再运行本入口；游戏运行中不能替换 AIDLL.dll。')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=('install','restore'))
    args = parser.parse_args()
    stopped()
    abi = bridge_support.manifest()
    candidate = bridge_support.BRIDGE/'output/AIDLL.dll'
    if digest(candidate) != abi['image_sha256']:
        raise ValueError('candidate DLL differs from current bridge build')
    record = STATE/'DEPLOYMENT.json'
    if args.operation == 'install':
        import run
        run.require_validation()
        current = digest(TARGET)
        if current == abi['image_sha256']:
            print('当前已安装本候选。')
            return
        # This is a concrete replacement: retain the exact prior bytes if they
        # are not the already-frozen, recoverable V022 distribution.
        baseline = ROOT/'releases/published/V022/AIDLL.dll'
        STATE.mkdir(parents=True, exist_ok=True)
        rollback = baseline if current == abi['base_sha256'] else STATE/('AIDLL-before-'+current[:12]+'.dll')
        if rollback != baseline and not rollback.exists():
            shutil.copyfile(TARGET, rollback)
        if digest(rollback) != current:
            raise ValueError('rollback bytes do not match the current installed DLL')
        if record.exists():
            old = json.loads(record.read_text(encoding='utf-8'))
            if old['before_sha256'] != current and old['candidate_sha256'] != current:
                raise RuntimeError('安装状态与上次记录不同，请先检查 '+str(record))
        state = dict(target=str(TARGET), rollback=str(rollback), before_sha256=current,
                     candidate_sha256=abi['image_sha256'])
        record.write_text(json.dumps(state, ensure_ascii=False, indent=2), encoding='utf-8')
        stopped()  # Immediately before the only live-file write.
        if digest(TARGET) != current:
            raise RuntimeError('AIDLL changed during installation preparation')
        shutil.copyfile(candidate, TARGET)
        if digest(TARGET) != abi['image_sha256']:
            raise RuntimeError('installed candidate readback mismatch; restore with the saved deployment record')
        print('已安装协作桥测试 AIDLL。重新启动游戏并进图后，运行 Run_Combined_AI_Test.cmd。')
    else:
        state = json.loads(record.read_text(encoding='utf-8'))
        rollback = Path(state['rollback'])
        if digest(rollback) != state['before_sha256']:
            raise ValueError('rollback source differs from the exact pre-install DLL')
        current = digest(TARGET)
        if current == state['before_sha256']:
            print('当前已是安装前版本。')
            return
        if current != state['candidate_sha256']:
            raise ValueError('installed DLL was changed by another operation; refusing to overwrite it')
        stopped()
        shutil.copyfile(rollback, TARGET)
        if digest(TARGET) != state['before_sha256']:
            raise RuntimeError('restore readback mismatch')
        print('已恢复安装前的 AIDLL。')


if __name__ == '__main__':
    main()
