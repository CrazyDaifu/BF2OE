# 原生运行时、渲染与 AI 技术路线

对应轮次见[开发基线](current-state.md)。运行时面向 BF2 1.5 的 B420 x86 基底。涉及引擎内部的改动应绑定实际映像、调用约定及对象归属。其它发行版或渲染器的兼容结论需要单独验证。

## 从配置进入引擎

| 阶段 | 源码入口与责任 |
| --- | --- |
| 设置投影 | [settings-registry.json](../../work/bf2-native/settings-registry.json) 与 [generate_settings.py](../../work/bf2-native/generate_settings.py) 统一生成宿主字段、默认值及 [runtime_config.generated.hpp](../../work/native/runtime_config.generated.hpp)。配置版本、字数与字节数见[开发基线](current-state.md)。新增设置先确定键、范围、默认值和消费方。 |
| PE 装配 | [build_current_native.py](../../work/build_current_native.py) 组织原生编译、组件整合与最终身份写入。[assemble.py](../../work/native/assemble.py) 以精确原件为底，校验原字和重定位，再按 [payload.def](../../work/native/payload.def) 的导出装配钩子。共享入口的写入归属由 [feature-contracts.json](../../work/bf2-native/feature-contracts.json) 和 [feature-relations.json](../../build-tools/feature-relations.json) 核对。 |
| 进程启动 | [missing_texture_startup.cpp](../../work/native/missing_texture_startup/missing_texture_startup.cpp) 处理启动分流、渲染身份复核与私有 DLL 路由。根据有效设置加载组件，保留原生调用的顺序与结果。 |
| 一次输入与画面 | [runtime.cpp](../../work/native/runtime.cpp) 的 `HoldInput` 先读原生输入包。[EngineAdapter.h](../../work/native/action_core/EngineAdapter.h) 在功能消费前发布帧快照，各动作使用各自的原生接受证据。画面修改集中在第一人称层级计算前后的借还边界。 |

## 输入、手持装备与武器配置

- **基础操控与瞄准 FOV**。[runtime.cpp](../../work/native/runtime.cpp) 的 `HoldInput` 处理按住或混合瞄准、切换或混合奔跑与蹲下、奔跑方向及装备输入。单击原版瞄准、按住瞄准和混合瞄准是替代方案；混合瞄准沿当前武器的原生倍率顺序推进。ADS 移速与鼠标 FOV 匹配分别从 `AdsSpeedValue` 和 `AdsMouseSensitivity` 查阅。[AdsFovTiming.h](../../work/native/action_core/AdsFovTiming.h) 的实验曲线只接管符合条件且有时长的腰射与 ADS 过渡，使用原生倍率和目标。镜内放大联动由 [LensFovCouplingRuntime.h](../../work/native/action_core/LensFovCouplingRuntime.h) 单独处理。
- **输入和装备事务**。快投雷、快出刀、回到原装备经 [QuickEquipService.h](../../work/native/action_core/QuickEquipService.h)、[MeleeChainP1.h](../../work/native/action_core/MeleeChainP1.h) 和 [EquipmentReturnService.h](../../work/native/action_core/EquipmentReturnService.h) 分别处理。切装备前的退镜检查在 [EquipmentAdsExit.h](../../work/native/action_core/EquipmentAdsExit.h)，首次部署和通用收枪分别看 [EquipmentLifecycle.h](../../work/native/action_core/EquipmentLifecycle.h) 与 [GenericHolsterPresentation.h](../../work/native/action_core/GenericHolsterPresentation.h)。缓存的动作依赖 [ActionFrameIdentity.h](../../work/native/action_core/ActionFrameIdentity.h) 和 [ActionOwnerSession.h](../../work/native/action_core/ActionOwnerSession.h) 的角色、装备、武器上下文和代次。
- **武器 INI**。武器的 BF2OE 子目录使用与 `.tweak` 同名的 INI。格式由 [WeaponProfileParser.h](../../work/native/action_core/WeaponProfileParser.h) 定义，资源关联由 [WeaponProfileReferences.h](../../work/native/action_core/WeaponProfileReferences.h) 检查。宿主离线预检的 [profile_check.cpp](../../build-tools/profile_check.cpp) 复用两者。常规配置从武器定义及 VFS 绑定开始，入口见 [AmmoProfileResource.hpp](../../work/native/action_core/AmmoProfileResource.hpp)。具备独立动画图契约的武器另走 [WeaponProfileBinding.h](../../work/native/action_core/WeaponProfileBinding.h) 或 [AuthoredAimGraph.h](../../work/native/action_core/AuthoredAimGraph.h)。增加新字段时，从 [空白模板](../../ProfileTemplates/weapon-template.ini)、解析器、引用校验、消费方到教程生成一起走查。
- **装填与检视**。分支换弹从 [ModernReload.h](../../work/native/action_core/ModernReload.h)、[ReloadTimingPlan.h](../../work/native/action_core/ReloadTimingPlan.h) 和 [ReloadSound.h](../../work/native/action_core/ReloadSound.h) 找到候选、时长、装填点和音效。ADS 换弹的画面锁定走 [NativeRootReloadPolicy.h](../../work/native/action_core/NativeRootReloadPolicy.h)，由当前原生换弹实例提供资格。[runtime.cpp](../../work/native/runtime.cpp) 的 `ProneReloadPose` 处理趴下及起身时的换弹保护，`InspectIdle` 和检视候选路径处理长按换弹。开火、真实换弹和切换装备的动作优先。
- **开火与弹数**。开火动作进入 [WeaponFirePresentation.h](../../work/native/action_core/WeaponFirePresentation.h)，开火中切换瞄准和跑跳开火分别看 [FireAimGate.h](../../work/native/action_core/FireAimGate.h) 与 [WeaponProfileFireModes.h](../../work/native/action_core/WeaponProfileFireModes.h)。受支持的自动武器使用 `FineRpmInterval` 在相邻整数物理 tick 之间分配开火间隔。强制回中沿用原后座曲线，装配入口在 [weapon_action_patches.py](../../work/native/weapon_action_patches.py)。弹药规则区分 [AmmoProfilePolicy.h](../../work/native/action_core/AmmoProfilePolicy.h) 的膛内留弹、[RoundAmmoRuntime.h](../../work/native/action_core/RoundAmmoRuntime.h) 的子弹总数、补给和 HUD 计数。共享弹池、未知组件或失效归属按各自准入分支回退。

