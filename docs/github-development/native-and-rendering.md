# 原生运行时、渲染与 AI 技术路线

对应轮次见[开发基线](current-state.md)。运行时面向 BF2 1.5 的 B420 x86 基底。涉及引擎内部的改动应绑定实际映像、调用约定及对象归属。其它发行版或渲染器的兼容结论需要单独验证。

## 从配置进入引擎

| 阶段 | 源码入口与责任 |
| --- | --- |
| 设置投影 | [settings-registry.json](../../work/bf2-native/settings-registry.json) 与 [generate_settings.py](../../work/bf2-native/generate_settings.py) 统一生成宿主字段、默认值及 [runtime_config.generated.hpp](../../work/native/runtime_config.generated.hpp)。配置版本、字数与字节数见[开发基线](current-state.md)。新增设置先确定键、范围、默认值和消费方。 |
| PE 装配 | [build_current_native.py](../../work/build_current_native.py) 组织原生编译、组件整合与最终身份写入。[assemble.py](../../work/native/assemble.py) 以精确原件为底，校验原字和重定位，再按 [payload.def](../../work/native/payload.def) 的导出装配钩子。共享入口的写入归属由 [feature-contracts.json](../../work/bf2-native/feature-contracts.json) 和 [feature-relations.json](../../build-tools/feature-relations.json) 核对。 |
| 进程启动 | [missing_texture_startup.cpp](../../work/native/missing_texture_startup/missing_texture_startup.cpp) 处理启动分流、渲染身份复核与私有 DLL 路由。根据有效设置加载组件，保留原生调用的顺序与结果。 |
| 一次输入与画面 | [runtime.cpp](../../work/native/runtime.cpp) 的 `HoldInput` 先读原生输入包。[EngineAdapter.h](../../work/native/action_core/EngineAdapter.h) 在功能消费前发布帧快照，各动作使用各自的原生接受证据。画面修改集中在第一人称层级计算前后的借还边界。 |

BF2OE 从 `GetModuleFileNameW` 取得游戏安装目录。直接读盘和日志使用 UTF-16，送给 B420 文件管理器的归档路径使用 UTF-8。[minizip 打开入口](../../work/crawl/owned_zip_open.hpp) 只对从本安装目录解析出的动作、兵种和烟雾托管 ZIP 用同一个 MSVCR71 的 `_wfopen`，以便后续读写定位和释放继续由原归档代码处理。配装规则向嵌入 Python 传 Unicode 文件名。目标模组自身的归档和脚本仍走它们原有的加载路径。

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

在满足条件的通用侧瞄中，`DefaultSideRetarget` 用原生枪骨反解共同根骨，使枪身达到既有目标轨迹，同时保留实时子骨骼局部姿态。已确认完整模型且动画队列确实为空时，可采用已校验的待机参考。原动画收臂、肩部近镜或模型交接不满足条件时沿用既有过渡。

[FirstPersonRig.h](../../work/native/action_core/FirstPersonRig.h) 校验 70 槽结构和左右腕父链。[FirstPersonRigResolver.h](../../work/native/action_core/FirstPersonRigResolver.h) 在本地输入阶段确认骨位名称，绘制时复核当前角色、骨架、局部姿态、定义及其骨名和父链。名称未确认时沿用原生显示。翻越使用 [ArmRetarget.h](../../work/native/action_core/ArmRetarget.h) 在短腕与完整链之间转换腕骨矩阵，前臂辅助骨继续参与蒙皮。轮盘和泳手按各自的动作范围适配短腕。ADS 握姿写入和归还共用同一位图。[骨架与持握兼容及复测](first-person-rig-compatibility.md)

另查 [BoltFallbackPresentation.h](../../work/native/action_core/BoltFallbackPresentation.h) 的 `BoltFallbackPrepare`。腰射与主瞄待机仍须通过原资源检查，拉栓片段允许只含部分轨道。`BoltFallbackClip` 要求轨道编号在 0–69 内且互不重复，并包含 0、1、54。回归时分别检查缺少非必需轨道可接续、缺少必需轨道或重复编号拒绝接续。

翻越的肩、肘和手腕在共同根空间求解，按两段臂长和目标距离逐步收小位置修正，掌向独立过渡。[PoseRotationBridge.h](../../work/native/action_core/PoseRotationBridge.h) 让翻越、通用侧瞄收尾和拉栓过渡跨越 180° 时沿同一旋转方向连续插值。临时旋转历史随显示会话更新。拉栓附件桥接失败时仍可发布合格的核心姿态。ADS 握姿在接近松手上限时渐退。

短腕骨架的镜内保持和跨瞄切换拉栓接续使用共同根骨达到原显示装备目标，子骨保留实时原生握持与附件动作。验证可使用 CND M24 的腰射与开镜资源，核对腕部相对装备的位置和显示层级结束后的原姿态归还。[拉栓接续](../../work/native/action_core/BoltAimPresentation.h) · [镜内保持](../../work/native/action_core/ScopedReloadPresentation.h)

单片段逐发换弹再进入准备状态时，[保镜判定](../../work/native/action_core/NativeRootReloadPolicy.h) 仍要求已有保镜意图、同一有效实例及足够的机械动画权重。实机可先检查 bf2 AKS-74U 和 PW M2 的回握，再用 SCAR-H 复测换弹中保镜。PW 喷火器的低帧率跑动样本仍需观察肘袖。

[隐藏枪身判定](../../work/native/action_core/ParkedAds.h)在建立姿态缓存时比较开镜终点、主瞄待机枪身和连续装备轨道。先检查两个部件，若两者均贴近枪身且没有旧版高位隐藏特征，则跳过终点采样。其余情况用三维距离作初筛，至少需要 2/2、2/3 或 3/4 个部件相互吻合。反向分离的部件至少需要三个。等票、轨道中断和整组同步移动都不会授予新的写入权限。缺少可用终点时仅保留原有的四部件高位隐藏判定。

[双腕隐藏判定](../../work/native/action_core/AdsArmVisibility.h)独立于枪身位置。普通主瞄缓存建立时，按实际父链检查待机首、中、尾帧。要求枪身稳定，右腕在镜头后超过 100 mm、左腕超过 20 mm。运动帧只验证当前动作与这套参考是否相容，不参与学习。换弹、补偿拉栓和切瞄接续可在当前主瞄模型上借用隐藏待机，缺失的装备轨道和短链跳过的辅助骨保持实时值。原生拉栓只拒绝会把手臂带回镜头的附加根修正。未知骨架需验证映射，确认双腕隐藏时停用冲突的根修正，不借用固定槽位。该判定不授予全屏镜身份，也不改变换弹或拉栓时钟。

[附件相对运动](../../work/native/action_core/GunParts.h)在补偿拉栓、拉栓切瞄接续与通用侧瞄交接时，把附件和枪身分别记作 P 和 G，行向量下取 R = P × inverse(G)。用当前 R × inverse(动作参考 R) × 目标参考 R 保留机械增量，在枪身相对坐标中混合，再乘以最终 G。原生主瞄拉栓保持已有根修正。缺失参考时只在有可靠当前姿态的分支跟随枪身，不用五点采样的阴性结果锁定枪机。

