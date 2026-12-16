# 独立工程构建 / Standalone build

[English](#english) · [文档目录](README.md) · [构建输入与排错](github-development/build-and-recovery.md)

从 [Releases](https://github.com/CrazyDaifu/BF2OE/releases/latest) 下载文件名以 `_Source.zip` 结尾的完整工程，或克隆 main。已发布的 R168 和 R172 工程包中，本指南位于根目录的 `HOTFIX.md`。

**只需下载这个 ZIP。构建无需安装 BF2、Python 或另找项目资源。** 运行游戏和实机测试仍需自己的游戏安装。

1. 使用 Windows x64，安装 Visual Studio 的“使用 C++ 的桌面开发”（MSVC x86/x64）、含 x86 FXC 的 Windows SDK 和 .NET Framework 编译器。
2. 完整解压到新的可写短路径，例如 `C:\dev`。如有旧工程修改，先保留旧目录。
3. 双击 `SETUP_AND_BUILD.cmd`。首次运行会在工程的 `temp\build-python` 解压内置 Python 3.14.3 和三个离线依赖，随后验证输入并构建。直接运行 `BUILD.cmd` 也可调用内置环境。
4. 在 `dist` 下按[当前 R 编号](github-development/current-state.md)查找同名程序。例如 R172 对应 `dist\BF2OE_R172\BF2OE_R172\BF2OE_R172.exe`。失败时查看第一条错误以及 `build-logs`。

只检查、不编译时运行 `VERIFY.cmd`。无需运行 `prepare_inputs.py`。如设置过环境变量 `BF2OE_PYTHON`，请先清除它以使用内置解释器。若首次解压失败，可重命名不完整的 `temp\build-python` 后重试。

## 没有系统 Python 时

在工程根目录打开 PowerShell。先运行预检，让启动器准备内置解释器。再按工程来源选择下面的一条检查命令。

```powershell
.\VERIFY.cmd

# Git 克隆
.\temp\build-python\python.exe -X utf8 -B build-tools/check_development.py plan

# ZIP 解压目录，请改成实际保留的原始压缩包路径
.\temp\build-python\python.exe -X utf8 -B build-tools/check_development.py plan --original-zip ..\BF2OE_R172_Source.zip
```

其他文档中的 `python` 可替换为 `.\temp\build-python\python.exe`。如果预检失败，先看第一条错误。仅在完整构建启动后才会生成构建日志。

## English

Download the [standalone project ZIP](https://github.com/CrazyDaifu/BF2OE/releases/latest) ending in `_Source.zip` or clone main. Building requires Windows x64 with Visual Studio Desktop development with C++ (MSVC x86/x64), Windows SDK including x86 FXC and the .NET Framework compiler. No BF2 installation, system Python, pip download or supplemental archive is needed to build.

Extract into a new writable short path and run `SETUP_AND_BUILD.cmd`. Use `VERIFY.cmd` for preflight only. Clear any custom `BF2OE_PYTHON` override to use the included interpreter. Find the executable under `dist` using the current R number. After `VERIFY.cmd`, you can use `.\temp\build-python\python.exe` in place of system Python. Playing and testing the game still require BF2.