快捷动作的自动切回继续使用已确认的角色、原装备和攻击装备身份。发现对象在同一地址换代时清除旧返回请求及其输入保护。已投出的手雷耗尽离槽时，仍可切回身份有效的原装备。 [装备返回实现](../../work/native/action_core/EquipmentReturnService.h)

## 第一人称姿态、模型与镜口

1. [NativeRootReloadPolicy.h](../../work/native/action_core/NativeRootReloadPolicy.h) 的 `RootHierarchyHook` 建立 [UnifiedDisplayScope.h](../../work/native/action_core/UnifiedDisplayScope.h) 的本帧作用域。在原生局部姿态混合后、层级计算消费前，`RootLocalApply` 发布显示姿态。每次借用核对线程、骨架、源矩阵与角色归属。嵌套评估先回退外层临时修改。层级退出按依赖归还 Root1、附件及手臂。
2. [DefaultSideInput.h](../../work/native/action_core/DefaultSideInput.h) 读玩家意图和原生瞄准资格，[DefaultSideGraph.h](../../work/native/action_core/DefaultSideGraph.h) 检查图与动作，[DefaultSidePresentation.h](../../work/native/action_core/DefaultSidePresentation.h) 合成通用侧瞄。原生姿态、已证的拉栓或换弹当前帧、镜模到完整枪模的 [SideZoomLod.h](../../work/native/action_core/SideZoomLod.h) 确认彼此对应。换模拒绝时归还该帧临时写入，沿用已确认模型。镜口和通用侧瞄准星的交接看 [AimModeHud.h](../../work/native/action_core/AimModeHud.h)。
3. 游泳收枪或游泳姿态可以在这个作用域先取得显示控制。常规武器路径先完成拉栓、侧瞄、换弹、镜模配对和附件，随后才处理翻越与轮盘。轮盘只借左臂。轮盘与通用收枪等已有画面所有者占用时，换弹侧瞄的模型交接有明确退让条件。
4. [PresentationClock.h](../../work/native/action_core/PresentationClock.h) 管理显示动作相位，[NativeTransitionRuntime.h](../../work/native/action_core/NativeTransitionRuntime.h) 管理原生移动混合，[MotionDiagnostic.h](../../work/native/action_core/MotionDiagnostic.h) 提供诊断边界。排查闪帧时先核对当帧动作实例、姿态所有者和 LOD，再调 FOV、混合时间或动作资源。

