# PY 机制定向回归

本目录固化本轮已复现的真实缺陷和防回归场景，不是完整旧 stage 集合，也不替代 Windows BUILD 或 BF2 实机验收。测试仅运行仓库 Runner/loader、自写规则和自写 host fixture，不读取或运行用户保存脚本，不启动游戏 EXE/DLL。

## 手动试跑自己编写的脚本

在高级页导出 .py，仅对自己编写或已审阅的文件运行下列命令。脚本拥有当前 Python 进程的文件和系统权限。编辑器预检和自动测试不会执行用户脚本。

```text
python -B tests/python/simulate_rule.py --run-trusted my_rule.py --kind unlock --threshold 5 --kills 12 --death-at 8 --wait 35
```

可改用 access 或 traveler。每秒模拟一次击杀，默认 2 栏 pistol，等级 0、2、5。可用 --slot、--weapon、--levels、--minutes 调整。输出为本机 Python 3 上的运行器模拟，无法验证游戏解释器、真实装备池、计时精度或换装画面。

## 用法

从源码根执行，Python 3.9+，不可使用 `-O` / `-OO`：

```text
python -B tests/python/test_runner_native_contract.py --output /path/to/test-reports
python -B tests/python/test_runner_loading_contract.py --output /path/to/test-reports
```

- `--source <源码根>` 可指定另一个候选，默认从脚本路径定位工程根目录。报告记录实际源码 SHA256。
- `--output <报告目录>` 可放到源码树外；省略时为本目录的 `results/`。
- native 脚本默认严格候选验收；`--strict` 是显式同义选项。仅重现旧基线时使用 `--baseline`，其 expectedFailure 不代表修复成功，不可用作新候选放行。
- native 脚本需可用的 `g++` 和 Linux 兼容共享库/ctypes 环境。它在临时目录编译并执行自写测试夹具，退出后清理；不是产品构建，也不是生产 x86 ABI 测试。Windows 当前可先运行 loading 脚本，不能把未运行 native 计为通过。
- 两脚本均写 `*_result.json`；失败退出码非零。`--output` 不改变被测源码位置。

## 覆盖

`test_runner_native_contract.py`：15项。8项通过自写 ctypes 传输连接实际 native catalog/policy/progression/admission；其余使用显式 Traveler/Timer 替身检查诊断错误、一次入口事实、独立事件字典及跨规则 epoch 取消。

其中4项会让旧 Runner 在 native 已接受/已commit后因 status/log 异常把业务结果推翻；1项复现先执行的规则改变底层对象后，后规则读到了另一个时点的事实。新代码必须全部严格通过。另2项保证缺事件武器时，Traveler 的 Kit读取错误不清除 unlock 已挣等级。

`test_runner_loading_contract.py`：38项。覆盖受管运行器与脚本的独立解压上限、跨队整局授权、暂停续计、死亡与重连后的过期回调、提示消退和错误恢复。覆盖整局计数、连杀重置、限时授权与故障隔离。单独启用配装界面条件时检查暂停、击杀去重、提醒与回合重置。模拟原版 Python 2.3 缺少 tuple.index 的环境，检查自定义规则连续击杀时的等级映射与原生发布结果。覆盖 prepare 只验证/compile、不eval或改native；能力/API检查；逐类compile/eval失败隔离；语法行号；旧runner/票据清理；7项注册唯一性；缺来源/重入/ACK三态；loader源码一致性预检；Host模板、生成loader头、Markdown与内置帮助的精确一致性。

## 证据边界

- Python3运行及有限旧语法AST扫描不等于Python2.3解释器或嵌入ABI验证。
- 自写ZIP只证明loader合同，不是当期Host生成与部署证明。若运行 `tests-release487/test_rule_loader.py`，其输入ZIP来源需单独记录；该脚本不会仅凭文件名认定来源。
- native夹具将catalog固定地址的WeaponType读取改为明确标量，其他被测目录/策略/进度/准入逻辑取自实际源码；不执行生产CPython2.3 C API、真实装备发放、收枪/回滚或BOT receive。
- Traveler 0.51秒调度、当前真实库存与槽位结果、实机事件寿命仍须目标环境验证。现有Traveler与分槽定向回归继续保留，不能被本目录替代。
- 不改变Python回调/API2/native ABI/产品版本；不替换用户自定义脚本或扩展执行权限。

## R3 完整包路径

`runner_native_contract_fixture.cpp.in` 是按文本读取并复制到临时目录的自写 C++ 模板；运行脚本用同包生产头和临时生成的 catalog 头编译它。模板字节未改，后缀用于区分构建输入模板与可直接编译的生产翻译单元。

本完整包仅提供上述两个自包含入口。历史 `tests-release487/verify_python23.py` 与 `test_rule_loader.py` 需要独立准备的当期 Host ZIP/规则 fixtures，故未随 R3 携带；不能用它们的历史结果代替真实 CPython2.3 或当期 Host 部署验证。

## 4.9.7 同阵营跨兵种共享逐级进度

Windows 定向入口（只运行自写事件、规则和目录；不启动游戏）：

```text
python -B tests/python/test_shared_unlock_progress.py --private-root <现有私有BF2 fork 2.7目录> --output temp/unlock-shared-progress-20261026
```

复用真实私有 2.7 桥接链夹具，再验证共享进度、稀疏等级映射、换阵营/切回清零、新局清零、死亡保留、玩家隔离、主副分级、其它栏首次实际解锁全开和通知去重。host/玩家/目录为合成边界，准入与进度逻辑取实际头文件；不等于 BF2 实机验收。目录读取借用的嵌套约束也在夹具中保留。
