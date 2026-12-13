# local worker 线程内准备数值节点

2026-10-24。独立新组件，基于已实机的 `ai-worker-local-terminal-20261024` 搜索/negative_goal和 `ai-native-plan-20261024/native_plan.cpp` 数值准备。未改旧候选、游戏或冻结DLL。

## 迁移的计算

此前worker返回polygon路径/portal steps后，publisher线程调用native_plan.dll重建门户中点、距离/坡度成本、逐步binary32 g/f落点及44B私有链。现在这段准备在worker线程池的每个job中执行，finished_tsc在准备完成后采样；host不再调用native_plan.dll，也不在live build_plan中重算门户、距离、坡度或累计成本。

这是真实的 **host数值准备→worker线程** 迁移，没有新增被跳过的游戏AI内核类别。local/cluster游戏owner的提交/取消/输出/释放仍原实现；成功搜索策略也未改成native双层frontier精确克隆。没有净CPU或FPS结论。

`prepared_core.hpp` 保留原native-plan算法的运算顺序和float存储点，只改为worker内命名空间函数；worker一次owned图初始化，job只读共享geometry，结果数组每job独立。数值中间表达式仍为binary64模型，不宣称原生x87逐位等价。

## 接入点

```python
Service = service.Service
worker_exe = component / 'local_worker.exe'
plan_module = component / 'plan.py'

# 现有Publisher接口不变：
plan = plan_module.build_plan(request, answer, geometry, nodes_base, graph_generation)
plan_module.validation_spans(plan)
plan_module.metrics()
plan_module.close(geometries)
```

runtime需同时替换local Service、worker和publisher.plan_module，成功mailbox的 `_PLAN_HELPER` 也指向本plan。只换worker或只换Service会因RES3版本不符拒绝，不能静默兼容回退。cluster的Service/worker不受本组件替换。

新 plan 仍核request echo、地图generation/descriptor、配置集合、simple chain、合法拓扑、ready端点材料/成本、节点有限值及结果cost容差；最终游戏owner的全部既有校验继续开。新host只把规范节点展开/重定位为当前slot的整数指针，不接管live地址生成权。zero/reserved、parent/previous、polygon、depth、首节点XYZ都要符合规范。

1..201个成功节点可准备；root publisher现有下限2保持。202以上仍返回found路径和 `prepared_status=path_capacity`、空数值准备，不截断、不伪造成功包。negative_goal仍原严格证书，无路径、无数值节点；不能因本组件出现prepared字段扩大其它失败采用。

## JOB2 / RES3

输入JOB2、READY/BYE及submit/drain/finish/metrics接口保持；结果版本为 **RES3 / binary-prepared-v3**，已有RES1 local字段后每job追加：

1. u16长度ASCII `prepared_status`，通常ready/not_found/path_capacity；
2. u32数值DWORD数，最多201×5；
3. 每节点5个原始DWORD：g、f、X、Y、Z。

新增跨进程数值体每节点20B。零DWORD、重复polygon、depth、规范parent/previous从已有path确定，host作整数展开为canonical44B，基址固定0x10000。随后plan将parent/previous重定位到任意合法slot，并保留全部数值bits。worker没有收到游戏指针/slot地址。

Service答案字段：`prepared_status`、`prepared_base=0x10000`、`prepared_node_count`、`prepared_node_bytes_hex`（展开后canonical44B）、`prepared_numeric_wire_bytes`。JSON中的完整hex是测试/诊断表示，不是worker实际wire格式。

此表示比直接传新增完整44B节点的准备体少54.5%，**整体回复仍比旧RES1增大**。对26份同一保存请求，实际进程管道累计回复（含READY/RESULT/BYE及长度头）为旧RES1 **16356B**、新RES3 **34270B**，增加 **17914B / 109.53%**；请求字节均1908B。新增数值体17620B，相当于完整节点38764B；其它294B为每job状态/计数字段。不能只报20vs44而声称总通信变少。

## Debug oracle 与runtime分离

live `build_plan`没有数值重算或native_plan.dll依赖。完整Python数值oracle在独立 `debug_oracle.py`，只由明确离线/debug调用导入：

```python
plan_module.validate_current(plan, current_echo, geometry, graph_generation,
    canceled=False, retired=False, debug_recompute=True)
```

默认不传 `debug_recompute=True` 会明确报错，防止接线无意将计算移回host。测试阶段最终游戏输入/节点/提交校验继续开；如需独立检查worker数值，采集结束后用上述oracle验证存储计划，避免在live publisher每请求重复整段数值准备。关闭Debug不能一并删请求绑定、GEN/slot/owner或决定终态有效性的当前输入guard。

## 定向检查与边界

`qualification.require_validation()` 绑定11项执行/源码身份，含debug_oracle；最新receipt取 `fixture-results/*/RESULT.json`。`build.cmd`构建x86 LAA、/fp:strict worker；`test_prepared.py`不访问游戏。

- 最新真实保存输入26份：24成功（2..137节点、长度分层采样）和2 negative_goal。搜索status/path/steps/cost/计数与保存结果、独立旧RES1 worker一致。
- 24成功×3基址=72份，重定位后的全部计划数据（仅scope/limitations明确改变说明）、节点字节、validation spans与旧host native plan相等。
- 15项定向边界：坡度/flag、大小坐标尺度、负start、region、真实alternate终点、4线程60独立job、损坏prepared节点及重定位地址拒绝。
- 201链准备并与旧host完全一致；202链明确不准备。负goal保持原证书，无prepared数值。
- host `native_build_ns=0`；显式离线debug oracle通过且隐式调用拒绝。没有重跑整个旧人工/实机矩阵。

这些验证支持新组件接联合候选；尚不是本组件的新游戏、性能或长局验收。算法数值准备离开publisher后，host的context/读集建立及引擎对象RPM仍存在，不能称host已零计算/零远程读。