通用侧瞄的 `DefaultSideRetarget` 仅在 `endpointReference` 生效时保留当帧原生子骨局部姿态。先按既有过渡权重算出目标枪身轨迹，再用原生枪骨反解共同根骨。模型配对失败仍按原交接规则处理。另查 [BoltFallbackPresentation.h](../../work/native/action_core/BoltFallbackPresentation.h) 的 `BoltFallbackPrepare`。腰射与主瞄待机仍须通过原资源检查，拉栓片段允许只含部分轨道。`BoltFallbackClip` 要求轨道编号在 0–69 内且互不重复，并包含 0、1、54。回归时分别检查缺少非必需轨道可接续、缺少必需轨道或重复编号拒绝接续。

ADS 换弹开始时，[ScopedReloadPresentation.h](../../work/native/action_core/ScopedReloadPresentation.h) 只接受当前瞄具已有的类 2D 识别结果。C867 渲染器在顶点上传前复制有限的 CPU 几何，在稳定的第一人称瞄准绘制中取得近景投影和部件矩阵。后台分别验证四角遮罩的中央开窗和独立透明层。模型、瞄准分支、档位或投影失配时走正常 ADS 换弹。简化分支保留有效瞄准待机轨道，包含独立准星槽，仅加入微幅晃动。识别与镜内放大有各自的启用条件。[渲染绑定](../../lens-mvp/source/sight_render_binding.hpp)

### 第一人称调度诊断

打开镜片区域识别，在本地单人第一人称腰射时按一次 `Ctrl+F10`。先静止约 2 秒，再持续移动、冲刺与短暂停速约 12 秒。采集自动结束，日志写到游戏目录 `BF2OE/logs/motion-schedule/motion-*.jsonl`。读数区分原生动画更新、骨架计算完成、原始手部网格提交和主交换链成功提交。只在已验证的原始材质作用域、当前本地骨架及第一人称深度分界均匹配时计入绘制记录。材质表槽数表示表长，实际贡献槽和所消费的骨架版本无法确认时记为未知。此时复用和混代同样记为未知。

[动作诊断日志 v3](../../lens-mvp/source/motion_schedule_capture.hpp) 沿用同一快捷键，记录全屏镜识别和换弹姿态发布结果。复现动作交接时，可在静止校准后正常进行换弹、主侧瞄切换和切枪。先查看末行的 `wristJumpAttempts`，按 `attempt` 找对应记录并查看前后约 100 ms。连续同一角色、装备、上下文和骨架的相邻层级中，手腕相对装备 54 单步转角超过 30° 或位移超过 0.05 个资源单位时标记。左腕为 `wristJumpMask` 的位 0，右腕为位 1。该标记用于选取复查片段，切换装备时另看 `hierarchy.epoch` 和 `weapon` 的变化。

`native.action` 与当前层级配对。它记录武器模板、瞄准层级、原生消息位、默认侧瞄状态、弹药状态及已匹配的换弹事务。原生消息位 2、4、16 分别为换弹、瞄准和侧瞄选择，侧瞄选择位可在腰射时保留。`layers` 按当前列表顺序最多记录 8 项，含 Trigger、Bundle、实例、单片段地址、时间、时长、速度、原生混合权重和乘数。动作名来自当前工厂的注册名，无法解析时为 null。多片段 Bundle 的 `singleClip` 为 0。`progress` 为 elapsed/duration，分母无效时为 null。权重为实例字段，不能直接当作骨骼最终贡献。仅在相邻记录同源且列表均完整时提供 `entered` 和 `left` 的实例差集；这些变化不能单独认定为按键或取消原因。

`beforeWriters` 和 `afterWriters` 在原生局部混合返回后、RootLocalApply 调用前后采样，各有四个行向量矩阵，依次为根空间的左腕 7、右腕 33、装备 54，以及相机空间的根 1。缺失阶段为 null。将这两组与 `hierarchyMatrices7_33_54Bits` 对照，可以定位变化出现在哪一步。已有采样权重调整先于这两个观测点。诊断协议由原生端与镜片组件配套使用。

## 轮盘、移动态与游泳

