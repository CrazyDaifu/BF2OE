# 共享发布脏页复制候选

本组件只减少 publisher 向既有共享槽写入的本地内存复制。每次 harvest 仍从映射新读完整 65536 字节，返回的 proof 和落盘格式保持完整；没有按猜测布局省略 header、checkstream、nodes、ORS1、终态或未知尾区。目标 owner、采用前门和 full 测试校验均不改。它不减少引擎 RPM，也不代表游戏性能结论。

## 接线

`publisher_connection.Connection(allocation, out, *, exe=None, variant=26|29)`；`call`、`call_many`、`finish`、`abort_transport` 与原共享 Connection 兼容。`exe` 仅为调用兼容参数，不启动 publisher 子进程。根集成应精确加载本目录模块，两 lane 共用该 wrapper，并保持现有运行会话/停止协议。

`protocol=PWB2`、`transport=shared-memory-v1` 保留，新增 `copy_policy=dirty-page-v1-full-proof`。native 导出 `shared_operation_slices`；`shared_load32/shared_store32` 及映射 ABI 不变。x64 DLL 与 x86 目标各自映射同一对象，地址可以不同。

## 允许复用 shadow 的合同

- 每个 mapping 只有一个 publisher 持独占 lease；原 owner 在 EMPTY(0) 时不写槽内容。
- shadow 仅来自本 Connection 成功 harvest 的完整实际 proof，本地副本只把 state 调整为 recycle 后的 0。实际 proof 不被改写。
- 发布时仍逐次新读 mapping 身份、控制、PIN、state/resource，另将 live `[4,0x100)` 与 shadow 比较；cookie 或这段 header 变化使 shadow 失效，本次全写。
- cold、未知或被丢弃的 shadow 均全写。可信 shadow 按 16 个 4KiB 页与完整新 packet 比较，只写变化页；第 0 页排除独立 state DWORD。WRITING(1) 和 READY(2) 的发布次序保持。
- 语义拒绝、STOP、DONE、transport 错误和关闭均清除 shadow；新 Connection 不继承前一会话。

header 门不能发现任意违反独占/EMPTY 无写者合同的外部未知尾区改写；本候选不声称有此能力。不能用于 owner 会在 EMPTY 后继续写槽的其他协议。

## 计数与失败

`publish_payload_bytes` 是已完成的本地 memcpy 范围，`publish_payload_requested_bytes` 是尝试范围；`full_proof_read_bytes/requested_bytes` 对应完整 proof。`shared_*` 包括控制/state，不能再与上述 payload 相加。这些是本地共享映射访问，不是 RPM、WPM、管道或网络字节。

`publish_copied_pages`、`publish_compared_pages`、`publish_full_count`、`publish_sparse_count`、`shadow_hits/header_rejections` 可观察策略。比较 shadow 本身仍需读取普通 host 内存，减少目标映射写入不等于减少所有 CPU 工作。

本地映射 memcpy 遇 AV/IN_PAGE/GUARD 时返回故障，当前范围可能已复制一部分，`copy_fault_bytes_unknown=true`，不把尝试字节伪报为成功字节。发布故障保留 WRITING、不发 READY；harvest 故障不回收 retired 槽，不返回半份 proof。Connection 随即 broken，保留 PIN，由原独立恢复流程处理，不重试/回退/清除未知状态。

## 当前定向资格

纯 gate：`qualification.require_validation()`，只读当前八项执行/fixture 身份、`VALIDATION_CURRENT.json` 及其小回执。构建入口 `build.cmd`、`build_fixture.cmd`；新测试体 `test_slices.py` 需读取其中指定的四组已有实机 packet/proof 原件，不等于纯 gate。

通过回执：`fixture-results/1792805154983169700/RESULT.json`。真实自有 x86 高地址 mapping + x64 publisher，variant26/29 分别 12/11 项边界，另真实 host-view NOACCESS 写/读故障两项；不是原 owner 算法执行或新游戏验收。

四组保存实机同槽前 proof → 新 packet 已实际发布到 x86 mapping，全部 65536 字节与全写目标相同，full proof 全字节相同：

| 请求对 | 类型 | 变化页数 | 本地 packet 写字节 | 原全写字节 |
|---|---|---:|---:|---:|
| 13 → 99 | found → found | 2 | 8188 | 65532 |
| 1551 → 1675 | negative_goal → found | 3 | 12284 | 65532 |
| 1423 → 1551 | found → negative_goal | 5 | 20476 | 65532 |
| 6055 → 6103 | found → found，原路径164节点 | 12 | 49148 | 65532 |

另覆盖 cold 脏槽、所有页变化与未知尾区清除、cookie/header/nonce 变化、独占 lease、顺序语义拒绝、无效 batch 零执行、STOP/DONE/PIN、新会话 cold，以及局部写/完整读故障。四组是代表性样本，不是整局缩减比例；没有重跑旧 pack/oracle 或游戏。
