# 区域不可达闭包联合候选

修复material134第二轮held cluster1807返回disconnected而主动停止的缺口。local材料/ORS1/CST1、worker节点准备、共享映射差分页和批次锁保持。新增CLJ2/RES5 worker回复与CUT1零节点失败包，沿用004E根AIDLL、variant29和8个cluster入口，不需要部署新DLL。

worker仅在原模型返回disconnected后独立遍历全部selected outgoing destination，忽略成本、反向portal、父节点和frontier策略。只有这个更宽的有向图也不能到达goal时才发bitmap；否则仍不支持该失败结果。host按owned输入复核，原owner按live描述符和每条出口重新检查闭包：集合含start、排除enabled goal，集合外目的地当前必须disabled。8192节点/65536条边上限；非法范围、故障和无效证明拒绝。enabled变化沿已有revision20刷新重算，不走超时原生回退。

这属于当前读集的fail-fast失败处理。前后enabled复核不提供原子全图epoch、ABA检测或未来开放出口的等待时序等价。完整失败nav清理、游戏行为和净性能分别按实际证据判断；fixture中保留原B33E0/消费/释放入口，但其深层清理仍有受限替身。

原owner新增扫描只在精确safe-read EIP捕获受支持读故障，异常留有witness；不扩大到原有cluster所有load，也不改DEP策略。当前实验要求原有已资格DEPflags0环境。

`terminalAdopted`仍为所有区域失败合计；新增`cutTerminalAdopted`与`disabledGoalAdopted`两个独立累计，最终与真实proof/消费/释放账对齐。每秒速率仍提供既有总终态指标，未增加两种原因的分别速率。

144项联合身份、17项组件资格、47类原生定向和10类联合场景通过。公开入口人工目标两轮共同30.1055994秒：local544成功、cluster427成功＋426禁用＋426闭包，原消费释放闭合；272带材料覆盖成功采用。cut_reopen独立联合场景实际拒绝/刷新重派33次后找到路径。完整资格见 `VALIDATION_CURRENT.json`；首次游戏两轮30.0682809秒通过：2175 local成功＋1005负目标＋322 cluster成功，3502结果消费释放闭合。材料覆盖、区域两种失败及动态重开均0，未触发的新分支保持原验证范围；没有FPS结论。

运行 `releases/candidate/ai-joint-cut-20261024/Run_Combined_AI_Test.cmd`，关闭修改器AI增强及自定义兵种配装，保持同一有BOT活动的未暂停地图。两轮各15秒，准备/复核另计；回传最外层Results。根004E不换DLL。不自动更新BF2OE技术包。详见 `docs/02_validation/ai-joint-cut-20261024/REPORT.md`。

本次游戏原件与字节/快照/拒绝边界见 `docs/02_validation/ai-joint-cut-20261024/FIRST_GAME_CAPTURE.md`。当前CUT144是最新完整两轮实验基线，V022公开单DLL发行保持。
