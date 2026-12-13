# BF2.exe 原生接口摘录

本页地址是 [B420](README.md#二进制身份) 的首选 VA，`+偏移` 须结合对应对象或虚表。HUD 的 O150-REF 双重对照另见 [HUD、镜片与 RendDX9](hud-renddx9.md)。

## 瞄准、拉栓与装填

| 词条 | 已核原生行为 |
| --- | --- |
| EXE:X131、X155、X597–X599 | 原生切换瞄准级别时记录时钟，FOV、模型有各自待提交位。相同级别早退。归零也会写新时间并条件请求 LOD 0，已有待提交位可能保留。当前本地武器通过 HUD 资格时发 `type 2 / code 31`，处理器按当前 HUD 组件重算 `GuiIndex`。 |
| EXE:X628 | FOV 虚调用在 `0x606CC3`、`0x606B07`，返回点是 `0x606CC6`、`0x606B0A`。选定时间转换回放中，float32 位型 `0x3D088888` 与 `0x3D088889` 分别转换到 0 和 1 tick。LOD 归零存在 RPG 特例，须满足 renderer、LOD 数、模板及名称条件，另要求武器槽 `+0x84` 返回有符号 `<=0`。 |
| EXE:X308、X314 | `SwitchMessageTrigger` 检查掩码边沿。两向均可经 `Play` `0x7F7A20`，优先级 10000，start +1，上升沿 rate +1，下降沿 rate -1。掩码无变化及无关位变化的隔离样本没有清动画列表。 |
| EXE:X470、X471、X627 | 拉栓从 pending 进入实际 start。接口 `+0x1C` 是接受脉冲，`0x60C3D0` 读并清它，动作未结束也可读到。选定 `0x60C5D0` 的 start 为 0 时跳过计时，非零时以无符号方式比较 `now` 和 32 位 `start+duration`，相等或超出即清 start。32 位加法回绕存在提前清零反例。 |
| EXE:X313、X576、X617、X618 | 选定命令 `ammo.ammoType` 和 `ammo.reloadAmount` 读写模板 `+0x08`、`+0x3C`。`0x622FD7` 路径中 `+0x3C==0` 写模板容量，非零分支加一。四处 HUD 窗口调用子接口 `+0xA0` 后减一，选定 GenericFireArm / DefaultAmmo 表能接到 vector 数量。空 vector 的局部减法可产生 `0xFFFFFFFF`，最终显示由后续消费决定。 |

产品接线见 [通用侧瞄](../../work/native/action_core/DefaultSidePresentation.h)、[镜模交接](../../work/native/action_core/SideZoomLod.h)、[换弹姿态](../../work/native/action_core/NativeRootReloadPolicy.h) 和 [弹数计数](../../work/native/action_core/RoundAmmoRuntime.h)。动作保活看当前的实例及接受状态。FOV 达标、HUD 更新、LOD 到位和换弹机械结束分别可能发生在不同时间。

验证原件中，拉栓计时与两种切瞄边沿分开执行，后者的模拟停在分配新实例之前。弹药附件核过 20 个窗和 24 个留存夹具结果，覆盖 HUD 16 例、装填末段 4 例和供应 4 例。错误镜模或完整拉栓时序应再用 [侧瞄过渡](../../tests-495/test_shared_aim_transition.py)、[ADS 换弹](../../tests-495/test_named_ads_reload.py)、[模型依赖](../../tests-495/test_lod_shared_dependency.py) 和实际武器复测。

## 第一人称姿态、几何与 LOD

- EXE:X207、X213、X234、X350、X533。选定 `0x61F630` 链按角色 `+0x2B8` 选择骨架，向 mesh 槽 `+0x54` 借 palette。`0x61D8A0` 后还有骨骼提交，包括独立送往当前装备的 bone 54 和后续 attachment 矩阵。确认局部矩阵更新后还应跟到层级消费、装备及 mesh 提交。
- EXE:X616、RDX:RC174/RC177。B420 `0x61F94E` 通过当前几何表 `+0x5C` 读数量，与本地上限取无符号最小值，结果大于 1 才进入选定索引循环。所列三份 renderer 的 BundledMesh 读 `this+0x284` 的 LOD 描述符首 DWORD，空返回 0。SkinnedMesh 对应槽返回 0。18 个合成用例覆盖空、1、4、上限截断及算术反例，停在部件处理前。数量不能直接给出镜口、材质或部件可动性。
- EXE:X626、RDX:RC174。所选水响应将 `response+0xFB` 复制到 `actor+0x2D4`，该字段参与后续收枪判定。选定本地第一人称收枪支路经槽 `+0x5C` 清 Soldier 对象 `+0x04` 的掩码 `0x2`，可连带失去本体绘制资格。B420 到 C867 的联合夹具用合成对象验证入列、拒绝和部分相交的复核入口，执行止于 renderer Draw 入口附近。

当前 hook 同帧借还局部姿态，渲染后归还原生矩阵。显隐、骨架发布和 renderer 提交各有条件。定位一帧枪模错误或泳手不显示时，先记录时间、角色与物品归属、姿态实例、当前 mesh 和其提交结果。 [显示作用域](../../work/native/action_core/UnifiedDisplayScope.h) · [泳手渲染](../../work/native/action_core/SwimPresentation.h)

## 步兵水响应和翻越

| 词条 | 已核原生行为 |
| --- | --- |
| EXE:X623 | 选定调度中物理 manager `+0x20` 先于完整水响应。水响应 `0x6EDA90` 跟踪五次采样中的最低 Y 并查询水高。无瓦片返回 0 与合法水高 0 同值。积分 `0x6EABD0` 以新旧速度平均作位置计算。 |
| EXE:X624 | 选定 Inside 视点在有限、有序且低于 float32 `0.025` 的条件下处理接近水线的眼高。相关阈值附近的调整值从 `[0x9EBEEC]` 指向的 float 读取，`0x853640` 的选定初始化约为 0.09。初始化和指针未被覆盖才适用这个值。 |
| EXE:X625 | 主数字绑定可经 `0x6AE910`。副键入口 `0x6AEE40` 按描述符类型分派，类型 2/3 调 `0x6AE910`，类型 1 调 `0x6AEB20`。输入取样和实际持续按住的方向需用同一个本地角色上下文。 |

翻越的移动接入在 `0x6EADF9` 的 FSTP/位置提交窗口，实际原生 setter CALL 位于 `0x6EADFB`。相机接入在 `0x4533A3`，消费即将传至 renderer 的栈上相机副本。当前游泳与翻越都涉及步兵原生提交，修改时应检查专用移动会话与按键所有权。 [接线](../../work/native/assemble.py) · [翻越位移](../../work/native/action_core/VaultMovementHook.h) · [翻越表现](../../work/native/action_core/VaultPresentation.h) · [游泳运行时](../../work/native/action_core/SwimRuntime.h)

原件的水响应、视点、输入和近景提交采用精确指令窗口及合成设备、水样、角色或 renderer 对象。不同地形的水线、岸边和高台、多个装备的第一人称画面仍由具体游戏地图验证。
