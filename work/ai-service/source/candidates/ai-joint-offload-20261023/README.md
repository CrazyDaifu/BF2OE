# local＋cluster联合候选

2026-10-23，同进程人工联合及首次30秒联合实机复核通过。详见 `docs/02_validation/ai-joint-offload-20261023/FIRST_GAME_CAPTURE.md`。复用独立local v26/cluster v28已实机实现，不改冻结V022或游戏文件。

## 实现

17窗互不重叠，但共页保护需要共同PID+FILETIME短操作锁；两个新的native owner已实现。两路独立Python避免同名模块污染，准备/snapshot串行，安装后ARMED再按共同未来QPC起点开始30秒。每lane最多2计算线程，总数≤4，单路>2地图拒绝。全局STOP与独立request-stop通知双方按quiescence/pin/DONE/匹配释放退出，不杀native owner。

## 已有人工结果

| 场景 | local采用 | cluster采用 | 共同正式秒数 | 退出 |
|---|---:|---:|---:|---|
| normal1792755865296961200 | 36 | 86 | 2.013029 | 双方restore/free |
| grow1792755887874919200 | 36 | 84 | 2.008996 | 双方restore/free |
| empty1792755902343264100 | 36 | 86 | 2.008398 | 双方restore/free |
| stop1792755923703512300 | 12 | 29 | 0.656277 | 提前STOP，双方restore/free |
| peer_failure_local1792755939174229400 | 不作功能通过 | 不作功能通过 | 约0.64 | 预期报错，双方restore/free |
| peer_failure_cluster1792755951620550000 | 不作功能通过 | 不作功能通过 | 短窗 | 预期报错，双方restore/free |

所有host在恢复后继续存活并正常退出，wrong_FP/GP/PC/args/state为0，总计算线程4。原始RESULT与精确执行身份保留于joint fixture-results；原人工验证后，新增联合实机1088次采用/输出/匹配释放（local857、cluster231），共同30.0007109秒、17窗恢复/free通过。人工local有90ms窗口、cluster首次立即advance但后续step限速，仅验证合同而非游戏时序/性能。

新增launch.py/qualification.py在上述控制引擎之上区分cleanup、双方DONE、双采用与实际共同窗口；六份原结果+零采用/缺DONE两个边界离线回放通过，未重签旧native回执为后来文件执行。

## 用户测试

运行 releases/candidate/ai-joint-offload-20261023/Run_Joint_AI.cmd，默认8秒切回后串行准备两路图，再共同正式30秒。保持BOT活动、未暂停，期间发几次移动/跟随命令，结束回传整条Results。不要同时运行其他研究采集入口。FUNCTIONAL_RESULT区分passed/insufficient/stopped/failed，SUMMARY中恢复成功本身不是功能通过。

## 保留缺口

local尚未移植cluster全部publisher错位/构造失败加固；共同worker故障已有人工退出。常驻/切图/硬崩溃/暂停退出、BF2OE设置组合与BotAffinity仍未验；联合游戏已完成一次30秒输出/释放采集。完整epoch、原生frontier/浮点等价与性能收益未知。原local PROCESS_CPU不是联合全进程口径，不应重复相加。BF2OE EXE尚未实现/构建。

完整补充交接见 docs/00_handoff/ai-separation-supplement-20261023/START_HERE.md。
