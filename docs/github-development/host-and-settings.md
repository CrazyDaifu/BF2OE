# 宿主、设置与安装

本文说明宿主设置和安装流程。宿主是 Windows WinForms 应用，[启动清单](../../work/bf2-native/app.manifest) 请求管理员权限。构建生成当前原生模板和配套资源。普通设置由玩家确认应用后写入所选安装的 `BF2.exe`，游戏 Python 版本切换和原版恢复各有独立确认。

从 R161 起，[主窗口](../../work/bf2-native/MainForm.cs)和[状态监测窗口](../../work/bf2-native/RuntimeDiagnosticsDialog.cs)通过 `ReleaseInfo.CandidateRevision` 显示 R 编号。测试回执记录窗口实际显示的编号、模组、操作步骤和观察结果。核对内部兼容性时另查 `ProgramVersion` 和组件指纹，见[构建输入与输出](inputs-and-outputs.md)。

## 界面与应用入口

界面文字、语言偏好和双语验证见[本地化维护](localization.md)。

入口是 [Program.cs](../../work/bf2-native/Program.cs)。[MainForm](../../work/bf2-native/MainForm.cs) 持有已读取的安装状态和独立的 `settingsDraft`。选安装后在后台读取实际磁盘文件及资源状态，结果绑定物理路径和本次读取代次。切换目标或应用后，过期结果不得覆盖当前界面。

[GameLocator](../../work/bf2-native/GameLocator.cs) 从修改器所在目录、上一层和直接子目录，以及 Windows 注册表收集候选。手动浏览可另选安装。定位成功只代表找到了文件，后续仍由安装和映像检查确认目标。

| 代码 | 找什么 |
| --- | --- |
| [WorkspaceCatalog](../../work/bf2-native/MainForm.WorkspaceCatalog.cs)、[FeatureUiRows](../../work/bf2-native/FeatureUiRows.cs) | 九类工作区的功能分组、状态和当前选择。可见表格直接投影磁盘设置与草稿。 |
| [WorkspaceReview](../../work/bf2-native/MainForm.WorkspaceReview.cs)、[WorkspaceShell](../../work/bf2-native/MainForm.WorkspaceShell.cs) | 应用前的字段差异、撤销联动、待维护与安装选择。对照 `inspection.Config` 和草稿查差异。 |
| [WeaponActionModule](../../work/bf2-native/WeaponActionModule.cs)、[WeaponActionsDialog](../../work/bf2-native/WeaponActionsDialog.cs)、[QuickEquipmentDialog](../../work/bf2-native/QuickEquipmentDialog.cs) | 武器动作页的固定能力、可选能力和参数。快捷投掷与近战在独立入口保留各自节奏与设置。 |
| [LensEffectsDialog](../../work/bf2-native/LensEffectsDialog.cs)、[WorkspacePython](../../work/bf2-native/MainForm.WorkspacePython.cs) | 镜片识别、放大、后处理的参数入口，以及游戏 Python 运行时的独立维护入口。 |
| [WheelEditControls](../../work/bf2-native/Host/WheelEditControls.cs) | 数值框和组合框通过左键进入滚轮编辑状态。新增同类控件时沿用这一行为。 |

`CaptureApplyRequest` 冻结目标路径、文件哈希、读取代次和草稿，`StartFileOperation` 提交后台操作，`FinishApply` 在目标仍对应时发布读回结果。参数对话框在确认后才写回草稿。新增字段同时检查差异、撤销、恢复默认和应用确认四条路径。

阈值控件按功能键及模块选择草稿字段、单位和范围。同安装重新读取时，`PendingTargetDraft.Rebase` 只把兼容的草稿修改重放到新观测。装备掉落的物理时长和总保留时长如果合并后不再有效，就保留草稿中的有效配对。 [宿主设置夹具](../../tests-495/test_host_row_policy.py)

### 教程、模板和离线预检

选中「武器动作」页的武器动作系统后，「武器动作说明」按钮打开 [TutorialForm](../../work/bf2-native/TutorialForm.cs)。教程可打印和导出 HTML，也提供 MCX 示例的查看、复制与 INI 导出。空白模板可复制全文或导出，红色提示标的是相应条件下必填的字段。

