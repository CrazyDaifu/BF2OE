# 持久句柄与批量操作锁

从 `ai-shared-slices-20261024` 新建。`shared_access.cpp/.dll`、自有 x86 mapping fixture 源码和 exe 均逐字复用原件；本轮只改变 Python 侧操作互斥的句柄寿命和锁范围，没有重编 native DLL、修改游戏或已验源。

`Connection(allocation,out,*,exe=None,variant=26|29)`、`call/call_many/finish/abort_transport`、PWB2、NativeResult、共享映射 ABI 均保持。接入方精确加载本目录 `publisher_connection.py`，资格入口换为本目录 `qualification.require_validation()`，运行身份纳入本目录 publisher/shared_mapping/shared_access.dll。

一个 Connection 创建一个 `Local\\BF2AIJoint_<pid>_<creation>` 操作互斥句柄，attach 核验等待/释放一次；每批 1–16 项操作等待/释放一次，关闭时关闭句柄一次。每项仍独立检查目标进程存活并调用未改的 native 身份/控制/PIN/state 门。批内语义拒绝仍按序记录并继续后续项；transport/copy fault 仍停止后续、标明 uncertain 索引、broken 并保留 PIN。完整 65536 字节实际 proof、日志和 full 校验不变。

锁内只执行原共享操作与有界响应整理，不等待 worker，不写 proof 文件，不等待游戏线程。此锁不是引擎锁，不暂停原 owner。调用接口仍要求单同步调用者；不支持同一 Connection 任意并发 close/call。WAIT_ABANDONED 与基线一样先接管，再逐项走新鲜门；没有修复未知原生状态的承诺。

新增 `lock_policy=persistent-handle-bounded-batch-v1`、`operation_mutex_*` 计数只统计本组件操作锁，不混入 publisher 独占 lease、进程存活等待或其它内核 API。`create_calls/handles_created`、`wait_calls/acquired`、`release_calls/released`、`close_calls/handles_closed` 分开记录实际尝试和成功，另有 `timeouts/abandoned`。正常完整连接 created=closed=1，acquired=released=batches+1（额外一次为 attach）；失败连接需按实际 timeout/fault 回执解释。

定向资格为 `fixture-results/1792807746398856900/RESULT.json`：真实自有 x86 高地址映射与 x64 publisher，两个 lane 各 8 项边界，另等待、超时、OS 线程 abandoned、host-view AV、target 实际退出与失败 attach 清理，共 8 个顶层用例。16 项混合 harvest/publish 批的 operation wait/release 各 1、create/close 各 0；所有完整 proof 和目标槽全字节相等。正常 lane 各 46 项操作、13 批，对应 attach+batch 14 次等待/释放，句柄创建/关闭各 1。故障批保存已知前缀，后续项未执行，PIN 保留并释放操作锁；不是原 owner 算法或游戏验收。

上一实机两轮 formal 操作量按同一序列推导：旧操作锁四 API 共 21216 次，新结构等工作量 5448 次，少 15768 次（74.3%）。这里只是内核调用数推导；没有重跑旧测试或游戏，也不是净 CPU/FPS 结果。完整 proof 的 173342720 字节读取保持。

遥测附带评估：主控原本仅约 1Hz 读取两份小 lane JSON；多余项是 monitoring 回读刚提交的约 3KB 聚合 JSON。以后可由新版本 `_Writer` 暴露成功提交的 json-safe snapshot 供 RateConsumer 直接消费，保持实际提交的 sequence/time/UUID 和失败语义，省每秒一次文件回读/解析。它不读引擎，收益小于本轮批锁；本组件没有改遥测。