| 功能 | 入口及冲突规则 |
| --- | --- |
| 轮盘手势 | [RadialFollowObserver.h](../../work/native/action_core/RadialFollowObserver.h) 观察原生命令，[RadialGestureP1.h](../../work/native/action_core/RadialGestureP1.h) 管理本地左臂会话，并兼容 SCAR 等武器的姿态触发器待机循环。主瞄、侧瞄时轮盘命令照常发送，手势资格保持关闭。普通请求最多等待 250 ms，冲刺请求最多等待 500 ms。已起播的动作可接续有效待机，确认的短步态空档最多保护 160 ms。开火、换弹、换枪、离地与归属失效优先。冲刺时 `AdsVisualMovement` 给右手使用普通持枪移动档，物理速度由原生移动链保留。 |
| 滑铲、鱼跃、匍匐与喷气 | [MovementAccess.h](../../work/native/action_core/MovementAccess.h) 提供角色、脚底和物理归属判断。[SlideP1.h](../../work/native/action_core/SlideP1.h) 和 [DiveP0.h](../../work/native/action_core/DiveP0.h) 共用移动提交，鱼跃持有位移时滑铲让行。[ProneSprint.h](../../work/native/action_core/ProneSprint.h) 管起身奔跑接续。第一人称趴姿由 [work/crawl/](../../work/crawl/) 及 [WeaponCrawlMode.h](../../work/native/action_core/WeaponCrawlMode.h) 辅助。喷气背包在 [JetP1.h](../../work/native/action_core/JetP1.h)。 |
| 翻越 | [VaultRuntime.h](../../work/native/action_core/VaultRuntime.h) 结合原生起跳、碰撞探测和移动提交绑定本地角色及装备。落脚与路径看 [VaultGeometry.h](../../work/native/action_core/VaultGeometry.h)、[VaultCollisionNative.h](../../work/native/action_core/VaultCollisionNative.h)，镜头与手臂看 [VaultPresentation.h](../../work/native/action_core/VaultPresentation.h)。重叠的水中上浮、鱼跃、空中推进和高优先级装备动作有退让条件。 |
| 游泳 | [SwimRuntime.h](../../work/native/action_core/SwimRuntime.h) 与 [SwimVerticalPolicy.h](../../work/native/action_core/SwimVerticalPolicy.h) 使用本地水体和原生物理提交。入水先沿用原版水面游动，长按蹲下或趴下主动下潜，潜水中松键缓沉。长按跳跃上浮，同时按键时上浮优先。第一人称入水收枪和泳手分属 [SwimEntryHolster.h](../../work/native/action_core/SwimEntryHolster.h)、[SwimPresentation.h](../../work/native/action_core/SwimPresentation.h)。潜水体力和缺氧进入 [SwimBreathPolicy.h](../../work/native/action_core/SwimBreathPolicy.h) 及运行时原生伤害路径。 |

## 兵种、掉落与生命规则

- **兵种与解锁**。[CustomKitP349Module.hpp](../../work/native/custom_kit_p349/CustomKitP349Module.hpp) 接入出生界面配装，装备池以本局已加载且原生允许的装备为基础。[progression.hpp](../../work/native/custom_kit_p349/progression.hpp) 和 [Python 规则入口](../../work/custom-kit/PYTHON_RULES_API.md) 用于配置可选的游戏侧进度。原版解锁武器的限制另由 [assemble.py](../../work/native/assemble.py) 中的 `weapon-unlock` 处理。
- **真实装备掉落**。[drop/payload.cpp](../../work/drop/payload.cpp) 处理死亡后的装备表现、物理、原 Kit 的拾取和回收。资源不足时依照现有回退路径保留原装备包处理。
- **呼吸回血**。[SegmentedRegen.h](../../work/native/health_rules/SegmentedRegen.h) 在士兵伤害、治疗及回收的原生路径附加四阶段上限或完全回血。[LocalKillDelay.h](../../work/native/health_rules/LocalKillDelay.h) 处理可选的本地击杀缩短等待，绑定当前角色和有效受伤记录。

## HUD、镜片、水下画面和音频