教程内的「配置离线预检」先选 `.ini`，可再选对应源动画图。宿主通过 [ProfilePreflight](../../work/bf2-native/Host/Application/ProfilePreflight.cs) 启动嵌入的检查器，也可以直接调用随包的 `BF2OE.ProfileCheck.exe <同名.ini> [源动画图.inc]`。检查器读取逐武器语法、已知适配、同名 `.tweak` 的本地音效声明及可选图的词法引用。直接引用的检视 BAF 按运行时同一规则检查解压文件的大小、轨道编码和第一人称骨号。游戏 VFS、原生解码、资源实例绑定和实际播放须另外验证。

## 设置和可执行文件

[settings-registry.json](../../work/bf2-native/settings-registry.json) 是持久键、单位、默认值、范围、原生偏移和固定项的登记处。[generate_settings.py](../../work/bf2-native/generate_settings.py) 生成 C# 字段投影、功能派发和原生配置。配置 ABI、持久设置键数和设置语义版本见[开发基线](current-state.md)。持久键数与原生槽数各有自己的含义。界面专用逻辑、开关联动和跨字段约束见 [Settings.cs](../../work/bf2-native/Settings.cs) 与 [SettingsRegistry.cs](../../work/bf2-native/Host/Settings/SettingsRegistry.cs)。

[FeatureEngine](../../work/bf2-native/Host/Application/FeatureEngine.cs) 从内嵌 `catalog.bfc` 载入单一当前目录，应用由 [ApplyService](../../work/bf2-native/Host/Application/ApplyService.cs) 处理。[TargetPath.cs](../../work/bf2-native/TargetPath.cs) 解析文件句柄对应的实际路径，并按 32 位 PE 和已知字节窗口核验 BF2 1.5 家族。文件名、版本提示和可重建目标的判定由不同检查负责。

1. [CurrentPeBuilder](../../work/bf2-native/Host/Build/CurrentPeBuilder.cs) 校验内嵌原版并获得规范化基底。根据当前目录的 `Edits` 和 `Append` 重建唯一模板，先核对原字节和模板哈希。
2. `ValidatedSettings` 固定本次设置。投影生成原生配置、条件写入和大内存声明，检查位置范围与所有权。需要时再应用私有 Python 路由变换。
3. 完成最终映像身份后，[SettingsRecord](../../work/bf2-native/Host/Settings/Protocol/SettingsRecord.cs) 在 PE 尾部写入严格的设置记录并重算 PE 校验和。记录绑定产品版本、语义版本、原生 ABI、模板与投影、原版和设置注册表的身份。
4. 读取时先校验 PE 和尾部记录，随后用记录的设置重建预期映像，核对实际字节。完整键集合、标量和规范化状态必须一致。旧版或不完整记录的 BF2 家族目标采用当前默认设置并提示重建，错误目标拒绝写入。

调整版本、注册表或 ABI 时，需验证是否会触发旧记录重建。更改原生槽位前检查保留槽和已有偏移。修改共享入口时同时检查 [feature-contracts.json](../../work/bf2-native/feature-contracts.json) 的字段、写入和共享所有权，以及 [feature-relations.json](../../build-tools/feature-relations.json) 的生产者、消费者、测试关系。

发布版本读自 [project.json](../../work/bf2-native/project.json)。目录定义中的 `ProductVersion` 和注册表中的 `status`、`sourceBaseline` 保存了早期输入标识。`status` 中的 4.9.5 隔离分支说明记录的是注册表来源，当前功能和版本以开发基线与功能索引为准。现有设置记录核对完整注册表的摘要。描述性字段与设置身份的拆分应随着设置迁移一起验证，覆盖旧记录回读和映像重建。

### 兼容键及保留槽

烟雾的 `smoke.mesh-radius-meters`、`smoke.start-delay-ms` 和 `smoke.end-lead-ms` 分别控制附加距离、投放延迟和提前消散时间，写入独立配置。`lens.fov-transition-ms` 仍在设置记录和原生偏移 524 中保留，当前界面和 FOV 过渡流程不使用该值。

