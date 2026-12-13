# 原 owner 成本核验与 owned descriptor 封包

成功路径封包不再逐请求读取成本 object、指针 vector 或记录值，也不再调用成本 VirtualQueryEx。它使用冻结准备阶段保存的成本地址信息与 owned cost bits；每请求 GEN 仍真实新读，正式共享 reader 将其映射为共享读取。原 owner 在采用前新读并严格比较当前成本 object 身份、begin/end、按索引的全部 record pointers 和全部 float bits，同次实际 load 形成 CST1，host在harvest后继续核验。

旧成本前置读取不是简单删除校验：其新鲜实际值由 owner CST1 返回；新的 owner 组件负责成本读的精确EIP SEH，host没有对活数组的worker借读。geometry ORS1、全部原采用前门、最终GEN/取消/owner门和独立数值复核继续保留。成本地址变化而 bits 相同也拒绝，常驻控制器需STOP并重新准备；该 descriptor 是准备时身份，不能称每请求快照或内容epoch。

## 接线

- local runtime `SNAPSHOT` 改用相邻 `ai-owned-cost-snapshot-20261024/snapshot.exe`，新输出每map的 `owned_cost_descriptor` 必须保留在geometry entry。不可复用只含旧字段的V1准备结果。
- local plan 改为本目录 `plan.py`。它精确包装已验 `ai-worker-prepared-20261024/plan.py`，保留 `build_plan/metrics/close/load_geometry/validation_spans` 接口，只给返回plan附上验证后的独立descriptor副本，不恢复host数值重算。
- mailbox 改为本目录 `mailbox.py`，`pack_plan/prepare/verify_snapshot/metrics/close` 签名保持。必须同时选择相邻新 `ai-owner-cost-readset-20261024` owner，不能把新包送旧owner后忽略CST1。
- 运行依赖本目录 `cost_descriptor.py/backend.py/native_mailbox.dll`。native seed改为 `NMCOST01`，仅内部packer ABI改变；正式映射/旧packet已用字段保持，新增input只有D1F0 expected_capacity。
- 两个新组件均有 `qualification.require_validation()` 纯门，只读源身份和已通过的小RESULT，不运行测试体或目标。

owned descriptor字段为 `schema=BF2_OWNED_COST_V1,object,begin,end,capacity,record_pointers`。count仍1..64，不去重/重排重复指针；同一指针对应冲突bits拒绝。object/vector/record地址要求DWORD对齐和PE32范围，这是与新owner一致的明确收窄范围；不支持未知布局或缺descriptor的fallback。准备capacity保留旧snapshot的1MiB预留上限；当前owner仍只检查live end<=capacity，不要求live capacity等于prepared capacity。合法容量增大可采用。

## CST1与结果字段

原ORS1区不变。D1F0为不可变prepared capacity；D200 metadata 26DWORD，余到D280保留0；D280..D480为64组 `(actual_pointer,actual_bits)`。metadata字段按序：

`magic,version,count,complete,cookie,resource,tid,ready_sequence,owner,manager,cost_object,begin,end,capacity,captured,fault_code,fault_address,fault_eip,status,bad_index,expected_pointer,actual_pointer,expected_bits,actual_bits,seh_active,phase`。

magic CST1=`31545343`，version1。status为0 incomplete、1complete、2mismatch、3guarded_read_fault、4bounds；phase为0未进入、1object、2vector、3record、4已读完。complete仅最终原owner所有门通过才与ORS1同步置1。成功采用必须同时 `verified` 与 `cost_verified`；成本读取齐全而后续node/GEN拒绝仍不可verified。

`verify_snapshot`保持原geometry结果，增加：`cost_verified,cost_status,cost_count,cost_captured_count,cost_complete,cost_attempted,cost_fault_code,cost_fault_address,cost_fault_eip,cost_bad_index,cost_phase`。cost_status字符串为 `not_attempted/incomplete/complete/mismatch/guarded_read_fault/bounds`。成本fault不写入原geometry fault_code。

phase1 begin/end不符、phase2指针不符与phase3 bits不符使用不同诊断格式；失败都保留identity，不伪报完成。控制器对mismatch/guarded_read_fault/bounds应按已有协同STOP协议收尾并保存原因，不能一直等待旧descriptor；必要owner门和DEP适用门不能关闭。

新增metrics：`cost_snapshot_proofs_seen/adopted_verified/words_verified/not_adopted/read_faults/mismatches/bounds_rejections/validation_rejections`（共同前缀cost_snapshot_）。words_verified为每成本两DWORD(pointer+bits)，不是成本项数。旧成功成本三阶段、VQE和query handle计数保留但均0；`close(reader)`无新资源需释放。其它终态封包、安装/恢复或observer引擎读取不在此“成功成本0RPM”口径。

## 已完成定向检查

`fixture-results/1792808145664491800/RESULT.json`：三份已保存实机成功包代表19/132/13节点，旧65536B包除新增D1F0外完全相同；13项host边界与三份实际自有x86内存目标通过。每包实际RPM仅GEN1次/2048B，成本RPM0、VQE0；正式GEN共享，不能把此fixture的1RPM当正式引擎读取。

另串验新owner已经执行并保存的11组独立input→proof，覆盖成功、容量增长、begin/end/pointer/bits变化、后续node拒绝、object/vector/record故障及几何故障。该步骤只读原件，不重跑producer；源回执为相邻 `ai-owner-cost-readset-20261024/fixture-results/1792807855368159100/RESULT.json`。host模型proof从其自有source实际读值，不把expected复制成actual；模型本身不替代native owner执行。

本组件尚无新游戏、长局、切图、自定义配装或FPS结论。相对上一局理论可移除成功成本三RPM/请求，不能据旧局请求数推本版实测收益。
