# Local 成功路径 cost 合读组件

接口保持 `mailbox.pack_plan(plan,request,reader,allocation_base,slot_index=0)` / `metrics()` / 原packet常量和decode；root可将成功路径mailbox换为本目录，`_PLAN_HELPER` 继续绑定已核native plan。额外 `mailbox.close(reader)` 可在该lane收尾时释放本组件单独持有的query handle；reader与共享映射仍由原owner管理。未改变游戏payload、检查流、worker、节点或接管范围。

## 做了什么

原cost vector中每个record执行一次4B远程读取。新实现保持读取cost object及vector之后的阶段位置，将同一4KiB页、相邻记录间距不超过64B、总跨度不超过512B的record合读。只比较原始record DWORD，gap不进入packet、不作语义输入。每个提出的合读范围在本packet重新 `VirtualQueryEx`，要求完整范围处在同一committed、可读、非guard region；不跨不可读页，不跨packet缓存readability或活对象值。失败直接抛出，没有逐点重试fallback。

generation与geometry读的地址、大小和阶段保持。相同cost指针只在本cost阶段去重，必须期待同一值；输出仍按原vector顺序保存pointer/value。原AIDLL owner的所有检查字、cost复核、generation/owner/raw状态、取消和释放门都保持，测试校验未关闭。

`metrics` 增加 `readability_callbacks`、实际 `virtual_query_ex_calls`、`cost_batch_read_calls/bytes`，以及冷启动 `query_handle_open_calls/query_identity_api_calls`。query句柄只有查询权限，首用时绑定原reader的process creation identity，reader销毁时释放；明确调用close可提前释放。`reader_calls` 仍是回调次数，不能作为RPM实测：游戏中的formal读来自共享映射，只有backing reader才走RPM。

## 定向验证

`build.cmd` x64 DLL、`build_fixture.cmd` x86/LAA人工内存宿主，均 `/W4 /WX`。`test_batch.py` 使用terminal首个完整30秒回执的4种path（5/16/22/116 nodes），每个64KiB packet与旧native实现、保存packet逐字节相等，并核对每个cost/检查投影word。12项边界包括中途cost变化、下一packet变化、generation变化、原geometry变化、重复指针、跨页与过大gap不合并、query/short read异常，以及实际guard页。

实际Windows API计数来自独立x86 fixture，未开游戏：4包 `ReadProcessMemory` 574→542，新增4次 `VirtualQueryEx`；稳态读/查询调用少28（4.88%）。请求字节132400→132528（+0.097%）。每包少8次RPM、加1次VQE和32B；query handle及identity冷启动API另列，未藏进“净减少”数字。formal generation在fixture也走RPM，在游戏中仍由原共享reader处理。不是游戏CPU/延迟/FPS结论。

没有默认合并稀疏geometry页：真实首包84页、3876B，很多页间隔8KiB～200KiB；强行扩大至64KiB会严重增加传输字节。更大收益需要原owner生成owned校验输入，独立于本次有限合读。

`qualification.require_validation()` 只读当前文件和回执，不构建、不重放、不接触进程。当前通过结果见 `VALIDATION_CURRENT.json`。
