# AI生命周期崩溃现场诊断候选

## 最新实机回执（2026-10-24）

1792771960643577800-b085a765已完成三轮，合计2289次采用/输出/匹配释放、AV0、游戏存活、恢复/free/readback通过。高地址分配已实机成立，无需重复同一三轮。详见docs/02_validation/ai-joint-address-20261024/FIRST_GAME_CAPTURE.md；后文待测试叙述为历史，原配装iface闪退根因和常驻/切图/FPS仍未验。

## 当前入口：高地址分配修正（2026-10-24）

最新1792770947051005700-b77f603b未崩溃但cluster准备分配失败，尚未正式运行。人工复现确认non-LAA helper自动申请受低2GiB限制；已把ENGINE切为ai-joint-address-20261023，四runtime owner均启用LAA+MEM_TOP_DOWN。local准备0xD0000、cluster准备0x110000，正式两路仍各0x490000。旧配装iface崩溃原因未定。

新33身份九项高地址native生命周期测试、公开3轮入口人工测试、完整诊断入口4项均通过；匹配回执见VALIDATION.json。下一次仍用同一Run_Diagnostic_AI.cmd，保持自定义兵种配装关闭，正式3×10秒，准备另计。异常采集/脱离规则不变，没有FPS结论。

MEMORY快照新增below_2g/above_2g各尺寸可容纳区间数，旧fitting_free_spans保持全4GiB统计。快照并非申请瞬间的成功保证。

## 以下为历史阶段记录

## 当前入口更新：关闭配装后的内存申请失败

最新用户回执1792768579181837700-dc00084f中，游戏未崩溃、AV记录0、collector正常detach，但第一轮local准备申请0x410000时win32=8，尚未进入正式AI。不能把该轮当作三轮通过或崩溃根因对照。

现diagnose.py的ENGINE已切换ai-joint-lifecycle-small-20261023；local准备申请降为0xD0000（0.8125MiB，原4.0625MiB），正式两路各0x490000未改。新增只读MEMORY_BEFORE/AFTER.json，记录最大空闲区、可容纳候选大小的区间数及系统commit余量，失败不猜成物理RAM不足。

新22项执行身份九项native人工门及三轮入口人工执行通过，小准备器自身另有环/路径覆盖与8窗恢复回执；诊断完整入口四项再验证通过于launcher-results/1792769189469836600-8b9cd884。以上仍不是新游戏验收。

下一实机继续使用同一Run_Diagnostic_AI.cmd，保持这次**自定义兵种配装关闭**的状态。目的先验证完整三轮能否进入并完成；若仍分配失败，以新内存快照判断下一步。旧普通lifecycle入口仍hold，本候选不宣称修复原装备iface崩溃。

## 目的与已知事实

此前run1792764942290085600第1轮local463/cluster94输出及匹配释放；第2轮local准备期间崩溃。用户确认自定义装备/BOT装备替换开启。Windows fault RVA750BE5在当前EXE.hat段，与CustomKitP349ChooseEditorEligibility读取iface虚表相符；没有可读旧dump，根因未闭合。旧Run_Lifecycle_AI.cmd继续hold。

本候选只增加独立异常采集器，再原样重现已失败的3×10秒实验。没有修复崩溃，没有更换算法/worker/payload，没有给旧实机结论升级，也没有修改游戏磁盘文件或整理BF2OE包。

## 实机操作

1. 进入同样地图，保持原BOT数量与自定义装备/BOT替换设置，让BOT活动。
2. 运行 `releases/candidate/ai-crash-diagnostic-20261023/Run_Diagnostic_AI.cmd`。默认8秒切回；先附加异常采集器，READY后才启动原3轮×10秒正式实验。各轮准备时间另计。
3. 等程序完成；若游戏再次崩溃，让诊断程序继续写完结果。不要手工关闭控制台、杀collector或native owner。
4. 回传最外层 `temp/runs/ai-crash-diagnostic-20261023/...` Results即可。无需打包上传，原生命周期Results也已记录在其中。

这是有目的地复现已知失败以取现场，不能视为正常使用版。附加和异常写dump时会暂停目标线程，不能将该次结果用于性能比较。若不崩溃，只说明本窗口未复现，不证明已经修好。

## 实现

- 独立32位collector通过PID+creation FILETIME绑定目标，不hash BF2.exe，不注入自定义异常处理器或打新hook；Windows调试附加本身会改变调试状态/时序。
- 初始系统附加断点继续后，等待注入break线程退出才READY。除该初始断点之外，异常以DBG_EXCEPTION_NOT_HANDLED交回目标；不会跳过故障指令、修改寄存器或吞掉原异常。
- 首次/二次AV保存原始x86 CONTEXT、ExceptionInformation、4096B原始栈、模块列表、寄存器小窗口。EBP/ESI/EDI各512B，用于iface/kit/item邻域；读不到保留失败地址和错误。
- 二次异常写含异常上下文的minidump，ClientPointers=false；独立进程生成，避免依赖已经被拒绝读取的WER目录。原始栈扫描不能直接冒充可靠调用栈，后续结合dump与实际代码分析。
- DebugSetProcessKillOnExit(FALSE)，正常超时/合作STOP脱离，不主动杀目标。最长150秒；原AI实验完成后STOP文件提前结束collector。collector就绪前失败则不启动实验；运行中collector提前结束但游戏仍活，则向AI会话发送STOP。
- 输出debugger/READY.json、exception_*_first/second.json、.context.bin、二次异常.dmp、CAPTURE.json/DETACHED.json；失败另ERROR.json。最外层RESULT仅记诊断进程/目标状态，不把崩溃计成功能通过。

API依据：[Microsoft异常处理](https://learn.microsoft.com/en-us/windows/win32/debug/debugger-exception-handling)、[调试API](https://learn.microsoft.com/en-us/windows/win32/debug/debugging-functions)、[MiniDumpWriteDump](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/nf-minidumpapiset-minidumpwritedump)。

## 验证与身份

- 最终collector：`fixture-results/1792766292143641900/RESULT.json`三项实际人工验证：AV首次/二次现场与dump、超时detach宿主存活、READY后立即合作stop宿主存活。
- 前一版 `fixture-results/1792766234424222700/RESULT.json`八项含六次紧接READY合作停止；最终版随后修改JSON路径编码/输入校验，不能把旧八项冒签成最终字节执行。
- 完整Python入口：`launcher-results/1792766381688768800-a8e51407/RESULT.json`四项通过：正常目标存活、真实人工AV与dump、就绪前FILETIME错误不启动实验、collector提前结束触发实验STOP。使用真实collector/人工x86宿主，仅把游戏发现和AI子程序替换为明确stub；不冒充3轮AI或游戏验证。
- `VALIDATION.json`绑定最终collector与source身份；完整入口测试的EXPECTATION中collector身份已与当前最终字节读回一致。原AI引擎18项执行身份及九个既有人工门复用，没有重跑已通过矩阵。

剩余：目标自身恢复逻辑/调试检测可能改变复现时序；尚无BF2现场，未确定iface具体值、释放者、是否由早先AI状态间接引起。新候选待用户实机。