[模型部件识别](../../lens-mvp/source/ads_part_binding.hpp)复用上传前的 CPU 顶点，只考察带透明材质的备用模型。原槽位几何与新槽位分离、且备用槽位的八个采样点都落在普通模型固定枪身顶点 2 mm 内时，记录候选。每个备用模型最多检查两个候选。缓存按模板、版本、代次和 LOD 匹配。独立查询不签发全屏镜凭据。[显示层](../../work/native/action_core/ReloadParts.h)另核对当前主瞄、实际 LOD 和待机首中尾三帧。通过后只在换弹或接续的临时显示中沿用固定参考，恢复时交还原矩阵。模型加载失败、身份变化、骨架不适用或证据不足时不用该修正。完全重建且不共享顶点的瞄具不能只靠这个判据识别。

Ctrl+F10 的 native.gunParts 仅在当前动作与层级序号一致时输出。lod、count 取写入前的模型，splitMask 表示普通换弹临时借用的附件位。before、after、hierarchy 分别对应写入前、写入后、层级计算后的相对姿态，每项为 [部件号, x, y, z, qx, qy, qz, qw]，平移以米计。部件号从 1 开始，对应骨槽 55 起。缺记录或未通过刚体校验的槽位不作为零位移。层级记录不证明 GPU 最终采用了这套矩阵。原生运行时与镜内模块需配套更新。

独立倾斜的玻璃或刻线不参与方向投票。它的位置与所有支持部件相符，且自身局部姿态在待机首、中、末帧一致时，显示层才沿用其原生待机角度。其它未通过的部件保留当前原生局部矩阵。验证时可对照 M2CG、MAS49 Sniper 的镜片，以及普通武器在换弹、退镜和重新开镜时的部件运动。

ADS 换弹的简化显示由 [ScopedReloadPresentation.h](../../work/native/action_core/ScopedReloadPresentation.h) 处理。隐藏主枪身的武器需要独立的待机姿态证据，并在发布时复核相同待机资源、当前换弹实例和连续轨道。类 2D 瞄具使用当前瞄具的识别结果。通过布局检查的渲染器在顶点上传前复制有限的 CPU 几何，在稳定的第一人称瞄准绘制中取得近景投影和部件矩阵。后台分别验证四角遮罩的中央开窗和独立透明层。模型、瞄准分支、档位或投影失配时走正常 ADS 换弹。简化分支保留有效瞄准待机轨道，包含独立准星槽，仅加入微幅晃动。识别与镜内放大有各自的启用条件。[渲染绑定](../../lens-mvp/source/sight_render_binding.hpp)

RendDX9 兼容性按功能核对已加载模块。全屏镜检查网格加载、销毁、上传和近景投影的指令与虚表，允许文件大小、校验和及附加节变化。材质绘制入口分别识别原生间接调用、既有 R6 和 ShaderRedux 地形扩展。地形扩展可随附加节整体移动，转发时保留其原始分支和设备回退。绘制入口、近景深度分界、全屏镜和热成像各有准入条件；诊断中 `nearClears=0` 时先检查材质桥与深度分界。参见 [绘制识别](../../lens-mvp/source/renderer_profiles.hpp) 和 [渲染节检查](../../lens-mvp/source/renderer_layout.hpp)。

### RendDX9 分项兼容检查

[RendererContract.hpp](../../work/native/action_core/RendererContract.hpp) 定义共用的 PE32 头、节访问范围与各功能依赖。启动器用 VirtualQuery 核实同一已加载映像，HUD 加载器仍以 ReadProcessMemory 读取目标，镜片保留自身异常边界。各自核对需要的代码与虚表，禁止以某一项通过推断其他项也通过。新增扩展先确定实际消费的入口和数据，保留现场对象、页面与重定位校验。

| 功能 | 必要条件和失配处理 |
| --- | --- |
| 宽屏 HUD | 四个渲染器挂钩、设备与相机、QuadDrawer、当前视口及主色面。Reset 只报告已知转接或未知形态，单独变化不阻断 HUD。当前没有 HUD Reset 钩子。 |
| 动态准星 | 核对世界渲染器全局槽、相机 getter 和表范围。运行中继续核对当前相机和模式。 |
| 镜片 | FOV 适配检查重定位指令和常量。材质入口分别验证原生、R6 或地形转接。网格与姿态沿用各自的虚表和代码检查。 |
| 世界清深及水下效果 | 原生清深只在对应窗口匹配时接入。ShaderRedux Vulkan 的 V1 提供者还需实际授予成对的清深回调。单独的 BeforeHud 可供水下效果使用。 |
| 缺图容错与粒子 | 缺图只使用实际加载函数、重定位数据、虚表与槽位，不依赖 DLL 时间戳。粒子检查自身代码及类型表，失配保留原处理。 |

兼容检查不按文件名、时间戳、整文件哈希或已发布版本名单放行。回归用的样本名称和哈希仅用于复现。PE 可选头允许扩展，空节跳过；已用区间仍要求边界完整、权限适用且归属唯一。HUD 只核对当前绘制时要重放的设备调用，不绑定设备创建代码。半像素常量在实际绘制时读取。缺图保留缺失分支、恢复点及相关调用校验，跳过替换成功后不执行的纹理转换代码。地形转接从指令中读出数据位置，再核对其余引用、回退入口和可写范围。R6 的转接与同组辅助入口、状态一起移动时仍按相对布局验证。未经验证的调用约定继续保留原生路径。

在 Windows 安装了 pefile 和 MSVC x86 工具的环境中，从仓库根运行下列定向回归。参数使用本机持有的 DLL 路径，三个 RendDX9 样本依次为原版、Redux 0.2.4、ShaderRedux Vulkan V1。脚本把文件映射成不可执行数据，编译临时测试 DLL，验证两个重定位地址、入口变化和独立拒绝。可加 `--r6` 测试旧 R6 转接。可选的 provider 参数只检查导出，不能证明注册或实机画面成功。

~~~powershell
py -3 -B tests-495/verify_renderer_contract.py --stock "$Stock" --redux "$Redux024" --vulkan "$VulkanV1" --provider "$D3D9" --temp "$TempRoot"
~~~

### 第一人称姿态交接

[主瞄动作参考](../../work/native/action_core/MountedAdsMotion.h)只读取当前主瞄分支中的待机、移动、射击及根开镜过渡。以可见主瞄待机为显示基准，用过渡末帧、移动循环的首尾和开火回落互相核对。枪身与镜头的相对距离在移动时持续偏离 40 至 150 毫米、横向和竖向合计偏移不超过 10 毫米时，才继续检查循环内部。重复复用的动画对象或轨道数据、未挂载的声明、多个候选和混合冲突都不授予修正。只消除经确认的固定纵深差，开火层按权重覆盖移动层。动作曲线、后坐、相机与原生计时保持原样。此路径沿用开镜换弹功能的准入条件，切换装备、姿态或瞄准分支后随原参考缓存重建。

[动作纵深](../../work/native/action_core/AdsActionDepth.h)以相机 Z 轴为准，拉栓和换弹的机械增量在 3 毫米以内不压缩，超过时平滑趋近 5 毫米。真正的开退镜和后坐不受这个上限约束。大幅拉栓偏移的横向与转动补偿还要求独立镜模、开镜终点和待机吻合。回归入口为 `tests-unified/test_mounted_ads_motion.py` 和 `tests-unified/test_sight_inertia.py`。

