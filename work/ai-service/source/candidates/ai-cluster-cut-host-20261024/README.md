# CUT1 host mailbox

独立新组件；不写进程、不运行 worker，不改旧 found/disabled-goal 实现。`mailbox.py` 复用 `ai-cluster-goal-terminal-20261024/mailbox.py` 的旧分支，仅为 `unreachable_cut` 增加 kind 2。

## 接线

- `pack(request, answer, snapshot, reader, allocation, slot, cookie)`：签名不变。旧两类交给原实现；新类先 `verify_cut_certificate(request, answer, snapshot)`，再构造 64 KiB packet。
- `verify(proof, answer)` / `decode(proof)` / `decode_checks(packet)`：签名不变。新类返回原字段与 `cut_witness`，后者含 `verified/attempted/status_name`、完整实际计数与 fault/诊断。`verified` 只为真实 adopted 且见证完整的 proof 为 true；未采用、incomplete、reason20/22/23 均不会算通过。
- `verify_cut_certificate(request, answer, snapshot)`：独立 owned 图/请求 overlay 验证，不以 worker 的 read_indices 为 oracle。
- 新运行 helper：`cut_certificate.py`、`cut_layout.py`。`qualification.py` 是纯读取门；`identity()` 返回全部直接执行源码的相对项目根路径与身份，包括复用的旧 mailbox/overlay 和实际选定的新 native payload/codegen/layout。不得省去相邻依赖。

root 继续负责 request/answer 完整 echo、active resource、pending slot cookie/发布回执及原 owner GEN/ready 身份。cluster cookie 独立于 request ID；本组件不假设 `ready_sequence=request_id+2`。

## 合同

worker 新字段为 `cut_node_count/cut_member_count/cut_edge_count/cut_bitmap_hex`。bitmap LSB-first，恰 `ceil(n/8)` 字节；n≤8192、成员数大于0、总枚举边≤65536，余位必须0。start 在集合、goal 不在；goal 当前启用，start 可禁用。disabled goal 继续走 kind 1。

host 对每个成员枚举 selected span 的**全部原始 portal**，包含 FFFF sentinel（计边后忽略），其它越界 destination 拒绝。每条指向集合外的有效 destination 必须当前禁用。既不使用 reverse-portal、cost、parent、frontier 或搜索顺序过滤边，也不只检查 worker 保存的探索 readset。只有独立闭包成立且 member/edge 计数一致才封包。

新 kind 2 使用原有 graph descriptor 8 + XYZ 6 + resource limits 2 + endpoint word 2，共18个 exact DWORD；封包仅保留旧 endpoint 的2次读取，不新增活几何读取。bitmap/descriptor 放在旧 node 存储的 reserved terminal 区；不会把完整 closure 展开塞入旧 0xBF00 typed readset。

| 区域 | 相对 slot | 内容 |
| --- | --- | --- |
| bitmap | 0xC000..0xC400 | 固定1024字节，有效部分后全0 |
| descriptor | 0xC400 | CUT1/version/total/member/edge/bitmapbytes/clusterptr/portalptr/portalcount/selectorlow16 + 6零DWORD |
| actual witness | 0xC480 | 32 DWORD，input全0，原 owner 实际生成 |

actual witness 完整布局在 `cut_layout.py`。成功需 complete/status=1、phase4、rows==member_count、edges==edge_count、pre/post==total_nodes；fault/诊断/SEH为0，原 terminal 消费 raw3与匹配释放成立。拒绝的实际 rows/edges 可超过 expected count，但不能超过总节点/65536；后续原身份门拒绝可保留 phase4/status0/complete0，绝不能当成采用。

安全谓词是 owner 当前实际闭包。host 不要求 live 图每字等于准备图，也不把 actual boundary count 强行等于 owned boundary count；live 改变后只要证书仍闭合且计数符合，其安全判断由 owner 完成。启用真值变化 reason20 进入既有新 revision 刷新链；certificate/拓扑/bounds reason22、guarded fault reason23 必须停止。完整 epoch、ABA、原生未来启用时序、原生 frontier 等价与 FPS 均未建立。

## 验证入口与分类

`python -X utf8 -B test_host.py --native-fixture ../ai-cluster-cut-20261024/fixture-results/<当前回执>`：少量纯 host 定向检查，并读保存的实际 native proof 互验，不运行旧 oracle/worker/游戏。涵盖真实1807回答、同证书 enable357 后拒绝、可达伪证、越界/尾位/计数/超限、零边/禁用start、未采用/实际见证突变与旧两分支字节不变。互验还重建一份正式 host packet，与实际 native 输入全65536字节比较，再核实际消费释放、变化/故障/取消及原门后拒绝。资格门要求这份实际互验，不接受仅人工 witness 的回执。

统计建议成功 kind0、disabled-goal kind1、unreachable-cut kind2 分列；terminal 总数可合并 kind1/2，但分别保留 `cut adopted/consumed/released`、verified rows/edges、boundary、enabled前后扫描、refresh与fault/invalid数。不得把 cut 成员/枚举边记成路径节点或原生成功输出。

最终 host 回执：`fixture-results/1792813527897759800/RESULT.json`，8组通过、13项源码身份及38项实际读取输入；纯 `require_validation()` 已读回通过。实际互验绑定 native `ai-cluster-cut-20261024/fixture-results/1792813449105362300/RESULT.json`：11份保存 proof，包含正式 host packet 全65536字节相等、实际完整消费释放、enabled变化、live拓扑/范围拒绝、GEN取消/复用、noaccess/guard/decommit，以及扫描完成后原typed门拒绝的 phase4/status0/complete0。后者明确未 verified；本组件没有重跑 native fixture 或游戏。
