# 单地图 resident 原生 owner

新组件继承已验 `ai-bridge-owner-20261024` 的共享映射、原字site验证、全target线程冻结、publisher PIN、release/quiescent及协作恢复实现；旧目录、004E AIDLL及两lane payload均未修改。独立构建 `local/observer_timed.exe`（variant26）和 `cluster/observer_timed.exe`（variant29）。

## CLI

旧 `--allocate/--capture/--start/--request-stop/--publisher-done/--free/--recover` 等命令保留。原timed capture仍要求 `(0,120]` 秒。

新增命令共16个argv（含exe）：

```text
observer_timed.exe --capture-resident gamePid gameTicks module base entry exits entryHEX exitHEX payload out supervisorPid supervisorTicks publisherPid publisherTicks
```

它与旧 `--capture ... payload out seconds` 共用前12项，但最后的seconds改为两个准确host进程身份。`supervisor` 是联合主控，`publisher` 是本lane实际执行drain/offer/harvest的Python进程，不是native owner或local capture包装进程。允许两个角色由同一host进程承担；拒绝0、目标或当前native owner PID。

native在写入payload/安装前分别 `OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION)`，核FILETIME creation且对象仍活，之后持有同一对象handle。PID重用不能替换所监控对象。creation错误在安装前拒绝；调用者仍须释放此前已建立但未安装的reservation。

## 停止与保留规则

resident formal **没有固定总时长deadline**，继续工作直到显式 `--request-stop`、目标退出或准确supervisor/publisher对象死亡。joint armed的30秒barrier及retire的10秒恢复边界保持。它没有heartbeat，也不检测仍活但挂起的进程；资源上限由上层正常轮询检查时，也不能称独立挂起检测。

supervisor或publisher死亡由独立native进程直接进入原STOP流程；host死亡记录为error、最终退出非零，即使另一活publisher协作DONE后恢复成功。目标退出写process_exited，不将其写成原字恢复/free成功。

**publisher死亡不自动代写DONE/清PIN。** PIN代表最终排空及无不确定操作的承诺，精确进程死亡本身不补足该承诺。本版保持原顺序：禁用新采用/日志→保留release dispatch→等待采用槽退休、logger quiescent及publisher PIN0→原字/dispatch核对→解除映射。缺DONE或仍有ADOPTED/执行线程时10秒后报告错误、保留dispatch/mapping；活publisher无响应同样不强清。不能通过kill native owner来“完成”恢复。

`CAPTURE.json` 新增 `resident`、`stop_reason`、两角色pid/creation；resident模式 `capture_mode=RESIDENT_SHARED_BRIDGE_CONSUMER_PINNED`、`requested_seconds=0`，0不是实际经过时长。stop_reason可为explicit_stop/supervisor_exited/publisher_exited/target_exited；旧timed正常结束为duration_elapsed。现有elapsed包含收尾，formal实际窗口仍看JOINT_START/END。

## 定向验证

`qualification.require_validation()` 核13项当前文件身份与匹配 `fixture-results/*/RESULT.json`。当前回执 `1792804790727148000/RESULT.json`，9项实际私有Win32 x86/004E静态桥fixture通过：

1. resident显式STOP，协作DONE后恢复/free。
2. supervisor死亡，native独立STOP，活publisher协作DONE后恢复/free，异常原因与非零退出保留。
3. publisher死亡，缺DONE时PIN与mapping保留，错误明确。
4. 两host仍活但不发DONE，显式STOP后同样保留，不强清。
5. supervisor creation错误，在安装前拒绝、formal未写、未安装reservation可释放。
6. publisher creation错误，同上。
7. 原local timed capture保持时限及恢复。
8. 原cluster timed capture保持时限及恢复。
9. 目标退出，准确process_exited。

两个保留案例在原owner已返回后由测试显式另发DONE与recover，验证恢复入口仍可用；这不是native在publisher死亡后自动DONE。所有目标/host均为本测试自建进程，没有搜索/附加游戏。该专项不发布AI结果，不替代联合worker采用/消费/释放、地图生命周期或游戏验收。

运行 `build_owners.cmd` 后执行 `test_native.py`。quoted native headers和`batch_service.inc`均在本目录，bridge ABI仍引用相邻已验004E组件。上层应将两个新exe和相关源码纳入新的执行身份，准备采集继续用timed，正式resident才用新命令。

本版支持限定当前已owned地图的可停止服务。原地图完整内容epoch、reload/地址ABA和全部销毁写者未闭合；切图、退图或重载前必须明确STOP并确认收尾，不能称无缝切图。上层还需施加明确资源上限并诚实报告其触发，不得称无限内存/磁盘常驻。
