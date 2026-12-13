# Owned AI worker binary transport — 2026-10-24

## 接入

本组件只改控制器与计算 worker 之间的通信。搜索算法、owned graph、原生 owner 的采用/输出/释放合同保持原实现。没有访问 BF2 进程或游戏文件。

```python
Service(local_worker_exe, graph, threads, generation, clock)
Service(cluster_worker_exe, graph, threads, generation, clock)
```

`Service`、`Clock` 来自本目录 `service.py`。程序路径分别使用本目录 `local_worker.exe` / `cluster_worker.exe`。`submit(batch_id, jobs)`、`drain()`、`finish()` 与旧 API 相同；`abort()` 可中止不再可信的计算 worker；`metrics()` 提供通信计数与 Python 编解码时间。

`drain()` 返回原有 `dict(result=..., received=...)`，`result` 及每个答案的字段保持兼容。request/config/xyz 的回显从已提交值的私有副本恢复，并在二进制回复逐项核对 request_id/generation，避免重复传输。cluster `nodes`、`node_words` 的重复信息也在 Python 重建；计算所得 g/f/depth、路径、incoming 及完整读集实际由 worker 返回。没有移除原生提交前的校验。

`qualification.py` 的 `identity()` 和 `require_validation()` 可由主控以独立模块名 import。后者只读当前 `VALIDATION_CURRENT.json`，核对当前执行文件及已通过的回放/边界回执，不重新运行测试。

## 通信与生命周期

- 所有帧为 little-endian `uint32 length` 加 payload，最大 64 MiB；输入保持原 `JOB2` / `CLJB` value-only 请求。
- 响应使用 `RDY1`、`RES1`、`BYE1`，没有 JSON 格式化或解析。数值直接传输二进制浮点/整数；字符串为 uint16 长度加 ASCII；向量为 uint32 数量加数据。
- `RDY1` 绑定 lane、实际线程数和 graph generation。每个 `RES1` 绑定 lane、batch、graph generation、线程数，按提交顺序核对 request_id 与 request generation。未知/重复批次、错代次、截断及多余字节直接报错。
- 有界输入队列为 32 帧，pending 上限 64 批；队列满时 `submit` 返回 False。写线程仅合并已经排队的帧，不等待凑批、不人为增加首项延迟。
- `finish` 将 QUIT 排在已排队工作之后；worker 完成所有批次再回 BYE，并带已完成批数。主控必须核实全部提交已完成及 BYE，然后确认子进程退出、线程结束和管道关闭。finish 后仍可 drain 结果。
- worker 提前结束、坏 READY/回复、无 QUIT/半帧输入均显式失败。没有回退到本地计算、吞错或替换搜索策略。

## 当前定向验证

最终回执：`fixture-results/1792773034500841800/RESULT.json`，绑定 10 项当前执行文件身份。

- 最新三轮实机保存请求共 2336 份离线 native worker 回放；除新的 finished 时间外，完整答案逐字段与保存结果相同。
- 同等答案数据下，二进制响应字节约为 JSON 的 local 26.82%、cluster 49.69%。计数包含二进制 READY/BYE；这只是字节大小比较，不是实机延迟、CPU 或 FPS 收益。
- 人工 cluster 图真实计算并解码 512 节点路径，支持主控后续 cluster 512 节点候选。
- 错命令、截断头/体、超长帧、无 QUIT、READY 代次不符、worker 被结束、坏回复身份/长度均被拒绝。
- 两 lane 各空批加 8 个未 drain 请求直接 finish，9 批完整 ACK，结果随后可 drain；所有线程、进程和管道结束。

本组件尚需在主控的新联合人工宿主中验证，再由一次用户实机联合测试确认。这里的保存实机请求回放属于离线检查，不是本组件已接入实机。

## 构建

运行本目录 `build.cmd`，使用现有 MSVC x86 `/O2 /W4 /WX /fp:strict /LARGEADDRESSAWARE`。两个 wrapper include 旧 worker 源码并重命名旧 `main` / `emit`，不修改旧候选；独立二进制 main 复用其 Graph / Job / solve / Pool。
