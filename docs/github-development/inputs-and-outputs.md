# 构建输入与输出

从仓库根目录运行命令。分发快照先做 [ZIP 检查](package-checklist.md)，再按[构建说明](build-and-recovery.md)运行 `VERIFY.cmd`。锁定版本和文件身份见 [恢复清单](recovery-inputs.json)。

| 阶段 | 提交到源码的输入 | 本地生成及消费关系 |
| --- | --- | --- |
| 原版导入 | [导入器](../../build-tools/prepare_inputs.py)、V022 差分、R24 锁、AudioRedux 配方 | 从合法原件读取 BF2.exe、AIDLL.dll、BF2Audio.dll 和 M4 collisionmesh。生成 work/inputs 下的 stock-bf2-150.gz 和 BF2OE.resources.zip、两处 V022 和宿主音频 ZIP。当前包已提供生成结果，正常构建无需导入。 |
| 设置与原生 | [设置注册表](../../work/bf2-native/settings-registry.json)、[功能合同](../../work/bf2-native/feature-contracts.json)、[原生编排](../../work/build_current_native.py) | [生成器](../../work/bf2-native/generate_settings.py) 同步 C# 初始化、ABI JSON 和 C++ 头。保留已跟踪的投影，修改默认值后一起更新。原生、drop、crawl 由 build.py 的 stage 编译，错误包装器使用同一工具链的 BF2OE_ML。 |
| R24 | [清单与绑定头](../../work/resource-pack/artifacts/0.4.0)、[40 个动作输入](../../work/resource-pack/r24-source)、[成员锁](../../build-tools/resource_pack_r24.json) | artifacts 这个子目录属于固定输入。导入生成的 ZIP 由 [宿主](../../work/bf2-native/build_current.py) 校验、复制并以 BF2OE.resources.zip 嵌入。核对 Drop、Crawl 和容器的身份一致性。 |
| HUD 和 Lens | [HUD 源码](../../work/hud-product/component/src)、[镜片源码](../../lens-mvp/source) | [HUD 打包](../../work/hud-product/package_product.py) 根据当次原生模板生成绑定，编译 DLL 后生成加载器用的身份头。Lens 的 FXC 头由 `compile_lens_shaders` 重建，输入和生成头数量见[开发基线](current-state.md)，保留 coverage_shader.hpp 和两个 gpu_summary 头。 |
| AI | [运行包编排](../../work/ai-service/prepare_product_runtime.py)、[输入清单](../../work/ai-service/development/PACKAGE_MANIFEST.json)、私有 Python 和 candidates 源 | 产品入口是 ai-joint-cancel-race-20261024/product_controller.py。ai-native-policy 和 ai-portal-shadow 的两个 test_worker.py 由运行时代码动态加载，必须保留。其余历史测试中的游戏路径不作为构建输入。正式构建重建工作进程和桥，校验与原生模板的配对。 |
| 兵种 UI 与音频 | [UI 源](../../work/custom-kit/ui-source)、[ZIP 元数据](../../work/custom-kit/zip-metadata.json)、[OpenAL 输入](../../work/audio-redux/openal-inputs) | [UI 生成器](../../work/custom-kit/build_ui_pack.py) 枚举文件并同步宿主和原生标识。音频文件 BF2AudioRedux-1.3.0.zip 的嵌入名为 BF2OE.AudioRedux.1.3.0.zip。 |
| 宿主和玩家包 | [宿主编译](../../work/bf2-native/build_current.py)、[构建编排](../../build-tools/build.py)、[内嵌资源校验](../../build-tools/verify_embedded.py) | 宿主枚举 MainForm.Workspace*.cs 和 *Dialog.cs，其余按显式列表收录。资源按嵌入名读取。work/artifacts 存放构建中间件，dist 存放玩家包。ProfileTemplates 的教程链接在打玩家包时切换到包内中文文件名。 |

### AI 候选目录与成品

[打包器](../../work/ai-service/prepare_product_runtime.py) 的 `ENTRY` 指向当前控制器。[runtime_components.py](../../work/ai-service/source/candidates/ai-joint-cancel-race-20261024/runtime_components.py) 的 `COMPONENTS` 指定本地和分区路径，`EXTRA_FILES` 还包含运行支持文件及开发夹具。目录名中的日期不能判断它是否还在使用。

| 变更位置 | 核对方法 |
| --- | --- |
| Python 模块和数据文件 | 查打包器的 `selected` 和 [固定输入清单](../../work/ai-service/development/PACKAGE_MANIFEST.json)。两个 `test_worker.py` 是生产动态依赖。运行 `ai` 核实入口和加载链，不直接导入控制器。 |
| 原生工作进程及辅助库 | 从 `REBUILT` 查产物，回查 C++ 编译输入与本地头。工作线程时钟和 AI 桥使用不同目录的源文件，父进程绑定从 [ai-parent-integration](../../work/ai-parent-integration/) 暂存。 |
| 开发验证记录 | `session-guard` 回归走 unittest，避免耗时变化改写已跟踪文件。独立运行 `test_session_guard.py` 才会刷新该项资格记录。构建侧的日志和发布器导入库留在 `build-logs/ai-service/` 或 `build-logs/`。 |

已有构建时，在 Git 检出目录运行以下命令。它先核对运行包内部清单、文件大小和哈希，再把打包器当前选择的已跟踪文件与现有运行包比较。

```cmd
python -X utf8 -B build-tools/check_development.py ai-diff work/artifacts/architecture-current/build/AIService.runtime.zip
```

