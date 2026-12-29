using System;
using System.Drawing;
using System.Windows.Forms;
namespace BF2Patcher {
 internal sealed class CustomKitPythonApiDialog : Form {
  // Generated from custom-kit/PYTHON_RULES_API.md by generate_api_dialog.py.
  internal const string SourceMarkdown = @"# BF2OE Python 规则接口

4.9.7 更新：逐级解锁同一玩家同阵营跨兵种共享各栏进度；主副仍逐级，其它栏首解统一全开；换队与新局清零。

4.9.3 更新：武器逐级规则按 1..8 栏独立推进；Bot 随机主/副武器；旅行者首次击杀达标后延迟 0.51 秒换装，1 栏随机、2/3 合池只留一把并自动切换，保留当前兵种。

本说明对应修改器的 Python 规则管理器。可直接勾选示例，或按类型编辑相应回调；装备池、真实模板/装备池检查、计数去重和延后换装由运行器维护。新配置的三个示例均默认关闭；已保存配置中的明确开关状态保持。更改开关后仍需应用设置。


## 新手入门

普通用户先把主界面“自定义兵种配装”功能设为开启，再选择“Python规则”，勾选或关闭条目→“保存并返回”→主界面“应用”。无需打开脚本编辑器。规则条目的启用不等于配装功能总开关；总功能关闭并应用后不会加载这些规则，但保留编辑内容。新示例默认关闭；关闭一条规则不会关闭其它同类已启用项，请看列表中的启用与优先级状态。

逐级规则全部关闭时，自定义配装池内普通解锁等级不再按击杀或账号等级限制；装备条件、阵营/兵种池、实际模组中存在的武器仍有效。不会凭空生成缺失武器，也不会改全局账号或模组文件。旅行者仅换装，不自己提高逐级进度。

高级编辑：新建（从详细示例开始）或复制一条规则→填写名称与简介→“接口说明”查看当前模式的数据→修改脚本→“基础检查”→“保存到规则列表”→勾选启用→“保存并返回”→主界面“应用”。复制默认关闭，原规则不改。取消只放弃当前窗口草稿；脚本保存到列表后，仍需保存列表才能返回主界面，最终应用才写入游戏文件。

脚本预检可发现常见缩进、括号、回调和版本兼容问题。应用前还会提示同类规则覆盖。静态检查不会执行脚本，仍需在目标解释器验证。可以用其它callable写法，但须自行验证。为兼容原版 Python 2.3 和可选 2.7，应按 2.3 语法编写：不要用f-string、with、集合推导式、类型注解或三元表达式；Tab按键插入四空格。保留回调单参数，必须返回准确类型。编辑器显示行号/UTF-8字节数，可按运行日志的source_line“转到行”。8192是UTF-8字节数，不是汉字个数。

示例见后续各页。新建和最小示例都不自动启用。应用最小示例将替换当前脚本、恢复示例阈值并关闭该条；自定义内容替换前会明确询问，取消保留原内容。

## 配装操作与目录

点击工具栏可搜索、循环切换当前栏存在的类别、仅显示可用项或收藏、置顶选中项和清空筛选。清空筛选保留置顶偏好。点星标不切换装备，也可收藏锁定的装备。底部“恢复栏”仅恢复当前栏，“恢复原装”恢复全部栏位，下一次部署生效。搜索按回车保留、Esc 清空，支持英文字母、数字、空格、减号和下划线。

启用配装并进入地图后，在装备条件中打开装备目录。这里可按来源筛选、勾选装备、批量设置条件或仅保存分类和别名。最近地图的目录保存在游戏安装目录 BF2OE/logs/loadout-catalog.tsv。修改器中可搜索中文别名，游戏中按调用代码、HUD 名称键或别名中的英文数字部分搜索。实际资格仍以本局为准，换图不保留玩家配装。

## 配装界面启用条件

第一条预设 access 默认关闭。启用后，出生界面显示 [X] 和当前进度。默认满 3 分钟或本地累计 50 敌杀即可打开，可单选一项或要求两项同时达标。可关闭达标提醒。提示沿用解锁通知的颜色、位置和时长，按秒检查。只控制界面入口，不改变武器等级、装备条件、Bot 或旅行者。

编辑器可设置 1–1440 分钟和 1–1000 击杀。暂停不计时，击杀不要求武器来源，死亡、换兵种和换阵营均保留本局进度。新局重置。每秒及有效击杀时检查，首次返回 True 后本局保持开放。自定义脚本必须返回 bool，错误时入口保持锁定。

def allow_loadout(progress):
    return (progress['seconds'] >= progress['minutes'] * 60 or
            progress['kills'] >= progress['kills_per_level'])

seconds 和 kills 表示已过的对局秒数和本局累计击杀。minutes 和 kills_per_level 是编辑器设置的目标。只保留一项比较可单独按时间或击杀开放，改用 and 可要求两项同时达标。

## 扩展解锁与计数

预设菜单增加全局击杀、单命连杀、限时主副武器和武器熟练度。它们同属 unlock，只有排序最前的启用项生效。按普通等级推进的旧脚本可继续使用。按钮上的 Access、Unlock 和 Traveler 对应三类规则，ERR 表示异常，L 后是行号。详情查看游戏 Python 日志。

unlock_level 可读取 total_kills（本局）、team_kills（本阵营）、class_kills（本阵营本兵种）、weapon_kills（本武器）、weapon（调用代码）、streak（死亡或换队清零）。仅统计通过 accept_kill 的击杀。普通模式要求击杀来源能匹配到合法栏位。

需要不区分来源时，脚本第一行写 # bf2oe:scope=round。此时也统计无来源武器的有效敌杀，slot 为 0，class_index 为 None，levels 为 (0,)，返回授权字典或 0。示例：

# bf2oe:scope=round
def accept_kill(event):
    return event['is_enemy']

def unlock_level(progress):
    if progress['streak'] >= progress['kills_per_level']:
        return {'slots': [2, 3], 'reset_on_death': True}
    return 0

字典替换上次额外授权。all=True 全开，class_all=True 开放匹配的当前兵种（仅普通模式），slots 指定 1–8 栏位，equipment 是最多 32 个调用代码的列表。seconds 为 1–86400 秒，省略或 0 不限时。reset_on_death=True 在死亡时撤销。返回 {} 撤销额外授权，整数保留额外授权。整局模式下，all=True 且没有时限、没有死亡重置的全开授权在换队后立即恢复。其它授权换队清除，新局和重连全部清除。限时奖励暂停时保留剩余秒数，重新发放替换旧时限。获得或失去奖励时会显示 HUD 提醒，沿用解锁通知的样式和声音开关。不会移除已装入的物品，也不能绕过模组装备池和装备条件。

## 最小逐级示例

只在unlock类型使用。levels可能是(0,2,5)，返回真实等级，不返回下标。slot 为已核实的击杀来源栏位；is_primary 仅在 slot=3 时为 True，不需要读取当前手持武器。

def accept_kill(event):
    return True

def unlock_level(progress):
    levels = progress['levels']
    step = progress['kills'] // progress['kills_per_level']
    return levels[min(step, len(levels) - 1)]

如只统计阵营1，把第一个return改为 return event['team'] == 1。结果是bool；不能写return 1。

## 最小旅行者示例

只在traveler类型使用。旅行者progress没有levels/current_level；class_index可能None。运行器处理事件注册、计数、重复击杀和延迟换装，不要自行注册PlayerKilled或创建计时器。

def accept_kill(event):
    return True

def traveler_trigger(progress):
    return progress['kills'] % progress['kills_per_level'] == 0

True表示提出换装请求，不保证当前环境有合法候选或换装已成功。False仍保留已接受击杀累计。

## 错误定位与关闭

编辑时的长度、无效编码、配置字段问题在保存前提示；基础检查不能识别完整语法。运行错误写入游戏Python日志，包含mode、异常类型/消息及可定位的source_line。该行号已扣除运行器内部增加的编码头，对应编辑器原脚本；SyntaxError还含column。缺少回调时会明确写出所需名称；返回类型错误写出accept_kill、unlock_level或traveler_trigger的要求。错误只停用该类本轮处理，高级解锁失败关闭，不自动把错误规则改成全解。

排查顺序：核对当前实际生效规则→核对已保存且已应用→用日志source_line定位→对照本模式字段表和返回类型→修正后保存、重新应用并重新进入游戏。加载时先检查配置、桥版本/必需能力和运行器源码一致性，并逐类编译；准备阶段不执行规则顶层代码。语法或激活错误仍只关闭对应类型，另一类可继续。该检查不保证回滚已经更新的原生/HUD策略或规则顶层副作用。模块缓存源码不一致时会提示restart the game，不能用旧解释器缓存冒充新规则。关闭并应用后不执行该条脚本；另有同类已启用规则时仍按优先级运行它，不能把关闭一条例子理解成关闭整个类别。

## 使用与参数

支持配装界面启用条件（access）、逐级解锁（unlock）和旅行者（traveler），可分别添加自定义脚本、启停和排序；不提供任意游戏事件或新效果类型。管理器按列表优先级从高到低选择规则：同一类型只运行最高的启用项，较低的同类项被覆盖；三类规则可以同时运行，各自计数和启停。开启、关闭或重排旅行者不会启用逐级解锁，也不会赋予装备解锁权限；换装仍检查装备池、静态准入与当前解锁等级。排序不会让一份同类脚本叠加执行。已有规则的类型固定，编辑逐级解锁不会把它改成旅行者。管理器提供预设菜单：缺少该类时添加独立关闭项；已有同类时只定位，保持脚本和开关。新建规则选择类型时，内置脚本自动切到对应模板并恢复相应默认阈值、保持关闭；自定义代码切换类型前须确认替换，拒绝则保留原类型、脚本和参数。“应用所选示例”也会替换脚本、恢复阈值并关闭该规则。旧 schema2/3 单规则保留原开关、类型、参数并补充关闭的示例；schema4 旧列表首次打开时在原有条目之前补充关闭的 access 预设，schema5 保留顺序与删除状态。仅逐字等于旧内置模板（允许换行形式差异）的脚本更新为当前模板；逐级模板升级为同阵营跨兵种共享、主副逐级/其它首解全开规则，旅行者模板更新延迟、不换兵种及主副仅留一把说明。任何自定义改动均保留。旧自定义脚本若自行检查 is_primary，仍只接收它允许的主武器击杀，可主动改用 slot 条件。

| 参数 | 类型 / 范围 | 默认 | 说明 |
| --- | --- | --- | --- |
| 启用 | bool | 新配置：三类均为 False | 各条独立开关；旧配置的明确 ON / OFF 保持。新建、复制或应用模板的规则保持关闭，确认后手动启用。 |
| 运行模式 | access / unlock / traveler | unlock | 规则类型决定调用哪个进度回调；旅行者不提高解锁等级。 |
| 每累计杀敌 | int，1..1000 | 界面 50；解锁 5；旅行者 2 | 回调内名为 kills_per_level；脚本可用此值定义自己的条件。 |
| 优先级 | 管理器列表顺序 | 用户排序 | 每类最高的启用项生效；三类各自计数。 |
| 名称 / 简介 | 文本 | 示例文字 | 帮助区分列表中的脚本，不改变游戏逻辑。 |
| Python 脚本 | UTF-8，最多 8192 字节 | 详细注释示例 | 字节限制包含中文注释；须使用 Python 2.3 语法。 |

## 公开回调

回调参数是本次事件的字典。管理器在运行任何规则回调前只采集一次基础身份、阵营、Kit 和击杀来源事实，再为每类规则建立独立字典；一类回调更改字典不会污染另一类。原生来源栏位匹配、等级发布和延后换装仍分别核对当前权限与代次，不把事件快照当永久装备许可。accept_kill 返回 False 时，后面的进度回调不运行。脚本没有可直接设置装备的公开接口。

| 签名 | 使用模式 / 时机 | 返回值 | 错误处理 |
| --- | --- | --- | --- |
| accept_kill(event) | 解锁和旅行者；通过本地玩家、敌我、有效身份与去重检查后 | 严格 bool；True 计数，False 忽略 | 1、None、字符串均不是合格返回值；异常或类型错误停用本类本轮处理并写日志。 |
| unlock_level(progress) | unlock；accept_kill=True 后，每次已接受击杀一次 | 有效等级整数或扩展授权字典，不能是 bool | 不存在的等级、数组下标或异常导致本类错误；更高等级锁住。 |
| traveler_trigger(progress) | traveler；accept_kill=True 后，每次有效敌方击杀一次 | 严格 bool；True 请求换装，False 仅累计 | 异常或类型错误只停止旅行者；正常无合法候选、已死亡或票据过期不算脚本错误。 |

## event 字段

武器逐级解锁只把实际击杀事件携带的武器对象，按当前合法目录唯一匹配到 1..8 栏后交给回调。旅行者不限定主武器；缺少装备名称仍可计数。名称是调用代码，不是中文 HUD 显示名。class_index 映射为 0 特种兵、1 狙击手、2 突击兵、3 补给兵、4 工程兵、5 医疗兵、6 反坦克兵。

| 字段 | 类型 | 含义 | 缺失 / 模式差异 | 示例 |
| --- | --- | --- | --- | --- |
| is_enemy | bool | 已核实攻击者与受害者为不同阵营 | 两类均为 True；队友与自杀不会进入回调 | True |
| slot | int | 实际击杀来源的武器栏位 | 仅 unlock；1..8。1刀、2副武器、3主武器，其余按模组真实栏位 | 2 |
| is_primary | bool | 保留旧脚本兼容字段：slot == 3 | 仅 unlock；副武器或其它栏位为 False，traveler 没有这个 key | False |
| team | int | 本次攻击者阵营 | 1 或 2，不为 None | 1 |
| victim_team | int | 本次受害者阵营 | 1 或 2，与 team 不同 | 2 |
| class_index | int 或 None | 本次攻击者兵种，按上方 0..6 映射 | unlock 一定 0..6；traveler 无唯一已缓存匹配时为 None | 2 |
| weapon | str | 伤害回调提供的武器模板调用代码 | unlock 非空；traveler 缺失时为空字符串，不是 None | 'usrif_m16a2' |
| kit | str | 当前 Kit 模板调用代码 | unlock 非空；traveler 缺失时为空字符串 | 'US_Assault' |
| attacker_index | int | 攻击者本回合玩家索引 | 0..255；连接身份另由运行器维护 | 1 |
| victim_index | int | 受害者本回合玩家索引 | 0..255；不能用它当跨回合永久身份 | 12 |
| round_epoch | int | 当前运行状态代号 | 正整数；只用于辨别本轮状态，不是击杀数或时间 | 7 |

来源安全策略：武器对象缺失、失效、模板名无效、未在当前合法目录中匹配或同名跨栏歧义时，不推进逐级解锁，并按原因限流写 skip_source 日志。不会用当前手持枪替代手雷、地雷或其它延迟伤害的来源。只读取事件 weaponObject.templateName，未假定字符串或投射物名称转换。阵营/兵种仍按事件时现有玩家/Kit 语义；事件没有发射时生命或兵种代号，因此不声称恢复跨死亡、拾包后的历史发射身份。

Bot 随机主/副武器在之后出生的 Bot 上分别抽取 2/3 栏，只从各自兵种的普通解锁装备池选择；保留静态装备条件，不受本地真人逐级进度限制。某栏无候选时只保留该栏默认装备，不妨碍另一栏随机。

## unlock 的 progress

武器逐级解锁仅作用于原有本地真人范围：同一玩家同一阵营跨兵种共享进度，2 栏副武器与 3 栏主武器仍分别按有效击杀累计和界面阈值逐级推进。首次实际获得正等级解锁后，1、4..8 栏统一开放；此前这些栏仍只开放等级 0。死亡、重生、同阵营切换兵种保留进度；换阵营立即清除旧阵营进度，切回也从零开始；新对局、重连或身份变化清零。返回真实等级值，不要返回其数组下标。原生装备资格、静态规则仍会继续检查；脚本不能凭空创建装备等级。

| 字段 | 类型 | 含义 / 示例 |
| --- | --- | --- |
| kills | int | 当前玩家本阵营本栏位跨兵种累计已接受击杀数，包含本次，如 10。 |
| kills_per_level | int | 界面阈值 1..1000，默认 5。 |
| team | int | 当前这份计数所属阵营，1 或 2。 |
| class_index | int | 当前这份计数所属兵种，0..6。 |
| slot | int | 本份进度的武器栏位 1..8，与 event 相同。 |
| levels | tuple of int | 仅本栏位合法装备池实际存在且带来新装备的等级，升序不重复，首项为 0，如 (0, 2, 5)。 |
| current_level | int | 本栏位本次计算之前已经发布的真实等级，如 2；不能倒退，示例到最高级后保持。 |
| round_epoch | int | 与 event 相同的当前状态代号。 |

## traveler 的 progress

旅行者使用当前本地玩家整回合共用计数，跨阵营、跨兵种，不在换职业时清零。True 只提出本次请求：运行器保存计时器，等待 0.51 秒（原 0.01 秒加 0.5 秒）后检查当前玩家仍存活、身份和 Kit 未过期再提交换装。出生或启用时保持普通配装，首次击杀达标才进入旅行者状态。保持当前兵种，每次继续随机 1 栏；2、3 栏合并合法主/副候选池，按实际武器模板去重后只抽一把，不预先把主、副各分配 50% 概率。全部候选准备成功后才清空 2、3 栏，抽中主武器装入 3 栏，抽中副武器装入 2 栏，另一栏为空并自动切换到抽中栏；不需要死亡或重生。没有合法候选时本次取消，已接受击杀仍累计。旅行者不调用 unlock_level、不发布更高装备等级，也不改变解锁规则的启用状态。4..8 栏保留原装备实例、现有弹药和能力，不重建整套 Kit；但成功后会切到抽中武器、不恢复原先手持的 4..8 栏；正常切出可能结束正在使用或换弹的阶段，不保证所有瞬时动作状态原封不动。若共享弹药链等条件无法安全隔离，取消本次换装。

| 字段 | 类型 | 含义 / 示例 |
| --- | --- | --- |
| kills | int | 本地玩家本回合累计已接受敌方击杀，包含本次，如 6。 |
| kills_per_level | int | 界面阈值 1..1000，默认 2；保留既有参数名。 |
| team | int | 本次事件的当前阵营，1 或 2；不是另一份分阵营计数。 |
| class_index | int 或 None | 本次事件当前兵种 0..6，未知为 None；不是另一份分兵种计数。 |
| round_epoch | int | 与 event 相同的当前状态代号。 |
| levels / current_level | 不提供 | 旅行者没有这两个 key；不能直接复用解锁回调读取它们。 |

## 生命周期与错误

这些行为由运行器维护，无需自己注册事件或保管计时器。脚本执行错误写入游戏 Python 日志；界面不会在游戏中另弹脚本错误框。

| 情况 | 行为 |
| --- | --- |
| 回合结束、Reset、本地重新连接或断开 | 清除计数、去重记录和待处理请求；共享原生 epoch 由管理器重置一次。 |
| 暂停 | 不接收新击杀；计数保留。暂停中触发的待处理旅行者计时器取消。 |
| 普通死亡、出生、复活 | 计数保留；本地玩家尚未提交的旅行者请求取消，避免新生命执行旧请求。 |
| 同一受害者重复 PlayerKilled | 每个已观察到的生命只处理一次；出生或复活后可再次计数。 |
| 自杀、队友、AI 攻击者、远程玩家攻击者 | 不交给自定义回调；本规则面向当前本地真人玩家。 |
| 脚本 False | 当前击杀不计数，或者 traveler_trigger=False 时计数但不换装。 |
| 一类脚本错误 | 只停止该类本轮处理；解锁更高等级锁住，旅行者待处理票据取消。另一类可继续；后续有效回合重置后重新尝试。 |
| 换装时死亡、拾取其他 Kit、身份过期或无候选 | 原生正常取消该请求；False 回执不当成成功，也不把整份规则判错；已接受击杀保留，不自动重发票据。 |
| 可选状态读取或日志输出失败 | 不撤销已接受击杀，不把原生已完成换装改成失败，也不重复提交。真正的规则/协议错误仍按原有失败关闭处理。 |
| 同一 tick 多次达到阈值 | 每次可产生独立请求；原生队列上限 16，满时取消本次换装，不重复计数。 |

## 改条件与 Python 2.3

1. 先应用对应示例，保持其必需回调的名字和参数不变。
2. 只改 accept_kill 的条件。例如只计阵营 1：先写 if event['team'] != 1:，下一行缩进四格写 return False。
3. 只计突击兵时再加 if event['class_index'] != 2: 和缩进 return False。旅行者未知兵种 None 会被这个条件拒绝。
4. 指定武器时比较调用代码：if event['weapon'] != 'usrif_m16a2':，下一行 return False；不要填写中文显示名。
5. 每 3 人触发可直接把界面阈值改成 3；旅行者示例的 kills % kills_per_level == 0 会相应改变。
6. 保留末尾 return True 或示例原条件。保存并在管理器勾选，然后应用设置。

使用四个空格缩进。允许 def、if、elif、else、and、or、not、字典下标、整数 // 和 %。True / False / None 区分大小写。不要使用 Python 3 的 f-string、print(...) 语义、类型注解、async、set 字面量、条件表达式 a if condition else b 或 with；也不要依赖后来版本才提供的库。错误示例：return 1 不能代替 return True；return 1 也不能代替实际等级 2。

## 内部桥与说明来源

内部桥 progression_api=2：snapshot/reset 必须报告版本 2；match 返回 slot；publish 参数为 epoch、sequence、team、class_index、slot、kills、level（7 个整数）。空 Kit/weapon 的 match 只同步当前本地玩家阵营范围，不匹配或计入击杀；换阵营仅清除逐级解锁，不重置旅行者计数。旧桥/新运行器不混用，须退出游戏后应用整套新源码构建。运行器、原生桥和界面资源须同批更新。自定义分类和别名使用 schema 6，保留原规则格式和启用状态。

snapshot、reset、match、publish、traveler_context、traveler_event、traveler_commit、traveler_cancel、fail 是运行器维护的内部原生桥。普通脚本无需调用；它们不是直接提供给回调的装备设置 API。另有只读排障接口 `bf2oe_native.traveler_status()`，无参数、无写入、无游戏指针，普通规则脚本无需调用。它是可选诊断，最近原因不是某个 ticket 的执行回执，不用于补发或重试。返回字段如下：

| 字段 | 类型 / 用途 |
| --- | --- |
| events / queued / commits / applied / cancelled / no_pool / failed / capture_rejected | int；旅行者事件、排队、提交及各处理结果累计值，仅用于排障。 |
| epoch | int；当前运行状态代号。 |
| reason / capture_reason / selection_reason | str；最近处理、捕获与选择原因，仅作诊断说明。 |

当前公开回调仅以上三种，没有承诺任意引擎事件或直接写 inventory 的能力。

本说明按实际运行器和宿主配置合同编写。字段分组与参数表组织参考 [Factorio event 文档](https://lua-api.factorio.com/latest/events.html) 和 [BepInEx 配置教程](https://docs.bepinex.dev/v5.4.21/articles/dev_guide/plugin_tutorial/4_configuration.html)；两者仅为说明方式参考，不是 BF2 的 API 或 ABI 证据。离线解释器与桥接夹具检查不等于 BF2 实机换装验收。
";
  internal CustomKitPythonApiDialog() {
   Text="Python 规则 · 接口说明"; Font=new Font("Microsoft YaHei UI",9);
   ClientSize=new Size(1120,760); MinimumSize=new Size(800,560);
   StartPosition=FormStartPosition.CenterParent; AutoScaleMode=AutoScaleMode.Dpi;
   var tabs=new TabControl{Dock=DockStyle.Fill}; Controls.Add(tabs);
   var footer=new FlowLayoutPanel{Dock=DockStyle.Bottom,Height=46,Padding=new Padding(10,7,10,0),FlowDirection=FlowDirection.RightToLeft};
   var close=new Button{Text="关闭",Width=90,DialogResult=DialogResult.Cancel}; footer.Controls.Add(close); Controls.Add(footer); CancelButton=close;
   string[] sections=SourceMarkdown.Replace("\r\n","\n").Split(new[]{"\n## "},StringSplitOptions.None);
   for(int section=1;section<sections.Length;section++) AddSection(tabs,sections[section]);
  }
  static string[] Cells(string line) {
   string[] cells=line.Trim().Trim('|').Split('|');
   for(int i=0;i<cells.Length;i++)cells[i]=cells[i].Trim(); return cells;
  }
  static void AddSection(TabControl tabs,string section) {
   int first=section.IndexOf('\n'); string title=section.Substring(0,first); string body=section.Substring(first+1).Trim();
   if(UiLanguage.IsEnglish&&title=="配装操作与目录"){
    title="Loadout and catalog";
    body="Use the toolbar to search, cycle categories present in the slot, filter available items or favorites, pin the selection, or clear filters. Clearing filters preserves pinning. Click a star to bookmark without equipping. Reset restores one slot, Restore native restores all slots at next deployment. Enter keeps a search, Esc clears it.\n\nAfter loading a map, open the equipment catalog in Equipment conditions to filter and select items or save categories and aliases. BF2OE/logs/loadout-catalog.tsv describes the latest map. Search by code, HUD key or Latin characters in the alias in game. The editor also supports Chinese aliases. Current map eligibility still applies. Loadouts reset on map change.";
   }
   if(UiLanguage.IsEnglish&&title=="配装界面启用条件"){
    title="Loadout access";
    body="The first preset is off by default. When enabled, LOADOUT [X] stays locked until 3 minutes of play or 50 local enemy kills. Choose either target, both or a single target. The optional HUD alert follows the unlock notification style and duration. This does not change weapon unlocks, Bot loadouts or Traveler.\r\n\r\nSet 1–1440 minutes and 1–1000 kills. Paused time is excluded. Death and kit or team changes keep progress. A new round resets it.\r\n\r\n"+CustomKitProgression.AccessScript.Replace("\n","\r\n")+"\r\nseconds and kills are current totals. minutes and kills_per_level are your targets. Keep one comparison to use a single target, or replace or with and to require both. Return a bool. The rule runs each second and on enemy kills until it returns True. Errors keep the launcher locked.";
   }
   if(UiLanguage.IsEnglish&&title=="扩展解锁与计数"){
    title="Grants and counts";
    body="Round unlock, kill streak, timed weapons and weapon mastery all use unlock. Only the first enabled rule of this type runs. ERR shows a rule failure, L is the source line. See the game Python log for details.\n\nAccepted kills provide total_kills, team_kills, class_kills (team and kit), weapon_kills, weapon and streak. Death or a team change resets the streak. Normal rules require a matched source. Put # bf2oe:scope=round first to include unclassified kills. Round scope supplies slot 0, class_index None and levels (0,). Return a grant or 0.\n\n"+CustomKitRulePresets.Streak+"\nA dictionary replaces the extra grant. Use all for all equipment, class_all for the matched kit, slots for slots 1–8, equipment for up to 32 codes, seconds for duration (1–86400, 0 unlimited) and reset_on_death to revoke on death. Return {} to revoke or an integer to keep the grant. Untimed round-scope all grants without death reset survive team changes. Other grants reset on team changes. New rounds or reconnects revoke all grants. Pausing freezes the remaining duration. Grant and expiry notifications use the unlock style and sound setting. The mod pool and equipment conditions still apply.";
   }
   var tab=new TabPage(title){Padding=new Padding(10)};tabs.TabPages.Add(tab);
   int tableAt=body.IndexOf("| ",StringComparison.Ordinal);
   string prose=tableAt<0?body:body.Substring(0,tableAt).Trim();
   var explanation=new TextBox{Multiline=true,ReadOnly=true,BorderStyle=BorderStyle.None,WordWrap=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill,BackColor=SystemColors.Window,Text=prose.Replace("\n",Environment.NewLine)};
   if(tableAt<0){tab.Controls.Add(explanation);return;}
   var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=2};
   layout.RowStyles.Add(new RowStyle(SizeType.Absolute,120));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));tab.Controls.Add(layout);layout.Controls.Add(explanation,0,0);
   var grid=new DataGridView{Dock=DockStyle.Fill,ReadOnly=true,AllowUserToAddRows=false,AllowUserToDeleteRows=false,AllowUserToResizeRows=false,RowHeadersVisible=false,AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill,AutoSizeRowsMode=DataGridViewAutoSizeRowsMode.AllCells,SelectionMode=DataGridViewSelectionMode.FullRowSelect,BackgroundColor=SystemColors.Window,BorderStyle=BorderStyle.FixedSingle};
   grid.DefaultCellStyle.WrapMode=DataGridViewTriState.True;grid.ColumnHeadersDefaultCellStyle.WrapMode=DataGridViewTriState.True;grid.ColumnHeadersHeightSizeMode=DataGridViewColumnHeadersHeightSizeMode.AutoSize;
   string[] lines=body.Substring(tableAt).Split('\n');string[] headings=Cells(lines[0]);
   for(int i=0;i<headings.Length;i++){grid.Columns.Add("field"+i,headings[i]);grid.Columns[i].SortMode=DataGridViewColumnSortMode.NotSortable;grid.Columns[i].MinimumWidth=i==0?120:130;}
   int row=2;for(;row<lines.Length;row++){if(!lines[row].StartsWith("|"))break;grid.Rows.Add(Cells(lines[row]));}
   string tail=String.Join("\n",lines,row,lines.Length-row).Trim();if(tail.Length>0){layout.RowCount=3;layout.RowStyles.Add(new RowStyle(SizeType.Absolute,130));layout.Controls.Add(new TextBox{Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,BackColor=SystemColors.Window,Text=tail.Replace("\n",Environment.NewLine)},0,2);}
   layout.Controls.Add(grid,0,1);
  }
 }
}
