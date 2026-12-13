# 每请求端点材料覆盖联合候选

从已通过两轮实机的cost125派生，local/cluster仍最多4个worker线程。新增处理此前因start/goal材料字节改变而未派发的寻路请求：只接已有ready观察，最多两个endpoint覆盖随JOB3/RES4完整回显；A*搜索、负目标判断和节点数值准备都使用同一只读请求视图，不修改共享worker图。

degree、region、first、manager/tree/GEN、成本表/指针及原owner全路径和CST1门保持。非端点变化、拓扑变化、ready后再变不因本功能放行。它不是全图材料/cost epoch；原成本表仍冻结。成功封包没有新增材料或成本RPM，有覆盖的host plan暂时复制一次polygons数组，未缓存所有整图变体；不是零开销声明。

## 已验证

134项执行身份匹配，九类联合人工场景通过：normal、stop、local_terminal、resident_restart、prepare、material_reopen、material_block、material_stale、material_nonendpoint。reopen实际19条新覆盖成功采用；block实际19次新覆盖负目标终态；后两场景实际触发原owner word_mismatch并协同STOP，完整恢复。worker定向含四线程隔离、静态逐字等同、实际10条材料变化重放与独立F32核验；host准入/三条真实worker→旧native数学、独立材料账九类模型通过。

公开诊断→lifecycle入口 `launcher-results/1792810170007920100/RESULT.json` 两轮正式30.08441秒：local546/cluster1277采用=输出=释放，273条含新覆盖路径实际采用；546包1365节点旧native独立数学wrong0，546几何/成本快照一致。速率17/17段、完整停止/fresh重启、worker退出、AV0/正常detach/目标存活通过；子导入失败清理后非零、实际CMD帮助0/非法参数2通过。资格 `VALIDATION_CURRENT.json`，人工验证不代替游戏/FPS验收。

## 首次实机回执

第一轮15.043321秒通过，5条真实端点材料覆盖共122节点完成采用/消费/释放；第二轮7.7249831秒因cluster1807返回当前不支持的disconnected而协同停止。两路完整恢复、无游戏崩溃，但联合30秒未通过。完整分析见 `docs/02_validation/ai-joint-material-20261024/FIRST_GAME_CAPTURE.md`；后续修复另建候选，不修改此执行源。

## 原实机入口

入口 `releases/candidate/ai-joint-material-20261024/Run_Combined_AI_Test.cmd`。不换根004E DLL，关闭修改器AI增强及自定义兵种配装，保持同一张有BOT活动、未暂停地图。两轮各正式15秒共30秒，准备/复核另计；可发布远距离移动/攻击，再改向或“跟我来”。回传最外层Results，不需手动查找JSON。

材料覆盖的实际观察/派发/发布/采用/拒绝计数在每轮 `local/MATERIAL_OVERLAY_REVIEW.json` 与 `COVERAGE.json`。如果本局未发生材料变化，0只表示新分支未触发，不能补成游戏采用成功；其它联合链仍按实际结果记录。发生更晚或非端点变化会按原owner门拒绝并可能提前STOP，保留Results供分析。

详见 `docs/02_validation/ai-joint-material-20261024/REPORT.md`。当前full校验；正常产品关闭额外校验、无缝切图、长局、配装开启及净性能未在本轮升级。旧已验执行源、游戏文件、冻结发行和BF2OE技术包未改，不自动整理新修改器包。
