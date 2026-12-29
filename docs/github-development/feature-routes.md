# 从功能找到实现与验证

按界面名称查 [行为和默认值](feature-overview.md)，按下表的功能 ID 查 [设置、偏移和共享写入组](settings-map.md)。点文件名进入实现。在大文件里搜索反引号内的函数或标识。最后一列列出建议回归场景，带链接的是相关夹具，不能据此推断整项已通过实机。

## 先分清三层

1. **界面**。[工作区目录](../../work/bf2-native/MainForm.WorkspaceCatalog.cs) 的 `WorkspaceFeatureKeys` 决定九页布局。聚合行、子开关和独立操作不会各自对应一个原生模块。按住和混合瞄准共用一个枚举，两个判断均为假时仍可用单击瞄准。
2. **保存与应用**。[注册表](../../work/bf2-native/settings-registry.json) 定义稳定键，[生成器](../../work/bf2-native/generate_settings.py) 生成派发、C# 默认值及原生投影。[设置记录](../../work/bf2-native/Host/Settings/Protocol/SettingsRecord.cs) 负责持久数据。历史 `source/r18` 引用只说明来源。查当前默认值用 `default`，查 ABI 用顶层 `runtimeAbi` 和 [投影](../../work/bf2-native/native-config-generated.json)，不要把旧字段的来源版本当成本版。
3. **运行**。[写入合同](../../work/bf2-native/feature-contracts.json) 的 Groups 列出共享入口的所有者。修改某个开关时，也检查同组其他功能单独开启的情况。固定功能仍受动作和对象资格限制。未列为独立模块的 `smoke` 走宿主资源，`generic-holster` 归入装备生命周期。

原生输入和帧处理集中于 [runtime.cpp](../../work/native/runtime.cpp)，静态条件和钩子装配见 [assemble.py](../../work/native/assemble.py)，更完整的时序见 [原生技术路线](native-and-rendering.md)。标有“构建后”的检查需要匹配的成品。运行前检查脚本是否生成 EXE，遵循 [项目约定](../../AGENTS.md)。


## 先跑哪些检查

从源码根目录执行。前三条只需 Python，第四条使用锁定的构建依赖和导入后的资源。更多准备步骤见 [输入与输出](inputs-and-outputs.md)。

```cmd
python -X utf8 -B build-tools/generate_settings_map.py --check
python -X utf8 -B build-tools/test_default_projection.py
python -X utf8 -B tests-495/test_transition_retirement.py
python -X utf8 -B build-tools/test_feature_relations.py
```

例如修改默认值时，在 [设置对照表](settings-map.md) 搜 `ads-reload.anti-clip-plane-mm`，可对应到 `AdsReloadAntiClipPlaneMm` 和偏移 272。只改注册表的 default，再更新生成投影与对照表。示例测试自动在副本里修改一档，比较 C# 初始化、原生头与 ABI JSON，并检查其他 DWORD 不变。

