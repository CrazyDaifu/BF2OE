# AI联合生命周期候选（2026-10-23）

## 本轮交付

新代码位于 `source/candidates/ai-joint-lifecycle-20261023` 和 `source/candidates/ai-local-controller-20261023`，不修改已通过实机的旧joint/expanded/pending代码或冻结V022。当前新控制链尚待实机；此前旧联合实机1088次采用/输出/匹配释放的结论保持，不能当作新控制器的游戏回执。

1. local publisher构造失败、Popen失败、回复错位、超时后：独立STOP，终止并回收不确定通信，再独立DONE，保留原始错误；不在错位通信流继续发送清理。
2. 纯worker构造及结束失败后回收进程和管道；local持续读取有界stderr，避免背压。外层lifetime adapter覆盖cluster等已有Service的构造未登记及finish提前closed路径。
3. 两路lane持有主控真实process handle并校验FILETIME；主控进程退出后，各自独立请求STOP，不依赖已死亡主控继续发消息。不是主控卡死心跳看门狗，也不能推定所有子进程同时被杀时可恢复。
4. 每路持有独立lane生命周期mutex直到worker与watcher清理完成。主控mutex弃置并不直接放行新会话；旧lane仍存活时拒绝重入。
5. 提前exit0、缺DONE和清理错误均进入失败判定。每轮用全新session目录、owned快照、worker及allocation；上一轮失败则停止后续轮次，不自动重试或换游戏实例。

搜索算法、两路payload、native owners与17处hook保持原实现。本轮没有新增一类AI重运算迁移；先补齐BF2OE反复开关所需的控制生命周期。

## 定向验证

`VALIDATION_CURRENT.json`绑定18项实际执行文件身份，九项当前native人工回执通过：

| 场景 | local采用 | cluster采用 | 结果 |
|---|---:|---:|---|
| normal | 36 | 86 | 双路输出/释放、共同2.0037秒 |
| grow | 36 | 86 | 非空前缀场景、共同2.0121秒 |
| empty | 36 | 86 | 空前缀场景、共同2.0003秒 |
| stop | 10 | 28 | 提前停止，双路恢复/free |
| peer_failure_local | 不作功能通过 | 28 | 注入错误被报告，双路恢复/free |
| peer_failure_cluster | 12 | 不作功能通过 | 注入错误被报告，双路恢复/free |
| restart第1轮 | 36 | 86 | 同一host全新准备，恢复/free |
| restart第2轮 | 36 | 86 | 同一host再次安装，恢复/free |
| controller_loss_armed | 未开始，不要求采用 | 未开始，不要求采用 | 强制结束Python主控，双lane恢复、worker退出、17窗原字节复核 |
| controller_loss_active | 不据此作完整功能验收 | 不据此作完整功能验收 | 正式开始后强制结束主控，同上 |

所有人工host在恢复后继续运行，最终exit0；local wrong_GP/FP/PC/args/state及cluster wrong_FP为零。采用/释放证明仍只到已知原生输出位置，不等同最终运动控制接受。

补充验证：

- `launcher-results/1792764173552740100-55dc87ed/RESULT.json`：公开lifecycle入口三轮实际执行通过，仅将游戏发现替换成人工metadata，输出放私有目录；每轮1秒，不冒充实机或30秒回执。
- `guard-results/1792764176971926100/RESULT.json`：真实Python进程的FILETIME正确/错误、latched退出、主控mutex存活/弃置、lane仍存活时拒绝重入、lane退出后重取通过。
- `WORKER_LIFETIME_CHECK.json`：两路各4项正常/EOF/坏READY/finish队列异常，进程回收、管道关闭、线程退出通过。队列异常为注入失败分支，不是实际32槽压满压力测试。
- local `controller-error-results/1792763464722783500-6316/RESULT.json`：四项publisher故障均保留原错并提前恢复/free（实际capture约0.328–0.494秒，请求3秒）。
- local `integration-results/1792763521842134500-4408/RESULT.json`：50次采用/输出/匹配释放、48复用。
- local `service-error-results/1792763505462741100/RESULT.json`：六项实际worker子进程异常/200KiB stderr背压通过。

## 实机操作

运行 `releases/candidate/ai-joint-lifecycle-20261023/Run_Lifecycle_AI.cmd`。默认8秒切回，3轮，每轮共同正式10秒，总正式30秒；每轮重新准备耗时另计。保持同一张有BOT活动、未暂停的地图，可发布几次移动/跟随命令。不要同时运行其他采集入口；等待程序自行完成后回传最外层Results。

预期：3轮FUNCTIONAL_RESULT均passed，分别有两路采用、输出/匹配释放及17窗恢复；旧worker退出后下一轮才重新启动。主观观察轮间及重启后BOT是否卡住、命令响应是否异常。不要手工杀native owner。本测试不要求人为制造崩溃、切图或关闭控制台。

## 未解决范围

- 非无缝常驻：每轮恢复原生行为后重新准备；没有自动切图、完整map/material/cost epoch或ABA方案。
- 主控退出已测试于armed/active人工阶段；准备期本次没有完整故障注入。cluster watcher覆盖preparation allocation；local旧variant21 warmup保持原有限时恢复，返回后禁止继续准备或安装，不能用variant26接口操作旧variant21。
- 同时杀死lane/capture/native owner、主控挂起、游戏已退出、暂停中长期未消费采用结果，不在上述人工恢复结论内；native仍按原pin/匹配释放/线程IP规则决定是否保留allocation。
- 设置/BotAffinity组合、最终路线策略与浮点严格等价、游戏长期稳定性和CPU/FPS收益未验。BF2OE EXE尚未构建。
- 研究入口使用开发机Python路径；产品仍需将控制链移入BF2OE或携带可再分发运行时。
