# Cluster 禁用终点的独立失败提交

仅新候选；不修改冻结 V022、004E 静态桥或游戏文件。外层 payload 仍是 variant29、原 8 个 SITES。保留 refresh 的 owned enabled overlay 和 typed 校验，只扩大到独立证明的 `disabled_goal` 终态；不能采用一般 `disconnected`、iteration/depth limit 或算法异常。

## 终态接口

CHECK_FORMAT=3。packet +B0 `result_kind`：0=success、1=disabled_goal；+B4 `terminal_status`：2/3；+B8 `terminal_observed_raw`、+BC `terminal_consumed`、+C0 `result_before`、+C4 `release_return_pc`。adopted/released 共用，consumed/output_count 只统计成功输出。终态 node_count/tail 为0，没有fake链。

原 owner 核同generation/TID/owner/manager/tree/graph/selector/endpoints/input revision，要求raw1/counter0、start!=goal及当前真实goal enabled==0后，仅写raw3并保存旧result指针作proof。保留原counter、OPEN/CLOSED及result，不修改原生容器。目标重新启用走reason20刷新及新revision重算。

matched release 对终态重核GEN，不清resource.result，不对scratch做成功链修正；记录原raw/result/returnPC后退休slot。仅返回点为B3488且raw3时记terminal_consumed，真实B33E0/47F90与bounded reset fixture由joint另验。采用器被移至formal+A000 helper（3903字节）；kind3通过CALL进入，避免原4KiB cave溢出。

有限STATIC判据及动态/算法等价边界见 `docs/02_validation/ai-cluster-terminal-20261024/CONTRACT.md`。这是采用时当前禁用目标的fail-fast策略，不是原生未来不能重开的承诺。

## 输入与生命周期

原 owner 的 ready 入口在 GEN 身份登记后，复制当前 cluster `+E` 的零/非零状态为 owned `0/1` 数组。worker 不读取活数组。`0x210000..0x410000` 是 128 个 `0x4000` overlay 记录；每条 64 字节头、最多 8192 个状态字节。槽号 `(ready_sequence >> 1) & 127`。超容量不截断：commit 清零并置 `HOLD_FAULT=2`，主控停止。

头为 16 个 little-endian DWORD：commit ticket、`COV1`、resource、TID、owner、manager、graph、cluster pointer、cluster count、selector、input revision、ready ticket、enabled count、schema1、tree、reserved0。ready revision 为1；刷新先清 commit，复制完成后 `XCHG` 最后发布。地址、身份、revision 由 reader 前后核对。

`dynamic_overlay.read(reader, allocation_base, request)` 返回 `input_revision`、`enabled_overlay` 和 `identity`。read 不读取活数组、不重试或制造新版本。请求需有原 ready_event、ready_sequence 及 resource/TID/owner/manager/graph/tree/selector。重复 reason21 只读当前版本，由主控确认是否比已提交版本更新。

## typed checks

packet `+88` 为 input_revision、`+8C` 为格式3；`+90/+94/+98/+9C` 是拒绝 stage/address/expected/actual；`+A0` 为 overlay 地址、`+A4` 为当前/刷新 revision，`+A8/+AC` 为 cluster pointer/count。均为十六进制偏移。

compact block 仍为 address/count/values，count 高2位区分 `EXACT=0`、`LOW16=0x40000000`、`BOOL_BYTE2=0x80000000`；`0xC0000000` 拒绝。BOOL_BYTE2 比较 DWORD 的 byte2 是否非零。旧格式1/2不被新采用器接受。

- cluster 结构只核 `+8` DWORD、`+C` 低16 firstcost；实际 `read_indices.enabled` 独立核 bool。
- portal 核 XYZ、destination 低16和 polygon ID。未消费的 cluster firstpoly/npoly/pad、portal pad 不进入校验。
- 描述符、XYZ、限额、endpoint、GEN 身份和节点父链仍保留。
- reason20 仅用于 bool 内容变化：原 owner 原地刷新完整 overlay、revision++，资源维持 raw1，不调用原生搜索回退。
- reason21 表示请求身份仍匹配但输入版本已过期；不重复刷新。其它错误仍明确拒绝。

`mailbox.decode_checks` 返回 `(address, kind, projected_expected)` 三元组。

## 定向验证

`test_native.py` 与 `fixture_owner.exe` 在独立 x86 人工进程实际执行本组件生成的 generation/adopt/release 指令，使用真实新版 CLJ2/RES2 worker。回执 `fixture-results/1792786526517991700/RESULT.json`，25项通过，21批请求/回复。新增终态raw3/result poison/counter和容器保持、错owner release保留、匹配release proof、goal重新启用→reason20/revision2→成功、kind/status/node/tail/同端点/owner/取消/新generation拒绝；保留原成功与overlay相关定向门。

这是受控 native fixture，不是游戏引擎验收。新 joint 的联调与实机回执另属主控。未证明完整 map epoch、所有跨线程写者或 FPS 收益；有限 overlay 环被覆盖时明确拒绝，不沿用旧记录。
