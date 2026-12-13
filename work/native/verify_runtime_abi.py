"""A runtime consumer must share the producer ABI identity; never use a private version literal."""
from pathlib import Path
import re,json,struct
R=Path(__file__).resolve().parent;T=R.parent
source=(R/'runtime.cpp').read_text(encoding='utf-8-sig')+(R/'runtime_config.generated.hpp').read_text(encoding='utf-8-sig')
version=int(re.search(r'static const u32 RuntimeConfigVersion\s*=\s*(\d+)\s*;',source).group(1))
abi=json.loads((T/'bf2-native/native-config-generated.json').read_text())
assert abi['ConfigVersion']==version and abi['ConfigWords']*4==abi['ConfigBytes']
registered=json.loads((T/'bf2-native/settings-registry.json').read_text(encoding='utf-8-sig'))['runtimeAbi']
assert (version,abi['ConfigWords'],abi['ConfigBytes'])==(registered['configVersion'],registered['configWords'],registered['configBytes'])
for p in R.rglob('*'):
 if p.suffix in ('.h','.cpp'):
  assert not re.search(r'RuntimeConfig\.version\s*(?:==|!=|<=|>=|<|>)\s*\d+',p.read_text(encoding='utf-8-sig')),('Private ABI literal',p)
assert 'RuntimeConfig.version==RuntimeConfigVersion' in (R/'action_core/JetP1.h').read_text(encoding='utf-8-sig')
meta=json.loads((T/'artifacts/bf2-native-v440/runtime.json').read_text())
data=(T/'artifacts/bf2-native-v440/runtime-template.exe').read_bytes()
assert struct.unpack_from('<II',data,meta['config_offset'])==(0x32434642,version)
assert meta.get('config_version',meta['jetpack']['config_version'])==version
project=json.loads((T/'bf2-native/project.json').read_text(encoding='utf-8-sig'))
assert project['NativeConfigVersion']==version,'Host/native ABI mismatch'
report={'Status':'PASS','ConfigVersion':version,'Consumer':'central producer constant, no independent version literals','NativeTemplateAndHost':'MATCH','Gameplay':'NOT_ASSERTED'}
(T/'runtime-abi-check.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print('RUNTIME_ABI_CONTRACT_PASS',version)
