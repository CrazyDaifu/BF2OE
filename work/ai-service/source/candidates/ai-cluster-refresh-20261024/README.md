# Cluster enabled overlay 与采用校验修复

仅新候选；不修改冻结 V022、004E 静态桥或游戏文件。外层 payload 仍是 variant29、原 8 个 SITES，供 `ai-joint-refresh-20261024` 绑定。

## 输入与生命周期

原 owner 的 ready 入口在 GEN 身份登记后，复制当前 cluster `+E` 的零/非零状态为 owned `0/1` 数组。worker 不读取活数组。`0x210000..0x410000` 是 128 个 `0x4000` overlay 记录；每条 64 字节头、最多 8192 个状态字节。槽号 `(ready_sequence >> 1) & 127`。超容量不截断：commit 清零并置 `HOLD_FAULT=2`，主控停止。

头为 16 个 little-endian DWORD：commit ticket、`COV1`、resource、TID、owner、manager、graph、cluster pointer、cluster count、selector、input revision、ready ticket、enabled count、schema1、tree、reserved0。ready revision 为1；刷新先清 commit，复制完成后 `XCHG` 最后发布。地址、身份、revision 由 reader 前后核对。

`dynamic_overlay.read(reader, allocation_base, request)` 返回 `input_revision`、`enabled_overlay` 和 `identity`。read 不读取活数组、不重试或制造新版本。请求需有原 ready_event、ready_sequence 及 resource/TID/owner/manager/graph/tree/selector。重复 reason21 只读当前版本，由主控确认是否比已提交版本更新。

## CHECK_FORMAT=2

packet `+88` 为 input_revision、`+8C` 为格式2；`+90/+94/+98/+9C` 是拒绝 stage/address/expected/actual；`+A0` 为 overlay 地址、`+A4` 为当前/刷新 revision，`+A8/+AC` 为 cluster pointer/count。均为十六进制偏移。

compact block 仍为 address/count/values，count 高2位区分 `EXACT=0`、`LOW16=0x40000000`、`BOOL_BYTE2=0x80000000`；`0xC0000000` 拒绝。BOOL_BYTE2 比较 DWORD 的 byte2 是否非零。格式1不被新采用器接受。

- cluster 结构只核 `+8` DWORD、`+C` 低16 firstcost；实际 `read_indices.enabled` 独立核 bool。
- portal 核 XYZ、destination 低16和 polygon ID。未消费的 cluster firstpoly/npoly/pad、portal pad 不进入校验。
- 描述符、XYZ、限额、endpoint、GEN 身份和节点父链仍保留。
- reason20 仅用于 bool 内容变化：原 owner 原地刷新完整 overlay、revision++，资源维持 raw1，不调用原生搜索回退。
- reason21 表示请求身份仍匹配但输入版本已过期；不重复刷新。其它错误仍明确拒绝。

`mailbox.decode_checks` 返回 `(address, kind, projected_expected)` 三元组。

## 定向验证

`test_native.py` 与 `fixture_owner.exe` 在独立 x86 人工进程实际执行本组件生成的 generation/adopt 指令，使用真实 CLJ2/RES2 worker。最新回执：`fixture-results/1792785534726143700/RESULT.json`，14项通过，覆盖 ready 复制、采用、1→2、padding、1→0 刷新与同 GEN 重派、陈旧版本、结构变化、旧格式、未知 projection、reader 身份/并发/规范化及超容量。

这是受控 native fixture，不是游戏引擎验收。新 joint 的联调与实机回执另属主控。未证明完整 map epoch、所有跨线程写者或 FPS 收益；有限 overlay 环被覆盖时明确拒绝，不沿用旧记录。
