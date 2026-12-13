# R3 可选定向检查

这些脚本不是 `BUILD.cmd` 的前置，不执行游戏 EXE/DLL。请在干净源码的另一个副本执行；部分脚本会写结果文件，不要把生成的日志、JSON、ELF或缓存混回交付包。Windows 产品构建、CPython2.3 嵌入 ABI 和游戏验收均为独立门禁。

## PY 规则

Python3、g++ 与 Linux 兼容共享库/ctypes 环境。输出目录可放源码树外：

    python -B tests-py-mechanism/test_runner_native_contract.py --output <结果目录>
    python -B tests-py-mechanism/test_runner_loading_contract.py --output <结果目录>

native 默认严格候选模式。`.cpp.in` 是供脚本复制到临时目录的源模板，所需生产头来自同包，catalog 头由当前生产源码作声明的单点适配后临时生成。不是缺失生产文件，不需要从旧包找头。

这组 native 使用宿主宽度而非生产 i386；Python3与有限旧语法扫描不证明Python2.3运行。两个历史 tests-release487 辅助需外部 Host ZIP/规则 fixtures，未随本包携带，不将其历史执行结果冒称本轮自包含验收。

## 动作参考缓存

Python3与g++：

    python -B tests-unified/action_cache_boundaries/run_portable.py

可选 AddressSanitizer/UndefinedBehaviorSanitizer：

    ASAN_OPTIONS=detect_leaks=0 python -B tests-unified/action_cache_boundaries/run_portable.py --sanitize

线程、QPC、资产采样和宿主字段是显式替身。更详细的覆盖、旧版成本对照与限制见该目录 README。

## Lens 诊断

Python3与支持 C++17 的g++：

    python -B tests-unified/test_lens_frame_diagnostics.py

使用生产记录/序列化源码及Sample116，自写CPU fixture，不是Windows或D3D行为模拟。

## 弹药分类

Python3、支持 `-m32` freestanding 编译的g++、同一解释器内已安装的Unicorn。脚本不自动安装依赖：

    python -B tests-unified/run_round_ammo_classification_u493.py

默认入口包含新增分类与4个已明确纳入的关联fixture；仅模拟刚编译的自写ELF32。`--focused-only` 仍需同包 round_ammo_runtime_u13.cpp 作为源码 include。旧源反例的可选 `--baseline-probe --baseline-root <旧R2根>` 仅用于历史比较，默认当前验收不依赖旧包。

具体边界见 ammo-classification-validation/README.md。Unicorn若装在单独位置，应使用本机实际环境，不依赖任何开发机临时路径。

## 保留回归

R1/R2回归入口仍见 README_R1_栈检查.md 与 README_R2_定向检查.md。各自所需工具和替身边界保持独立，不把不同测试数量相加解释为实机场景数。