展示使用的骨架资格按当前角色序号、骨架实例、定义和父链复核。已确认的结构或所有者失效会撤销缓存，恢复后重新核对骨名。借用中的局部姿态暂时拒绝写入，结构一致时可以继续使用原资格。名称确认不足的语义读取与固定槽写入各有准入。 [骨架缓存](../../work/native/action_core/FirstPersonRigResolver.h) · [骨架夹具](../../tests-unified/test_first_person_rig.py)

物理输入按输入环、包、序号和阻塞状态去重。同包遇到角色或装备换代时刷新对象事实与动作代次，保留首次读取的输入。原生飞扑绑定仍可主动请求重读。翻越移动归还后，旧相机和手臂恢复按输入已观察到的发布代次撤销，换主、中断或游泳接管只影响该旧代次。 [输入快照](../../work/native/action_core/EngineAdapter.h) · [翻越回放](../../tests-unified/test_vault_recovery_owner.py)

| 阶段 | 写入范围与优先关系 |
| --- | --- |
| 提前接管 | 入水收枪和游泳先判断是否接管表现。 |
| 枪身与机械动作 | 拉栓接续、保镜和拉栓回退择一。没有这些写入时，才尝试 ADS 换弹或通用侧瞄的当前姿态。瞄准姿态与对应模型配对失败时，先归还临时写入，再维持有效配对。 |
| 后续姿态 | 在既有归属检查下应用专用瞄具、翻越、轮盘手势。翻越可借用根骨及左臂。轮盘手势只写左臂，可与同一次层级计算中不重叠的镜片附件借用共存。 |
| 归还 | 先归还最后发布的轮盘或翻越借用，随后归还压低根骨、镜片附件、换弹和侧瞄。归还和嵌套回退均核对线程、骨架、缓冲和定义，手势验证受保护骨骼时附件仍保持同一次层级计算的值。 |

[姿态调度](../../work/native/action_core/NativeRootReloadPolicy.h) · [归还顺序](../../work/native/action_core/UnifiedDisplayScope.h)。防穿模系数与手势源骨架由实际计算和校验返回，诊断字段只用于记录。调试快捷键继续单独控制主动采集。

### 第一人称调度诊断

在「游戏实时观测」开启「调试快捷键」，应用并重启游戏后再使用本页的 F6、F7、F8、F9 或 Ctrl+F10。采集第一人称动作时，在本地单人第一人称腰射状态按一次 `Ctrl+F10`。先静止约 2 秒，再持续移动、冲刺与短暂停速约 12 秒。采集自动结束，日志写到游戏目录 `BF2OE/logs/motion-schedule/motion-*.jsonl`。读数区分原生动画更新、骨架计算完成、原始手部网格提交和主交换链成功提交。只在已验证的原始材质作用域、当前本地骨架及第一人称深度分界均匹配时计入绘制记录。材质表槽数表示表长，实际贡献槽和所消费的骨架版本无法确认时记为未知。此时复用和混代同样记为未知。

当头部带有 `drawSampleVersion=1` 时，按以下顺序定位手部采集缺口。字段为 v4 的可选扩展，老记录缺字段时保留未知。

1. `fullDepthCandidates` 只计完整清深候选，`nearClears` 只计进入采集边界的次数。`captureRoute` 区分原生渲染器分界、已配对的转发分界、无分界和取样失败。设备直通时仅允许在这两种已确认分界上只读观察，未开放额外的渲染权限。
2. 在边界成立后，依次看 `originalCandidates`、`matchedTokens`、`handMatches`、`targetMisses`、`ownerMisses`、`drawFailures`。比较同一进程创建时间、PID、线程和设备内的数据。材质作用域匹配只说明该原始调用被识别。
3. `preDrawHierarchy` 按成功的原始绘制保存绘制前骨架观测（旧采集每个间隔前 8 次，带 paletteMatchVersion 的采集整次共享 32768 条，满后在该间隔结束时停止），多余次数记入 `drawSamplesLost`。`dip` 顺序为类型、基顶点、最小顶点、顶点数、起始索引和图元数。用序号和 QPC 区分绘制前的骨架与 Present 时的最新骨架。两者相同也不能证明设备已使用这次骨架，仍保留 `consumedHierarchy=null`。测试入口为 `python -B tests-unified/test_motion_draw_capture.py`，运行隐藏窗口 D3D9 设备和模拟的手部提交。

头部有 `paletteMatchVersion=1` 时，用 `python -B diagnostics/analyze_motion_draws.py --draws motion-示例.jsonl` 查看各次绘制，省略 `--draws` 只列汇总。每份文件单独统计。旧文件可用 native 部分，缺少绘制证据时 result 为 insufficient_evidence。

- 动画更新 U 与层级完成 H 分开计数。native 只比较相邻成功提交、同一装备和骨架、线程和代次一致、无丢记录的样本。singleStep 只计两者各前进一步且都在上次提交开始之后的 U→H 间隔。updateOnly 表示 U 前进而 H 不动。longestUpdateOnly 定位最长连续段，hierarchyAgeMs 表示段末距离最后一次观测到 H 的时间。隐藏手部、观测入口失配也可能导致 H 停止。
- `preDrawHierarchy[].paletteMatch` 比对当前原始绘制前的设备 VS 常量、当前材质矩阵表和最近至多四次连续 H。仅识别 VS3 MatBones 列布局。按材质槽的 partId 取骨架，计算绑定矩阵乘骨架的前三列，每个分量绝对误差上限 0.00002。matches 和 tableMatches 分别为设备和表的整表匹配位，低位起表示 H、H−1、H−2、H−3。sameSlots 是设备和表逐槽按位相同的掩码。stamp 只供对照。
- current_match 和 older_match 表示窗口内唯一数值候选，serial 是候选 H，update 是当时最近的同归属 U。ambiguous 表示多个 H 等价，split_candidates 表示各槽都能找到候选却没有公共版本，unmatched 表示窗口内无法解释。缺表、布局未知、快照竞争等单列，不能算作旧姿态。未验证真正起作用的顶点权重、代理后续改写或最终像素，consumedHierarchy、reuse 和 mixed 仍为 null。
- 只统计 drawWitness 成立的间隔。比较同一设备、线程、对象、LOD、着色器、材质和绘制参数在同一或相邻间隔的记录。repeatCandidate 表示 H 已前进而唯一候选未变。此时若 tableMask 为 1 而 deviceMask 为 2，优先查表到设备的常量提交。两者都为 2 时优先查材质表生成。noNewHierarchy 表示观测到的 H 未变，若同时 updateAdvanced，优先查更新到层级的路径。ageH 为层级次数，candidateToProbeMs 终点为读取着色器之前，probeMs 单列观测成本，均不能当作 GPU 延迟。

头部有 `timingVersion=1` 时，执行 `python -B diagnostics/analyze_motion_draws.py --timing --draws motion-示例.jsonl`。ReadTiming 用独立的 92 字节结构，保留运动快照的布局。它在 Present 前单独读取，更新、层级或丢记录计数变化时 timing 为 null。