- **宽屏 HUD 与准星**。配置 0 关闭，2 使用配对纠正组件。原生启动器 [hud_product_startup.hpp](../../work/native/missing_texture_startup/hud_product_startup.hpp) 验证组件身份后启动配对加载器。HUD 的坐标与分组测试使用 [layout_policy.hpp](../../work/native/widescreen_hud/layout_policy.hpp)，实际纠正位于 [hud-product/component/src](../../work/hud-product/component/src/)。宿主安装和复核看 [HudBackendResources.cs](../../work/bf2-native/Host/Resources/HudBackendResources.cs)。[动态准星](../../work/native/action_core/DynamicCrosshair.h) 依赖原生散布与相机投影，准星持续显示保留现有准星，通用侧瞄准星另有原生输入。
- **镜内效果**。[Lens MVP 入口](../../lens-mvp/source/component.cpp) 通过 [lens_mvp.hpp](../../lens-mvp/source/lens_mvp.hpp) 和 [R6BridgeX86.cpp](../../lens-mvp/source/R6BridgeX86.cpp) 接收原生相机、瞄具和材质事实。镜片区域识别是组件内这些镜内效果的共同基础。放大和 ADS 准星裁剪各有设置。低于放大阈值或等待相机时，已确认的 HUD 镜片按当前帧重建遮罩，不占用其他放大候选的机会。换序按已确认的绘制范围分别跟踪，实际放大仍需相机允许。逐武器 `Lens.PostProcess` 填 1 选择热成像、填 2 选择敌人高亮，留空或填 0 关闭后处理。世界标记、镜片遮罩和后处理复原依赖当帧目标、深度及当前武器、相机身份。GPU 路径与回退分别验证，设备重置时清理私有资源。 [许可策略](../../lens-mvp/source/lens_effect_policy.hpp) · [世界遮罩](../../lens-mvp/source/world_thermal_mask.hpp)
- **水下和出水渲染**。游泳也使用 Lens MVP。由 [水下场景样本](../../lens-mvp/source/swim_scene_sample.hpp) 与 [出水后处理](../../lens-mvp/source/underwater_postprocess.hpp) 接通实际下潜、出水状态和镜头污渍。当前 C++ 桥与 HLSL 都在本仓源码树。
- **水下音频与电台**。[SwimAudioMix.h](../../work/native/action_core/SwimAudioMix.h) 与 [swim_audio_filter.hpp](../../work/native/missing_texture_startup/swim_audio_filter.hpp) 使用有效水下视点调节音色，[audio_route.hpp](../../work/native/missing_texture_startup/audio_route.hpp) 管理 AudioRedux 组件的选择与验证。潜水时的阵营无线电与近身播报由 [SwimCommandGate.h](../../work/native/action_core/SwimCommandGate.h)、[SwimRadioPlayback.h](../../work/native/action_core/SwimRadioPlayback.h) 处理，离开水下恢复原生播放路由，轮盘文字与语音有各自的边界。改滤镜须分别验证原版音频、AudioRedux 和离水后的原声恢复。
- **武器激光与烟雾**。[HandheldLaserLifetime.h](../../work/native/action_core/HandheldLaserLifetime.h) 管理 `e_Laser+` 随本地武器选择启停，视觉参数来自模组特效。独立烟雾遮蔽走 [SmokeIndependent.cs](../../work/native/smoke_occlusion/host/SmokeIndependent.cs) 和 [原生烟雾控制器](../../work/native/smoke_occlusion/runtime.hpp)。[挂载入口](../../work/native/smoke_occlusion/mount.hpp) 将公共 `Smoke.zip` 映射到虚拟目录 `bf2oe_fog_v1`。手持烟失效或换图后异常时，先查 `BF2OE/logs/BF2OE.Smoke.log` 的模板登记与代理创建记录。控制器按当前关卡的直接效果模板选择公共网格，实例及清退跟随模拟步。未识别的别名、复杂嵌套及旋转层当前跳过。原生可见性和查询边界见 [particle_gas/live.hpp](../../work/native/particle_gas/live.hpp)。
- **资源容错与全屏报错**。界面把全屏报错与缺失贴图容错投影到同一方案。受支持的缺图路径使用替代纹理并报告缺图名称。全屏报错包装在显示原生错误框前尝试最小化游戏窗口。 [缺图实现](../../work/native/missing_texture/missing_texture_runtime.cpp) · [报错包装源码](../../work/native-error-wrapper/source/)

### 热成像与敌人高亮

两种效果共用世界热源遮罩。CPU 根据当前绘制的归属确定热源，再记录和提交绘制状态。GPU 用场景深度绘制遮罩，并在镜口内合成热成像或高亮。热成像开启「只显示敌方」时，队伍过滤在记录绘制状态前执行。F6 的热源绘制计数可以比较过滤前后的提交量，包含其他镜片工作的计时不能直接作为热源耗时。

效果一致且总耗时接近时，优先选减轻 BF2 渲染线程负担的 GPU 路径。比较方案时把驱动等待和 GPU 到 CPU 的读回同步计入耗时。

### 普通主瞄 K1 的首次识别与重入

