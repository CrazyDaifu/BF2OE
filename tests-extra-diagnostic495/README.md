# 临时 EXTRA-DIAG/1 源码诊断版

仅记录，不是 R6025 修复。没有增加 hook、配置字段或修改玩法分支；同步磁盘写入可能影响帧时间，不能声称零时序影响。当前仅完成云端宿主测试，未运行游戏或 Windows/MSVC 完整构建。

## 文件

实际 BF2.exe 同目录下：`BF2OE\logs\BF2OE.ExtraDiag.<八位十六进制PID>.txt`。
首次事件创建该进程文件；随后每条事件同步追加，使用 WRITE_THROUGH 并关闭句柄后才返回游戏调用。每文件最多 16384 条；下一条从头重写同文件，序号继续并增加 rotations，因此只保留最近一段，**不是永久完整历史**。内存另有128条固定环，覆盖计数在导出的诊断状态中。重入或跨线程try-lock争用时直接计入skipped，该条不写环或文件，不阻塞游戏等待锁；因此不能承诺每次purecall前必有对应日志。连续8次磁盘/API失败后停止落盘，内存环仍记录；获取文件失败时不要把“无日志”当作“无事件”。

## 行格式

每行以 `EXTRA-DIAG/1` 开始，后面均为8位十六进制值，依次为：

`sequence pid thread tick kind source phase kit id temp head node item itemId target proxy proxyObject count selected1 selected2 selected3 skipped errors rotations`

- kind 1 CREATE：phase1 创建虚调用前，phase0 成功记账后。
- kind 2 DROP：phase1 旧Kit代理不再指向记录Kit，删除账目之前；phase2 原有旧ID精确节点清理之后、删除账目前。
- kind 3 SELECT：phase1 owner-zero库存候选的item模板读取之前；phase2 模板命中、返回候选之前。不是每条SELECT都代表最终选中。
- kind 4 REBUILD：调用原生596080之前；phase1玩家，phase2 BOT。
- source 0未知/共享清理、1普通玩家、2 BOT、3 Traveler。
- `id/temp/itemId/proxy`优先来自匹配Extra记录，并不代表重新读取现场对象；无来源记录为0。REBUILD的id/temp来自当前Active快照。
- `proxyObject`仅DROP phase1为原有代理判断读到的实际值；其它事件0表示未观察，**不能解释为proxy已失效**。
- Traveler没有直接596080调用，所以只产生其实际CREATE/SELECT，不伪造REBUILD。

诊断入口保存并恢复目标32位Windows当前线程TEB的LastErrorValue（包括首次API解析前与失败返回），宿主测试使用明确替身。

所有事件只新增标量复制；不为日志读取历史Kit/item，不额外持有代理，不改变返回值和随机数。日志失败不会改变玩法结果。

## 测试

`python tests-extra-diagnostic495/run.py`

编译实际诊断头文件，Win32文件API使用明确替身；覆盖同步写/关闭、路径、重入、容量、轮转、失败与源代码事件顺序。既有Extra/BOT/Traveler测试中的诊断函数是no-op替身，专门验证原玩法逻辑；并非实机安全证明。

FIX3 lifecycle candidate: DROP phase 1 (owner invalidation) is no longer emitted; identity renewal retains provenance. DROP phase 3 records concrete Kit destructor ledger cleanup before releasing its proxy reference. Phase 2 remains exact current-Kit old-key cleanup. Other field semantics unchanged.
