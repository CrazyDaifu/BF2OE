# R2 定向离线检查

这些检查是可选源码回归，不是 Windows 的 BUILD.cmd 前置，不会由 BUILD.cmd 默认执行。R1 的栈检查说明仍见 README_R1_栈检查.md。请在另一个干净副本运行本节脚本：它们会在各自测试目录写入生成的 C++、日志、JSON 和自建 fixture 程序，不应把这些产物混回交付源码或作为游戏 EXE。

## 旅行者

在源码根目录执行统一入口 python -B customkit-validation/traveler-runtime-fix/run_targeted.py，也可逐项运行以下入口。C++ fixture 需要 Linux 主机上的 g++（支持 C++17）及 nm；Python 队列检查只需 Python。无需 BF2 安装目录，不执行游戏/修改器 EXE 或 DLL。

```text
python -B customkit-validation/traveler-runtime-fix/test_traveler_holster_integration.py
python -B customkit-validation/traveler-runtime-fix/test_ammo_diagnostic.py
python -B customkit-validation/traveler/test_traveler_preparation.py
python -B customkit-validation/traveler/test_traveler_runner.py
```

- 联动检查抽取真实 Commit、换装、Select、Defer、Maintain 和身份保护控制流，对照旧行为与新行为；游戏原生接口、库存内存和外观边界由明确的替身模拟。准备及抽选不是该接缝的实机证据。
- preparation 检查实际准备函数及已知保留栏弹药组件的窄兼容边界，未知或共享弹药仍拒绝。
- diagnostic 检查现有日志格式、字段、转义及4096字节缓冲边界，文件系统 API 由替身模拟。
- runner 检查实际 Python 队列与累计计数，包括普通出生、阈值、死亡、普通复活、下一累计阈值及陈旧票据取消。BF2/native 接口为替身。

customkit-validation/traveler-runtime-fix/baseline 下的两个旧头是比较 fixture 的必要文本输入。脚本只抽取指定函数；不编译整个旧头，也不沿其未使用的历史 include 补齐旧项目。机器清单在 textExtractionOnlyInputs 中明确列出这两个例外，其他本地源码 include 仍逐条核验。

这些检查不等同于 MSVC/x86 无 CRT 链接、Windows 完整构建或 BF2 实机验收。旧 reason40 的具体拒绝原因仍需新版实机日志，不能由联动 fixture 推断。

## BOT 与分槽进度

```text
python -B customkit-validation/bot-receive/test_bot_receive.py
python -B customkit-validation/bot-receive/test_bot_log.py
python -B tests-unified/run_customkit_slot_native.py
```

需要 Linux g++（C++17）和同包生产头。测试分别覆盖实际 receive 身份、选池与 admission 控制流，实际日志格式/限频，及分槽 progression/catalog/HUD 路径；原生内存、对象工厂、随机源或文件 API 由显式替身模拟。

BOT receive 脚本只交付默认“当前源码”模式。其可选 --baseline 历史对照模式需要未随包携带的旧头，故不要在本完整构建包中使用该参数；它不是 BUILD 或当前回归所需输入。没有携带 BOT 的旧baseline树或已生成测试成果。