- 先看相邻成功提交内的 updateToEntryMs、entryToReturnMs、returnToHMs 和 hToPresentMs。仅当 U、H、同线程入口与返回各一步且顺序成立时拆分。入口与返回来自 RootHierarchyHook 的两个观测点，包含回调和姿态处理。alignedDraws 要求同一 U 和 H 的序号及 QPC 均匹配，列出 H 到探测、探测本身、绘制前到 Present 的间隔。后者包括其他提交工作。不同步的绘制仍可在 --draws 中按自身快照查看。
- U 前进而 H 停留时，gapEvidence 区分没有入口、未见返回、观测锁冲突、作用域/深度/资格不符。entered、local、returned 分别累计上一次有效 U 对应骨架的层级入口、局部处理事件 2、事件 4 返回。markLoss 变化时不做分段归因。noEntryGateSet 表示 U 和 Present 前两次抽样中角色 +0x254 都非零，该字段能触发原生跳过，但没有直接观测分支。noEntryGateClear 仍可能是上层调度未调用。
- paletteAtUpdate 按 U 时当前有效的同一骨架数组与上次 H 对照全部 70×16 个分量的位值。different 表示期间有其他写入或未被观察的变化，same 不能排除重复写入相同姿态。witnessAfterUpdate 只说明有 U 之后且与当前 H 对齐的原始手部绘制。缺少绘制记录时不推断手部是否可见。

头部有 `movementVersion=1` 时，`native.movement` 提供本地第一人称的只读运动记录。保留原有版本 4、绘制前观测和最近切瞄记录。按以下顺序分析冲刺退出。

1. 用同一角色、装备、上下文、骨架、线程和代次内的 `movement.updateSerial`、`movement.pass` 区分动画更新与本次层级。按 pass 对齐 `native.action`。Present 时的最新 update 可能已经前进。没有配对时 movement 为 null。多次更新以最终配对为准，遇到序号跳变、丢记录或截断不能推断中间动作。
2. `worldTick` 是 B420 世界步数，`speed` 是动画上下文速度，已可能受姿势或开火限制覆盖。仅在同一世界步和对象、线程匹配时提供 `sprintStep`。其 serial 为采集期间本地非视觉仿真调用序号，qpc 记录原生冲刺更新返回后的时间。多帧共用一步时先去重。requested、previousRequest 是玩家当前与上次请求，未知为 null。pending 是调用前的一次性请求，activeBefore/After 是实际活动状态。对照 blocked、staminaBefore/After、原始 dt 和实际 appliedDt。返回 43 也可由受阻或耗尽产生，不能单独认定松键。不要用 action.messages 代替冲刺请求。
3. plays 记录本次更新中送入原生 Play 的 trigger、bundle、priority、start、speed 和返回 instance，按返回次序至多 8 条。weights 最多 12 条，按 apply、path、instance 对照事件和姿态两路。source 是实际取权重的实例，可能与原采样 instance 不同。native 和 selected 分别为来源 +28 原值和实际加载标量，decision 为 0 旁路、1 应用、2 无效。后续原生运算仍乘原采样实例 factor24 和 factor20，事件路径另乘 eventFactor。记录不代表最终骨骼或 GPU 贡献。以 playCount、weightCount 对照数组长度判断截断。仅过渡开关打开且当前采样通过归属检查时有权重观测，空数组不能解释为权重为零。

源码检查可运行 `py -B tests-unified/test_sprint_capture.py`。实测优先比较主动松开、按住减速、快速重按和体力耗尽，按同一 sprint 实例记录从请求撤销到首次 base 下降间的更新数。未接入预测或权重修正。

[动作诊断日志 v4](../../lens-mvp/source/motion_schedule_capture.hpp) 沿用同一快捷键，记录全屏镜识别、ADS 参考来源、换弹姿态发布结果与侧瞄准入状态。复现动作交接时，可在静止校准后正常进行换弹、主侧瞄切换和切枪。先查看末行的 `wristJumpAttempts`，按 `attempt` 找对应记录并查看前后约 100 ms。连续同一角色、装备、上下文和骨架的相邻层级中，手腕相对装备 54 单步转角超过 30° 或位移超过 0.05 个资源单位时标记。左腕为 `wristJumpMask` 的位 0，右腕为位 1。该标记用于选取复查片段，切换装备时另看 `hierarchy.epoch` 和 `weapon` 的变化。

`native.action` 与当前层级配对。它记录武器模板、瞄准层级、原生消息位、默认侧瞄状态、弹药状态及已匹配的换弹事务。原生消息位 2、4、16 分别为换弹、瞄准和侧瞄选择，侧瞄选择位可在腰射时保留。`layers` 按当前列表顺序最多记录 8 项，含 Trigger、Bundle、实例、单片段地址、时间、时长、速度、原生混合权重和乘数。动作名来自当前工厂的注册名，无法解析时为 null。多片段 Bundle 的 `singleClip` 为 0。`progress` 为 elapsed/duration，分母无效时为 null。权重为实例字段，不能直接当作骨骼最终贡献。仅在相邻记录同源且列表均完整时提供 `entered` 和 `left` 的实例差集；这些变化不能单独认定为按键或取消原因。

`beforeWriters` 和 `afterWriters` 在原生局部混合返回后、RootLocalApply 调用前后采样，各有四个行向量矩阵，依次为根空间的左腕 7、右腕 33、装备 54，以及相机空间的根 1。缺失阶段为 null。将这两组与 `hierarchyMatrices7_33_54Bits` 对照，可以定位变化出现在哪一步。已有采样权重调整先于这两个观测点。诊断协议由原生端与镜片组件配套使用。

`native.lastSightSwitch` 记录最近一次瞄准切换决策。只有角色、装备和动画上下文与当前层级一致，且处于 250 毫秒窗口内才会输出事件。`WaitFire`、`KeepReload`、`KeepModern`、`CarryBolt` 分别表示等待射击、保留原生换弹、保留改进换弹和承接拉栓。该字段记录动作层决策，最终画面仍要与层级和实际绘制证据对照。

[快照协议](../../lens-mvp/source/motion_schedule_protocol.hpp) 的基础前缀为 2684 字节，加入切瞄事件后为 2728 字节，R181 追加 904 字节的运动诊断，完整长度为 3632 字节。新原生端仍可按旧请求长度返回原前缀，新镜片端读取完整快照。正式构建需要同步更新原生运行时、启动桥、镜片组件和宿主，按构建产物校验内嵌配对。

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
宽屏组件对可核对的普通单图／单文字叶节点复用布局结果。重用前逐项确认本次读取顺序和数值，失配后继续原遍历。画布与矩阵的读取保护按组处理，保留父级权限、绘制前检查及现有状态归还。[`leaf_layout.hpp`](../../work/hud-product/component/src/leaf_layout.hpp) · [`diagnostic_dll.cpp`](../../work/hud-product/component/src/diagnostic_dll.cpp)

设备变化诊断由 [`device_trace.hpp`](../../work/hud-product/component/src/device_trace.hpp) 记录主色面、视口和首个可信提交。手头没有实际 Reset 代次时保留为未知。离线回执对照工具用同一运行和线程的 Lens Reset 请求及返回辅助定位。 [回执对照](../../work/hud-product/component/tests/compare_reset_receipts.py)

