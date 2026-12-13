# Per-request cluster enabled overlay worker

仅供新的cluster refresh候选使用，不修改旧worker或local路径。几何、门户、成本和搜索策略沿用已有owned模型；每个job额外携带独立enabled向量，禁止修改共享Graph以套用请求状态。

## API

```python
from service import Service, Clock
worker = Service(cluster_worker_exe, owned_graph_file, threads, graph_generation, clock)
worker.submit(batch_id, jobs)
worker.drain()
worker.finish()
worker.metrics()
```

构造及公开生命周期API沿旧Service。**local继续使用 `ai-worker-transport-20261024/service.py` 和旧local_worker.exe**，本模块显式拒绝local可执行文件。

每个cluster请求必须增加：

```python
input_revision: int  # 1..0xffffffff
enabled_overlay: list[int]  # 每项严格为0/1，长度必须等于graph.clusters.size()
```

bool、bytes、缺字段、长度不匹配、0或溢出revision都拒绝，不补默认overlay或回退旧Graph.enabled。提交后复制owned输入，调用者修改原list不能改变已排队job。Pool只共享const Graph；Job拥有自己的vector，solve不复制Graph，也不额外复制整个Job。

回复保留原字段，新增 `input_revision` echo及 `read_indices.enabled`；不重复回显整条overlay。读集记录所有实际执行到enabled判断的目标cluster，包括值0的被关闭边和在parent短路判断前已读的目标。非法destination在判断enabled之前被过滤，不记enabled读集。`read_indices.clusters`继续只代表实际结构读取，不能据此推断enabled读取。

revision只是该次owned输入的身份，**不是已闭合的全地图epoch**。生产/更新overlay、绑定请求、提交时按当前原生语义核enabled由新的owner/mailbox接线负责。

## Wire

- 继续使用长度前缀、RDY1/lane2、BYE1和原QUIT排空合同。
- 请求tag只接受 **CLJ2**：24B batch头；每job为原60B字段 + u32 revision + u32 enabled_count + count个raw u8，worker要求count等于图cluster数，每byte为0/1且严格无尾字节。
- 结果tag只接受 **RES2**：原result头不变；每条rid/generation后加u32 revision；原三项readset后加enabled readset。g/f/depth、path等原字段保持原表示。
- CLJB/RES1不混用；新Service核回复revision、读集边界、batch和请求代次。metrics transport为`binary-overlay-v2`。
- 64MiB frame、32帧输入队列、64 pending批上限及QUIT/BYE收尾复用原Service实现。

## 本次短验证

回执见 `VALIDATION_CURRENT.json`：同一常驻图文件enabled故意全0，四线程依次请求overlay1→0→1得到found/disconnected/found；36个同批不同overlay互不污染，submit后修改调用者list不影响结果。测试enabled读集包含关闭边及原表达式短路顺序。

原生wire拒绝旧tag、revision0、count0/错长、非法byte2、截断及多余尾字节；Python拒绝无效list/revision、旧RES1和错误revision echo。没有重跑旧数千请求矩阵，没有新游戏附加或性能结论。

`build.cmd`使用MSVC x86 `/fp:strict /LARGEADDRESSAWARE`；`qualification.require_validation()`仅读现有短回执。root需与 `ai-cluster-refresh-20261024` 的生产/typed-check/重派候选一起做接线验证。