## 安装、资源和恢复

[`ApplyService`](../../work/bf2-native/Host/Application/ApplyService.cs) 以刚读过的目标和配套文件快照为输入。[WindowsFileOps](../../work/bf2-native/Host/Storage/WindowsFileOps.cs) 与 [GameProcess](../../work/bf2-native/GameProcess.cs) 核验绑定目录、文件状态、重定向和目标安装的进程。安装锁与发布前复查贯穿本次写入。依赖在预览之后发生变化时，应重读并重新应用。

[TransactionCoordinator](../../work/bf2-native/Host/Storage/TransactionCoordinator.cs) 把 PE 和受管资源写入同卷 `BF2OE/.apply`。暂存读回后保留读句柄到改名前，发布读回后保留读句柄到提交。替换时核对被移走的原件身份，主文件写入前和提交前复查已删除项。中断后以本次写入的计划与暂存文件判定能否回滚或清理。无法确认归属时保留现场。当前资源计划只跟踪受管路径及 AI 服务清单列出的资产。

「安装与恢复」可重读磁盘和恢复内置原版。缺失或严重损坏的 EXE 需先核对 `RendDX9.dll`、`dice_py.dll` 和 `mods/bf2` 基础文件，写入后回读原版哈希。恢复范围是 `BF2.exe` 和经识别的私有 Python 加载清单项。主文件已是精确原版且无需处理私有路由时，直接返回当前状态。其他配套资源沿各自入口维护。

[ResourcePlanner](../../work/bf2-native/Host/Resources/ResourcePlanner.cs) 汇总配套文件。新增资源应明确归属、目标路径、启用条件和原有文件的处理方式。

| 功能 | 当前文件与规则 |
| --- | --- |
| 宽屏 HUD | [HudBackendResources](../../work/bf2-native/Host/Resources/HudBackendResources.cs) 随设置 0/2 部署成对的 HUD DLL 与 Loader。 |
| 镜片、游泳、ADS 换弹与调试快捷键 | 共同使用 `BF2OE.LensMVP.dll`。镜片区域识别、游泳、ADS 换弹或调试快捷键任一开启即需要组件，各自按功能设置启动。资源待维护与应用使用同一判断。 |
| 动作与兵种 | [GestureResourcePack](../../work/bf2-native/Host/Resources/GestureResourcePack.cs) 识别当前资源包并保留有效的自定义手势。[CustomKitEditorPack](../../work/bf2-native/Host/Resources/CustomKitEditorPack.cs) 从已核验的界面包、配装设置和解锁文档生成兵种模块包。支持含中文的游戏安装目录。原生读取使用 [UTF-16 路径](../../work/native/owned_resource_path.hpp)，游戏通过 UTF-8 挂载这两个包。 |
| 音频 | 默认关闭，应用后下次启动生效。首次开启部署配套 AudioRedux 1.3.0 三件，[AudioEnhancementCompatibility](../../work/bf2-native/Host/Resources/AudioEnhancementCompatibility.cs) 核对文件架构与基本导出。常规规划复用预览的音频观察，提交时仍复查实际文件。普通应用保留通过检查的三件，显式升级或修复经用户确认后更新整组。关闭时只删除有安装记录且内容仍匹配的文件。音频设备和实际听感另行实测。 |
| AI | 启用时选择普通 V022 或异步桥的 BF2OE 子目录 DLL。[AiServiceResources](../../work/bf2-native/Host/Resources/AiServiceResources.cs) 部署并校验异步服务树 `BF2OE/AIService`。根目录原有 `AIDLL.dll` 继续由游戏安装管理。 |
| 烟雾 | [SmokeIndependent.cs](../../work/native/smoke_occlusion/host/SmokeIndependent.cs) 从内嵌资源提取 `BF2OE/resources/Smoke.zip`，独立配置写入 `BF2OE/resources/smoke-v1/settings.bin`。关闭时移除烟雾回调入口，保留公共资源和旧散文件。资源准备失败后可按保存的设置重试。 |

