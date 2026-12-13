# BF2OE R168 Hotfix · 完整开发包

**只解压这一个包即可。** 无需旧源码、BuildInputs.zip、玩家 EXE 或额外的 pip 下载。已有改动请保留旧目录，先在新目录验证，再迁移自己的修改。

1. 准备 Windows x64、Python 3.14.3 x64、Visual Studio 的“使用 C++ 的桌面开发”（x86/x64）、Windows SDK 的 x86 FXC 和 .NET Framework 编译器。需要一份未修改的 BF2 1.5 B420 安装。
2. 将压缩包完整解压到游戏目录以外的可写短路径，如 `C:\dev`。双击 `SETUP_AND_BUILD.cmd`，输入原版 `BF2.exe` 所在文件夹。也可在工程根目录的命令提示符中执行下面的命令。
3. 脚本在本工程的 `.venv` 离线安装依赖，读取原版游戏文件，运行预检后构建。成功后查看 `dist\BF2OE_R168\BF2OE_R168\BF2OE_R168.exe`。不会启动或修改游戏。

```bat
SETUP_AND_BUILD.cmd "C:\Games\Battlefield 2"
```

只安装 Python 依赖可运行 `SETUP_AND_BUILD.cmd --setup-only`。如果已有其他 Python 环境，先用 `set "BF2OE_PYTHON=C:\具体路径\python.exe"` 指向 3.14.3 x64。原版文件校验失败时，请检查是否选择了修改过的游戏安装。手动排错参见[构建与恢复](docs/github-development/build-and-recovery.md)。

## English

Extract this archive alone into a new writable folder outside the game. Keep any edits in your previous checkout. No other BF2OE download or PyPI connection is needed.

Use Windows x64, Python 3.14.3 x64, Visual Studio Desktop development with C++ (x86/x64), Windows SDK with x86 FXC, .NET Framework compiler and an unmodified BF2 1.5 B420 installation. Double-click `SETUP_AND_BUILD.cmd` and enter the folder containing the original `BF2.exe`. The launcher installs the bundled wheels locally, imports game inputs, verifies the project and builds the executable under `dist\BF2OE_R168`. It does not launch or modify the game.
