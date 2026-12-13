# R1 可选栈回归检查

这些源码供维护者复查 __chkstk 问题，不是运行 BUILD.cmd 的必要前置。Windows 的完整 BUILD 仍使用原有编译、链接与设置验证流程；不会自动调用这里的 Linux/GCC 检查。

## 只编译、不执行的栈检查

在有 g++（支持 -m32、noipa、-fstack-usage）、nm、objdump 的 Linux 环境中，从源码根运行：

python -B tests-unified/run_bolt_stack_probe_u493.py

检查器把实际生产 BoltFallbackApply 与明确编写的引擎适配器一起展开，分别以 GCC O1/O2 编译 i386 ELF 对象，检查 2048 字节栈预算和未定义符号。对象和测试程序均不执行，不读取游戏 EXE/DLL，也不需要 unicorn。缺少工具会明确停止，不自动安装。

可以添加 --output-dir <目录> 保留展开源、对象、汇编和报告；默认使用临时目录。--baseline-header 仅用于维护者指定旧源码做预期失败对照，正常检查不需要旧包或旧头。

## 包内直接依赖

- run_bolt_stack_probe_u493.py：当前栈回归入口。
- run_bolt_fallback_r1.py：复用其实际生产函数提取和测试源生成部分。
- run_side_exit_u14_linux.py：只读取其第一个临时构建块之前的编译/展开适配器定义。
- side_exit_u14.cpp、profile_disabled_fov_fixture.h、slide_pose_profile_disabled_fixture.h：直接引用的作者自写 fixture。
- work/native/action_core：实际生产头，已随完整构建包包含。

后两份 profile 禁用 helper 只明确禁止该特定 fixture 凭空准入专用武器；不是在产品里禁用功能。这些 helper 以其原文件名保留，避免修改提取合同；不把它们当成完整历史 U14 测试套件。不要使用 helper 中未包含的历史可选测试分支。

若维护者另外直接运行 run_bolt_fallback_r1.py 行为 fixture，除 GCC 外还需要在所用 Python 环境安装 unicorn。它只模拟本次由自写 fixture 编译出的 ELF，不执行游戏机器码。不要依赖 helper 中历史 /tmp 路径的兜底导入。正常 Windows 构建和上面的只编译栈检查都不需要 unicorn。

## 证明范围

GCC 测得的栈帧不是 MSVC 栈帧。本检查可以复现旧大栈数组并约束回归，但不能替代实际 MSVC/COFF 原生链接，也不能证明游戏内行为已经验收。R1 保持 /NODEFAULTLIB，没有用添加 CRT 或关闭检查绕过链接失败。
