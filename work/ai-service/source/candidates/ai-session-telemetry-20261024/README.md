# Live session telemetry：本轮独立结构组件

`session_telemetry.py` 仅用标准库，供 `ai-joint-structured-20261024` 接线。复用 `tools/delivery/ai_telemetry.py` 的 camelCase 累计字段；**`sourceKind=reference-live`** 是本轮新增种类，明确区别于历史离线 `reference-postrun`，也不宣称修改器 `product-live` 已完成。

本组件不导入 reader、payload、mailbox、oracle，不读取引擎，不排空 worker、不启动线程或进程。lane 在原控制循环内以 **1Hz** 提供已有本地计数；factory 只有到采样时才执行。主控独占 session 状态，聚合器只读两份各不超过64KiB的小文件。单写者临时文件＋`os.replace` 发布；Windows 临时打开/替换失败显式返回错误或标记 `unreadable`，不把它当作正常快照。

## 固定 API

```python
from session_telemetry import LaneTelemetry, SessionTelemetry, sample_workers

# 每lane进程一个实例；directory、nonce必须与supervisor完全一致。
lane_stats = LaneTelemetry(session/'telemetry', pid=pid,
    creation_ticks=creation_ticks, nonce=session.name, lane='local')

# 原循环中调用；下面factory只复制本地累计值。不要调用summary/oracle、
# 扫requests/proofs、读取引擎或为了监测额外调用publisher.harvest()/service.drain()。
def live_stats():
    return dict(
        counters=dict(requestsObserved=len(tracker.requests),
            dispatched=tracker.counters['dispatched'],
            replies=tracker.counters['replies'],
            published=publisher.counters['published'],
            successAdopted=publisher.counters['adopted'],
            successOutput=publisher.counters['output_verified'],
            # 新累计只能在现有已验证harvest分支按真实decoded字段更新。
            successReleased=publisher.counters['released'],
            successfulNodes=publisher.counters['adopted_nodes'],
            terminalAdopted=publisher.counters['terminal_adopted'],
            terminalConsumed=publisher.counters['terminal_consumed'],
            terminalReleased=publisher.counters['terminal_released'],
            publishedAwaitingProof=len(publisher.slots),
            slotReuses=sum(max(0,n-1) for n in publisher.per_slot.values())),
        workers=sample_workers(services.values()),
        rejections=dict(publisher.rejections),
        missedRingEvents=reader_state.get('logical_missed', reader_state.get('missed')),
        transport={}, cleanupConfirmed=None)

result = lane_stats.emit_due(live_stats)
# force只用于启动/最终排空后的最后快照，不应对每次循环强制写。
final_result = lane_stats.emit_due(live_stats, force=True)
```

`sample_workers()` 只读取现有 `ready_value`、`metrics()`、`process.poll()`，最多两个Service/每lane实际总线程≤2；不消费回复。`workerPendingBatches` 若未显式提供，取该真实 transport 数量，不用reply数量推断。瞬间跨字段不是事务；不作为校验证书。

local现有publisher缺少成功释放/节点在线累计，接线需在**现有原proof验证成功**处按 `release_count` 和 `plan.node_count` 增加，不从slot清空猜测。cluster在已核 `d` proof追加位置增量维护成功采用/输出/释放/节点、失败终态三项及拒绝原因；不能每秒重新扫整个proof历史。四个线程是计算worker实际READY线程合计，不计监控/管道线程。

未提供的counter用 `null`，不会补成0；累计counter同session不可回退，在途数量允许下降。新地图必须新nonce/新实例。传输字段只复制已有计数，分开publisher共享I/O和其它引擎RPM；不要宣称全系统零RPM。64位creation/单调时间用字符串，超过2^53的计数也导出字符串。

```python
# supervisor的run.execute创建后、启动lane前。
stats = SessionTelemetry(out/'telemetry', pid=config['pid'],
    creation_ticks=config['creation_ticks'], nonce=out.name, configured_threads=4)
stats.transition('preparing', reason='lane_preparation_started')
# until()和主循环中；每秒最多聚合一次。
stats.emit_due()
# 两个真实JOINT_START均读到之后。
stats.transition('running', reason='both_joint_start_received')
# 共同结束/用户STOP/异常发出协同停止时。
stats.transition('stopping', reason='cooperative_stop_requested')
# 原退出/恢复逻辑完成后，使用真实文件，不用猜测。
stats.finalize(error=None, reason='workers_exited_and_cleanup_confirmed',
    worker_exit={lane: read(out/lane/'WORKER_EXIT.json') for lane in ('local','cluster')},
    cleanup_confirmed={'local': actual_local_cleanup, 'cluster': actual_cluster_cleanup})
```

异常时 `error` 传入真实异常文字；仍须经过原协同停止，遥测不执行恢复。`finalize()` 有缺失/nonzero worker退出或未确认cleanup时保持`error`；`live=0` 必须由真实 `WORKER_EXIT` 的PID/exit_codes确认。`stopped`不能直接transition绕过。若stage已error，后续finalize可补真实收尾事实，但不会改成成功。

## 状态与读取语义

- 联合文件：`telemetry/AI_TELEMETRY.json`；lane文件：`local.json` / `cluster.json`。lane没有session状态写入权。
- 阶段：`preparing → running → stopping → stopped`，任意活动阶段可进`error`；停止中不得回到running，终态不能复用旧session。
- `stateHistory` 最多32条显式状态/reason变化，保留monotonic timestamp。周期采样不追加，最终文件可以证明曾经过running/stopping。
- lane PID、creation、nonce不匹配或文件丢失/损坏/超过2.5秒不更新时，`sampleStatus`给出原因、`snapshotComplete=false`、`telemetryHealth=incomplete`、未知数量及workerLive为null。**session状态不因lane的阶段/计数而反向改变**，UI必须同时显示health，不能把incomplete显示为健康运行。
- 最终已结束文件可读取最后一份lane累计值；主控结束前要让lane强制发布排空后的最终值。文件年龄不再等同于活跃服务失联。
- `PublishResult(written=False,error=None)`为未到1Hz；`error`有值/`last_error`有值为真实落盘失败，不要吞为成功。坏调用/回退counter/过大快照抛`ValueError`，便于开发时暴露接线错误。
- `validationMode`本轮仅`qualified-full`。普通/debug校验分层未实现，不允许通过该监测参数伪造关闭校验。

## 有依据的定向测试

`test_session_telemetry.py` 使用临时目录和人工Service，无游戏操作。覆盖factory 1Hz门、真实字段/worker状态、不drain、缺失/陈旧/PID与creation与nonce错配、未知不补0、累计回退、64KiB上限、失败写保留上一完整文件、并发原子读取、真实退出/恢复门、非法转换、history上限和四线程限制。它是组件单测；联合人工宿主与游戏采样由主集成候选另验，不能据此声称常驻/切图或性能收益。

```powershell
python -X utf8 -B test_session_telemetry.py
```
