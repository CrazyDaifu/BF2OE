# BF2OE 开发交接

当前轮次和 ABI 见[开发基线](current-state.md)。版本和输出目录见 [project.json](../../work/bf2-native/project.json)。原玩家包的验证范围见 [发版流程](package-checklist.md)。目标引擎是《Battlefield 2》1.5 的 B420 x86 原生程序。游戏内验证以本地单机场景为准，具体可用范围见各功能的准入条件与实机记录。

## 从哪里开始

| 要做的事 | 入口 |
| --- | --- |
| 从功能 ID 找执行入口与回归场景 | [九个工作区技术路线](feature-routes.md) |
| 查默认值、稳定键、C# 属性、原生偏移和共享组 | [设置对照表](settings-map.md) |
| 查当前功能、默认值、界面位置和适用范围 | [功能与界面索引](feature-overview.md) |
| 了解宿主、功能页面、设置、重建与安装 | [宿主与设置](host-and-settings.md) |
| 找原生动作、移动、AI、HUD、镜片或音频入口 | [原生运行时与渲染](native-and-rendering.md) |
| 查 BF2.exe、RendDX9 与 AIDLL 的身份和原生证据 | [原生证据索引](../reverse/README.md) |
| 从下载副本开始验证、构建和恢复开发 | [构建与恢复](build-and-recovery.md) |
| 核对依赖的精确路径、版本和校验值 | [恢复输入清单](recovery-inputs.json) |
| 区分固定输入、导入物和输出，选择测试 | [构建输入与输出](inputs-and-outputs.md) |
| 查 R158 时期的事务、设置、原生交接和资源记录 | [架构审阅记录](architecture-review-r158.md) |
| 整理下一次 GitHub 开发包 | [打包与验收](package-checklist.md) |

## 现行结构

- **宿主**是 C# WinForms 修改器。它读取所选 BF2 安装，将界面草稿冻结为一份已验证设置，预览变更，然后通过事务应用 EXE 和配套资源。 [宿主源码](../../work/bf2-native)
- **游戏端**是面向已校验 B420 基底构建的原生 PE 载体。设置投影和功能条件写入由目录统一管理，运行时按实际本地玩家、装备、姿态和帧归属接入。 [原生源码](../../work/native) · [写入归属合同](../../work/bf2-native/feature-contracts.json)
- **组件**由宿主按需安装，分别处理 HUD 绘制、镜片与水下后处理、AI 路径计算及可选音频。生成的载体、目录、组件和 AI 运行包按同一次构建的身份配对。 [HUD](../../work/hud-product) · [镜片](../../lens-mvp/source) · [AI 服务](../../work/ai-service)

## 定位功能

1. 用界面功能 ID 或持久设置键搜索 [可见工作区目录](../../work/bf2-native/MainForm.WorkspaceCatalog.cs) 和 [设置注册表](../../work/bf2-native/settings-registry.json)。同一页面可能容纳多个功能 ID。
2. 需要改共享钩子时核对 [功能合同](../../work/bf2-native/feature-contracts.json) 和 [依赖关系](../../build-tools/feature-relations.json)。运行 `python -X utf8 -B build-tools/feature_relations.py --changed <相对路径>` 查看已声明的影响和夹具，从实际调用确认完整范围。
3. 涉及逐武器设置时同时查 [共享 INI 解析器](../../work/native/action_core/WeaponProfileParser.h)、[模板](../../ProfileTemplates/weapon-template.ini) 和 [教程源](../../work/bf2-native/Tutorials/Source)。语法、离线预检和游戏读取应同步变化。

### 三个接手示例

| 改动 | 从源码到验证 |
| --- | --- |
| 调 ADS 换弹防穿模默认值 | 在设置注册表找 `ads-reload.anti-clip-plane-mm` 的 `default`。先用 [隔离测试](../../build-tools/test_default_projection.py) 核对默认值投影。正式修改后运行 `python -X utf8 -B work/bf2-native/generate_settings.py` 更新投影。界面单位换算见 [参数对话框](../../work/bf2-native/AdsReloadParameterDialog.cs)，成品设置回读见 [VerifyCurrentSettings.cs](../../tests-unified/VerifyCurrentSettings.cs)。 |
| 加武器 INI 参数 | 改共享解析器、引用检查和实际消费处，更新模板和教程。运行 `python -X utf8 -B tests-495/test_weapon_profile_text.py` 和教程目录的 `build_weapon_actions_manual.py --check`。 |
| 调宽屏小地图锚点 | 从 [HUD 绘制入口](../../work/hud-product/component/src/diagnostic_dll.cpp) 查 [地图配套](../../work/hud-product/component/src/map_companion.hpp) 和 [锚点计算](../../work/hud-product/component/src/math/group_edge_anchor.hpp)。此夹具会编译 EXE，获得构建授权后运行 `python -X utf8 -B build-tools/test_hud_corrective.py --output temp/hud-map --case group_edge_anchor_test --case wide_map_group_guard_test --case wide_map_receipt_test --case wide_map_subtree_test`，然后在目标模组验收画面。 |

## 基线与验收边界

当前设置语义版本、原生配置尺寸与持久键数由[开发基线](current-state.md)列出。当版 EXE 和设置记录通过联合身份校验后读取其保存值。符合目标身份但需要重建的安装载入当版默认，点击应用后才写入。

手势、侧瞄、渲染和音频的历史定向回放只证明各自覆盖的阶段。各轮的下载后恢复、正式构建和实机复测分别记录。