- **镜内效果**。[Lens MVP 入口](../../lens-mvp/source/component.cpp) 通过 [R6BridgeX86.cpp](../../lens-mvp/source/R6BridgeX86.cpp) 接收原生相机、瞄具和材质数据。普通模式用已核实的模型表面、闭孔或手动标记生成当帧遮罩。准星裁剪用原始遮罩，镜内放大还需满足相机条件。逐武器 `Lens.PostProcess` 填 1 选择热成像、填 2 选择敌人高亮，留空或填 0 关闭后处理；`Lens.ThermalPalette` 选择逐武器色板。无实体镜片建模的 ADS 瞄具可用 `Lens.FullScreenThermal 1`，在 ADS 动作完成后于 HUD 前阶段兜底全屏热成像（仅 `Lens.PostProcess=1`，HUD/UI 在该阶段后绘制；未设置 ADS 动作时长时沿用原行为立即渲染；详见[空白模板](../../ProfileTemplates/weapon-template.ini)）。后处理根据当帧遮罩和热源独立判断。设备重置时清理私有资源。 [当前识别路径](lens-gpu-aperture-p0-p3.md#r175-实测后的入口替换) · [世界遮罩](../../lens-mvp/source/world_thermal_mask.hpp) · [镜口发布时序与 F6/F7 复测](lens-stage-scheduling.md) · [镜口连通恢复](lens-connectivity.md) · [行走定位](lens-walking.md)
- **水下和出水渲染**。游泳也使用 Lens MVP。由 [水下场景样本](../../lens-mvp/source/swim_scene_sample.hpp) 与 [出水后处理](../../lens-mvp/source/underwater_postprocess.hpp) 接通实际下潜、出水状态和镜头污渍。原版沿用已核验的 HUD 前入口。搭配 ShaderRedux Vulkan（DXVK）时，可按需注册 [V1 阶段回调](../../lens-mvp/source/shaderredux_render_stage.hpp)。水效消费 HUD 前阶段，在合成入口核对设备和主背缓冲。世界清深前后回调用于镜片视图和热源遮罩。
- **水下音频与电台**。[SwimAudioMix.h](../../work/native/action_core/SwimAudioMix.h) 与 [swim_audio_filter.hpp](../../work/native/missing_texture_startup/swim_audio_filter.hpp) 使用有效水下视点调节音色，[audio_route.hpp](../../work/native/missing_texture_startup/audio_route.hpp) 管理 AudioRedux 组件的选择与验证。潜水时的阵营无线电与近身播报由 [SwimCommandGate.h](../../work/native/action_core/SwimCommandGate.h)、[SwimRadioPlayback.h](../../work/native/action_core/SwimRadioPlayback.h) 处理，离开水下恢复原生播放路由，轮盘文字与语音有各自的边界。改滤镜须分别验证原版音频、AudioRedux 和离水后的原声恢复。
- **武器激光与烟雾**。[HandheldLaserLifetime.h](../../work/native/action_core/HandheldLaserLifetime.h) 管理 `e_Laser+` 随本地武器选择启停，视觉参数来自模组特效。独立烟雾遮蔽走 [SmokeIndependent.cs](../../work/native/smoke_occlusion/host/SmokeIndependent.cs) 和 [原生烟雾控制器](../../work/native/smoke_occlusion/runtime.hpp)。[挂载入口](../../work/native/smoke_occlusion/mount.hpp) 将公共 `Smoke.zip` 映射到虚拟目录 `bf2oe_fog_v1`。手持烟失效或换图后异常时，先查 `BF2OE/logs/BF2OE.Smoke.log` 的模板登记与代理创建记录。控制器按直接效果模板或当前模组内唯一匹配的别名，结合已核实的主烟层和有效寿命选择公共网格。嵌套深度有上限，支持子层旋转；实例创建及清退跟随模拟步。公共资源含 11 档网格，最大遮蔽时长默认 90 秒，已保存的自定义上限继续生效。详见[烟雾遮蔽](../../work/native/smoke_occlusion/README.md)。原生可见性和查询边界见 [particle_gas/live.hpp](../../work/native/particle_gas/live.hpp)。
- **资源容错与全屏报错**。界面把全屏报错与缺失贴图容错投影到同一方案。受支持的缺图路径使用替代纹理并报告缺图名称。全屏报错包装在显示原生错误框前尝试最小化游戏窗口。 [缺图实现](../../work/native/missing_texture/missing_texture_runtime.cpp) · [报错包装源码](../../work/native-error-wrapper/source/)

武器自带侧瞄使用独立的 HUD 瞄具身份，主瞄遮罩与普通标记只用于其所属分支。配置了独立镜片的侧瞄可通过 `_BF2OELENS_SIDE` 标记取得裁剪。主镜片先完成同帧合成时，主色面上后一笔符合条件的独立侧镜仅生成专用裁剪遮罩。发布时记下当前模型，绘制准星时再复核实例、附件、LOD 与瞄具。共享多面材质仍按既有分片逻辑处理。 [标记识别](../../lens-mvp/source/texture_lens_marker.hpp) · [HUD 瞄具身份](../../lens-mvp/source/hud_gui_reference.hpp)

[镜片乘员入口](../../work/native/runtime.cpp) 先确认本地玩家正在控制开放座位、乘员身份仍匹配，再用活体士兵自己的枪械和 Zoom 组件处理镜内效果。步兵动作准入有独立入口。对于同一模型的多层曲面玻璃，[模型筛选](../../lens-mvp/source/model_optic.hpp) 按部件、中心、半径、深度和倾斜核对同轴关系，取靠眼一层。通用纹理名只有在当前 ADS GUI 内符合[准星叶节点语义](../../lens-mvp/source/hud_reticle_policy.hpp)时才进入裁剪。通用侧瞄回主瞄完成换模后，[姿态归还](../../work/native/action_core/NativeRootReloadPolicy.h)再核对主线程、武器、代次与当前准星分支，发送一次原生 HUD 通知。提前通知失败时由原有输入流程重试。

### 热成像与敌人高亮

[材质入口](../../lens-mvp/source/r6_material_install.hpp)先确认原版间接调用、R6 或 ShaderRedux 地形转发，再分别验证世界深度分界、[场景对象布局](../../lens-mvp/source/world_thermal_layout.hpp)和后处理调用。入口类型只决定绘制如何转发。深度分界或角色布局不匹配时不启用热源识别。装备、载具、乘员、火焰和后处理各自校验，不能凭 DLL 名称或文件大小启用。

[场景分类](../../lens-mvp/source/R6BridgeX86.cpp)在当前绘制内取得一次对象记录。敌人高亮只接受已验证的敌方人物和穿戴装备，热成像按设置处理载具和其他热源。阵营不明时不猜测敌我。[热源队列](../../lens-mvp/source/world_thermal_mask.hpp)仅在本帧同一颜色、深度及视口组合中复用静态缓冲属性和顶点声明。每次绘制仍检查实际绑定、偏移、步长与频率，动态缓冲不进入延迟回放。世界深度清除前由 GPU 完成可见性判断，无新增像素读回。RendDX9 的选定调用点在深度清除失败后仍可能继续绘制。镜片收到失败返回时清掉当帧热源遮罩、场景底图和 F6 就绪标记，关闭本帧的热源收集。原生 HRESULT 照常返回。

实测先检查启动日志的 `world_soldier_heat_binding_verified`。F6 的 `diagnostic.thermal` 中，`requested` 和 `highlightRequested` 分别表示请求热成像和高亮，`worldSoldierQueued`、`worldWornQueued`、`worldVehicleQueued` 统计成功入队数量，`maskReady` 表示当帧生成了世界遮罩，`compositeSubmitted`、`highlightSubmitted` 分别表示两类合成已提交。无人可高亮时遮罩可能为空，热成像还可使用无热源的调色。合成提交不能证明屏幕上一定存在高亮像素。

两种效果共用世界热源遮罩。CPU 根据当前绘制的归属确定热源，再记录和提交绘制状态。GPU 用场景深度绘制遮罩，并在镜口内合成热成像或高亮。热成像开启「只显示敌方」时，队伍过滤在记录绘制状态前执行。F6 的热源绘制计数可以比较过滤前后的提交量，包含其他镜片工作的计时不能直接作为热源耗时。

[倒地冷却](../../lens-mvp/source/soldier_cooling.hpp) 以同一士兵实例及序号匹配身体和当前穿戴装备。敌方路径允许已失去玩家关联的倒地角色继续淡出，前提是同一角色在近 500 ms 内有当前本地队伍下的活体记录。首次确认倒地后约 1.2 秒淡出，救活后恢复。角色几何提前移除时，淡出随该几何停止。冷却复用现有 GPU 遮罩绘制和深度检查，同通道几何重叠会影响局部衰减。

效果一致且总耗时接近时，优先选减轻 BF2 渲染线程负担的 GPU 路径。比较方案时把驱动等待和 GPU 到 CPU 的读回同步计入耗时。

R176 的原版 DX9 日志记录 `world_heat_depth_shader_unproven`。同版 F6 的 PID 26008 样本内，180 帧均请求热成像，士兵绘制被拒 5,451 笔，138 帧只提交调色，世界热源遮罩提交为零。PID 13900 检出同类装备拒绝。原版可选 `ps_2_a` 和 `ps_2_b` 都输出 `0xffff0201`，此前校验只接收普通 PS2 的 `0xffff0200`。新实现接收两种标记并复用原深度、遮挡检查。带原生 alpha test 的 PS2 仅在末笔为从完整临时寄存器输出时用一个 MOV 替换 RGB，保留原 alpha、深度和裁切。新版需在原版 DX9 实测热成像、敌人高亮和遮挡，并可用同机 DXVK 复测。

原版 PS2 兼容补丁以 24 个重编的原版材质变体和系统 D3D9 HAL 为对照。同一夹具中，24 个遮罩测试从旧版 8 个同帧提交增至 24 个。此为故障定位证据。

当前普通热源回放沿用捕获的原生像素着色器，在私有目标用零混合因子标记通过深度与透明裁切的像素。RGB 的 R、B 和 Alpha 分别记录士兵、装备与载具，镜内取覆盖范围内的最大热量。绿色通道保留火焰。在精确等深的热源重叠处，最终强度由最高热源决定。原生 D3D9 与独立 DXVK 用 0× 和 4× 多重采样复测了扩展 PS2 裁切、PS3 自定义深度、火焰、遮挡与状态归还。[热源回放夹具](../../tests-unified/thermal_native_capture.cpp)

F6 的 `diagnostic.thermal` 可分别查看 `boundarySource`、`boundaryOutcome`、`maskState`、`firstQueueRejection`、`replayFailure`、`consumerDenial`。空的可信遮罩也允许 `maskReady=true`，用 `maskState` 区分 `cold` 与 `world`。`worldMaskSubmitted` 表示合成提交，结合画面确认最终效果。世界清深使用原生入口或 V1 的前后配对；游泳使用独立的 HUD 前阶段。[帧诊断夹具](../../tests-unified/test_lens_scene_receipt.py)

### 第一人称投影

候选筛选、连续跟随、近景识别和 F7 采集优先级共用 `capture_projection_policy.hpp` 的 `first_person_rows`。第一人称远裁面为 15 时，分别核对默认近裁面 0.01 与 CND 的 `renderer.tweaknearplane1p 0.04` 对应的深度比例和偏移，保留方向一致性检查。AATW_LAC 的 Ejod Desert 6 把第一人称远裁面设为 10000001。此时只接受深度行与齐次行前三项完全一致、第四项差值接近 −0.01 的投影。同帧场景的 −0.08 近裁面不适用。K1 跟随也要复核本次投影。

陌生参数只有在本帧已成功通过世界深度分界、近景视图来源可用时才允许补充验证。比较当前相机的视图投影矩阵与着色器深度行、齐次行，并核实透视参数和近裁面。额外的近景视图证据由 ADS 换弹的瞄具桥提供，需要该入口启用且渲染布局通过核验。未取得独立证据时沿用原有判定，不缓存跨帧或跨地图的裁面参数。匹配投影只允许继续检查材质和遮罩。

若 F6 的 `earlyGateCounts.projection` 持续非零而 `alphaCandidatePassed` 为零，先查看 `diagnostic.firstProjectionReject` 中当帧首个投影拒绝的绘制参数与原始投影字，再用 F7 的 `positionMatrixUsed`、`packed24` 和 `projectionWords` 配合模组设置检查。F6 的计数覆盖所有绘制，新增字段不读取 GPU 像素。

实机回归使用 AATW_LAC 的同一装备和普通开镜模式，保持 ADS 换弹等设置一致，在同一进程依次进入 Burning Sands、Ejod Desert 6，再返回 Burning Sands。重点核对回图后能否继续识别。未识别时分别采集故障地图或回图后的 F6 与 F7。

### R175 及更早的镜片路径

以下 K1、CPU 选区和候选锁记录用于解读旧日志。新普通模式的源码与复验见[当前识别路径](lens-gpu-aperture-p0-p3.md#r175-实测后的入口替换)。

#### 普通主瞄 K1 的首次识别与重入

切换瞄具时，K1 和普通材质都可以在旧锁等待期内复验新区域。要求当前场景目标与视口已确认，使用相同对象、缓冲、着色器、纹理和深度目标，顶点与索引区间分离。颜色目标或倍率档变化时可当帧复验。两者不变时，需原绘制至少缺席一帧，且相机目标相对上次稳定值变化超过 1%。没有这些证据时仍保护原锁 8 帧。

替换时不借用旧瞄具的屏幕位置、遮罩或相机许可。旧锁缺失的前两帧允许快速复查，冷却跳过不占替换名额，每帧仍限制一次替换验证。新区域通过当前帧验证和合成后才提交切换。日志的 `lens_scene_lod_reproved` 表示新区域已经接管。

CND 实机复测应在同一装备上分别用普通模式和 F8 强制模式双向切瞄，记录切换到首次合成的间隔，并观察移动或 ADS 换弹时是否误换镜片层。

- 首次进入且尚未成功时，GPU 摘要确认中心为空，[重试调度](../../lens-mvp/source/candidate_schedule.hpp) 给一个完整绘制键在随后两帧各一次额外机会。同帧去重，第 3 帧照常复查。尚未提交绘制的帧无法因此提前合成。
- 重入时，同等级、同材质且历史匹配无竞争的原生主瞄可用上次居中成功的宽、高、面积筛选。仅起始索引不同的排序允许共存。[当前行摘要](../../lens-mvp/source/gpu_summary.hpp) 必须证明完整连通区域，三项均在历史值的 75%–125% 内，中心沿各轴偏移不超过历史宽、高。尺寸不符仍按中心为空处理。
- 偏心区域逐次重验，用当帧原生深度重绘可见像素。捕获失败跳过该次合成，渲染状态恢复失败则停用并清理。偏心结果不建立跟随锁，回中后再走常规确认。
- F6 的 `priorDrawRange` 仅统计几何参数匹配及早期筛选结果。[诊断夹具](../../tests-unified/test_lens_frame_diagnostics.py) 编译可执行文件检查记录格式。实机延迟需将搜索开始、首候选、首次合成与画面对齐，单看计数无法判定改善幅度。

#### 低倍率下的准星裁剪

已确认的 K1 镜片在倍率未达门槛或相机尚未允许放大时仍可跟踪。镜片偏心或透明绘制换序时重新核对当帧投影，用原始镜片区域裁剪准星。临时过渡玻璃不会建立跟踪。

查看 [F6 诊断](../../lens-mvp/source/performance_capture.hpp) 的 `diagnostic.hudClip`。先比较 `published` 与 `submitted` 判断遮罩发布和准星绘制提交是否都发生，再看 `noMask`、`ownerMismatch`、`indexMismatch`、`bypass` 和 `failed`。计数不读取最终画面，需在实机核对镜缘和遮挡。

#### 多层镜片与过渡玻璃

- 透明排序仅改变起始索引且相差完整三角形列表时，允许 K1 在当帧重新验证。首次成功后按完整绘制键记录结果，不共用旧遮罩。CPU 选区占全部有效像素时用整层跟随，精确匹配当前行区间时用 GPU 行跟随，否则保留 CPU 选择。F6 的 `legacy_whole_exact`、`legacy_rows_exact` 与 `legacy_row_follow` 分别区分这两种验证和行跟随。两个交替排序只保留各自最近的 GPU 边界，重新关联时最多间隔 3 帧。

- 「内镜效果-放大」的作用范围默认 0%，走不含缩放映射的着色器。内侧过渡默认 25%。旧版按现有重建流程使用新默认值，当版设置可正常保存。热成像和敌人高亮按原始遮罩裁剪，放大只改变其内部对应的场景采样位置。K1 的[当前遮罩](../../lens-mvp/source/live_mask_capture.hpp)按本帧玻璃几何投影生成，关闭深度、模板测试和写入，镜内前景一起放大。内缩合成只使用缩放后的选区，不再与未缩放的遮罩求交。普通材质的识别检查和准星独立裁剪保持。F6 保留旧字段 `wholeGlassDiscs`，移除单片特例后固定为 0。
- 已有唯一精确历史的普通镜片连续中心为空后，在冷却期间允许 GPU 用当前可见区域、原始几何和封闭边界临时判断显示。F6 的 `seed_cooldown_gpu_bounds` 表示已提交验证，不证明屏幕有像素。它不会更新锁定、延长冷却或增加同步读回。已知主瞄缺失后重新出现时，正常可用的验证机会优先于陌生候选预留帧。

- [探测预算](../../lens-mvp/source/probe_budget.hpp)从首次符合探测条件的绘制开始计时。快速窗口为 300 ms，最多尝试 8 次。已识别镜片另有受限的恢复机会。[调度夹具](../../tests-unified/lens_layer_budget.cpp)覆盖晚到、同帧重复、失败退避和重新开镜。
- [waitingGlassTarget](../../work/native/action_core/LensFovEpisode.h) 校验同一主瞄的成功历史。首次开镜还可由请求 46 核对当前模板的倍率项、实际相机和玻璃纹理绑定，等级、策略或归属冲突时拒绝。[过渡夹具](../../tests-unified/lens_waiting_glass.cpp)检查绘制范围、网格和历史条件。
- [侧瞄返回主瞄](../../lens-mvp/source/candidate_schedule.hpp)沿用同一次 ADS 中已稳定的旧镜片视角。视角收窄并到达目标后，同一网格、视口和深度目标中的匹配主瞄可以当帧重新验证。F6 的 `zoom_return_probe` 表示已进入验证，只有合成成功才交接。普通短暂缺失仍沿用原来的 8 帧保护。
- [GPU 过渡选区](../../lens-mvp/source/glass_bounds_shader.hlsl)按当前行区间核验连通性、中心、尺寸与边界。偏心重开仅可参考同一绘制键和等级的尺寸，显示像素取自当帧镜片投影。F6 的 `gpuGlassDecisions` 统计交给 GPU 判定的次数，`summaryRowReadbacks` 统计常规行摘要读回尝试。`glass_gpu_submitted` 表示已提交条件绘制，空区域也可提交成功，首个可见放大需对齐录屏。
- 普通 K1 在首次确认中心为空后，仅相邻下一帧的同一绘制有机会使用 GPU 条件复查。要求当前纹理、材质和已应用的相机状态能核实，且此前没有竞争候选。热成像还需要已验证的镜片绘制范围。F6 的 `k1GpuRetries` 和 `k1_gpu_submitted` 记录复查与提交，二者都不代表已确认可见或建立跟随锁。索引改变时恢复完整判定。
- 全局放大开启时，逐武器 `Lens.Magnification 1` 跳过武器倍率门槛，`0` 禁用放大，留空或省略按全局门槛判定。明确开启仍需有效相机与镜片证据。实际武器倍率不足以分配 FOV 补偿时，按固定镜内倍率显示。此优先级不影响准星裁剪和独立后处理。
- 普通放大与准星裁剪在没有材质回调时可从当前 D3D9 绘制首次识别。先检查透明状态、紧凑顶点格式、第一人称投影、当前纹理和网格计数。着色器优先使用实际采样的漫反射绑定。没有常量表时，只有唯一声明且实际采样的 2D 纹理位于 s0 才接受该采样证据。它不能替代手动标记。已有材质回调拒绝、失效或作用域不匹配时不降级。
- 扇形和同心环候选可以直接进入 GPU 验证。已确认的 K1 过渡玻璃仍可按同一对象、倍率档、缓冲及绘制目标补充筛选。只有当帧可见区域、原始覆盖、闭合边界和尺寸等检查通过后才能建立跟踪。独立路径不能用整图读回兜底。无需缩放时，支持当前行遮罩的路径从首次确认开始使用全分辨率行数据，跳过额外的显示遮罩生成。热成像、敌人高亮和具名材质标记仍依赖各自的渲染器支持。
- F6 的 `diagnostic.independentCandidates`、`independentAttempts` 统计直接匹配或精确跟随的绘制及合成尝试。`pairedLodCandidates`、`pairedLodAttempts` 只记录用过渡玻璃匹配的当次绘制。结合 `initialGpuReason`、`initialCompactReads`、`lastComposite` 和 `hudClip` 核对首次确认、跟随和裁剪。提交成功不能证明最终画面。
- 镜片投影和可见行遮罩都可能包含镜口装饰边。边缘处理由合成器的 `transition_control` 统一生成，识别分支不再决定是否补偿。固定遮罩、实时边界、行遮罩、CPU 上传和预缩放路径均使用同一规则。已缩放的输入保留原设置用于计算剩余边缘宽度，不重复缩放。启用内侧过渡时，沿 GPU 已有的各方向半径提前将放大位移平滑降到零。沿每条射线换算实际像素半径，在视口短边的 15% 到 27.5% 之间连续插值。只要内侧过渡大于 0，常规预留为半径的 12.5%，大镜片上限为 20%，两端均扣除已有内缩。默认过渡宽度仍为 25%，宽度随实际放大倍率略作调整。放大过渡带内有轻微暗角，完整放大区、边缘保护区以及热成像和敌人高亮不受这项暗角影响。F6 的 `edgeReserveFraction` 和 `largeEdgeReserveFraction` 记录两端参数，未读回逐像素结果。此策略不检测实际镜筒深度，也不修改镜片遮罩、准星或后处理范围。过渡为 0 时不使用该策略。
- F6 的 `diagnostic.lastComposite` 在合成提交后记录 `maskPath`、`regionScalePercent`、`edgeReserveFraction` 和 `largeEdgeReserveFraction`。末两项是提交给着色器的半径预留系数，实际预留按当帧镜片尺寸插值。旧版仅有一个预留值时，汇总工具用该值表示原固定过渡。从仓库运行 `python -B build-tools/lens_f6_review.py <采集目录或 summary.json>` 可逐份核对合成路径、过渡参数和读回尝试次数。输出的合成耗时是 CPU 经过时间，包含驱动等待。旧记录缺少这些字段时标明缺失。成功提交仍需对照截图或录屏确认画面。 [F6 汇总工具](../../build-tools/lens_f6_review.py)
- K1 在倍率未达标时，完整的当前镜片也可建立仅用于 HUD 的跟踪。中心移出后用当前几何重建，不需要再次命中中心。首次就偏心且没有可信历史时仍需取得有效选区。临时过渡玻璃不能单独建立跟踪。
- F6 的 `diagnostic.hudClip` 按帧记录已发布遮罩 `published`、进入准星绘制分支 `scoped`、缺少当帧遮罩 `noMask`、身份或瞄具变化 `ownerMismatch`、HUD 索引不匹配 `indexMismatch`、合成提交成功 `submitted`、回退原绘制 `bypass` 和调用失败 `failed`。一个遮罩可对应多个 HUD 绘制。提交成功不保证可见像素，未增加 GPU 读回。
- F6 的 `summaryPath` 记录实际捕获、历史尺寸、种子与搜索窗、直通和回退次数。`summaryTicks` 拆分命令提交、读回、锁定复制和 CPU 判定，`overlayTicks` 单列提示文字栅格化、纹理创建、上传和绘制。这些值都是已有阶段的子项，除以 `qpcFrequency` 换算为秒，不要与阶段总数重复相加。
- [首次正式选区](../../lens-mvp/source/gpu_initial_proof.hpp)仍读取当前候选的判定结果。普通主瞄内缩后能保证区域非空时，首帧直接消费跟随用的全分辨率行数据，省去缩放坐标上传和第二次结果读回。裁切、稀疏或大幅缩放等无法证明的情况沿用精确缩放检查。
- [合成入口](../../lens-mvp/source/component.cpp)重新核对当帧相机和可见区域。过渡合成成功后记录 `waiting_glass_composited`，正式镜片仍需独立确认。[D3D9 夹具](../../tests-unified/lens_gpu_glass.cpp)使用更新后的着色器头，检查偏心、空区、跨等级和缩放读回。改动 [公共边缘过渡](../../lens-mvp/source/gpu_radial_transition.hlsli) 后，构建时重编固定遮罩、实时边界、行遮罩和 CPU 上传的过渡着色器，包括无缩放变体。实机回归应分别观察 CND 原三把样本武器的普通模式和 F8，并检查大镜片对亮背景、左右偏移和 ADS 换弹时的镜口。

## AI 的三个责任层

| 层 | 改动入口 |
| --- | --- |
| 主进程启动与回退 | [ai_route.hpp](../../work/native/missing_texture_startup/ai_route.hpp) 根据功能请求和文件身份选择 AI 路由。只有异步桥在载入前失败，且能确认未持有模块或会话时，才可尝试一次经校验的 V022 回退。主进程通过 [ai_product_runtime.cpp](../../work/native/missing_texture_startup/ai-product/native/ai_product_runtime.cpp) 管理桥绑定和服务生命周期。 |
| Bot 弹道高度积分 | [构建入口](../../build-tools/ai_trajectory/__init__.py) 在普通 V022 与新生成的异步桥上分别集成 [AIDLL 实现](../../build-tools/ai_trajectory/height_loop.asm)。冻结 V022 仅保留为桥验证和重建输入，普通版内嵌资源沿用原逻辑名称。 | 先生成原桥，再执行 `prepare_ai_trajectory`、`sync_r5_ai_bridge_v2` 和身份头生成。两版均在首载校验后、引擎初始化前配置。不得只替换单个 DLL 或复用旧的绑定。 |
| 桥接与进程身份 | [桥接构建](../../work/ai-service/source/candidates/ai-aidll-bridge-20261024/build_bridge.py) 生成配对 AIDLL，[ai-parent-integration](../../work/ai-parent-integration/) 提供原生端绑定与契约测试。更改请求结构、布局或启动条件时同时核对原生桥、会话所有权和 watcher 的启动/收尾。 |
| 服务与配套部署 | [prepare_product_runtime.py](../../work/ai-service/prepare_product_runtime.py) 按闭包打包控制器、Python 运行时和辅助模块。[product_controller.py](../../work/ai-service/source/candidates/ai-joint-cancel-race-20261024/product_controller.py) 持有服务端入口。宿主由 [AiServiceResources.cs](../../work/bf2-native/Host/Resources/AiServiceResources.cs) 规划和维护配套文件。回归须覆盖正常结果、地图切换、停止收尾、回退与旧会话退出。 |

AI 运算分离由 [AffinityPayload.cpp](../../work/affinity/AffinityPayload.cpp) 临时调整已确认的同步回调线程亲和性。它可独立于 AI 增强，与需要 AI 增强的实验性异步寻路互斥。默认关闭的 [远距碰撞精度优化](../../work/native/far_bot_collision_lod.hpp) 只为满足条件且距本地步兵约 50 米或更远的站姿 Bot 简化移动探针，蹲趴和投射物沿用原生。

AI 增强的[五探针根区间复用](../../work/native/ordered_bot_root.hpp)独立于远距精度选项。仅在同一站姿 Bot 的五探针批次中，局部垂向位移为零且半径、根框边界、横向输入和 x87 状态通过校验时复用包围盒相交区间。树内遍历和接触由原版处理。降为三球的批次沿用远距规则。`collision-summary.json` 的 `farBot` 记录分项拒绝原因、网格局部性、空探针对照及 `rootEligible`、`rootReused`。旧 160 字节候选块仍可读，缺少的分项保持未知。 [诊断读端](../../diagnostics/AIPerformance.Collision.ps1)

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
