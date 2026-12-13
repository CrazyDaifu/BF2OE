# 4.9.5 有效第一人称装备统一收枪 — 云端源码验证

## 结果与实际原因

只改两个生产头：`work/native/action_core/GenericHolsterPresentation.h`、`EquipmentLifecycle.h`。未构建 Windows EXE/DLL、未部署游戏，以下不是实机验收。

真实路径：原生选择边界 `EquipmentSwitchGateHook -> EquipmentSwitchDefer -> GenericHolsterBegin`；层级钩子 `RootLocalApply -> GenericHolsterObserve / DefaultSideDisplay -> GenericHolsterTransform`；最后 `EquipmentMaintain` 调回原生选择。

此前存在三个限制：
1. `EquipmentContext` 和收枪观察只接受 DefaultAnimationComp(8F6CA0)，未接受 ThrownAnimationComp(8F6EF8)。已有 `SlideP1::animationContextFromComponent` 明确支持二者，注释记录 thrown/utility 使用后一种。本次直接复用此已有实现，没有新增装备编号表。
2. `GenericHolsterCaptureLine` 必须存在 `zoom_still` 光学动画；即使有有效当前1P骨架，无ADS资源仍收枪失败。本次优先保留原光学帧；无可用光学帧时，由已经绑定/验证的当前 camera0/root1/mesh54 刚性帧计算局部收纳参考。仅影响显示变换，不制造ADS能力，不改侧瞄开关。
3. 选择门要求必须有 FireComp。本次允许已验证原生手持布局、有效1P组件但没有 FireComp 的工具；存在 FireComp 时，先核对已支持的原生接口(8F4FB0/8F52A0/8F7C98)和反向owner，才读取+120并拒绝非零 fire/strike/throw 状态；未知非空FireComp直接原生放行，连-4/+120都不读。

`GenericFireArm +170` 是布局接口，不等于“仅枪类”。保留此查询是为了在读取 +1A4/+1CC 等字段前验证布局，不能删掉后对未知对象乱读。收枪 live 阶段现在先验证保留的 actor/weapon identity，再核对实时组件 context，避免同组件更换 context 后沿用旧呈现。

## 装备边界

- 枪/火箭筒：原 DefaultAnimationComp、有 authored ADS 时继续原光学路线。
- 手雷：现有源码确有 ThrownFireComp(8F7C98)；通用呈现路径已有 ThrownAnimationComp 支持。此次补入收枪使用同一已审计路径。
- C4、刀、医疗/弹药包、工具：不按名称/槽位推断类别。运行时取得上述有效1P接口与标准70骨架即走统一收枪，无FireComp或已验证的上述FireComp、有/无ADS资源均被覆盖；未知FireComp保持原生。现有源码有刀的独立 Melee FireComp(8F4FB0)识别；本次不把它用于收枪分类。
- 本工作区没有逐一确认用户模组每件 C4/医疗包/工具的实际运行时组件，不能声称每件资源已实机覆盖。未知手持布局、未知FireComp、未知动画组件、没有当前1P骨架或不匹配已支持标准70拓扑的装备，安全放回原生切换；没有猜测布局或扩大侧瞄能力。

## 保留的行为

全局 equipmentLifecycle / genericHolsterEnabled；所有收枪时长/变换参数；已存在的 first-deploy、reload 实例/时间；目标 native membership/identity 验证；改选/取消/原生commit/失败watchdog；同步库存事务例外；快速投掷/攻击门；gesture/slide 保护。没有改 Profile/parser、ammo、customkit、配置ABI、资源或侧瞄能力。

## 重跑

```sh
python holster-all-equipment-validation/run_display.py
python holster-all-equipment-validation/run_display.py --side-regression
python holster-all-equipment-validation/run_switch.py
```

- 显示：**53断言**；当前生产 GenericHolster/DefaultSide/UnifiedDisplayScope/GenericHolsterPose 头，生产 RootSkeletonProfile 及 SlideP1 上下文解析函数。验证两种1P组件的无ADS显示与完成/取消、开关、参数、owner/context丢失、过期场景、非有效矩阵、未知布局/动画组件/骨架、gesture/slide、原 authored 光学优先。
- 侧瞄回归：历史 side-exit 用例 **181断言**，生产显示头；没有扩展其武器专用准入。
- 切换/生命周期：**36222断言 / 92用例**（含原55用例29808断言）。编译提取的生产 Defer/Maintain/identity/scope/clear-pending 控制流，覆盖各位置源装备有/无FireComp、三个已验证fire类型的活动状态拒绝、未知仅容纳vtable的短FireComp越界读陷阱（仅读0、不读-4/+120）、反向owner不匹配拒绝、原生commit与原库存事务回归。位置仅用于测试，生产准入不依赖编号。

限制：显示fixture用合成引擎/资产/时间/owner边界，以 freestanding i386 ELF 经 Unicorn 执行；只测试新编译的离线fixture，不执行游戏。切换fixture为host C++映射内存和native边界双替身，显示准入在此缝隙是显式stub，由显示suite另测；历史随机池历史记录是no-op stub，不验证随机池算法。不是Windows编译/链接或画面观感验证。旧fixture当前FOV枚举包含顺序由runner移动现有枚举修正，不改生产逻辑。

仍需用户实机检查：手雷、C4/遥控器、刀、医疗/弹药包/维修工具各自静止切出、投掷/攻击中切出、deploy/reload中切出、连续改选与关闭开关；尤其模组自定义骨架、1P动画资源及收纳旋转视觉。

## 根审补充：FireComp范围保护

旧通用路径对非空fire直接读+120；扩装备后不能沿用这个隐式假设。新增先认已存在源码使用的三个原生fire接口，再核对反向owner和状态。未知短组件反例设置读陷阱，任何非0字段读取立即失败；最终用例确认只读vtable并原生放行。没有选择对未知vtable调用+6C busy：FireAimGate虽有该原生接口调用，未知短vtable仍不足以授权调用。既有quick_attack分支未扩大，其创建路径仍仅已分类手雷/近战。

## 原有fixture同步修复（整合收尾）

除了两个生产头，统一更新这些既有测试适配，避免只让新wrapper通过：
- `customkit-validation/traveler-runtime-fix/integration_equipment.hpp`：同一显示context边界stub。
- `integration_traveler.hpp`：历史随机池记录no-op边界与4槽targets（不验证历史算法）。
- `integration_cases.cpp.inc`：fixture中的已知fire vtable/反向owner与显式main返回。
- `tests-unified/run_side_exit_u14_linux.py`：在原runner抽取生产SlideP1 context解析函数、修历史FOV枚举顺序、沿用可用Unicorn路径；新display runner复用，不再重复注入。

直接运行原 `test_traveler_holster_integration.py`：baseline **1932断言/4用例**、fixed **29808断言/55用例**通过；直接运行原 `run_side_exit_u14_linux.py`：**181断言**通过。新switch **36222/92** 与新display **53** 再次通过。生产改动没有为mock作任何妥协。
