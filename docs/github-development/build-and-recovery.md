# 构建与恢复

按[独立构建指南](../../HOTFIX.md)准备 Windows C++ 工具链。双击 `SETUP_AND_BUILD.cmd` 即可。先用 `VERIFY.cmd` 可单独检查输入。默认解压随包 Python 到工程临时目录，不需要系统 Python、游戏目录或网络。若显式设置 `BF2OE_PYTHON`，会使用指定解释器并由使用者管理其依赖。

## 维护者可选的输入重制

下表记录预处理输入的来源。包内已有结果。只有维护者需要从原件重新生成时，才用 [prepare_inputs.py](../../build-tools/prepare_inputs.py) 和原版安装。

| 来源 | 内容与用途 |
| --- | --- |
| 本地原版安装 | 导入器读取并核对 `BF2.exe`、`AIDLL.dll`、`BF2Audio.dll`，以及原版 `mods/bf2` 的 `Objects_client.zip` 或 `Objects_server.zip` 中的指定 M4 碰撞资源。导入只在源码目录生成结果，身份不符需换用精确原件。已有修改器的游戏目录可能含不匹配的前两个二进制。 |
| 原生和 AI | 由原版 EXE 产生本地 gzip，构建从它得到 B420 规范基底。V022 由原版 AIDLL 和固定差分重建。x86 桥核心从源码编译，再生成配对 AIDLL。核心构建重新编译 AI 服务的 13 个产品 PE 和 cluster 回归夹具。 |
| 资源包和兵种界面 | R24 使用本地 M4 碰撞资源、随开发快照的姿态和手势输入重建。兵种 UI ZIP 由随包 UI 源和 ZIP 元数据生成。具体资产分发范围见 [开发包清单](package-checklist.md)。 |
| 音频与诊断 | AudioRedux 1.3.0 从导入的原版 BF2Audio、配套两个 OpenAL 组件和说明组装。配套 OpenAL 的对应编辑源码用于后续开发。PresentMon 2.3.1 x64 按诊断工具的许可和资料保存。 |
| 配套 Python | AI 服务使用私有 Python 3.12.14 x64，游戏可选路由使用 BF2-CPython 2.7.12 x86。游戏的原生 2.3.4 路由取本机游戏文件。构建解释器和这三种运行时分开。 |

查看 [精确输入及恢复位置](recovery-inputs.json) 和 [二进制身份](../reverse/README.md)。本地完整玩家包由构建写入实际资源和原版恢复所需字节。公开发布的文件范围以逐项确认为准。

## 查构建结果

`VERIFY.cmd` 验证当前源码关系、设置和资源合同、教程以及导入的规范原版基底。同时检查 R24 宿主资源合同与 AI 的两个动态导入助手。详见 [输入和输出](inputs-and-outputs.md)。若本地已有 `baseline.exe`，也验证它的身份。

`BUILD.cmd` 生成 INI 检查器、Lens 和 HLSL、原生载体、配套 HUD、AI 服务包及 WinForms 宿主。[project.json](../../work/bf2-native/project.json) 的 `BuildOutputSubdirectory` 指定 `dist/` 下的交付目录。具体目录、玩家包和 EXE 名称见[开发基线](current-state.md)。发布用源码包从整合提交[导出](package-checklist.md)。

先读 `build-logs/startup.log` 和 `build-logs/build.log` 定位失败阶段。构建结果和测试分级见 `build-logs/result.json`、`build-logs/validation.json`，组件及宿主的配对身份见 `work/artifacts/architecture-current/build/build-identity.json`。默认构建通过表示核心检查通过。扩展用例、宿主交互、应用读回和实机结果各自记录。

从 GitHub 克隆可保留历史，网页的源码 ZIP 是单个提交快照。若配套通过 Git LFS 或 Release 附件交付，确保恢复时确实取得文件内容。发布前按 [干净环境验收](package-checklist.md#发布前验收) 用实际下载件走一遍。
