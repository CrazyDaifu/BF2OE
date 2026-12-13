# Cluster disabled-goal certificate worker

本候选由 `ai-worker-overlay-20261024` 的最小执行文件集复制，旧目录未改。仍使用owned几何与每job独立enabled覆盖层、CLJ2/RES2、revision echo和原Service生命周期。只在合法ID、有限XYZ检查之后新增：

```text
start != goal && enabled_overlay[goal] == 0 -> status = disabled_goal
```

该证书不执行搜索，`expansions/counter/updates/reopens=0`，path/nodes为空，读集精确为：

```json
{"clusters": [], "portals": [], "weights": [], "enabled": ["goal ID"]}
```

依据为本项目既有 exact-V022-E896 STATIC `D9BC0` 邻居过滤：目标cluster的 `+0xE` 为0时不产生可进入该目标的候选。见 `research/ai-heavy-compute-20261021/CLUSTER_GRAPH_INPUT_CONTRACT.md` 和对应原字excerpt `D9BF0..D9C25`。这不依赖外部模型的全局最小frontier、double/x87差异或全图穷举。

## 边界

- `start == goal` 保留原found处理，即使该cluster已禁用；不读取enabled。
- 起点禁用不构成此失败证书，可以向启用的目标离开。
- 非法ID、非有限XYZ先返回原状态，不误归为disabled_goal。
- 其它 `disconnected/iteration_limit/depth_limit` 保持各自状态，不升级为原生失败。
- 非终态搜索也会实际读取goal enabled作为快速判据，因此它的enabled读集中可新增goal；采用时必须验证该真实读集。
- worker仅返回owned输入下的证书。原owner提交仍须核实同请求/代际、manager/graph/端点身份、当前goal仍禁用、原始raw状态与未推进条件。此组件自身不写游戏对象，也不决定raw3消费者/释放过程。
- request `input_revision` 不是完整地图epoch。运行时goal重启用应由owner拒绝旧证书、采新overlay并重算。

## 构建与接线

`build.cmd` 使用MSVC x86、`/fp:strict /LARGEADDRESSAWARE`。接线保持：

```python
worker = Service(cluster_worker_exe, owned_graph_file, threads, graph_generation, clock)
worker.submit(batch_id, jobs)
worker.drain()
worker.finish()
```

local仍使用既有local worker。新组件的pure qualification入口为 `qualification.require_validation()`，只读已有回执，不重建、不重放、不附加游戏。当前身份覆盖源、exe、Service、二进制表示、定向测试和构建命令；`VALIDATION_CURRENT.json` 指向相应短回执。

## 已执行的定向验证

`fixture-results/1792786319126128600/RESULT.json`：

| 检查 | 结果 |
|---|---|
| 实机保存request813，1112→1051，goal.enabled=0 | disabled_goal、0扩展、只读goal enabled |
| 同一owned图和请求，仅goal启用 | found、23扩展、12节点，路径与旧worker反事实重放相同 |
| 起终点相同且禁用 | found、0扩展、单节点、空读集 |
| 起点禁用、目标启用 | found |
| 非法ID／XYZ、其它disconnected、iteration/depth limit | 保留各自状态 |
| 常驻4线程、60个同批独立overlay | found/disconnected/disabled_goal逐项符合，互不污染 |
| submit后修改调用者输入 | 排队job保持原owned副本和revision |
| 人工图与实际保存图 | 原文件字节未改，worker退出0 |
| 可执行文件 | i386、PE32、LAA |

这些是原生worker离线和人工验证；不代表本候选已通过游戏终态提交/清理，也不代表CPU或FPS收益。