`changed` 是同名内容差异，`selectedOnly` 是仅在当前选取范围中的文件，`runtimeOnly` 包含生成的工作进程、绑定和 ABI 等。差异用于审阅。遗漏或损坏内部清单成员会使检查失败。未直接复制到运行包的文件也可能承担编译、生成或专项测试，清理前要核对其引用。

### 独立烟雾资源

[打包脚本](../../work/bf2-native/Host/Resources/SmokeSupport/package_support.py)从 [smoke_occlusion/assets](../../work/native/smoke_occlusion/assets) 读取 11 套网格、脚本和绑定脚本，共 33 项。另写入 `meta/native.identity`，将共 34 项的公共包作为 `shared/Smoke.zip` 放入宿主内嵌的 `SmokeSupport.zip`。源码归档需收录整个[独立烟雾模块](../../work/native/smoke_occlusion/README.md)，包括挂载代码、宿主、资源、生成器和夹具。

## 从 R 编号核对输出

[版本配置](../../work/bf2-native/project.json) 的 `BuildOutputSubdirectory` 是对外编号的来源。[目录检查](../../build-tools/source_preflight.py) 的 `read_build_target` 从目录名提取 R 编号。若设置了 `BF2OE_DIST_SUBDIR`，值须与配置一致。实际名称见[开发基线](current-state.md)。

源码 ZIP 的导出和验证见[发版流程](package-checklist.md)。同一轮的源码与玩家包分开解压。交付不同成品时递增编号，保留已交付文件和历史标签。内部 `ProgramVersion`、ABI 与组件指纹仍用于校验。

## 定向检查

[统一入口](../../build-tools/check_development.py)从仓库根目录运行。下表中的子命令接在 `python -X utf8 -B build-tools/check_development.py` 后面，均不构建 EXE。

| 子命令 | 执行内容 | 所需条件 |
| --- | --- | --- |
| `plan` | 对照 [功能关系表](../../build-tools/feature-relations.json) 列出影响、建议组及未映射的路径，仅供选择测试 | Git，分别列出暂存、未暂存和未跟踪路径，`partiallyStaged` 为前两项的交集 |
| `plan --original-zip ../BF2OE-main.zip` | 与下载时的原始源码 ZIP 逐文件比较，列出新增、修改、删除并建议测试 | 在原解压目录执行，无需 Git。见[贡献步骤](../../GITHUB.md) |
| `plan --since HEAD~1` | 包含最近一次提交和其后的工作区改动 | 有上一个提交的 Git 检出目录 |
| `plan work/bf2-native/settings-registry.json` | 仅分析指定相对路径，可传多个 | 可用于解压目录 |
| `source` | [源码检查](../../build-tools/source_package.py)及[缺件、版本和归档测试](../../build-tools/test_source_package.py)、[本地 Git 更新测试](../../build-tools/test_git_update.py) | Git，无需游戏输入 |
| `ai` | AI 输入清单身份、动态加载链和离线会话测试 | 无需游戏输入 |
| `build` | [报告](../../tests-495/test_build_release_report.py)与[检查分层](../../tests-495/test_build_validation_tiers.py)模拟测试 | Windows，无需游戏输入 |
| `inputs` | [源码预检](../../build-tools/verify_buildkit.py)和[功能关系测试](../../build-tools/test_feature_relations.py) | Windows，使用[随包输入](build-and-recovery.md) |

`plan` 的 `unmapped` 需另查[功能路线](feature-routes.md)。建议列表里的专项夹具可能编译 EXE，仅在获得授权后运行。GitHub 的[源码工作流](../../.github/workflows/source.yml)在 Ubuntu 和 Windows 上运行 `source`、`ai` 和临时归档比对。Windows 另运行 `build` 模拟测试，并在新目录解压导出的工程，用内置解释器验证首次初始化与缓存复用。

- 不需要游戏或编译器。运行 `python -X utf8 -B build-tools/test_default_projection.py`，在临时副本里改一档默认值并核对 C#、ABI 和 C++。运行 `python -X utf8 -B tests-495/test_weapon_profile_registration.py` 检查注册表和当前 MCX 配套。Windows 会跳过 Unix 共享库夹具，缺少符号链接权限时另行报告。
- 在完整工程中运行 `python -X utf8 -B build-tools/test_feature_relations.py` 和 `python -X utf8 -B tests-495/test_lod_shared_dependency.py`。只查 R24 可运行 `python -X utf8 -B build-tools/verify_resource_pack.py`。旧 [迁移资料](../../build-tools/history/fire-migration/README.md) 只用于追溯。
- 在 Windows 上，[宿主行和回读](../../tests-495/test_host_row_policy.py)、[暂存事务](../../tests-495/test_transaction_stage_reads.py) 和 [音频宿主](../../tests-495/test_audio_host_fixture.py) 编译隔离 DLL。音频使用导入步骤生成的 AudioRedux ZIP。给事务夹具传 `--stock-exe <原版路径>` 可补测恢复与重复恢复。 [原生自动回切](../../tests-495/test_equipment_return_identity.py) 和 [启动选择](../../tests-495/test_native_selection.py) 使用 x86 DLL。
- 组件配对、宿主资源、安装回读与实机效果需要后续分层复核。试用 CPU Sets 的固定映像限制属于运行条件，不能用作构建路径。
- AI 视线和姿态取样的开发诊断包含 WPR 栈拆分、动画预解码、资源退役回放，以及已录制的 WinDbg TTD 日志入口。游戏运行时继续使用原生视线和姿态取样。 [复现命令与适用范围](../../diagnostics/README.md#ai-视线诊断与离线旁路)
