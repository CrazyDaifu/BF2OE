# 构建与恢复

**[Hotfix 构建指南](../../HOTFIX.md)** · 本工程已包含全部项目依赖。在 Windows 上运行 `SETUP_AND_BUILD.cmd`，无需另下补包。

适用轮次见[开发基线](current-state.md)。从下载得到的源码目录重建，另准备一份受支持的 BF2 1.5 原版安装作为只读输入。

## 下载与检查

- 当前 `main` 已包含游戏侧 CPython 2.7、AI Python 3.12.14、OpenAL、PresentMon 及音频和 AI 处理数据。无需另找这些文件或安装这两套运行时。
- 只有原 R168 标签和旧版源码包需要额外下载 [BuildInputs.zip](https://github.com/CrazyDaifu/BF2OE/releases/download/R168/BF2OE_R168_BuildInputs.zip)。解压到 `BUILD.cmd` 所在目录，合并 `build-tools`、`diagnostics`、`work`。确认 `build-tools/audio_frontend_recipe.json` 已就位。R167 是历史源码快照。
- [输入清单](recovery-inputs.json)列出原版身份与工具版本。仅做源码检查时运行 `python -X utf8 -B build-tools/check_development.py source`。

**English** · Clone main for all project dependencies. For the original R168 tag or old source ZIP, extract [BuildInputs.zip](https://github.com/CrazyDaifu/BF2OE/releases/download/R168/BF2OE_R168_BuildInputs.zip) next to `BUILD.cmd`. Install Python 3.14.3 x64, Visual Studio Desktop development with C++ (x86/x64), Windows SDK including x86 FXC and .NET Framework. Run the commands below in cmd.exe with the path to your unmodified BF2 installation. After verification, run `BUILD.cmd` to compile.

## 快速开始

- Windows 上安装 Visual Studio 的 **使用 C++ 的桌面开发**，含 MSVC x86/x64 工具和 Windows SDK。游戏、原生载体和 Lens 使用 x86，AI 服务还需要 x64。着色器需要 SDK 的 x86 FXC，WinForms 宿主用 .NET Framework 的 `csc.exe`。
- 构建解释器使用 **Python 3.14.3 x64**。依赖已固定在 [requirements-build.txt](../../requirements-build.txt)，包括 `capstone 5.0.7`、`pefile 2024.8.26` 和 `unicorn 2.1.4`。
- 源码解压到游戏目录以外的可写短路径，例如 `C:\dev\BF2OE`。部分 .NET Framework 资源夹具会展开多层目录。在源码根目录执行，游戏路径换成自己合法取得的原版安装。

```cmd
python -m venv .venv
call .venv\Scripts\activate.bat
python -m pip install -r requirements-build.txt
python -X utf8 -B build-tools/prepare_inputs.py --game-root "C:\Games\Battlefield 2"
VERIFY.cmd
```

两条 CMD 共用 [解释器选择](../../build-tools/select_python.cmd)。依次采用显式 BF2OE_PYTHON、激活的虚拟环境、根目录 .venv、用户安装的 3.14 和 PATH。显式值填写 python.exe 完整路径。仅在明确要求构建 EXE 时运行 `BUILD.cmd`。`BUILD.cmd --describe-output` 可查看启动器实际选中的解释器。也可用同一个解释器直接调用 `python -X utf8 -B build-tools/verify_buildkit.py` 和 `python -X utf8 -B build-tools/build.py`。完整恢复使用默认构建。日常复用已有配对结果时才用 `--host-only` 或 `--components-only`。需要扩展夹具时使用 `BUILD.cmd --full-validation`。

## 原版导入和随包参考输入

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
