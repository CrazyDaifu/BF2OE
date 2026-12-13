from pathlib import Path
import hashlib,json
def prepare_hud_product(source,out):
 info=json.loads((source/'hud-product-component.json').read_text())
 binding=json.loads((source.parent/'hud-product'/'product-binding.json').read_text())
 if binding.get('templateProvenanceSHA256')!=info.get('nativeTemplateProvenanceSHA256'):raise ValueError('HUD product provenance identity differs from its verified source binding')
 native=(source.parent/'artifacts/bf2-native-v440/runtime-template.exe').read_bytes()
 if hashlib.sha256(native).hexdigest()!=info['nativeTemplateSHA256']:raise ValueError('HUD helper/parent build mismatch; rebuild component package')
 for stem,name in [('dll','BF2OE.HudCorrective.dll'),('loader','BF2OE.HudCorrectiveLoader.exe')]:
  body=(source/'Assets'/name).read_bytes()
  if len(body)!=info[stem+'Bytes'] or hashlib.sha256(body).hexdigest()!=info[stem+'SHA256']:raise ValueError('HUD helper identity mismatch')
 (out/'HudProductComponentInfo.g.cs').write_text('namespace BF2Patcher {internal static class HudProductComponentInfo {'+
  'internal const string NativeTemplateProvenanceSHA256="'+info['nativeTemplateProvenanceSHA256']+'";'+
  ''.join('internal const int '+stem.title()+'Length='+str(info[stem+'Bytes'])+'; internal const string '+stem.title()+'SHA256="'+info[stem+'SHA256']+'";' for stem in ('dll','loader'))+'}}\n')