自定义兵种配装的 [参数入口](../../work/bf2-native/CustomKitParameterDialog.cs) 管理装备池、名称显示及两种互斥的 Bot 配装方案，并打开界面布局、装备条件和 Python 规则三个编辑入口。游戏在目录可用时将最近地图的装备写入安装目录 BF2OE/logs/loadout-catalog.tsv，仅存调用代码、阵营、兵种、栏位、等级、推断分类和 HUD 键。修改器读取该清单合并同名来源，自定义分类和别名写入配置 schema 6 并随资源包应用，不改变合法装备池。同类规则按列表内首条启用规则生效。随包预设有配装界面启用条件、杀敌逐级解锁和旅行者换装，三类默认关闭，可分别启用并同时生效。配装界面条件的预设为对局满 3 分钟或本地击杀满 50 名敌人，两项可调；暂停不计时，换兵种、死亡或换队保留本局进度，新局重置。配装条件支持单项、任一或同时达标，提醒可关闭。全局击杀、单命连杀、限时主副武器和武器熟练度都属于 unlock，同类只执行首条启用规则。脚本预检和应用提醒会检查常见语法、2.3 兼容问题及同类覆盖，不执行用户代码。手动模拟见 [规则试跑](../../tests/python/README.md)，最终以目标解释器和实机为准。 [逐级解锁与规则接口](../../work/custom-kit/PYTHON_RULES_API.md)

「资源与环境」的游戏 Python 版本默认显示原版 Python 2.3.4，可独立确认切换私有 Python 2.7。 [PythonRuntimeUpgradeService](../../work/bf2-native/Host/Application/PythonRuntimeUpgradeService.cs) 核对原安装和实际载入路由，[PythonRuntimeRouting](../../work/bf2-native/Host/Application/PythonRuntimeRouting.cs) 生成私有组件和激活清单。常规应用会把已确认路由纳入映像重建验证。切回原版环境时保留私有缓存及外部清单内容；仅有 Python 2.3 编译文件的模组需要源码或配套的 2.7 编译文件。私有运行时不提供 `multiprocessing`，原生 `.pyd` 扩展需匹配此分支的 x86 ABI 和依赖。这个选择作用于同一 `BF2.exe` 进程的各个模组。AI 服务在另一进程使用自己的 Python。

## AI 与诊断的宿主边界

AI 增强页的预算因子和 Bot 跟随通过宿主写入，AI 运算分离与实验性异步寻路互斥。远距 Bot 碰撞精度另有独立开关，符合条件的站立 Bot 才会使用较粗检测。实际异步服务由游戏原生启动路径交接到 [AI 运行时准备](../../work/ai-service/prepare_product_runtime.py) 所装配的控制程序。[AiAsyncServiceController](../../work/bf2-native/Host/Application/AiAsyncServiceController.cs) 按安装路径、进程 PID 与创建时间读取观察结果，状态页分别报告已启动、已派发和已由原生采用。

### 游戏实时观测

