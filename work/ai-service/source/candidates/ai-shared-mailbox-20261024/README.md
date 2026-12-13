# Shared formal buffer access

新组件，不修改已测候选。用于目标AIDLL桥已创建的Windows命名共享映射；不会自行创建缺失映射。当前人工测试没有附加游戏。

## ABI

映射总长 `0x491000`：4KiB descriptor prefix，其后完整 `0x490000` formal buffer。原payload内部偏移不变。目标 `allocation_base=target_view+0x1000`，外部view可以在不同VA，绝不能把目标指针直接作为host指针使用。

descriptor为64字节、little endian，Python `<8s10I2Q`、C `pack(4)`：

| 偏移 | 字段 |
|---:|---|
| 00 | magic[8] = BF2SHM01 |
| 08 | u32 version = 1 |
| 0C | u32 ready，初始化最后原子置1，排空销毁前置0 |
| 10 | u32 pid |
| 14 | u32 lane，local=1/cluster=2 |
| 18 | u32 variant，26/29 |
| 1C | u32 formal_size = 0x490000 |
| 20 | u32 target_base |
| 24 | u32 mapping_offset = 0x1000 |
| 28 | u32 mapping_size = 0x491000 |
| 2C | u32 reserved = 0 |
| 30 | u64 creation_ticks |
| 38 | u64 session_nonce，非零 |

metadata包含原 `pid/creation_ticks/allocation_base`，并补充 `variant/mapping_name/mapping_size/mapping_offset/mapping_nonce`。名称由creator提供，调用者核descriptor身份，不凭名称猜版本。metadata文件应完整写好后原子发布。

## Python reader

```python
reader = SharedProcessReader(backing_reader, allocation=None,
    allocation_path=out/'capture'/'ALLOCATED.json', close_backing=False)
```

支持原 `read/alive/close`、context manager及creation_ticks；其他属性委托backing。给allocation立即attach，给allocation_path则首次文件出现时attach。只有formal范围内读取转换为本地shared copy；引擎对象、几何、material和cost等formal范围外读取仍交原ProcessReader。跨范围读取拒绝，不静默拆分或fallback。

保留原owner进程退出监测。`alive()`会检查目标process handle；映射read检查ready。异常退出留下的外部view可能继续保存旧数据，不能凭映射仍存在认定游戏存活。

## Publisher

```python
connection = Connection(allocation, out, exe=None, variant=26)
```

`call/call_many/finish/abort_transport`及ordered partial outcome形状保留，逻辑protocol仍PWB2，transport为`shared-memory-v1`。**没有publisher子进程**，`process=None`，接线时跳过原publisher PID CPU计数。

每operation仍使用原`Local\BF2AIJoint_{pid}_{ticks}` mutex；Connection持有原PublisherLease named mutex直到finish/abort。额外进程内lease登记防止Windows同线程递归mutex放行第二Connection。接口与named mutex保持同一线程使用。

一次DLL调用执行原native publish/recycle/STOP/DONE：验证descriptor和formal头、现场control门、槽状态与cookie/resource、完整65532B packet写入、完整65536B proof读取和尾部state/cookie复核；状态发布用InterlockedExchange，不删除PIN/DONE或改变取消方式。批次在第一项之前完整验证所有Python输入，语义失败仍返回前后已完成结果。abort不清PIN，独立owner恢复路径继续负责收尾。

原生读取/写入发生在本地映射。`remote_*`、sent/received和packet/proof_wire字节均为0；`packet/proof_original_bytes`是逻辑完整包量，`shared_*`是实际本地copy/字段访问量，不能把逻辑包量当IPC节省量。coverage需要按transport区分，不能再要求有proof时proof_wire必须非零。

## 本次短验证

`VALIDATION_CURRENT.json`绑定执行文件和两lane短回执：x86目标formal在高地址，x64 Python不同VA；dirty整槽/proof逐字；同批harvest→republish；成功/拒绝/成功；坏包整批零执行；STOP/PIN/DONE；错nonce拒绝；目标解除后ready清零、外部view可安全关闭。没有重跑旧完整矩阵或游戏验证。

构建：`build.cmd`生成x64 `shared_access.dll`；`build_fixture.cmd`生成x86 LAA人工creator。`qualification.require_validation()`纯读当前回执，不发现或启动进程。root需继续验证真实AIDLL桥和两路接线。
