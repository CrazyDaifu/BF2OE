# 冻结准备成本 descriptor

本目录是既有 `ai-owned-astar-20261023/snapshot.cpp` 的独立候选副本。保留冻结目标线程、复制owned地图、恢复线程后再校验/写盘的顺序，仅把capture本来已经读取的成本vector begin/end/cap和逐项record pointers保存到 `SNAPSHOT.json` 每map的 `owned_cost_descriptor`。不增加成本RPM，不改地图或游戏文件，不在worker中保留活数组引用。

原 `BF2NAV_OWNED_V1`、六数组和costs文件保持；新增descriptor schema为 `BF2_OWNED_COST_V1`，含 `object/begin/end/capacity/record_pointers`。它只表示准备时结构，地址重配后需要新准备，不是live pin、每请求fresh数据或完整内容epoch。

local新适用域与host/owner一致：成本count1..64，object/vector/record地址DWORD对齐且在PE32范围，vector长度精确对应count。capacity仍保留旧snapshot的1MiB预留界限。保留ordered重复pointer，不排序不去重。`owned_bytes`现在同时计入保存的pointer数组与cost值；新增 `snapshot_read_calls/snapshot_read_requested_bytes` 是实际RPM请求量。

编译 `build_snapshot.cmd`，运行CLI仍为 `snapshot.exe --snapshot PID creation_ticks spec.bin out`。必须使用用户已经授权的准备流程，不把它当游戏运行时每请求工具。新host `plan.py`会要求该descriptor，缺失直接拒绝。

纯门 `qualification.require_validation()`；回执 `fixture-results/1792808034375827700/RESULT.json`。新自有x86目标5项检查通过：正常输出、重复ordered pointer、未对齐record、错误vector end、未对齐object；成功和拒绝后目标heartbeat均继续，线程恢复。正常实际18RPM/412B，读形状为tree1＋数组6＋cost object1＋vector1＋records9，descriptor输出额外读0；保留值/指针后owned_bytes240B。不是新游戏或FPS验收。