- 首次进入且尚未成功时，GPU 摘要确认中心为空，[重试调度](../../lens-mvp/source/candidate_schedule.hpp) 给一个完整绘制键在随后两帧各一次额外机会。同帧去重，第 3 帧照常复查。尚未提交绘制的帧无法因此提前合成。
- 重入时，同等级、同材质且历史匹配无竞争的原生主瞄可用上次居中成功的宽、高、面积筛选。仅起始索引不同的排序允许共存。[当前行摘要](../../lens-mvp/source/gpu_summary.hpp) 必须证明完整连通区域，三项均在历史值的 75%–125% 内，中心沿各轴偏移不超过历史宽、高。尺寸不符仍按中心为空处理。
- 偏心区域逐次重验，用当帧原生深度重绘可见像素。捕获失败跳过该次合成，渲染状态恢复失败则停用并清理。偏心结果不建立跟随锁，回中后再走常规确认。
- F6 的 `priorDrawRange` 仅统计几何参数匹配及早期筛选结果。[诊断夹具](../../tests-unified/test_lens_frame_diagnostics.py) 编译可执行文件检查记录格式。实机延迟需将搜索开始、首候选、首次合成与画面对齐，单看计数无法判定改善幅度。

### 低倍率下的准星裁剪

已确认的 K1 镜片在倍率未达门槛或相机尚未允许放大时仍可跟踪。镜片偏心或透明绘制换序时重新核对当帧投影，用原始镜片区域裁剪准星。临时过渡玻璃不会建立跟踪。

查看 [F6 诊断](../../lens-mvp/source/performance_capture.hpp) 的 `diagnostic.hudClip`。先比较 `published` 与 `submitted` 判断遮罩发布和准星绘制提交是否都发生，再看 `noMask`、`ownerMismatch`、`indexMismatch`、`bypass` 和 `failed`。计数不读取最终画面，需在实机核对镜缘和遮挡。

### 多层镜片与过渡玻璃

- 透明排序仅改变起始索引且相差完整三角形列表时，允许 K1 在当帧重新验证。首次成功后按完整绘制键记录结果，不共用旧遮罩。CPU 选区占全部有效像素时用整层跟随，精确匹配当前行区间时用 GPU 行跟随，否则保留 CPU 选择。F6 的 `legacy_whole_exact`、`legacy_rows_exact` 与 `legacy_row_follow` 分别区分这两种验证和行跟随。两个交替排序只保留各自最近的 GPU 边界，重新关联时最多间隔 3 帧。

- 「内镜效果-放大」的作用范围默认 0%，走不含缩放映射的着色器。内侧过渡默认 25%。旧版按现有重建流程使用新默认值，当版设置可正常保存。热成像和敌人高亮按原始遮罩裁剪，放大只改变其内部对应的场景采样位置。K1 的[当前遮罩](../../lens-mvp/source/live_mask_capture.hpp)按本帧玻璃几何投影生成，关闭深度、模板测试和写入，镜内前景一起放大。内缩合成只使用缩放后的选区，不再与未缩放的遮罩求交。普通材质的识别检查和准星独立裁剪保持。F6 保留旧字段 `wholeGlassDiscs`，移除单片特例后固定为 0。
- 已有唯一精确历史的普通镜片连续中心为空后，在冷却期间允许 GPU 用当前可见区域、原始几何和封闭边界临时判断显示。F6 的 `seed_cooldown_gpu_bounds` 表示已提交验证，不证明屏幕有像素。它不会更新锁定、延长冷却或增加同步读回。已知主瞄缺失后重新出现时，正常可用的验证机会优先于陌生候选预留帧。

