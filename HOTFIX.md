# BF2OE R172 · 独立开发包 / Standalone developer kit

**只需下载这个 ZIP。构建无需安装 BF2、Python 或另找项目资源。** 运行游戏和实机测试仍需自己的游戏安装。

1. 使用 Windows x64，安装 Visual Studio 的“使用 C++ 的桌面开发”（MSVC x86/x64）、含 x86 FXC 的 Windows SDK 和 .NET Framework 编译器。
2. 完整解压到新的可写短路径，例如 `C:\dev`。如有旧工程修改，先保留旧目录。
3. 双击 `SETUP_AND_BUILD.cmd`。首次运行会在工程的 `temp\build-python` 解压内置 Python 3.14.3 和三个离线依赖，随后验证输入并构建。直接运行 `BUILD.cmd` 也可调用内置环境。
4. 成品位于 `dist\BF2OE_R172\BF2OE_R172\BF2OE_R172.exe`。失败时查看第一条错误以及 `build-logs`。

只检查、不编译时运行 `VERIFY.cmd`。无需运行 `prepare_inputs.py`。如设置过环境变量 `BF2OE_PYTHON`，请先清除它以使用内置解释器。若首次解压失败，可重命名不完整的 `temp\build-python` 后重试。

## English

Download this ZIP alone. Building requires Windows x64 with Visual Studio Desktop development with C++ (MSVC x86/x64), Windows SDK including x86 FXC and the .NET Framework compiler. No BF2 installation, system Python, pip download or supplemental archive is needed to build.

Extract into a new writable short path and run `SETUP_AND_BUILD.cmd`. Use `VERIFY.cmd` for preflight only. Clear any custom `BF2OE_PYTHON` override to use the included interpreter. Find the output under `dist\BF2OE_R172`. Playing and testing the game still require BF2.