## 武器动作

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 瞄准模式 `aim` `hold-aim` `hybrid-aim` | [make_candidate.py](../../work/tools/bf2-hold-aim/make_candidate.py) · [runtime.cpp](../../work/native/runtime.cpp)。基础瞄准由装配工具接入，`HoldInput` 按模式处理，`HybridAimStep` 分辨短按与长按。 | 短按应按原生倍率推进，长按松手退瞄，切装备按既有规则退镜。夹具生成 EXE。 [test_equipment_ads_switch.py](../../work/native/action_core/tests/test_equipment_ads_switch.py) |
| 武器动作系统 `weapon-actions` | [WeaponActionModule.cs](../../work/bf2-native/WeaponActionModule.cs) 的 `Choice`、`SetAll`、`ResetDefaults` 管理聚合行，由 [WeaponActionsDialog.cs](../../work/bf2-native/WeaponActionsDialog.cs) 编辑草稿，确认应用后写入。 | 批量关仅改变可选动作，固定项和已填写的动作参数应保留。 [test_weapon_mainform_draft.py](../../tests-495/test_weapon_mainform_draft.py) · [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 瞄准视野与移速 `ads-fov-timing` `ads-speed` | [AdsFovTiming.h](../../work/native/action_core/AdsFovTiming.h) · [LensFovCouplingRuntime.h](../../work/native/action_core/LensFovCouplingRuntime.h) · [runtime.cpp](../../work/native/runtime.cpp)。曲线和镜内倍率共用视野状态。`AdsSpeedValue` 默认应用 2.00 倍，并以同姿态腰射移速为上限。 | 进瞄中途松开或关闭放大时检查 FOV 过渡，蹲走与站走分别核对移速上限。界面倍率与重置见 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py)。 |
| 装备选择 `direct-switch` `two-weapon` | [runtime.cpp](../../work/native/runtime.cpp)。`CommitSelectedItem` 处理选中确认，`TwoWeaponAllowed` 过滤循环候选。 | 滚轮、直接栏位、缺副武器时分别验证。 |
| 快捷装备 `quick-grenade` `quick-fast` `quick-melee` `melee-fast` | [QuickEquipmentDialog.cs](../../work/bf2-native/QuickEquipmentDialog.cs) · [QuickEquipService.h](../../work/native/action_core/QuickEquipService.h) · [MeleeChainP1.h](../../work/native/action_core/MeleeChainP1.h) · [EquipmentReturnService.h](../../work/native/action_core/EquipmentReturnService.h)。利落时序依赖对应快捷动作，关闭后保留倍率参数。`arm_return` 记住角色、原装备及攻击装备身份，`QuickFireState` 确认实际发射，`ReturnInput` 等忙态结束再选回有效原槽。对象换代时 `prune_return_identity` 清除旧请求和保护。 | 分别关闭父项、手动换装、同址换代和已投出后空槽。换代释放旧引用，耗尽离槽仍可返回原装备。 [test_equipment_return_identity.py](../../tests-495/test_equipment_return_identity.py) |
| 主侧瞄与组合镜 `aim-mode-switch` | [DefaultSideInput.h](../../work/native/action_core/DefaultSideInput.h) · [AuthoredOpticProfile.h](../../work/native/action_core/AuthoredOpticProfile.h) · [DefaultSidePresentation.h](../../work/native/action_core/DefaultSidePresentation.h) · [SideZoomLod.h](../../work/native/action_core/SideZoomLod.h)。武器专用图与通用姿态分别选路。使用腰射和主瞄端点时，根据原生枪骨反解共同根骨，保留手部与枪体子骨关系。部分骨骼轨道的拉栓动画由 [BoltFallbackClip](../../work/native/action_core/BoltFallbackPresentation.h) 单独检查，见[姿态与模型交接](native-and-rendering.md#第一人称姿态模型与镜口)。显示阶段同步模型、镜口和准星。 | [侧瞄握持与枪身过渡](../../tests-unified/test_side_endpoint_grip.py)覆盖进退侧瞄、快速重入、换弹收尾和模型配对。另测拉栓片段缺少非必需轨道时可接续，关键轨道缺失或编号重复时拒绝。准星夹具生成 EXE。 [test_default_side_crosshair.py](../../tests-495/test_default_side_crosshair.py) |
| 多级变焦 `weapon-multi-zoom` | [WeaponMultiZoomPolicy.h](../../work/native/action_core/WeaponMultiZoomPolicy.h) · [WeaponMultiZoom.h](../../work/native/action_core/WeaponMultiZoom.h) · [runtime.cpp](../../work/native/runtime.cpp) · [assemble.py](../../work/native/assemble.py)。六个 HUD 滚轮 action 测试点按 `weapon-multi-zoom` 条件组接入；按住变焦键时仅吞滚轮并登记一次步进，由 `HoldUpdate` 验证当前本地主瞄后设档。V 的键盘绑定在 `ReadGrenadePrimary/Secondary` 实例消费前抑制。单击切换模式中右键直接退 ADS，再次右键按记忆主档直接进入。 | [test_weapon_multi_zoom.py](../../tests-495/test_weapon_multi_zoom.py)覆盖纯策略夹具、CV148 字段、合同、六站点原字与 UI 门控；[Verify495Layout.cs](../../tests-495/Verify495Layout.cs)覆盖混合瞄准禁用、按键冲突、恢复默认与摘要。完整构建与实机多档、拉栓、侧瞄、热成像共存待验收。 |
| 射速与开火中瞄准 `fine-rpm` `fire-ads` | [runtime.cpp](../../work/native/runtime.cpp) · [FineRpmTable.h](../../work/native/action_core/FineRpmTable.h) · [FireAimGate.h](../../work/native/action_core/FireAimGate.h)。`FineRpmInterval` 调度整数间隔，瞄准切换另受开火状态判定。 | 持续输入时进退瞄，核对换弹打断。补丁检查需导入原版及 GNU as、objcopy。 [test_weapon_action_native.py](../../tests-495/test_weapon_action_native.py) |
| 回中与跑跳开火 `force-recoil-return` `sprint-fire` `jump-fire` | [weapon_action_patches.py](../../work/native/weapon_action_patches.py) · [SprintFireWeapon.h](../../work/native/action_core/SprintFireWeapon.h) · [JumpFireWeapon.h](../../work/native/action_core/JumpFireWeapon.h) · [WeaponProfileRuntime.h](../../work/native/action_core/WeaponProfileRuntime.h)。回中使用静态条件，跑跳的前置钩子固定装配，单把武器按 INI 的 `Fire.sprint`、`Fire.jump` 覆盖全局选项。该武器最终关闭时沿原生判断和等待。 | 分别关闭全局项并设显式覆盖，核对该武器与无覆盖武器分别走对应分支。 [test_weapon_profile_text.py](../../tests-495/test_weapon_profile_text.py) |
| 换弹与检视 `modern-reload` `prone-reload` `hold-reload-idle` | [ModernReload.h](../../work/native/action_core/ModernReload.h) · [ReloadTimingPlan.h](../../work/native/action_core/ReloadTimingPlan.h) · [runtime.cpp](../../work/native/runtime.cpp)。短按和第二次按下选择分支，长按查 `InspectRouteFor`，姿态切换查 `ProneReloadPose`。 | 空仓、缺快换素材、检视失败和起身。 [test_inspect_candidates.py](../../tests-495/test_inspect_candidates.py) |
| 瞄准中换弹 `ads-reload` | [AdsReloadBinding.h](../../work/native/action_core/AdsReloadBinding.h) · [NativeRootReloadPolicy.h](../../work/native/action_core/NativeRootReloadPolicy.h) · [ReloadPresentationPolicy.h](../../work/native/action_core/ReloadPresentationPolicy.h)。区分换弹接受、变焦意图、姿态显示。先看同一武器和播放实例。全屏镜检查 [AdsSightRuntime.h](../../work/native/action_core/AdsSightRuntime.h) 和 [ScopedReloadPresentation.h](../../work/native/action_core/ScopedReloadPresentation.h) 是否取得稳定 ADS 绘制验证过的投影和识别结果。 | 单击保持、长按松手、主动退镜和侧瞄。 [test_named_ads_reload.py](../../tests-495/test_named_ads_reload.py) |
| 膛内留弹 `mcx-chamber` | [McxChamber.h](../../work/native/action_core/McxChamber.h) · [AmmoProfilePolicy.h](../../work/native/action_core/AmmoProfilePolicy.h)。留空使用全局容量范围。原生弹匣容量须高于排除阈值（默认 6 发）且不超过上限（默认 75 发）。`Ammo.chamber on` 可跳过该范围，仍须通过原生弹匣资格。`off` 禁用。逐发或不支持的装备保持原生。 | 对照空仓、非空仓、两端容量边界和显式覆盖时的装填结果。夹具依赖 g++ 和 32 位 ELF 环境。 [test_ammo_profile.py](../../tests-495/test_ammo_profile.py) |
| 首次部署与通用收起 `equipment-lifecycle` `generic-holster` | [EquipmentLifecycle.h](../../work/native/action_core/EquipmentLifecycle.h) · [GenericHolsterPresentation.h](../../work/native/action_core/GenericHolsterPresentation.h) · [WeaponProfileDeploy.h](../../work/native/action_core/WeaponProfileDeploy.h)。首次部署按装备来源判定，通用收起接管表现后归还，检查共用模型切换组。 | 出生、拾取、手动切换和开火冲突。 [test_lod_shared_dependency.py](../../tests-495/test_lod_shared_dependency.py) |

## 移动与操控

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 鼠标输入 `mouse-fix` `ads-mouse` | [assemble.py](../../work/native/assemble.py) · [runtime.cpp](../../work/native/runtime.cpp)。跳帧修正查 `mouse-fix`。ADS 的 `AdsMouseSensitivity` 以当前 FOV 比例替代武器的鼠标倍率，两轴同倍率，额外系数默认 1.00 倍。 | 对照不同倍率的两轴响应，腰射灵敏度应保持。 |
| 轮盘指令和手势 `radial-gestures` | [RadialFollowObserver.h](../../work/native/action_core/RadialFollowObserver.h) · [RadialGestureP1.h](../../work/native/action_core/RadialGestureP1.h) · [GestureResourcePack.cs](../../work/bf2-native/Host/Resources/GestureResourcePack.cs)。开关默认开启并控制左臂手势，命令由原生发送，动作资源随包挂载。已确认占用左手的装备只发令。短腕骨架保留腕骨和手指的局部姿态。[臂部转换](../../work/native/action_core/ArmRetarget.h) | 关闭后照常发令，重新开启后手势参数可恢复使用。核对左持 C4、起搏器、右手可独持的装备、奔跑中松开、瞄准中发令和取消后姿态归还。 [轮盘夹具](../../tests-495/test_radial_gesture_aim_guard.py) · [腕链夹具](../../tests-unified/test_first_person_rig.py) |
| 奔跑与蹲下模式 `hybrid-sprint` `toggle-sprint` `hybrid-crouch` `toggle-crouch` | [runtime.cpp](../../work/native/runtime.cpp) · [ProneSprint.h](../../work/native/action_core/ProneSprint.h)。`HybridStep` 与 `ToggleStep` 分别处理长短按和切换，起身衔接独立判定。 | 蹲卧起跑、提前松键、受阻取消。夹具生成 EXE。 [test_495_sprint.py](../../build-tools/test_495_sprint.py) |
| 方向模式 `diagonal-sprint` `omni-sprint` | [runtime.cpp](../../work/native/runtime.cpp) · [MovementAccess.h](../../work/native/action_core/MovementAccess.h)。同一方向枚举由 `RuntimeConfig.omniSprint` 消费，检查方向分类与本地移动输入。 | 斜向、侧向和后退分别对照。夹具生成 EXE。 [test_495_sprint.py](../../build-tools/test_495_sprint.py) |
| 无限奔跑耐力 `infinite-sprint-stamina` | [SwimRuntime.h](../../work/native/action_core/SwimRuntime.h) · [SprintStaminaPolicy.h](../../work/native/action_core/SprintStaminaPolicy.h)。共用 Soldier 耐力更新入口。本地陆上奔跑只调整本次耐力计算的步长，跳跃写入和潜水分支仍按原路径执行。 | 验证开关启停、松键和原生阻断、起跑门槛、恢复。用单人地图核对长跑、跳跃与出入水。[test_sprint_stamina.py](../../tests-unified/test_sprint_stamina.py) |
| 第一人称过渡 `first-person-transition` | [NativeTransitionRuntime.h](../../work/native/action_core/NativeTransitionRuntime.h) · [PresentationClock.h](../../work/native/action_core/PresentationClock.h)。显示时钟驱动过渡权重，切换实例时检查旧状态是否释放。 | 切装备、改变步态、同帧中断。 [test_transition_retirement.py](../../tests-495/test_transition_retirement.py) |
| 滑铲与飞扑 `slide` `prone-dive` | [SlideP1.h](../../work/native/action_core/SlideP1.h) · [DiveP0.h](../../work/native/action_core/DiveP0.h) · [GroundActionFov.h](../../work/native/action_core/GroundActionFov.h)。共用触发速度 5 m/s 和冲击速度 20 m/s，区分蹲下与卧倒触发。滑铲末段的 [450 ms 回枪](../../work/native/action_core/SlideSidePresentation.h)与物理滑铲均结束后才可开镜。期间由 [SlideBlocksAim 和 SlideBlocksZoom](../../work/native/runtime.cpp) 拦截开镜，[ZoomTrace.h](../../work/native/action_core/ZoomTrace.h) 保留退镜路径。在一页恢复默认会还原共享项，另一页独有值保持。 | 改动共享项并重置，检查两页和草稿一致。回归时检查滑铲期间能否拦截开镜、结束后重新按键能否开镜。另查阈值两侧、同时按键与受阻退出。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 匍匐 `crawl` | [directional.cpp](../../work/crawl/directional.cpp) · [crawl_camera.hpp](../../work/crawl/crawl_camera.hpp) · [crawl_rig.hpp](../../work/crawl/crawl_rig.hpp) · [plane_runtime.hpp](../../work/crawl/plane_runtime.hpp)。标准链按原方向将镜头轨道重采样到替换片段，并使用原生混合。独立载荷查询主运行时的当前骨架身份，构建时两端配套。短腕链、部分方向缺失镜头轨道或已参与绘制的附件存在独立运动时，保留原动作和镜头，再做贴地。[附件检查](../../work/crawl/crawl_parts.hpp) | 对照四向变换、循环接缝、停走、起身、切枪和逐武器覆盖。地形与最终镜头留给游戏实测。[镜头回放](../../tests-unified/test_crawl_camera.py) · [骨架与贴地](../../tests-495/test_crawl_rig.py) |
| 翻越 `infantry-vault` | [VaultGeometry.h](../../work/native/action_core/VaultGeometry.h) · [VaultCollisionNative.h](../../work/native/action_core/VaultCollisionNative.h) · [VaultRuntime.h](../../work/native/action_core/VaultRuntime.h) · [VaultPresentation.h](../../work/native/action_core/VaultPresentation.h)。第一人称绑定通过后才查询障碍。左右手按实际父链判定握持，短链左腕的撑扶以标准链求解后转换回实际父骨，右手随装备保持握持。 | 跳键边缘、退瞄超时和相机先归还由 DLL 夹具覆盖。落地和障碍物碰撞留给对局。 [test_native_selection.py](../../tests-495/test_native_selection.py) |
| 游泳 `infantry-swim` | [SwimRuntime.h](../../work/native/action_core/SwimRuntime.h) · [SwimEntryHolster.h](../../work/native/action_core/SwimEntryHolster.h) · [SwimBreathPolicy.h](../../work/native/action_core/SwimBreathPolicy.h) · [SwimRadioPlayback.h](../../work/native/action_core/SwimRadioPlayback.h) · [underwater_shader.hlsl](../../lens-mvp/source/underwater_shader.hlsl)。入水收起、升潜、呼吸、显示和音频分别维护状态。短腕入水收枪使用角色原生姿态，泳手沿用实际臂链。[泳手表现](../../work/native/action_core/SwimPresentation.h) | 隔离测试出水松键和只启用游泳时的组件选择。水线、手臂、电台和出水恢复留给对局。 [test_native_selection.py](../../tests-495/test_native_selection.py) |

## 兵种与装备

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 解锁和配装 `weapon-unlock` `custom-kit` | [assemble.py](../../work/native/assemble.py) · [CustomKitP349Module.hpp](../../work/native/custom_kit_p349/CustomKitP349Module.hpp) · [progression.hpp](../../work/native/custom_kit_p349/progression.hpp) · [bf2oe_progression_runner.py](../../work/custom-kit/bf2oe_progression_runner.py)。区分解锁条件与本局合法装备池。UI 源、规则回调、下一次部署和旅行者即时更换分别检查。 | 未解锁显示、阵营切换、连续换装。夹具依赖 GNU 工具，使用隔离副本。 [test_traveler_holster_integration.py](../../tests/kits/traveler-runtime-fix/test_traveler_holster_integration.py) |
| 弹药计数 `handheld-ammo-counting` | [RoundAmmoAccounting.h](../../work/native/action_core/RoundAmmoAccounting.h) · [RoundAmmoRuntime.h](../../work/native/action_core/RoundAmmoRuntime.h) · [RoundAmmoHud.h](../../work/native/action_core/RoundAmmoHud.h)。`handheld-ammo.counting-mode` 归在 modern-reload，按实际补入量核算，HUD 另取显示值。 | 逐发、共享弹池和原版模式。夹具依赖 g++ 和 32 位 ELF 环境。 [test_ammo_profile.py](../../tests-495/test_ammo_profile.py) |
| 装备掉落 `real-equipment-drop` | [payload.cpp](../../work/drop/payload.cpp) · [bridge.cpp](../../work/drop/bridge.cpp) 处理掉落对象、资源绑定和物理参数。[Settings.cs](../../work/bf2-native/Settings.cs) 的 `HasValidEquipmentDropDurations` 要求总保留时间不小于物理时长。重读时保留有效草稿组合，撤销时用原基线的一对值。 | 各改一项后重读或撤销，检查时长成对有效。死亡、主动丢弃与旅行者退役留给对局。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 回血 `health-regen` | [SegmentedRegen.h](../../work/native/health_rules/SegmentedRegen.h) · [LocalKillDelay.h](../../work/native/health_rules/LocalKillDelay.h)。`HealthRegenDamage` 建立受伤状态，`HealthRegenUpdate` 更新活士兵。医疗可跨分段，默认关闭的击杀跳延迟只处理本地玩家已有的受伤等待。 | 再次受伤后重算等待，死亡重生后清除旧受伤状态。 |
| 喷气背包 `jetpack` | [JetP1.h](../../work/native/action_core/JetP1.h) · [JetP1FuelPolicy.h](../../work/native/action_core/JetP1FuelPolicy.h)。`input` 按离地和燃料条件决定推进。固定前置组 `jetpack-skydive` 的 `suppressSkydive` 只处理符合条件的本地步兵。 | 核对燃料耗尽和落地恢复，关闭喷气仍可操作装备并按原版条件主动开伞。 |

## HUD 与镜片

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 宽屏 HUD 适配 `hud-widescreen` | [HudBackendResources.cs](../../work/bf2-native/Host/Resources/HudBackendResources.cs) · [hud_product_startup.hpp](../../work/native/missing_texture_startup/hud_product_startup.hpp) · [map_companion.hpp](../../work/hud-product/component/src/map_companion.hpp) · [group_edge_anchor.hpp](../../work/hud-product/component/src/math/group_edge_anchor.hpp)。宿主成对部署 DLL 和 Loader，启动确认身份，地图按控件组和锚点换算。组件失配或渲染器未知时保留原生。 | 用 [HUD 设置](../../tests-495/test_hud_widescreen_settings.py)、[资源检查](../../tests-495/test_hud_shader_resources.py) 和 [v3 事务源码检查](../../work/hud-product/component/tests/transaction_source_test.py) 查配对与条件。地图绘制留给成品和 [HUD 坐标夹具](../../build-tools/test_hud_corrective.py)，后者会编译 EXE。 |
| 准星尺寸和持续显示 `dynamic-crosshair` `persistent-weapon-crosshair` | [DynamicCrosshair.h](../../work/native/action_core/DynamicCrosshair.h) · [weapon_action_patches.py](../../work/native/weapon_action_patches.py) · [CrosshairPresentation.h](../../work/native/action_core/CrosshairPresentation.h)。尺寸按散布和视野计算，持续显示另走 HUD 设置路径。 | 不同宽高比、切换武器和开关组合。夹具使用本机共享库。 [test_dynamic_crosshair_widescreen.py](../../tests-495/test_dynamic_crosshair_widescreen.py) |
| 区域识别、放大与后处理 `lens-region-recognition` `lens-magnification-prototype` `lens-thermal-appearance` | [LensEffectsDialog.cs](../../work/bf2-native/LensEffectsDialog.cs) · [R6BridgeX86.cpp](../../lens-mvp/source/R6BridgeX86.cpp) · [component.cpp](../../lens-mvp/source/component.cpp)。区域识别、游泳或 ADS 换弹均可请求共享 DLL。普通模式通过模型表面、镜口或手动材质标记取得当帧 GPU 遮罩。各效果分别检查准入，后处理由武器 INI 的 `Lens.PostProcess` 选择。 [识别与合成](lens-gpu-aperture-p0-p3.md#r175-实测后的入口替换) | [双后端隔离夹具](../../tests-unified/test_lens_aperture.py)检查普通模式、透明层、采样器、关闭放大后的裁剪和后处理。实际开镜、切瞄、换弹、热源归属和帧耗时在游戏中复测。 |

## AI增强

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| AI 预算、跟随与兼容 `ai-enhancement` | [ai_route.hpp](../../work/native/missing_texture_startup/ai_route.hpp) 在启动时装载已核验的普通或异步 AIDLL，[ai_config.hpp](../../work/native/missing_texture_startup/ai_config.hpp) 应用预算与跟随。预算为 0.20–0.50，默认 0.30。[ai_flashbang_name.hpp](../../work/native/missing_texture_startup/ai_flashbang_name.hpp) 另按模板资格处理闪光兼容。 | 关闭增强时禁用随附兼容和异步服务。模板资格失败沿原生判断。换图、模板和实际 Bot 行为留给对局。 |
| Bot 弹道预测优化 `ai-enhancement` | `ai.trajectory.enabled` 在 [MainForm.cs](../../work/bf2-native/MainForm.cs) 编辑，启动时 [ai_trajectory.hpp](../../work/native/missing_texture_startup/ai_trajectory.hpp) 通过已核验组件的 `BF2OEConfigureBotTrajectoryV1` 传入 0 或 1。 | 默认关。复查父项、普通与异步选择、旧 DLL、重复加载和启动回退。见 [开关测试](../../tests-495/test_ai_trajectory_switch.py)。 |
| 同步回调分离 `bot-affinity` | [AffinityPayload.cpp](../../work/affinity/AffinityPayload.cpp) · [AiDiagnostics.cs](../../work/bf2-native/AiDiagnostics.cs)。与异步寻路互斥，区分同步回调的处理器分配和独立服务的任务调度。 | 观察实际回调归属和退出恢复。 |
| 异步寻路 `ai-async` | [Settings.cs](../../work/bf2-native/Settings.cs) 的 `RequiresAiService` 统一待应用、资源规划和宿主状态。游戏端 `BF2OEAIAsyncBridgeRequested` 核对增强及异步两位。服务资源由 [AiServiceResources.cs](../../work/bf2-native/Host/Resources/AiServiceResources.cs) 检查身份，[product_controller.py](../../work/ai-service/source/candidates/ai-joint-cancel-race-20261024/product_controller.py) 接续任务。 | 关闭父项保留子项偏好并停用服务，运算分离保持独立。另检查实际换图和退出。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) · [test_runtime_dependency_closure.py](../../work/ai-service/tests/test_runtime_dependency_closure.py) |
| 远距碰撞 `far-bot-collision-precision` | [far_bot_collision_lod.hpp](../../work/native/far_bot_collision_lod.hpp) · [collision_candidate_metrics.hpp](../../work/native/collision_candidate_metrics.hpp)。`ai.collision.far-bot.enabled` 另行判断远距站姿资格。统计记录与实际策略分开。 | 近距、蹲卧、远距和关闭对照。夹具需要构建后的 baseline.exe，仅查统计入口。 [test_collision_candidate_patch.py](../../work/native/tests/test_collision_candidate_patch.py) |
| 修复 AI 指挥官、强制所有载具变成复活点 `ai-commander` `vehicle-ai-spawn` | [assemble.py](../../work/native/assemble.py) · [VehicleAiSpawn.h](../../work/native/action_core/VehicleAiSpawn.h)。指挥官走条件装配，载具另核对 AI 模板和已有复活点。 | 已有入口不重复添加，缺模板保持原状。 |
| 烟雾遮蔽 `smoke` | [SmokeIndependent.cs](../../work/native/smoke_occlusion/host/SmokeIndependent.cs) 核对公共 `Smoke.zip` 和独立配置。[mount.hpp](../../work/native/smoke_occlusion/mount.hpp) 挂载 `bf2oe_fog_v1`。[原生控制器](../../work/native/smoke_occlusion/runtime.hpp) 核对当前模组的直接效果模板及别名映射，按烟雾实例的尺寸、寿命和玩家距离创建及清退遮蔽。默认接受寿命大于 4 秒且各轴至少 3 m 的烟雾，实际遮蔽时长默认最多 90 秒。 | 检查公共资源损坏后的修复、距离与时序参数回读、运行状态的网格和预计时长，以及不同模组效果、跨图回收和 Bot 视线。 |

## 资源与环境

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 全屏报错弹窗与缺图 `fullscreen-native-error` `missing-texture-fallback` | [Settings.SetFullscreenErrorHandling](../../work/bf2-native/Settings.cs) 写两个设置，`ValidatedSettings` 归一化。原生报错由 [NativeErrorDialogPatch.cs](../../work/bf2-native/Host/Application/NativeErrorDialogPatch.cs) 处理，缺图交给 [missing_texture_runtime.cpp](../../work/native/missing_texture/missing_texture_runtime.cpp)。 | 核对旧值不一致时的草稿和归一化。缺图及非贴图报错的实际提示留给成品。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 音频增强 `audio-enhancement` | [AudioEnhancementCompatibility.cs](../../work/bf2-native/Host/Resources/AudioEnhancementCompatibility.cs) 捕获三件组件和收据，[ResourcePlanner.Plan](../../work/bf2-native/Host/Resources/ResourcePlanner.cs) 复用 `snapshot.Audio`。普通应用保留兼容组，显式修复替换整组，关闭仅清理收据匹配的组。提交重查磁盘，下次启动选 [音频路由](../../work/native/missing_texture_startup/audio_route.hpp)。 | 导入后用 DLL 夹具检查兼容复用、缺件、整组修复、关闭及磁盘变化拒绝。实际设备与音效留给成品。 [test_audio_host_fixture.py](../../tests-495/test_audio_host_fixture.py) |
| 游戏 Python | [MainForm.WorkspacePython.cs](../../work/bf2-native/MainForm.WorkspacePython.cs) 的 `RequestWorkspacePythonStatus` 根据磁盘路由显示原版、私有或待核对。`QueueWorkspacePythonChoice` 检查目标代次并独立确认，再交 [PythonRuntimeUpgradeService.cs](../../work/bf2-native/Host/Application/PythonRuntimeUpgradeService.cs) 切换。 | 使用 `--stock-exe` 核对恢复中的私有清单移除和外部清单保留。完整启停待成品测试。 [test_transaction_stage_reads.py](../../tests-495/test_transaction_stage_reads.py) · [成品 Python 夹具](../../work/bf2-native/tests/PythonRouteFinalImageTests.cs) |

## 前置特性

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 大内存声明 `large-address` | [SettingsRegistry.cs](../../work/bf2-native/Host/Settings/SettingsRegistry.cs) 归一化为固定开启，[CurrentPeBuilder.cs](../../work/bf2-native/Host/Build/CurrentPeBuilder.cs) 的 `RuntimeProjection` 设置 PE 特征位 0x20。此设置无原生配置槽。 | 核对固定项归一化，成品另核对 PE 标志。Windows 下 [test_fixed_native_policy.py](../../tests-495/test_fixed_native_policy.py) 的 POSIX 夹具跳过。 |
| COOP BOT 数量上限 `coop-bot-cap` | [assemble.py](../../work/native/assemble.py) 固定写入三处 BF2 1.5 B420 引擎 clamp；[menu_overlay_mount.hpp](../../work/crawl/menu_overlay_mount.hpp) 在 FileManager 启动可用挂钩中先挂载 `BF2OE/resources/BF2OEMenu.zip` 到 `Menu` 前缀，并读回 `mainMenu.swf` 哈希确认生效；宿主 [ResourcePlanner.cs](../../work/bf2-native/Host/Resources/ResourcePlanner.cs) 固定部署该资源。 | 三处原字、`BF2OEMenu.zip` 资产与绑定常量、读回哈希校验和失败状态；完整构建与实机 COOP 255 BOT 待验收。 [test_f00_features.py](../../tests-495/test_f00_features.py) · [test_f00_menu_overlay.py](../../tests-495/test_f00_menu_overlay.py) |
| 共用机制 | [设置注册表](../../work/bf2-native/settings-registry.json) 的 `prerequisiteMechanisms` 生成 `PrerequisiteInfo.Mechanisms`。[主窗](../../work/bf2-native/MainForm.WorkspaceCatalog.cs) 的 `ChooseWorkspaceTask` 插入只读说明行。 | 切到前置特性核对五项说明，包括 ShaderRedux Vulkan 后处理通信。接入由 [V1 渲染阶段](../../lens-mvp/source/shaderredux_render_stage.hpp) 在游戏中验证。 |

## 游戏实时观测

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 调试快捷键 `debug-hotkeys` | [实时观测面板](../../work/bf2-native/MainForm.WorkspaceShell.cs) 使用持久键 `game-observation.debug-hotkeys.enabled` 写入草稿。[Settings.cs](../../work/bf2-native/Settings.cs) 将开启状态纳入镜片组件需求。[镜片组件](../../lens-mvp/source/component.cpp) 在游戏启动后按配置处理 F6、F7、F8、F9 和 Ctrl+F10。 | 单开开关时能准备配套组件。关闭时这五项诊断不轮询、不启动采样，普通镜片功能和其他观测入口仍可用。 |
| 游戏进程与 HUD 实时状态 | [MainForm.cs](../../work/bf2-native/MainForm.cs) 的 `UpdateProcess` 调 [GameProcess.Inspect](../../work/bf2-native/GameProcess.cs) 查对应安装。磁盘模式 2 时每两秒尝试 [HudRuntimeMonitorController.Observe](../../work/bf2-native/Host/Application/HudRuntimeMonitorController.cs)，匹配组件、进程路径和创建时间，再区分已安装、绘制和纠正提交。 | 无进程、切目标或关闭模式后，旧观测应失效。该夹具会编译 EXE。 [test_hud_monitor_v3.py](../../build-tools/test_hud_monitor_v3.py) |
| AI 两种观测 | `ReadAiDetails` 调 [AiDiagnostics.Inspect](../../work/bf2-native/AiDiagnostics.cs) 一次性读已应用运算分离的实际状态。异步页 [AiAsyncServiceController.Observe](../../work/bf2-native/Host/Application/AiAsyncServiceController.cs) 读 watcher，页面每秒尝试，检查进程身份、记录序号和当前应用选择。 | 切换目标或 watcher 失效后，不沿用上一进程数据。异步依赖检查见 [test_runtime_dependency_closure.py](../../work/ai-service/tests/test_runtime_dependency_closure.py)。 |
| AI 性能采样 | [AiPerformanceDialog.BeginCapture](../../work/bf2-native/AiPerformanceDialog.cs) 启动 [Collect-AIPerformance.ps1](../../diagnostics/Collect-AIPerformance.ps1)，默认 30 秒，帧采样默认勾选，WPR 调用栈默认关闭且需管理员。 | 成品中检查启动、请求停止、日志输出和不可用的采样条件。 |
| BF2 状态监测 | `OpenRuntimeDiagnostics` 打开 [RuntimeDiagnosticsDialog](../../work/bf2-native/RuntimeDiagnosticsDialog.cs)。用户用 `StartMonitoring`、`ExportSnapshot`、`StopMonitoring` 开始、取样和停止。Shift+F10、Shift+F11 用于输入采样，快捷键冲突时可用按钮。 | 成品中切换前后台和退出，确认日志绑定同一目标。记录退出不终止进程。 |
| 错误诊断、故障帮助与强行终止 | [FullscreenErrorForm.StartMonitoring](../../work/bf2-native/FullscreenErrorForm.cs) 启动报错观测，`ShowHelp` 打开静态说明。资源页的全屏报错开关控制原生代码。主窗 `TerminateGame` 另行确认，再按同路径、PID 和创建时间核验终止目标。 | 成品中分别打开说明和监测，验证确认取消或进程换代时不终止其他进程。 |

## 安装与恢复

| 功能与 ID | 实现路径 | 验证重点 |
| --- | --- | --- |
| 选择安装与重读 | [主窗 Shell](../../work/bf2-native/MainForm.WorkspaceShell.cs) 的 `OpenWorkspaceInstallSelector` 经 [GameLocator.Discover](../../work/bf2-native/GameLocator.cs) 自动定位，也接受手选。切安装前确认草稿处理。同安装的 `ReloadTarget` 把兼容草稿合入新观测。 | 同安装重读保留可合并设置，异目标不得复用旧草稿。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 待应用、撤销与普通应用 | [MainForm.WorkspaceReview.cs](../../work/bf2-native/MainForm.WorkspaceReview.cs) 计算差异和撤销联动。`CaptureApplyRequest` 冻结路径、哈希、代次和设置。[ApplyService.Apply](../../work/bf2-native/Host/Application/ApplyService.cs) 计划组件和映像，事务核对、暂存、发布、回读后才提交。`FinishApply` 在目标和代次匹配时回显。 | 校对待应用文字、关联项撤销、后续编辑不会改变已冻结请求，以及源记录回读。 [test_host_row_policy.py](../../tests-495/test_host_row_policy.py) |
| 写入中断与内置原版恢复 | [TransactionCoordinator.cs](../../work/bf2-native/Host/Storage/TransactionCoordinator.cs) 只在同卷 `.apply` 暂存本次文件，核对发布与原件身份再提交。`PreviewOriginalRestore` 对缺失或损坏 EXE 核验核心库及原版模组证据，`RestoreOriginal` 恢复内置原件并处理已识别的私有 Python 清单。文件已是原版且无私有路由待处理时直接返回。 | 注入暂存改写、发布前换目标和中断，核对第三方内容及可恢复原件。加 `--stock-exe` 核对原版恢复、外部清单保留和重复恢复无覆写。 [test_transaction_stage_reads.py](../../tests-495/test_transaction_stage_reads.py) |