- [探测预算](../../lens-mvp/source/probe_budget.hpp)从首次符合探测条件的绘制开始计时。快速窗口为 300 ms，最多尝试 8 次。已识别镜片另有受限的恢复机会。[调度夹具](../../tests-unified/lens_layer_budget.cpp)覆盖晚到、同帧重复、失败退避和重新开镜。
- [waitingGlassTarget](../../work/native/action_core/LensFovEpisode.h) 校验同一主瞄的成功历史。首次开镜还可由请求 46 核对当前模板的倍率项、实际相机和玻璃纹理绑定，等级、策略或归属冲突时拒绝。[过渡夹具](../../tests-unified/lens_waiting_glass.cpp)检查绘制范围、网格和历史条件。
- [侧瞄返回主瞄](../../lens-mvp/source/candidate_schedule.hpp)沿用同一次 ADS 中已稳定的旧镜片视角。视角收窄并到达目标后，同一网格、视口和深度目标中的匹配主瞄可以当帧重新验证。F6 的 `zoom_return_probe` 表示已进入验证，只有合成成功才交接。普通短暂缺失仍沿用原来的 8 帧保护。
- [GPU 过渡选区](../../lens-mvp/source/glass_bounds_shader.hlsl)按当前行区间核验连通性、中心、尺寸与边界。偏心重开仅可参考同一绘制键和等级的尺寸，显示像素取自当帧镜片投影。F6 的 `gpuGlassDecisions` 统计交给 GPU 判定的次数，`summaryRowReadbacks` 统计常规行摘要读回尝试。`glass_gpu_submitted` 表示已提交条件绘制，空区域也可提交成功，首个可见放大需对齐录屏。
- 普通 K1 在首次确认中心为空后，仅相邻下一帧的同一绘制有机会使用 GPU 条件复查。要求当前纹理、材质和已应用的相机状态能核实，且此前没有竞争候选。热成像还需要已验证的镜片绘制范围。F6 的 `k1GpuRetries` 和 `k1_gpu_submitted` 记录复查与提交，二者都不代表已确认可见或建立跟随锁。索引改变时恢复完整判定。
- K1 在倍率未达标时，完整的当前镜片也可建立仅用于 HUD 的跟踪。中心移出后用当前几何重建，不需要再次命中中心。首次就偏心且没有可信历史时仍需取得有效选区。临时过渡玻璃不能单独建立跟踪。
- F6 的 `diagnostic.hudClip` 按帧记录已发布遮罩 `published`、进入准星绘制分支 `scoped`、缺少当帧遮罩 `noMask`、身份或瞄具变化 `ownerMismatch`、HUD 索引不匹配 `indexMismatch`、合成提交成功 `submitted`、回退原绘制 `bypass` 和调用失败 `failed`。一个遮罩可对应多个 HUD 绘制。提交成功不保证可见像素，未增加 GPU 读回。
- F6 的 `summaryPath` 记录实际捕获、历史尺寸、种子与搜索窗、直通和回退次数。`summaryTicks` 拆分命令提交、读回、锁定复制和 CPU 判定，`overlayTicks` 单列提示文字栅格化、纹理创建、上传和绘制。这些值都是已有阶段的子项，除以 `qpcFrequency` 换算为秒，不要与阶段总数重复相加。
- [首次正式选区](../../lens-mvp/source/gpu_initial_proof.hpp)仍读取当前候选的判定结果。普通主瞄内缩后能保证区域非空时，首帧直接消费跟随用的全分辨率行数据，省去缩放坐标上传和第二次结果读回。裁切、稀疏或大幅缩放等无法证明的情况沿用精确缩放检查。
- [合成入口](../../lens-mvp/source/component.cpp)重新核对当帧相机和可见区域。过渡合成成功后记录 `waiting_glass_composited`，正式镜片仍需独立确认。[D3D9 夹具](../../tests-unified/lens_gpu_glass.cpp)使用更新后的着色器头，检查偏心、空区、跨等级和缩放读回。实机回归应分别观察首次无历史、重复开镜、遮挡和正式镜片接替时的画面。

## AI 的三个责任层

| 层 | 改动入口 |
| --- | --- |
| 主进程启动与回退 | [ai_route.hpp](../../work/native/missing_texture_startup/ai_route.hpp) 根据功能请求和文件身份选择 AI 路由。只有异步桥在载入前失败，且能确认未持有模块或会话时，才可尝试一次经校验的 V022 回退。主进程通过 [ai_product_runtime.cpp](../../work/native/missing_texture_startup/ai-product/native/ai_product_runtime.cpp) 管理桥绑定和服务生命周期。 |
| 桥接与进程身份 | [桥接构建](../../work/ai-service/source/candidates/ai-aidll-bridge-20261024/build_bridge.py) 生成配对 AIDLL，[ai-parent-integration](../../work/ai-parent-integration/) 提供原生端绑定与契约测试。更改请求结构、布局或启动条件时同时核对原生桥、会话所有权和 watcher 的启动/收尾。 |
| 服务与配套部署 | [prepare_product_runtime.py](../../work/ai-service/prepare_product_runtime.py) 按闭包打包控制器、Python 运行时和辅助模块。[product_controller.py](../../work/ai-service/source/candidates/ai-joint-cancel-race-20261024/product_controller.py) 持有服务端入口。宿主由 [AiServiceResources.cs](../../work/bf2-native/Host/Resources/AiServiceResources.cs) 规划和维护配套文件。回归须覆盖正常结果、地图切换、停止收尾、回退与旧会话退出。 |