- **调试快捷键**。默认关闭，应用后在下次游戏启动时生效。用一个开关控制 F6、F7、F8、F9 和 Ctrl+F10。启用时如果安装缺少配套镜片组件，应用流程会部署该组件。
- **HUD 与 AI 状态**。[HudRuntimeMonitorController](../../work/bf2-native/Host/Application/HudRuntimeMonitorController.cs) 与 [读取器](../../work/bf2-native/Host/Diagnostics/HudRuntimeMonitorReader.cs) 结合实际进程及对应组件身份读取 HUD 状态。「读取 AI 实际状态」经 [AiDiagnostics](../../work/bf2-native/AiDiagnostics.cs) 对照已应用的设置和运行情况，「刷新自动 AI 状态」读取异步服务记录。观测失败或身份改变时应显示原因，实际使用状态由对应观测证据判断。
- **AI 性能采样**。[AiPerformanceDialog](../../work/bf2-native/AiPerformanceDialog.cs) 调用 [采样脚本](../../diagnostics/Collect-AIPerformance.ps1)。AI 关闭时也可采样 CPU；帧采样和调用栈由各自条件决定。报告的证据范围见 [AI 性能观测](../AI_PERFORMANCE_USER_GUIDE.md)。
- **BF2 状态监测**。[RuntimeDiagnosticsDialog](../../work/bf2-native/RuntimeDiagnosticsDialog.cs) 由玩家开始和停止，采集退出过程、Alt+Tab 前后的输入快照和最近可得的弹药快照。可用 Shift+F10 和 Shift+F11 或窗口按钮取快照。日志保存到所选安装的 `BF2OE/logs/state-monitor`。
- **错误诊断与故障帮助**。[FullscreenErrorForm](../../work/bf2-native/FullscreenErrorForm.cs) 监视所选游戏的已识别报错和异常退出，按条件将原报错置于可见位置并保存记录。它是独立的宿主工具。资源页通过 [Settings.SetFullscreenErrorHandling](../../work/bf2-native/Settings.cs) 同时控制全屏错误处理和缺失贴图容错。前者包含由 CurrentPeBuilder 写入的原生错误回调设置，可用 [NativeErrorDialogPatch](../../work/bf2-native/Host/Application/NativeErrorDialogPatch.cs) 读取。 [故障帮助](../../work/bf2-native/FailureHelp.cs)
- **手动结束所选游戏**。正常退出是应用和恢复之前的常规流程。「强行终止进程」需单独确认，结束前复查所选安装路径、PID 和启动时间。 [进程识别与终止](../../work/bf2-native/GameProcess.cs)

[CpuSetsForm](../../work/bf2-native/CpuSetsForm.cs) 与 [CpuSetsController](../../work/bf2-native/CpuSetsController.cs) 是保留的开发实验入口。当前主窗只显示上列工具。CPU Sets 单独实验仍用固定安装和映像身份，复测要先核对这两项。

### 命令行入口

[Program.cs](../../work/bf2-native/Program.cs) 中的 `--editor-preview` 和 `--unlock-preview` 直接打开默认设置下的兵种编辑界面，`--startup-check <报告路径>` 在主窗完成显示后写出启动检查报告。 `--fullscreen-error [游戏 EXE 路径]` 打开宿主错误诊断。 `--collect-motion --help` 给出 [动作环形日志采集器](../../work/bf2-native/MotionCollector.cs) 的参数，采样使用与当前格式匹配的标记和运行时。正式发布包的程序启动仍需满足其 Windows 权限要求。

## 修改后的定向验证

源文件、生成字段和动作写入关系先跑 [功能关系测试](../../build-tools/test_feature_relations.py)。在仓库根用 `py -3 -B build-tools/feature_relations.py --changed <仓库内路径>` 可查相关生产者、消费者和测试。Windows 下可用以下入口，命令前提见各脚本。

| 变更 | 主要验证入口 |
| --- | --- |
| 主窗分组、草稿、差异、撤销和应用 | `py -3 -B tests-495/test_workspace_visible_grid.py` 使用当前宿主源码、准备好的嵌入资源与自有临时安装。 |
| 设置记录、原版或旧版识别和当前映像 | [VerifyCurrentSettings.cs](../../tests-unified/VerifyCurrentSettings.cs) 和 [Verify494.cs](../../tests-unified/Verify494.cs) 由构建核心验证调用。 |
| 当前资源观察、旧残留、应用和启停 | `py -3 -B tests-495/test_hud_companion_reads.py` 使用当前实现和准备好的资源。 |
| 私有 Python 路由和观察 | `py -3 -B tests-495/test_python_route_reads.py <含原版 Python 的 BF2 安装目录>`。该目录须有 `dice_py.dll` 和 `pylib-2.3.4.zip`。实际带所配路由的成品 PE 需另行回读。 |
| HUD 状态和采集 | [test_hud_monitor_v3.py](../../build-tools/test_hud_monitor_v3.py) 提供隔离读取和诊断页面夹具，调用时传入 `--output <本次输出目录>`。 |

状态页、离线测试与构建报告分别记录各自验证范围。游戏中动画、视觉及性能验收应记录模组、运行时身份和重现场景。
