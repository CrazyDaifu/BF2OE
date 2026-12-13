# 原 owner 成本读集见证（CST1）

本新组件承接已验 `ai-owner-readset-20261024` 的local variant26、九site、0x490000 formal、8×64KiB槽位，保留ORS1及原配置/GEN/raw/owner/节点/输出/释放门。`payload.build(allocation,module)` 接口不变，不改根004E桥DLL。成功成本门增加精确受保护读取与同次读值见证，配套host使用新准备阶段owned成本descriptor，成功封包不再逐包读取live成本。两者须一起接入新的联合候选，不能只替换一侧。

这是成本校验/读取搬移，不增加worker搜索范围，不构成新的性能、游戏或完整地图epoch结论。

## 输入与原门

request/ready现有信息只绑定cost_object及端点selected bits；旧owned快照只保存成本float bits，没有保存vector/record指针。因此host须从**新准备阶段**的 `BF2_OWNED_COST_V1` 提供object、begin、end、capacity和有序record_pointers，数值仍与owned full_cost_bits逐项绑定。不可用旧SNAPSHOT臆造指针或让worker生成live地址。

原packet输入不改位置：cost_object0x20、count0x38、begin/end0x4C/0x50、0x4100起每项(pointer,bits)。新增immutable DWORD `0xD1F0` 为prepared_capacity，host核其准备时自洽并在proof中保持原字。capacity保持原语义：**当前end<=当前capacity，不要求当前capacity等于prepared_capacity**；合法reserve增长允许。

原owner先核原manager对应的cost_object、请求/GEN身份，成本阶段从这个当前object读取begin/end/capacity，严格比较begin/end与owned输入，检查count1..64、DWORD对齐、非低地址、begin+4*count无溢出且恰好=end、end<=capacity。object须对齐且落在0x10000..0xFFFFFFF0；每个record须对齐并落在0x10000..0xFFFFFFFC。此适用域比旧记录值load显式要求更多对齐条件，准备/host侧必须相同拒绝不支持的输入。

vector和record的实际读取地址只由**当前object→当前vector→当前record**导出。packet指针仅用于相等比较；不会把任意expected地址加入可读范围。逐项保留原pointer与完整成本bits比较，有序重复pointer不排序或去重，不因内容相同省掉索引。

## 槽位 ABI

旧ORS1 actual、descriptor、metadata、range scratch保持原区域和用途。新增位置均相对slot：

| 偏移 | 内容 |
|---|---|
| 0xD1F0 | immutable prepared_capacity |
| 0xD200..0xD280 | CST1 metadata（以下26 DWORD，其余6 DWORD为0） |
| 0xD280..0xD480 | 最多64组actual(pointer,bits)，每组8B |

metadata顺序：`magic(CST1=0x31545343), version1, count, complete, cookie, resource, tid, ready_sequence, owner, manager, cost_object, begin, end, capacity, captured, fault_code, fault_address, fault_eip, status, bad_index, expected_pointer, actual_pointer, expected_bits, actual_bits, seh_active, phase`。

status：0 incomplete、1 complete、2 mismatch、3 guarded_read_fault、4 bounds。phase：0未进入、1object、2vector pointer、3record value、4成本读完。所有绑定身份在成本阶段开始、第一次foreign load前写齐；begin/end/capacity是实际依次读取的值，早停时后续字段可以仍0。

object header mismatch为phase1；vector pointer mismatch为phase2且captured不含该项；record bits mismatch为phase3且captured包含该失配项。按phase解释diagnostic，不能把所有status2都当成已复制完整pair。成功captured=count，phase4、status1、complete1，fault/bad_index/expected_pointer/actual_pointer/expected_bits/actual_bits/seh_active全部0，actual pairs逐字等于原输入pairs。成本读取完成但后续node/GEN等原门失败时，phase4/captured=count可保留，status0/complete0，不是已验证采用。

每个pointer/value均在用于原比较的**同一次load**后写actual；没有通过重读模拟实际值。complete仅全部原node/GEN/raw/owner最终门通过后，与ORS1一起置1，然后原result/raw2 commit。任何成本失配/bounds/fault或更晚拒绝都不会完成，也不写resource/result；已采用后STOP/release保留committed见证，下一全槽新packet才替换。

## 精确异常边界

原geometry safe EIP仍formal+0xF500；新成本safe EIP为formal+0xF510，均恰好 `MOV EAX,[EDX]; RET`。共享handler formal+0xF600只接受这两种精确EIP的初次continuable读取AV/IN_PAGE/GUARD（flags必须0、NumberParameters>=2、kind0），其他异常、地址、写/执行、unwind/非连续flags继续搜索。geometry恢复至原F400，成本恢复至新F480；成本guard有独立局部24B FS记录，即使异常时存在内部call/push也恢复注册点ESP、原FS链和外层GP/FP。

成本fault reason15，CST1 status3及fault字段；ORS1保持incomplete0，不能误写成几何故障。成本bounds或内容失配reason6，对应CST1 status4/2。新owner success helper5924B，未越D000..F400 cave；handler/epilogue各有生成长度门。全程整数指令，原FP保护保留。

适用进程门继续是fresh实际x86/WOW64且 `GetProcessDEPPolicy` 成功、flags精确0，绑定PID creation；不按EXE NX位推断，不修改进程或系统策略。fixture使用 `/NXCOMPAT:NO`、默认SafeSEH，以匹配这一已知形状。

**此SEH只保护本组件新增success成本校验读取。** 既有ready事件中端点selected-cost日志和原游戏自己的成本读取仍在原域；候选拒绝后只维持原raw1，不代表坏成本指针的整个引擎可恢复。它不吞原生未知异常，不延长live数组寿命，不证明ABA/地图内容epoch，也没有迁移negative_goal原路径的成本读取。

## 定向资格

`qualification.require_validation()` 核9项组件身份和匹配回执。当前回执 `fixture-results/1792807855368159100/RESULT.json`：**58项**私有实际x86/有界dispatch检查通过，未重复旧完整几何矩阵：

- 当前成本完整读取、实际pairs及identity、capacity合法增长、有序alias、最大64项。
- begin/end、record pointer、record bits变化；count/对齐/capacity/加法溢出拒绝；原后续node门、STOP/取消、unused与复用。
- object/vector/record三层各真实PAGE_NOACCESS、PAGE_GUARD、unmapped异常，故障后重新成功；一次旧geometry F500故障分流回归。
- 每次实际调用均核非返回GP、x87/XMM/MXCSR、FS链及ESP；STOP/release保留committed CST1。
- 成本精确EIP的AV/GUARD/IN_PAGE合成dispatch、未知code/EIP、全部非零flags、写/执行继续搜索。IN_PAGE只有合成记录，不冒称真实存储异常。

运行 `build_fixture.cmd` 后 `test_native.py`；不附加游戏。新host针对上述保存proof的互验、两路联合接线和新实机由主控接入与记录。无新游戏、CPU/FPS或长局验收。
