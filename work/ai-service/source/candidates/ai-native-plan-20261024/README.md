# Owned native local plan builder

本候选把外部 host 的 local path plan 准备从 Python 转到 native，保留既有游戏内原 owner 的全部比较、提交、输出和释放合同。**没有扩大游戏 AI kernel 的接管范围，也不改游戏文件。**

## 接入

`plan.py` 保留 `load_geometry(folder,map_index=0)`、`build_plan(request,answer,geometry,nodes_base,graph_generation)`、`validate_current(...)` 和 `validation_spans(plan)` 接口；输出 schema 和完整 JSON 字段不变。

在新的 joint lane 中将 publisher 的 `plan_module`、controller 的 `plan_module` 和 `mailbox._PLAN_HELPER` 绑定到本模块。后者用于消费保序、内容寻址的只读 span 缓存。

- `metrics()` 返回本进程实际调用、native 计算纳秒、owned geometry 创建/载入、context/span 缓存计数。
- `close(geometries)` 接受 geometry 字典集合或列表，释放附着的 native owned 副本；在 publisher 退出/通信异常清理后调用。调用两次安全。几何对象销毁也会释放副本。
- `qualification.require_validation()` 要求当前五项实现身份同时匹配回放及人工边界回执。

每份 owned geometry 第一次使用时复制五份数组到 x64 DLL 的普通堆中；后续只使用这份独立数据。原数组 bytes 对象被替换、counts/pointers/identity 改变时会重建，不拿原进程 live 数组并发读。缓存不替代 mailbox 对现有原进程 path words/full costs 的检查。

DLL 完成每条边的门户中点、距离、slope cost、float32 g/f 储存和 44-byte fake node 构造。Python 仍执行 request/answer/ready/endpoint/simple-chain/sets/span 合同和 JSON 对象组装。native 错误直接拒绝，没有退回旧 Python 数值计算的路径。

返回的 contexts/cost bits/descriptor 均是独立 JSON 容器；调用者修改历史计划不污染后续构建缓存。span 缓存键包含实际输入内容，修改 plan context 后不会误用旧比较字节。

## 已执行的定向验证

- `build.cmd` 使用 VS x64 `/O2 /W4 /WX /MT /fp:strict /LD` 编译通过。
- `test_replay.py`：最新已保存实机 local 1202 份已出版计划全部 JSON 字段一致；19189 节点与原 `PACKETS.bin` 字节一致；295090 个 selected wordchecks 一致。
- `test_boundaries.py`：269 项人工输入，含 256 组 mode/flag/negative-start/alternate-goals/regions/尺度组合，以及身份、容量、非有限、blocked、owned 数组替换和返回 JSON 改动。与旧实现一致，错误均暴露。

`REPLAY_RESULT.json` 的最终离线 warm build+spans 三轮中位：旧实现 224.28ms，新实现 142.88ms（0.637 倍）。这是同一保存输入的 host 准备段耗时，**不是游戏 CPU 或 FPS 收益**。double 表达式、`std::hypot` 与 Python `math.dist` 在上述输入的 float32 节点结果一致；不能据此扩大为任意 native x87 字节等价。

本候选尚需由新的联合实机候选验证实际持续链。旧候选、冻结发行物、游戏文件和中央词典均未改。
