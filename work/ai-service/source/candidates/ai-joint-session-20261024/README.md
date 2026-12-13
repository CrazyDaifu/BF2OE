# 单地图显式启停联合候选

本版已完成两轮BF2实机，共同正式30.0971253秒；以114项执行身份作为后续实验基线。新增受限单地图resident原生owner、共享发布差分页复制、有效速率证据留存和逐request封包失败证据。冻结V022、已验snapshot、004E桥与上一DOT包保持。

## 2026-10-24 实机结果

诊断1792806391190433500-aea00b88／计算1792806400319396300，两轮共2234条local成功路径、124次负目标终态、282条cluster成功路径，原消费/输出/释放闭合。2234份快照1058474DWORD及2234发布成功包72096节点数值wrong0；2645发布全部收回完整proof。payload实际复制60888748B，对同包旧全写结构173332140B少64.87%，仅限该复制阶段，非FPS。

两轮完整显式STOP、恢复/free、fresh准备和重启通过，AV0/collector正常detach/游戏存活/worker退出通过。正数与合法零速率witness均已保存并独立复算，最终null不覆盖样例；request2983的实际代次过期封包拒绝原文已留存。无新故障注入、长局或切图覆盖，本轮正常同场景无需重测。报告 `docs/02_validation/ai-joint-session-20261024/FIRST_GAME_CAPTURE.md`。

另补实际timed准备→fresh owned复制→两路formal的 `prepare` 人工接线场景通过，回执 `fixture-results/1792806169878243500-fcf120ce/RESULT.json`；当前汇聚资格共九类场景。

## 已执行的两轮测试

默认公开诊断执行 **2轮×15秒，共正式30秒**。每轮用resident native owner启动，由主控在15秒时显式STOP；轮间必须完成两路恢复、释放及worker退出，再fresh准备owned输入并重新启用。地图准备、快照与停止后数值复核另计，不计入这30秒。

入口 `releases/candidate/ai-joint-session-20261024/Run_Combined_AI_Test.cmd`，对应本目录 `diagnose.py`。继续使用已部署根004E桥，不需替换DLL；修改器AI增强及自定义兵种配装关闭，进入同一张有BOT活动、未暂停的地图。两轮可分别发布远距离移动/攻击，再改向或“跟我来”。回传最外层Results。测试期间不要退图、重载或换图。

仍要求实际x86/WOW64且fresh DEP flags0，准确PID/creation绑定；不满足时安装前拒绝，不改变系统或游戏执行保护。所有本轮测试维持full校验，包含原owner采用门、ORS1实际快照、完整proof与停止后独立数值核对。

## resident范围与停止

formal原生owner不再依赖固定总时长退出；上层可配置计划时长来显式STOP，或直接 `run.py --resident --seconds 0` 持续至操作者STOP、资源上限或错误。后者仍是受限实验服务，不是无限内存、无限磁盘或成品无缝切图功能。

手动模式应在本次Results会话目录创建名为 `STOP` 的空文件请求正常停止，等待恢复/退出确认；不要用关闭控制台或终止native owner代替正常停止。

两个native owner各持有supervisor和实际publisher lane的准确进程对象，安装前核creation，formal时检测对象死亡并独立STOP。它没有heartbeat，不检测仍活但挂起的host。现有armed 30秒、retire 10秒及主控协作收尾边界保留。缺publisher DONE、仍有采用槽或未确认quiescent时保留dispatch/映射并报错，不通过强清PIN或kill owner完成收尾。

native子进程以 `CREATE_NO_WINDOW` 启动，避免继承测试CMD控制台，使进程对象watch有机会完成独立STOP。此为当前启动设计；尚未在游戏中实际触发关闭CMD或 `CTRL_CLOSE_EVENT`，不将其写成已验的控制台关闭恢复。

`SessionGuard` 在正常poll检查每lane请求/事件/回复/发布上限，默认8192/131072/8192/8192；超出后保存 `SESSION_GUARD.json` 并请求两路协作STOP。它另对新出现的未知local tree/cluster graph和已收回的无效owner snapshot请求STOP。它不执行地图自动重建、重派旧地图任务、清PIN或free。

这些是协同STOP请求阈值，不是严格RAM硬上限：触发时当前循环及已经在途的有限轮询/批次可能继续到native STOP传播完成，不能称触发瞬间零新提交或独立挂起看门狗。原owner采用前门及不支持请求的既有原生处理范围保持。完整map内容epoch、reload和同地址ABA仍未闭合；切图前必须先显式STOP并确认恢复。已知context内cost/selector变化不能自动等同地图重载，未知context检查也不能证明检测了所有reload。

## 两项通信与监测变化

共享publisher对可信的同Connection槽位shadow按4KiB页比较，只向现有映射写变化页；cold、未知、header变更、STOP或错误后恢复全写。WRITING→READY次序和逐次控制/PIN/身份门保持。**每次harvest仍新读完整65536B proof**，返回及落盘都不按布局裁剪，包含ORS1与终态尾区。它减少的是本地共享映射payload复制，不是整个系统RPM、网络带宽或已证CPU/FPS收益。

监测仍为真实约1Hz lane/聚合、唯一run/session与累计账；新增 `telemetry/AI_RATE_EVIDENCE.json`，保存有效速率interval计数及最近一段非null速率的原始counter/time witness，供停止后独立复算。0可以是合法测得速率，未知保持null；最终同tick/null合法，但不能冲掉此前有效证据。`AI_MONITOR.json` 仍带session/sequence/过期和错误信息，速率不是FPS。

`local/PACK_FAILURES.json` 保存实际catch位置的request ID、resource、found/negative_goal、阶段、异常类型/文案及单调时刻；保留最近32项、累计数及丢弃明细数。它补齐上一局只能按节点差推断单次pack失败的可见性，不编造历史异常文案。

## 验证与结果

组件定向证据已有：resident native9项、shared slices两variant及映射故障边界、SessionGuard8项、rate evidence8项、实际Publisher.offer失败catch验证。当前114项身份已通过normal/stop/local_terminal/restart/resident_restart/resident_controller_loss_active，以及seconds0＋外部STOP的resident_stop、max_requests1的resident_limit八种联合人工场景。

最终公开链 `launcher-results/1792805875067188200/RESULT.json`：两轮共同正式合30.0985583秒，local550/cluster1286采用=输出=释放；550快照33550DWORD、550发布成功包1100节点独立数值wrong0，完整proof读取120324096B，实际payload复制19850064B。两轮有效速率段18/19，各有两lane原累计witness通过；AV0/目标存活/detach/worker退出与fresh重启通过。子进程导入失败清理后非零及实际CMD帮助0/非法参数2通过。当前精确资格为 `VALIDATION_CURRENT.json`，不是新游戏或净性能验收。

本轮两次完整启停、fresh准备、原消费与匹配释放、发布proof、差分页字节、速率witness和封包失败明细已获实机依据。保留此前人工资格原件，未将其故障场景扩大为游戏故障触发。实现说明见 `docs/02_validation/ai-joint-session-20261024/REPORT.md`。

本轮不自动整理或更新DOT/BF2OE包；需要时由用户另行下令。
