# 原 owner 有界读集见证

本组件替换 local `payload.py`，沿用 variant26、九处 site、0x490000 formal、8×64KiB 槽位。新 `build(allocation,module)` 签名不变，不需替换 AIDLL。host 配套组件为相邻 `ai-owner-readset-host-20261024`；root 负责最终联合候选及运行门。

host 删除成功包的重复 geometry RPM，但保留每次 fresh GEN、cost object/vector/records。原游戏 owner 仍在同一次最终提交回调按原 compact stream 逐 DWORD 读取并比较；同一次读值额外复制到槽位，所有原 cost/node/GEN/raw/owner 门通过后才写 `complete=1`，随后原先的 result/raw2 commit。测试阶段 host 在 harvest 原有64KiB proof 时核实际读值，完整数值 oracle 仍在停止后执行。没有新增等待、hold、槽位状态或单独通信回合。

## 必要适用门

**仅允许实际目标为 x86，fresh `GetProcessDEPPolicy` 查询成功且 flags 精确为0的进程。** 还须核同 PID creation 身份；查询失败、DEP enabled 或未知均必须在准备、分配及分派前拒绝本候选。EXE 文件 NX 标志不能替代进程查询。不修改系统、游戏文件或运行进程的 DEP 策略。

默认 NXCOMPAT 的私有 fixture 在真实 noaccess 上被 Windows 拒绝动态 FS handler（退出 `0xC00001A5 STATUS_INVALID_EXCEPTION_HANDLER`）；单独 `/SAFESEH:NO` 也未解决。原始反例保存在 `fixture-results/1792800867794043200/debug` 与 `debug-nosafeseh`。因此本轮 fixture 采用 `/NXCOMPAT:NO`，默认 SafeSEH 不变，以匹配已知 BF2 的适用进程形状，并不代表启用了 DEP 的目标可用。联合宿主也须按此构建并实测运行门。

## 槽位 ABI

旧有协议区域0..0x9000保持用途，新增区域如下，均相对槽位 base：

| 偏移 | 内容 |
|---|---|
| 0x9000..0xD000 | 最多4096 DWORD actual，严格按原 compact stream 顺序 |
| 0xD000..0xD040 | 16 DWORD 输出 metadata |
| 0xD040..0xD060 | host immutable descriptor：4 counts，再4 pointers；顺序 polygons/vertices/vertex_indices/neighbors |
| 0xD060/64/68 | first_bad_index / expected / actual，仅 mismatch 有意义；成功全0 |
| 0xD06C/70 | captured_count / 内部 SEH_active；成功为 word_count/0 |
| 0xD080..0xD0E0 | owner 私有12段 inclusive DWORD range scratch |

metadata 顺序为 `magic(ORS1=0x3153524F), version1, word_count, complete, cookie, resource, tid, ready_sequence, owner, manager, tree, check_bytes, fault_code, fault_address, fault_eip, status`。

status：0 incomplete、1 complete、2 word_mismatch、3 guarded_read_fault、4 unsafe_range、5 descriptor_mismatch。拒绝原因沿用5 wordcheck；新增15 guarded_read_fault、16 unsafe_readset。status2..5进入几何阶段前已完整绑定该包身份；原身份/GEN等更早拒绝保持全零输出，不能算 verified。

完成标记仅在全部原门通过后发布。未采用的 STOP、取消、异常及更晚 cost/node/GEN 拒绝不产生 complete；已采用后正常 release 或 STOP 保留 committed witness，直到 host 全槽覆写为下一新包。复用不携带旧 witness。

## 范围与异常

owner 在局部 FS SEH 内比较当前 tree 的8项 counts/pointers 与输入 descriptor，构造4个经尺寸/对齐/溢出核准的数组跨度、4个准确 tree header 跨度及4个原 GEN 绑定的端点 ID/XYZ 跨度。每个 compact block 先核整个区间属于这12段的并集（可跨相邻合法段），之后才读取。4096 word 上限、16KiB encoded stream、node 2..201、所有原 cost/config/GEN/owner/resource 门保持。

所有几何及 descriptor 实际读取共用 `formal+0xF500` 的 `MOV EAX,[EDX]; RET`，只有该精确 EIP 的初次 continuable read AV、IN_PAGE、GUARD 可恢复；exception flags 必须全0，读信息参数必须齐全且 access kind 为0，其余返回底层 `ExceptionContinueSearch=1`。handler 恢复 CONTEXT.Esp 至本次注册记录、Eip 至有界拒绝尾部，恢复原 FS 链与 ESP，只拒绝槽位，不修改 resource/result。`ExceptionContinueExecution=0` 是底层 disposition，不是 `__except` filter 的同名宏取值。

支持代码放在 formal C000 原终态、D000 success helper、F400 fault epilogue、F500 safe load、F600 handler、F800 range helper；不与 slot 相同数字偏移混淆。仅整数指令；原外层 flags/GP/FP 保护和终态路径保持。

## 定向证据与接入

`qualification.require_validation()` 查8项当前身份和匹配 `fixture-results/*/RESULT.json`。当前 `1792801168116928200`：35项真实 Win32 x86/有界合同检查通过，包括完整成功/真实值及原 host verify_snapshot、word/descriptor/range拒绝、原后续 cost/node 门、STOP/取消/unused/reuse、4094最大 encoded readset、实际 PAGE_NOACCESS/PAGE_GUARD/unmapped 异常后继续成功、FS链/ESP/非返回 GP/x87/XMM/MXCSR。未知 EIP/code、非读及全部非零 flags 走 ContinueSearch。IN_PAGE 仅合成 EXCEPTION_RECORD 的 handler dispatch，不声称实际存储异常。

运行 `build_fixture.cmd`，再运行 `test_native.py`；只产生本组件私有进程。`payload.py/readset_codegen.py/layout.py` 均须进入 root 当前执行身份；不得仅核旧 payload。测试未附加游戏，不构成游戏、长局、切图、CPU 或 FPS 结论。此优化移除的是 host 重复 geometry 远程读取，不是原 owner 验证，也不是整个系统零 RPM。