AI 运算分离由 [AffinityPayload.cpp](../../work/affinity/AffinityPayload.cpp) 临时调整已确认的同步回调线程亲和性。它可独立于 AI 增强，与需要 AI 增强的实验性异步寻路互斥。默认关闭的 [远距碰撞精度优化](../../work/native/far_bot_collision_lod.hpp) 只为满足条件且距本地步兵约 50 米或更远的站姿 Bot 简化移动探针，蹲趴和投射物沿用原生。

AI 指挥官修正影响 UAV、载具空投、炮击和补给的原生判断。载具复活点只为满足 AI 模板及原生资格、且缺少复活点的载具补建。启用 AI 增强后，闪光弹受闪兼容要求武器模板名含小写 `flashbang`、有效 AI 模板和正数受闪半径，`isThrown` 可省略。 [静态条件装配](../../work/native/assemble.py) · [载具复活点](../../work/native/action_core/VehicleAiSpawn.h) · [闪光弹兼容](../../work/native/missing_texture_startup/ai_flashbang_name.hpp)

## 选测试入口

各功能的实现入口和回归场景见 [技术路线](feature-routes.md)。从仓库根目录调用对应脚本。HUD 坐标及状态监测夹具会编译 EXE，需先获得构建授权。Windows x86 隔离 DLL 用例需要可发现的 MSVC x86 工具链。表中的验证环境限定了能据此判断的行为。

| 改动 | 对应验证与范围 |
| --- | --- |
| 武器 INI 语法、BAF/音效引用 | [test_weapon_profile_text.py](../../tests-495/test_weapon_profile_text.py)、[test_direct_baf_validation.py](../../tests-495/test_direct_baf_validation.py)、[test_profile_sound_preflight.py](../../tests-495/test_profile_sound_preflight.py)。文本/离线解析夹具按各脚本要求选择编译环境。 |
| 装备、瞄准与换弹的衔接 | [test_equipment_ads_switch.py](../../work/native/action_core/tests/test_equipment_ads_switch.py)、[test_shared_aim_transition.py](../../tests-495/test_shared_aim_transition.py)、[test_named_ads_reload.py](../../tests-495/test_named_ads_reload.py)、[test_lod_shared_dependency.py](../../tests-495/test_lod_shared_dependency.py)。分别检查装备退镜、选择原生动作、换弹资格和可用的模型交接契约。 |
| 轮盘与左臂姿态 | [test_radial_gesture_aim_guard.py](../../tests-495/test_radial_gesture_aim_guard.py) 从现行实现抽取代码，隔离执行触发、不同步态、时间窗口和骨骼归还；[test_radial_gesture_spot.py](../../tests-495/test_radial_gesture_spot.py) 需要已匹配的基底，核对点标入口。 |
| HUD 纠正与镜片诊断 | [test_hud_corrective.py](../../build-tools/test_hud_corrective.py) 需传入临时 `--output`，使用合成 COM/坐标夹具；[test_lens_frame_diagnostics.py](../../tests-unified/test_lens_frame_diagnostics.py) 使用 g++ 验证诊断记录。轮廓、第一人称显示与着色器需另做 D3D9 或游戏画面回归。 |
| 音频与异步 AI | [test_audio_native.py](../../work/native/missing_texture_startup/tests/test_audio_native.py) 读精确音频输入并在模拟环境核对路由；[test_binding_packaging.py](../../work/ai-parent-integration/test_binding_packaging.py)、[test_preparation_shared_mapping.py](../../work/ai-service/tests/test_preparation_shared_mapping.py)、[test_product_seam.py](../../work/ai-service/tests/test_product_seam.py) 分别针对绑定、共享映射和服务通信。 |
| 修改 PE、共享 hook 或运行时 ABI | [verify_runtime_abi.py](../../work/native/verify_runtime_abi.py) 读取已生成模板，核对配置投影；[test_495_hook_abi.py](../../build-tools/test_495_hook_abi.py) 核对构建出的原生钩子。更改到同一个原生调用点的多个功能，应携带同帧所有权与退让回归。 |

原标签 v5.2.0 的 31 项核心验证只覆盖该标签。当前源码按 [构建与恢复](build-and-recovery.md) 单独验证。枪模瞬变、遮罩稳定性、潜水恢复和 Bot 表现仍用实际版本、模组、武器及场景作为结论的边界。
