# 唯一 session 身份与 live 速率接收组件

独立组件，供 `ai-joint-snapshot-20261024` 接入；不修改已通过实机的 `ai-joint-structured-20261024`。不读文件、引擎或进程，不启动worker，不改变`sys.path`。身份由主控创建，lane只消费；速率接收者只处理调用者提供的小型JSON对象。

## 固定 API 与接入点

```python
new_run_id() -> str
create_session_identity(pid, creation_ticks, *, run_id=None) -> dict
session_nonce(config) -> str
RateConsumer(*, stale_seconds=2.5, clock_ns=time.monotonic_ns,
             future_tolerance_seconds=0.001, retired_capacity=64)
RateConsumer.accept(snapshot) -> dict
```

`create_session_identity()` 返回 `run_id` / `session_nonce` / `session_id`。run ID为UUID hex，session nonce为`<run UUID>-<本session UUID>`；sessionId还绑定PID和creation。不会使用`round-1`、地图名字或地址作为唯一性来源。

建议按本地adapter精确文件、私有模块名加载；不要把组件目录加到全局模块搜索路径。`qualification.py`是组件自己的gate，不能用裸`from qualification`加载为联合功能gate。

1. **lifecycle外层run创建时**生成一个`run_id = new_run_id()`，每轮config带同一run_id。外层不同run生成不同UUID。
2. **run.execute写SESSION之前**每次创建新的session身份，覆盖任何继承的旧session字段：

   ```python
   config = dict(config)
   config.update(create_session_identity(config['pid'], config['creation_ticks'],
                                         run_id=config.get('run_id')))
   nonce = session_nonce(config)
   save(out/'SESSION.json', config)
   stats = SessionTelemetry(out/'telemetry', pid=config['pid'],
       creation_ticks=config['creation_ticks'], nonce=nonce, configured_threads=4)
   ```

   若上层未提供run_id，也只由主控在此创建；单独run/fixture照样可用。restart每次调用必须新建session，不能仅复用上轮SESSION。
3. **lane读SESSION之后**用同一`session_nonce(config)`构造LaneTelemetry。该函数只验证并返回已有nonce，缺少字段/旧round-only值/与PID或creation不符直接报错，lane绝不另造UUID或回退。
4. **telemetry_review**比较`monitor.sessionId == config['session_id']`，并先对SESSION调用`session_nonce(config)`。保留lane身份、真实worker退出与cleanup检查，删除旧的`f'{pid}-{creation}-{session.name}'`推导。
5. **监测接收端**对新发布的aggregate快照调用同一个RateConsumer实例。换session不重建接收器，以便拒绝前一会话迟到；跨独立run/进程变化会自动清基线。正常写出新的aggregate后再消费，避免把重复轮询同一文件的`out_of_order_sequence`误当worker故障。

## 接收与输出

输入沿用聚合schema：`schemaVersion=1`、`sourceKind=reference-live/product-live`、`sessionId/process/sequence/monotonicNs/snapshotComplete/lanes/transport`。本组件不生成或升级`product-live`，也不把`reference-postrun`冒充live。

`accept()`返回：

- `accepted/reason/error`：拒绝不推进身份、序列或速率基线。坏snapshot返回可见原因；constructor坏配置才抛错。
- 接收成功时带`sessionId/process/sequence/sampleAgeSeconds`。
- `baselineReset/resetReason/intervalSeconds`，以及`ratesPerSecond[local|cluster][field]`和`transportRatesPerSecond[local|cluster][field]`。
- 首样本、身份变化、不完整快照后的首完整样本、合法零间隔状态更新都不给虚构速率。未知累计值为null，不补0。

只给累计事件/节点/字节计数求差率，不给`publishedAwaitingProof`和`workerPendingBatches`这类当前在途数量算速率。不从成功率/worker线程数推导AI迁出比例、CPU节省或FPS；派发/回复/采用/输出/释放仍各自独立。超过2^53的十进制字符串按Python整数先求差，避免丢掉小增量。

## 关键边界

- 按sessionId＋PID＋creation绑定；同一PID被复用也换基线。最近64个退休绑定有界保存，旧会话迟到不能切回旧基线；跨绑定样本时间倒退也拒绝。
- seq重复/下降、单调时间倒退、超过2.5秒旧样本、明显未来时间、同session累计值下降均拒绝；拒绝不污染随后合法样本。
- **相同monotonicNs、seq升高合法**，适用于forced `running→stopping→stopped`同tick。接收状态更新，`resetReason=same_timestamp`且速率/间隔为null，不除0。新session同tick同样可接收并清基线。
- snapshot不完整时仍可接收状态事实，但不建立速率；下次完整样本重新建立基线。接收器没有超时回退或游戏写入。
- 所有monotonicNs必须来自同一主机的单调时钟。接收器用`time.monotonic_ns`，与原SessionTelemetry的`time.monotonic()`浮点换算同源；不是网络跨主机时钟协议。
- stopped快照之后也会陈旧。若UI展示已存结果，应明确最后记录/离线状态，不能无限重复消费旧文件当成当前live进度。

## 定向验证

`test_session_identity.py`共15项通过；`VALIDATION.json`保留真实测试回执，`qualification.require_validation()`只读回执并核三份源身份，不自动重跑。覆盖：80次同round显示名的独立run/restart身份、lane无UUID生成、篡改/旧nonce拒绝、跨run与PID/creation变化重置、退休会话迟到、时间与序列顺序、陈旧/未来样本、同tick最终状态、未知/不完整、累计回退、uint64精确差、postrun拒绝、有界退休记忆。

这是纯组件测试；联合人工宿主、实际监测接线与新实机由新联合候选另行验证，不改变旧91项已实机来源。
