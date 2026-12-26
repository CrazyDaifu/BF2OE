# 独立工程构建 / Standalone build

[English](#english) · [文档目录](README.md) · [构建输入与排错](github-development/build-and-recovery.md)

从 [Releases](https://github.com/CrazyDaifu/BF2OE/releases/latest) 下载文件名以 `_Source.zip` 结尾的完整工程，或克隆 main。已发布的 R168 和 R172 工程包中，本指南位于根目录的 `HOTFIX.md`。

**只需下载这个 ZIP。构建无需安装 BF2、Python 或另找项目资源。** 运行游戏和实机测试仍需自己的游戏安装。

1. 使用 Windows x64，安装 Visual Studio 的“使用 C++ 的桌面开发”（MSVC x86/x64）、含 x86 FXC 的 Windows SDK 和 .NET Framework 编译器。
2. 完整解压到新的可写短路径，例如 `C:\dev`。如有旧工程修改，先保留旧目录。
3. 双击 `SETUP_AND_BUILD.cmd`。首次运行会在工程的 `temp\build-python` 解压内置 Python 3.14.3 和三个离线依赖，随后验证输入并构建。直接运行 `BUILD.cmd` 也可调用内置环境。
4. 在 `dist` 下按[当前 R 编号](github-development/current-state.md)查找同名程序。例如 R178 对应 `dist\BF2OE_R178\BF2OE_R178\BF2OE_R178.exe`。失败时查看第一条错误以及 `build-logs`。

只检查、不编译时运行 `VERIFY.cmd`。无需运行 `prepare_inputs.py`。如设置过环境变量 `BF2OE_PYTHON`，请先清除它以使用内置解释器。若首次解压失败，可重命名不完整的 `temp\build-python` 后重试。

## 构建失败时先看哪里

| 停在哪一步 | 先检查 |
| --- | --- |
| 找不到 `VERIFY.cmd` | 确认打开的是完整工程根目录。不要只解压其中一个子目录。 |
| 提示 `Corrupt input` | 对照发布正文检查 ZIP 的 SHA-256。在新目录解压，保留自己的源码修改。 |
| 提示 `Unknown temp/build-python` | 确认没有构建在运行，重命名该目录，再运行 `VERIFY.cmd`。 |
| 找不到 `cl.exe`、`ml.exe`、`fxc.exe` 或 `csc.exe` | 检查 Visual Studio 的 x86/x64 C++ 工具、Windows SDK 的 x86 FXC 和 .NET Framework 编译器。 |
| 预检通过、编译失败 | 查看 `build-logs/startup.log` 和 `build-logs/build.log` 中的第一条错误，按[构建问题表单](https://github.com/CrazyDaifu/BF2OE/issues/new?template=build.yml)报告。 |

使用内置环境时，启动器核对运行时和离线依赖清单，并尝试导入三个模块。依赖变化或导入失败时会重新准备环境，旧目录保留在 `temp` 下的 `*.previous`。确认新环境正常且旧目录无自有文件后可清理。显式指定的外部解释器由使用者管理。

## 没有系统 Python 时

在工程根目录打开 PowerShell。先运行预检，让启动器准备内置解释器。再按工程来源选择下面的一条检查命令。

```powershell
.\VERIFY.cmd

# Git 克隆
.\temp\build-python\python.exe -X utf8 -B build-tools/check_development.py plan

# ZIP 解压目录，请改成实际保留的原始压缩包路径
.\temp\build-python\python.exe -X utf8 -B build-tools/check_development.py plan --original-zip ..\BF2OE_R178_Source.zip
```

其他文档中的 `python` 可替换为 `.\temp\build-python\python.exe`。如果预检失败，先看第一条错误。只有完整构建启动后才会生成构建日志。

## English

Download the [standalone project ZIP](https://github.com/CrazyDaifu/BF2OE/releases/latest) ending in `_Source.zip` or clone main. Building requires Windows x64 with Visual Studio Desktop development with C++ (MSVC x86/x64), Windows SDK including x86 FXC and the .NET Framework compiler. No BF2 installation, system Python, pip download or supplemental archive is needed to build.

Extract into a new writable short path and run `SETUP_AND_BUILD.cmd`. Use `VERIFY.cmd` for preflight only. Clear any custom `BF2OE_PYTHON` override to use the included interpreter. Find the executable under `dist` using the current R number. After `VERIFY.cmd`, you can use `.\temp\build-python\python.exe` in place of system Python. Playing and testing the game still require BF2.

If verification fails, check the archive hash and extract into a new directory. If the launcher reports an unknown cache, preserve and rename `temp/build-python` before retrying. When the bundled runtime changes, the launcher keeps the previous cache under `temp/*.previous`. If compilation fails after verification, check the C++ and SDK components and include the first error in a [build report](https://github.com/CrazyDaifu/BF2OE/issues/new?template=build.yml). Remove personal paths before posting.
