using System;using System.IO;using System.Text;using System.Linq;using System.Collections.Generic;using System.Text.RegularExpressions;
namespace BF2Patcher {
 internal sealed class CustomKitProgression {
  internal const string MinimalUnlockScript="# coding: utf-8\ndef accept_kill(event):\n    return True\n\ndef unlock_level(progress):\n    levels = progress['levels']\n    step = progress['kills'] // progress['kills_per_level']\n    if progress['slot'] not in (2, 3):\n        if step:\n            return levels[-1]\n        return 0\n    return levels[min(step, len(levels) - 1)]\n";
  internal const string MinimalTravelerScript="# coding: utf-8\ndef accept_kill(event):\n    return True\n\ndef traveler_trigger(progress):\n    return progress['kills'] % progress['kills_per_level'] == 0\n";
  internal const string LegacyDefaultScript="# coding: utf-8\n# 逐级解锁示例，新配置默认关闭；已保存的开关状态保持。\n# 同类仅最高优先级的启用项生效。\n# 可与另一类规则同时启用；列表中较低的同类启用项会被覆盖。\n# 应用本模板会把界面阈值恢复为 5，仍须手动勾选启用。\n# 使用 BF2 内置 Python 2.3 语法，保存为 UTF-8；整个脚本最多 8192 字节。\n#\n# 计数范围：本地玩家本回合内，按阵营、兵种分别累计。\n# 只有对应兵种主武器造成的敌方击杀会进入此示例；自杀、队友、其他武器不计。\n# 换兵种后使用该兵种自己的计数；回合重置、重新连接或本地玩家身份变化会重置。\n# 不要把返回的装备等级当成数组下标，真实解锁级可能是 0、2、5 等非连续数值。\n\ndef accept_kill(event):\n    # event 是运行器已核实的本地击杀事件。此模式的 is_enemy/is_primary 均为 True。\n    # team / victim_team：攻击者 / 受害者阵营，1 或 2。\n    # class_index：0特种、1狙击、2突击、3补给、4工程、5医疗、6反坦克。\n    # weapon / kit：实际武器 / 兵种的调用代码，不是界面显示名。\n    # attacker_index / victim_index：本回合玩家索引；round_epoch：当前回合状态代号。\n    # 以下可选筛选仅影响“是否计入本示例”，不会绕过装备池或准入条件：\n    # if event['team'] != 1:\n    #     return False\n    # if event['class_index'] != 2:\n    #     return False\n    # if event['weapon'] != 'usrif_m16a2':\n    #     return False\n    # 必须返回真正的 bool：True 计数，False 不计数；不要返回 1、None 或字符串。\n    return event['is_enemy'] and event['is_primary']\n\ndef unlock_level(progress):\n    # kills：含本次已接受击杀的累计数；不会在普通死亡或出生时自动清零。\n    # kills_per_level：界面“每累计杀敌”的值，1..1000；此模板默认 5。\n    # team / class_index：当前计数所属阵营和兵种；round_epoch：当前回合状态代号。\n    # levels：当前兵种实际存在、升序且不重复的装备解锁级，首项一定为 0。\n    # current_level：这次事件计算之前已开放的真实等级。\n    # 每满 N 人前进一个实际等级，到末级后保持末级。\n    index = progress['kills'] // progress['kills_per_level']\n    levels = progress['levels']\n    # 返回 levels 中的整数，不能返回 bool、虚构等级或数组下标。\n    return levels[min(index, len(levels) - 1)]\n";
  internal const string PreviousDefaultScript="# coding: utf-8\n# 武器逐级解锁示例：默认关闭；保存的开关和阈值保持。\n# 同类仅最高优先级的启用项生效，可与旅行者同时运行。\n# 本地玩家本回合按阵营、兵种、栏位 1..8 分别计数。\n# 仅使用击杀事件携带的真实武器来源；缺失、无法匹配或跨栏歧义不计。\n# 不读取当前手持武器来猜测延迟投射物来源；自杀和队友击杀不计。\n# 使用 Python 2.3 语法和 UTF-8；脚本最多 8192 字节。\n\ndef accept_kill(event):\n    # slot 是已唯一核实的击杀武器栏位；1刀、2副武器、3主武器。\n    # 4..8 按当前模组的真实栏位，不能跨栏推进。\n    # is_primary 兼容旧自定义脚本，仅 slot == 3 时为 True。\n    # team/victim_team：阵营1或2；class_index：当前兵种0..6。\n    # weapon/kit：实际模板调用代码，不是中文显示名。\n    # attacker_index/victim_index：本回合玩家索引；round_epoch：状态代号。\n    # 可按 slot、team、class_index 或 weapon 筛选，但不能绕过装备准入。\n    return event['is_enemy']\n\ndef unlock_level(progress):\n    # kills 仅属于本阵营、本兵种、本栏位；普通死亡或出生不清零。\n    # slot 与 event 相同；kills_per_level 为界面阈值1..1000，默认5。\n    # levels 是该栏位合法装备池实际等级，升序且不重复，首项为0。\n    # 例如 (0, 2, 5)，返回真实等级，不要返回数组下标或 bool。\n    # current_level 为此前已开放等级；不能倒退，达到末级后保持。\n    # 回合重置、重新连接或本地身份变化会清除全部计数。\n    levels = progress['levels']\n    step = progress['kills'] // progress['kills_per_level']\n    return levels[min(step, len(levels) - 1)]\n";
  internal const string DefaultScript="# coding: utf-8\n# 武器逐级解锁示例：默认关闭；保存的开关和阈值保持。\n# 同类仅最高优先级的启用项生效，可与旅行者同时运行。\n# 本地玩家同一阵营跨兵种共享各栏进度；换阵营或新对局清零，死亡/同队换兵种保留。\n# 仅使用击杀事件携带的真实武器来源；缺失、无法匹配或跨栏歧义不计。\n# 不读取当前手持武器来猜测延迟投射物来源；自杀和队友击杀不计。\n# 使用 Python 2.3 语法和 UTF-8；脚本最多 8192 字节。\n\ndef accept_kill(event):\n    # slot 是已唯一核实的击杀武器栏位；1刀、2副武器、3主武器。\n    # 2 副武器、3 主武器仍各自逐级；其它栏在本局首次实际解锁后统一全开。\n    # is_primary 兼容旧自定义脚本，仅 slot == 3 时为 True。\n    # team/victim_team：阵营1或2；class_index：当前兵种0..6。\n    # weapon/kit：实际模板调用代码，不是中文显示名。\n    # attacker_index/victim_index：本回合玩家索引；round_epoch：状态代号。\n    # 可按 slot、team、class_index 或 weapon 筛选，但不能绕过装备准入。\n    return event['is_enemy']\n\ndef unlock_level(progress):\n    # kills 属于当前玩家本阵营的本栏位，跨兵种共享；普通死亡或出生不清零。\n    # slot 与 event 相同；kills_per_level 为界面阈值1..1000，默认5。\n    # levels 是该栏位合法装备池实际等级，升序且不重复，首项为0。\n    # 例如 (0, 2, 5)，返回真实等级，不要返回数组下标或 bool。\n    # current_level 是共享解锁步数映射到当前兵种后的真实等级；不能倒退。\n    # 换阵营（含切回旧阵营）、新对局、重新连接或本地身份变化清除全部计数。\n    levels = progress['levels']\n    step = progress['kills'] // progress['kills_per_level']\n    if progress['slot'] not in (2, 3):\n        if step:\n            return levels[-1]\n        return 0\n    return levels[min(step, len(levels) - 1)]\n";
  internal const string LegacyTravelerScript="# coding: utf-8\n# 旅行者示例，默认关闭；同类仅最高优先级的启用项生效。\n# 可与另一类规则同时启用；列表中较低的同类启用项会被覆盖。\n# 应用本模板会把界面阈值恢复为 2，仍须手动勾选启用。\n# 使用 BF2 内置 Python 2.3 语法，保存为 UTF-8；整个脚本最多 8192 字节。\n#\n# 计数范围：当前本地玩家本回合的敌方击杀总数，不限定兵种主武器。\n# 全部阵营和兵种共用这份计数，换职业不清零；普通死亡、出生不清零。\n# 回合重置、重新连接或本地玩家身份变化会重置；不在跨回合档案中累计。\n# 返回 True 后，在伤害回调退出后的下一逻辑 tick 为当前仍存活的玩家立即换装，\n# 不必等待死亡或重生。随机兵种与主副武器由原生选择，仍遵守装备池和解锁条件。\n# 此规则只提出换装请求，不发布或提高解锁等级；开启旅行者不会赋予解锁权限。\n\ndef accept_kill(event):\n    # is_enemy：运行器已核实为敌方击杀；自杀、队友击杀不会计入。\n    # team / victim_team：攻击者 / 受害者阵营，1 或 2。\n    # class_index：0特种、1狙击、2突击、3补给、4工程、5医疗、6反坦克；未知为 None。\n    # weapon / kit：武器 / 兵种调用代码；缺失时为空字符串，不是显示名。\n    # attacker_index / victim_index：玩家索引；round_epoch：当前回合状态代号。\n    # 此模式没有 is_primary 字段，不会把装备名猜成“主武器”。\n    # 若只想让某些击杀计数，可取消对应条件的注释；未知字段值会被这些条件拒绝：\n    # if event['team'] != 1:\n    #     return False\n    # if event['class_index'] != 2:\n    #     return False\n    # if event['weapon'] != 'usrif_m16a2':\n    #     return False\n    # 必须返回 bool：True 计入总数，False 不计；不要返回 1、None 或字符串。\n    return event['is_enemy']\n\ndef traveler_trigger(progress):\n    # kills：含本次已接受击杀的本地玩家总数，跨兵种、阵营共用。\n    # kills_per_level：界面触发阈值，1..1000；字段名为兼容既有参数保留，默认 2。\n    # team / class_index：事件当前阵营和兵种；class_index 可能为 None。\n    # round_epoch：当前回合状态代号。旅行者的 progress 没有 levels/current_level。\n    # 必须返回 bool。True 请求本次换装，False 仅累计计数而不换装。\n    return progress['kills'] % progress['kills_per_level'] == 0\n\ndef unlock_level(progress):\n    # 仅供将此脚本切回“逐级解锁”模式时使用；旅行者不会调用此函数。\n    # 该模式才提供 levels/current_level，且只按对应兵种主武器分别计数。\n    index = progress['kills'] // progress['kills_per_level']\n    levels = progress['levels']\n    return levels[min(index, len(levels) - 1)]\n";
  internal const string PreviousTravelerScript="# coding: utf-8\n# 旅行者示例，默认关闭；同类仅最高优先级的启用项生效。\n# 可与另一类规则同时启用；列表中较低的同类启用项会被覆盖。\n# 应用本模板会把界面阈值恢复为 2，仍须手动勾选启用。\n# 使用 BF2 内置 Python 2.3 语法，保存为 UTF-8；整个脚本最多 8192 字节。\n#\n# 计数范围：当前本地玩家本回合的敌方击杀总数，不限定兵种主武器。\n# 全部阵营和兵种共用这份计数，换职业不清零；普通死亡、出生不清零。\n# 回合重置、重新连接或本地玩家身份变化会重置；不在跨回合档案中累计。\n# 返回 True 后，延迟 0.51 秒（原 0.01 秒增加 0.5 秒）再为仍存活且身份未变的玩家换装，\n# 不必等待死亡或重生。保留当前兵种和 4..8 栏，只随机 1、2、3 栏，仍遵守装备池和解锁条件。\n# 此规则只提出换装请求，不发布或提高解锁等级；开启旅行者不会赋予解锁权限。\n\ndef accept_kill(event):\n    # is_enemy：运行器已核实为敌方击杀；自杀、队友击杀不会计入。\n    # team / victim_team：攻击者 / 受害者阵营，1 或 2。\n    # class_index：0特种、1狙击、2突击、3补给、4工程、5医疗、6反坦克；未知为 None。\n    # weapon / kit：武器 / 兵种调用代码；缺失时为空字符串，不是显示名。\n    # attacker_index / victim_index：玩家索引；round_epoch：当前回合状态代号。\n    # 此模式没有 is_primary 字段，不会把装备名猜成“主武器”。\n    # 若只想让某些击杀计数，可取消对应条件的注释；未知字段值会被这些条件拒绝：\n    # if event['team'] != 1:\n    #     return False\n    # if event['class_index'] != 2:\n    #     return False\n    # if event['weapon'] != 'usrif_m16a2':\n    #     return False\n    # 必须返回 bool：True 计入总数，False 不计；不要返回 1、None 或字符串。\n    return event['is_enemy']\n\ndef traveler_trigger(progress):\n    # kills：含本次已接受击杀的本地玩家总数，跨兵种、阵营共用。\n    # kills_per_level：界面触发阈值，1..1000；字段名为兼容既有参数保留，默认 2。\n    # team / class_index：事件当前阵营和兵种；class_index 可能为 None。\n    # round_epoch：当前回合状态代号。旅行者的 progress 没有 levels/current_level。\n    # 必须返回 bool。True 请求本次换装，False 仅累计计数而不换装。\n    return progress['kills'] % progress['kills_per_level'] == 0\n\ndef unlock_level(progress):\n    # 仅供将此脚本切回“逐级解锁”模式时使用；旅行者不会调用此函数。\n    # 该模式才提供 levels/current_level，且按阵营、兵种、武器栏位分别计数。\n    index = progress['kills'] // progress['kills_per_level']\n    levels = progress['levels']\n    return levels[min(index, len(levels) - 1)]\n";
  internal const string TravelerScript="# coding: utf-8\n# 旅行者示例，默认关闭；同类仅最高优先级的启用项生效。\n# 可与另一类规则同时启用；列表中较低的同类启用项会被覆盖。\n# 应用本模板会把界面阈值恢复为 2，仍须手动勾选启用。\n# 使用 BF2 内置 Python 2.3 语法，保存为 UTF-8；整个脚本最多 8192 字节。\n#\n# 计数范围：当前本地玩家本回合的敌方击杀总数，不限定兵种主武器。\n# 全部阵营和兵种共用这份计数，换职业不清零；普通死亡、出生不清零。\n# 回合重置、重新连接或本地玩家身份变化会重置；不在跨回合档案中累计。\n# 返回 True 后，延迟 0.51 秒（原 0.01 秒增加 0.5 秒）再为仍存活且身份未变的玩家换装，\n# 出生或启用时保持普通配装，首次击杀达标后才换装；保留当前兵种和 4..8 栏。\n# 每次达标继续随机 1 栏；合并合法主/副武器池、按武器模板去重后只抽一把。\n# 清空 2、3 栏后把抽中武器放回其对应栏并自动切换，另一栏为空；仍遵守装备池和解锁条件。\n# 此规则只提出换装请求，不发布或提高解锁等级；开启旅行者不会赋予解锁权限。\n\ndef accept_kill(event):\n    # is_enemy：运行器已核实为敌方击杀；自杀、队友击杀不会计入。\n    # team / victim_team：攻击者 / 受害者阵营，1 或 2。\n    # class_index：0特种、1狙击、2突击、3补给、4工程、5医疗、6反坦克；未知为 None。\n    # weapon / kit：武器 / 兵种调用代码；缺失时为空字符串，不是显示名。\n    # attacker_index / victim_index：玩家索引；round_epoch：当前回合状态代号。\n    # 此模式没有 is_primary 字段，不会把装备名猜成“主武器”。\n    # 若只想让某些击杀计数，可取消对应条件的注释；未知字段值会被这些条件拒绝：\n    # if event['team'] != 1:\n    #     return False\n    # if event['class_index'] != 2:\n    #     return False\n    # if event['weapon'] != 'usrif_m16a2':\n    #     return False\n    # 必须返回 bool：True 计入总数，False 不计；不要返回 1、None 或字符串。\n    return event['is_enemy']\n\ndef traveler_trigger(progress):\n    # kills：含本次已接受击杀的本地玩家总数，跨兵种、阵营共用。\n    # kills_per_level：界面触发阈值，1..1000；字段名为兼容既有参数保留，默认 2。\n    # team / class_index：事件当前阵营和兵种；class_index 可能为 None。\n    # round_epoch：当前回合状态代号。旅行者的 progress 没有 levels/current_level。\n    # 必须返回 bool。True 请求本次换装，False 仅累计计数而不换装。\n    return progress['kills'] % progress['kills_per_level'] == 0\n\ndef unlock_level(progress):\n    # 仅供将此脚本切回“逐级解锁”模式时使用；旅行者不会调用此函数。\n    # 该模式才提供 levels/current_level，且按阵营、兵种、武器栏位分别计数。\n    index = progress['kills'] // progress['kills_per_level']\n    levels = progress['levels']\n    return levels[min(index, len(levels) - 1)]\n";
  internal bool Enabled;
  internal const string AccessScript="def allow_loadout(progress):\n    return (progress['seconds'] >= progress['minutes'] * 60 or\n            progress['kills'] >= progress['kills_per_level'])\n";
  internal string Mode="unlock";
  internal int KillsPerLevel=5,Minutes=3;
  internal string Script=DefaultScript;
  internal bool IsDefault { get { return !Enabled&&Mode=="unlock"&&KillsPerLevel==5&&Script==DefaultScript; } }
  internal CustomKitProgression Clone(){return (CustomKitProgression)MemberwiseClone();}
  internal static string UpgradeBuiltinScript(string mode,string source){if(source==null)return source;string normalized=source.Replace("\r\n","\n").Replace("\r","\n");if(mode=="unlock"&&(normalized==LegacyDefaultScript||normalized==PreviousDefaultScript))return DefaultScript;if(mode=="traveler"&&(normalized==LegacyTravelerScript||normalized==PreviousTravelerScript))return TravelerScript;return source;}
  internal void Validate(){
   if(Mode=="access"&&(Minutes<1||Minutes>1440))throw new InvalidDataException(UiLanguage.IsEnglish?"Time must be 1–1440 minutes.":"时间须为 1–1440 分钟。");
   if(Mode!="unlock"&&Mode!="traveler"&&Mode!="access")throw new InvalidDataException("Python 规则模式无效。");
   if(KillsPerLevel<1||KillsPerLevel>1000)throw new InvalidDataException("触发击杀数须为 1–1000。");
   if(String.IsNullOrWhiteSpace(Script)||Script.IndexOf('\0')>=0)throw new InvalidDataException("Python 规则不能为空或包含空字符。");
   try{if(new UTF8Encoding(false,true).GetByteCount(Script)>8192)throw new InvalidDataException("Python 规则最多 8192 字节。");}catch(EncoderFallbackException e){throw new InvalidDataException("Python 规则含无效 Unicode。",e);}
  }
 }
 internal sealed class CustomKitUnlockRule {
  internal string Equipment="",Title="",Condition="";
  internal int Teams=3,Classes=127,Contexts=16383;
  internal CustomKitUnlockRule Clone(){return (CustomKitUnlockRule)MemberwiseClone();}
 }
 internal sealed class CustomKitPythonRule {
  internal string Id="",Name="",Description="",Kind="unlock",Script=CustomKitProgression.DefaultScript;
  internal bool Enabled;
  internal int KillsPerLevel=5,Minutes=3;
  internal CustomKitPythonRule Clone(){return (CustomKitPythonRule)MemberwiseClone();}
  internal CustomKitProgression ToProgression(){return new CustomKitProgression{Enabled=Enabled,Mode=Kind,Minutes=Minutes,KillsPerLevel=KillsPerLevel,Script=Script};}
  internal void Apply(CustomKitProgression value){Enabled=value.Enabled;Kind=value.Mode;Minutes=value.Minutes;KillsPerLevel=value.KillsPerLevel;Script=value.Script;}
  internal static CustomKitPythonRule AccessPreset(){
   return new CustomKitPythonRule{Id="builtin_access",Kind="access",KillsPerLevel=50,Script=CustomKitProgression.AccessScript,
    Name=UiLanguage.IsEnglish?"Loadout access":"配装界面启用条件",
    Description=UiLanguage.IsEnglish?"Unlock LOADOUT when either the time or enemy kill target is reached. Death keeps progress. A new round resets it.":"本局进行时间或累计击杀敌人数任一达标，即可打开配装界面。死亡保留进度，新对局重置。"};
  }
  internal object SavedRule(){
   var item=new Dictionary<string,object>{{"id",Id},{"name",Name},{"description",Description},{"kind",Kind},{"enabled",Enabled},{"killsPerLevel",KillsPerLevel},{"script",Script}};
   if(Kind=="access")item.Add("minutes",Minutes);
   return item;
  }
  internal static CustomKitPythonRule Builtin(bool traveler,bool english=false){
   string name=traveler?(english?"Traveler":"旅行者"):(english?"Weapon progression":"武器逐级解锁");
   string description=traveler
    ?(english?"Request a loadout change 0.51 seconds after each kill target. The kit and slots 4–8 are retained. No unlock levels are granted.":"每达到一次击杀目标，延迟 0.51 秒随机换装。保留兵种和第 4–8 栏，不提高解锁等级。")
    :(english?"Primary and secondary slots progress separately. Kits on the same team share progress. Death preserves progress, changing teams or starting a round resets it.":"同阵营跨兵种共享进度，主、副武器分别按击杀目标逐级开放，其它栏首次实际解锁后全开。换阵营或新对局清零，死亡保留。");
   return new CustomKitPythonRule{Id=traveler?"builtin_traveler":"builtin_unlock",Name=name,Description=description,Kind=traveler?"traveler":"unlock",Enabled=false,KillsPerLevel=traveler?2:5,Script=traveler?CustomKitProgression.TravelerScript:CustomKitProgression.DefaultScript};
  }
 }
 // Policy stays in the host table and owned HUD declarations; native Config is unchanged.
 internal sealed class CustomKitCatalogOverride {
  internal string Code="",Alias="";
  internal int Category;
  internal static bool ValidCode(string code){return Regex.IsMatch(code??"",@"\A[A-Za-z0-9_-]{1,63}\z");}
  internal void Validate(){
   if(!ValidCode(Code)||Category<0||Category>8||Alias==null||Alias.Length>24||
      Alias.Any(c=>Char.IsControl(c)||c=='"'||c=='\\'||c==';')||(Category==0&&String.IsNullOrWhiteSpace(Alias)))
    throw new InvalidDataException(UiLanguage.IsEnglish?"Invalid code, category or alias. Use up to 24 characters without quotes, backslashes or semicolons.":"装备代码、分类或别名无效。别名最多 24 个字符，不能含双引号、反斜杠或分号。");
   try{new UTF8Encoding(false,true).GetByteCount(Alias);}
   catch(EncoderFallbackException e){throw new InvalidDataException(UiLanguage.IsEnglish?"Invalid Unicode in equipment alias.":"装备别名含无效 Unicode。",e);}
  }
 }
 internal sealed class CustomKitUnlockDocument {
  internal readonly List<CustomKitCatalogOverride> Catalog=new List<CustomKitCatalogOverride>();
  internal const int MaximumLength=262144,MaximumRules=128,AllContexts=16383;
  internal readonly List<CustomKitUnlockRule> Rules=new List<CustomKitUnlockRule>();
  internal readonly List<CustomKitPythonRule> PythonRules=new List<CustomKitPythonRule>();
  internal CustomKitProgression Progression=new CustomKitProgression();
  internal bool ContainsProgression;
  internal bool ContainsRuleMode;
  internal bool ContainsPythonRules;
  bool accessPresetOffered;
  internal List<CustomKitPythonRule> GetPythonRules(){if(ContainsPythonRules)return PythonRules;var result=new List<CustomKitPythonRule>{CustomKitPythonRule.AccessPreset()};if(ContainsProgression||ContainsRuleMode||!Progression.IsDefault){var legacy=new CustomKitPythonRule{Id="legacy_rule",Name="旧自定义规则",Description="从旧版配置迁移，保留原开关、阈值和完整脚本。"};legacy.Apply(Progression);result.Add(legacy);var independent=CustomKitPythonRule.Builtin(legacy.Kind=="unlock");independent.Enabled=false;independent.Description="旧版迁移补充的独立示例，默认关闭。"+independent.Description;result.Add(independent);}else{result.Add(CustomKitPythonRule.Builtin(false,UiLanguage.IsEnglish));result.Add(CustomKitPythonRule.Builtin(true,UiLanguage.IsEnglish));}return result;}
  internal void EnsurePythonRules(){
   if(!ContainsPythonRules){PythonRules.AddRange(GetPythonRules().Select(r=>r.Clone()));ContainsPythonRules=true;}
   else if(!accessPresetOffered&&PythonRules.Count<MaximumRules&&!PythonRules.Any(r=>r.Kind=="access"||String.Equals(r.Id,"builtin_access",StringComparison.OrdinalIgnoreCase))){
    PythonRules.Insert(0,CustomKitPythonRule.AccessPreset());
    try{Write();}catch(InvalidDataException){PythonRules.RemoveAt(0);}
   }
   accessPresetOffered=true;
  }
  internal List<CustomKitPythonRule> EffectivePythonRules(){return GetPythonRules().Where(r=>r.Enabled).GroupBy(r=>r.Kind,StringComparer.Ordinal).Select(g=>g.First()).ToList();}
  internal static int EffectiveMask(CustomKitUnlockRule rule){
   if(rule==null||rule.Teams<0||rule.Teams>3||rule.Classes<0||rule.Classes>127||rule.Contexts<0||rule.Contexts>AllContexts)throw new InvalidDataException("解锁规则范围无效。");
   int mask=0;for(int team=0;team<2;team++)if((rule.Teams&(1<<team))!=0)for(int category=0;category<7;category++)if((rule.Classes&(1<<category))!=0)mask|=1<<(team*7+category);return mask&rule.Contexts;
  }
  internal void Validate(){
   if(Catalog.Count>MaximumRules||Catalog.Select(c=>c.Code).Distinct(StringComparer.OrdinalIgnoreCase).Count()!=Catalog.Count)
    throw new InvalidDataException(UiLanguage.IsEnglish?"Edit at most 128 distinct equipment codes.":"分类和别名最多可自定义 128 个不同装备代码。");
   foreach(var entry in Catalog)entry.Validate();
   if(Progression==null)throw new InvalidDataException("Python 游戏规则配置缺失。");Progression.Validate();
   if(PythonRules.Count>MaximumRules)throw new InvalidDataException("Python 规则最多 "+MaximumRules+" 条。");var ids=new HashSet<string>(StringComparer.OrdinalIgnoreCase);foreach(var rule in PythonRules){if(rule==null||!Regex.IsMatch(rule.Id??"",@"\A[A-Za-z][A-Za-z0-9_-]{0,47}\z")||!ids.Add(rule.Id))throw new InvalidDataException("Python 规则 ID 无效或重复。");if(String.IsNullOrWhiteSpace(rule.Name)||rule.Name.Length>48||rule.Name.Any(c=>c<32)||rule.Description==null||rule.Description.Length>512||rule.Description.Any(c=>c<32&&c!='\n'))throw new InvalidDataException("Python 规则名称或简介无效。");try{new UTF8Encoding(false,true).GetBytes(rule.Name+rule.Description);}catch(EncoderFallbackException e){throw new InvalidDataException("Python 规则名称或简介含无效 Unicode。",e);}rule.ToProgression().Validate();}
   if(Rules.Count>MaximumRules)throw new InvalidDataException("解锁规则最多 "+MaximumRules+" 条。");var equipment=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
   foreach(var rule in Rules){
    if(rule==null||!Regex.IsMatch(rule.Equipment??"",@"\A[A-Za-z0-9_-]{1,63}\z")||!equipment.Add(rule.Equipment))throw new InvalidDataException("装备标识无效或重复。");
    if(rule.Title==null||rule.Title.Length>48||rule.Title.Any(c=>c<32))throw new InvalidDataException("规则标题无效。");try{new UTF8Encoding(false,true).GetBytes(rule.Title);}catch(EncoderFallbackException e){throw new InvalidDataException("规则标题含无效 Unicode。",e);}
    if(rule.Condition==null||rule.Condition!=""&&!Regex.IsMatch(rule.Condition,@"\A[A-Za-z][A-Za-z0-9_]{0,47}\z"))throw new InvalidDataException("自定义条件名称无效。");
    EffectiveMask(rule);if(rule.Condition==""&&rule.Contexts!=AllContexts)throw new InvalidDataException("无自定义条件时，条件结果须包含全部阵营与兵种。");
   }
  }
  internal string Write(){
   Validate();bool hasMode=ContainsRuleMode||Progression.Mode!="unlock",hasProgression=hasMode||!Progression.IsDefault||ContainsProgression;if(Catalog.Count==0&&Rules.Count==0&&!hasProgression&&!ContainsPythonRules)return "";var rules=Rules.Select(rule=>(object)new Dictionary<string,object>{{"equipment",rule.Equipment},{"title",rule.Title},{"teams",rule.Teams},{"classes",rule.Classes},{"condition",rule.Condition},{"contexts",rule.Contexts}}).ToArray();
   var root=new Dictionary<string,object>{{"schema",ContainsPythonRules?(accessPresetOffered?5:4):hasMode?3:hasProgression?2:1},{"rules",rules}};
   if(ContainsPythonRules)root.Add("pyrules",PythonRules.Select(rule=>rule.SavedRule()).ToArray());else if(hasProgression){var progression=new Dictionary<string,object>{{"enabled",Progression.Enabled},{"killsPerLevel",Progression.KillsPerLevel},{"script",Progression.Script}};if(hasMode)progression.Add("mode",Progression.Mode);root.Add("progression",progression);}
   if(Catalog.Count!=0){
    // Preserve legacy rule metadata without manufacturing a Python list.
    root.Add("ruleSchema",root["schema"]);root["schema"]=6;
    root.Add("catalog",Catalog.Select(c=>(object)new Dictionary<string,object>{{"code",c.Code},{"alias",c.Alias},{"category",c.Category}}).ToArray());
   }
   string value=Encoding.ASCII.GetString(StrictJson.Canonical(root));if(value.Length>MaximumLength)throw new InvalidDataException("解锁规则超过保存上限。");return value;
  }
  internal CustomKitUnlockDocument Clone(){return Read(Write());}
  static Dictionary<string,object> Map(object value,string label){var map=value as Dictionary<string,object>;if(map==null)throw new InvalidDataException(label+"须为对象。");return map;}
  static void Shape(Dictionary<string,object> map,params string[] fields){if(map.Count!=fields.Length||fields.Any(field=>!map.ContainsKey(field)))throw new InvalidDataException("解锁规则字段不完整或包含未知字段。");}
  static int Number(Dictionary<string,object> map,string key){object value;if(!map.TryGetValue(key,out value)||!(value is int))throw new InvalidDataException("解锁规则整数字段无效："+key);return (int)value;}
  static string Text(Dictionary<string,object> map,string key){object value;if(!map.TryGetValue(key,out value)||!(value is string))throw new InvalidDataException("解锁规则文字字段无效："+key);return (string)value;}
  internal static CustomKitUnlockDocument Read(string value){
   var document=new CustomKitUnlockDocument();if(value=="")return document;if(value==null||value.Length>MaximumLength)throw new InvalidDataException("解锁规则长度无效。");var root=Map(StrictJson.Parse(new UTF8Encoding(false,true).GetBytes(value),MaximumLength*3,3,true,MaximumRules,8192),"解锁规则");int schema=Number(root,"schema");
   if(schema==6){
    schema=Number(root,"ruleSchema");
    object data;if(!root.TryGetValue("catalog",out data)||!(data is object[]))throw new InvalidDataException(UiLanguage.IsEnglish?"Invalid equipment catalog.":"装备目录格式无效。");
    foreach(var row in (object[])data){
     var entry=Map(row,"catalog");Shape(entry,"code","alias","category");
     document.Catalog.Add(new CustomKitCatalogOverride{Code=Text(entry,"code"),Alias=Text(entry,"alias"),Category=Number(entry,"category")});
    }
    root.Remove("catalog");root.Remove("ruleSchema");
   }
   if(schema==1)Shape(root,"schema","rules");else if(schema==4||schema==5){document.accessPresetOffered=schema==5;Shape(root,"schema","rules","pyrules");document.ContainsPythonRules=true;var python=root["pyrules"] as object[];if(python==null)throw new InvalidDataException("Python 规则须为数组。");foreach(var item in python){var rule=Map(item,"Python 规则");bool access=Text(rule,"kind")=="access";if(access)Shape(rule,"id","name","description","kind","enabled","killsPerLevel","script","minutes");else Shape(rule,"id","name","description","kind","enabled","killsPerLevel","script");if(!(rule["enabled"] is bool))throw new InvalidDataException("Python 规则开关无效。");document.PythonRules.Add(new CustomKitPythonRule{Id=Text(rule,"id"),Name=Text(rule,"name"),Description=Text(rule,"description"),Kind=Text(rule,"kind"),Minutes=access?Number(rule,"minutes"):3,Enabled=(bool)rule["enabled"],KillsPerLevel=Number(rule,"killsPerLevel"),Script=Text(rule,"script")});}}else if(schema==2||schema==3){document.ContainsProgression=true;document.ContainsRuleMode=schema==3;Shape(root,"schema","rules","progression");var progression=Map(root["progression"],"Python 游戏规则");if(schema==3)Shape(progression,"enabled","killsPerLevel","script","mode");else Shape(progression,"enabled","killsPerLevel","script");if(!(progression["enabled"] is bool))throw new InvalidDataException("Python 规则开关无效。");document.Progression=new CustomKitProgression{Enabled=(bool)progression["enabled"],Mode=schema==3?Text(progression,"mode"):"unlock",KillsPerLevel=Number(progression,"killsPerLevel"),Script=Text(progression,"script")};}else throw new InvalidDataException("不支持的解锁规则版本。");var rules=root["rules"] as object[];if(rules==null)throw new InvalidDataException("解锁规则须为数组。");foreach(object item in rules){var rule=Map(item,"解锁规则项");Shape(rule,"equipment","title","teams","classes","condition","contexts");document.Rules.Add(new CustomKitUnlockRule{Equipment=Text(rule,"equipment"),Title=Text(rule,"title"),Teams=Number(rule,"teams"),Classes=Number(rule,"classes"),Condition=Text(rule,"condition"),Contexts=Number(rule,"contexts")});}if(document.Progression.Mode=="access")throw new InvalidDataException("Python 规则模式无效。");document.UpgradeBuiltinScripts();document.Validate();return document;
  }
  void UpgradeBuiltinScripts(){
   Progression.Script=CustomKitProgression.UpgradeBuiltinScript(Progression.Mode,Progression.Script);
   foreach(var rule in PythonRules){string upgraded=CustomKitProgression.UpgradeBuiltinScript(rule.Kind,rule.Script);if(upgraded!=rule.Script){rule.Script=upgraded;if(rule.Kind=="unlock"&&rule.Name=="主武器逐级解锁")rule.Name="武器逐级解锁";if(rule.Kind=="unlock"&&(rule.Description=="对应兵种主武器每累计 5 次敌方击杀，开放下一个实际装备等级。按阵营、兵种分别计数，初始仅开放等级 0。"||rule.Description=="同一武器栏每累计 5 次敌方击杀，仅开放该栏下一个实际装备等级。按阵营、兵种、栏位分别计数，初始仅开放等级 0。"))rule.Description=CustomKitPythonRule.Builtin(false).Description;if(rule.Kind=="traveler"&&(rule.Description=="每累计 2 次敌方击杀，为当前存活玩家随机切换兵种与合法主副武器。跨兵种共用回合计数，无需重生；仅换装，不提高解锁等级。"||rule.Description=="每累计 2 次敌方击杀，延迟 0.51 秒后保留当前兵种，仅随机 1、2、3 号武器栏。跨兵种共用回合计数，无需重生；仅换装，不提高解锁等级。"))rule.Description=CustomKitPythonRule.Builtin(true).Description;}}
  }
  internal static bool IsValid(string value){try{Read(value);return true;}catch(InvalidDataException){return false;}catch(EncoderFallbackException){return false;}}
 }
}
