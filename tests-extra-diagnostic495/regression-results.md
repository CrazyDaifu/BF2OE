# 已实际运行的云端回归

- `run.py`：实际诊断头文件宿主执行15项检查 + 10项事件接线源码检查，通过。
- `tests-kit-round495/test_extra_lifetime.py`：63953项通过；旧容量变异按预期失败。
- `customkit-validation/bot-receive/test_bot_receive.py`：210项通过。
- `customkit-validation/traveler/test_traveler_preparation.py`：22880项/157场景通过。
- `customkit-validation/traveler/test_traveler_runner.py`：8项通过。
- `customkit-validation/traveler-runtime-fix/test_traveler_holster_integration.py`：baseline问题重现1932项/4例；fixed 29808项/55场景通过。
- `customkit-validation/traveler-runtime-fix/test_ammo_diagnostic.py`：通过。
- `customkit-validation/bot-receive/test_bot_log.py`：通过。

测试使用明确原生边界/Win32 I/O替身，不是游戏执行。未运行Windows/MSVC完整构建，也不宣称修复了R6025。本版本用途是记录已确认悬空树引用的形成顺序。
