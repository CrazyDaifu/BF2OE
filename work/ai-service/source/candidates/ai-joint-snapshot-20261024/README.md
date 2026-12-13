# 联合 AI：原 owner 几何快照候选

当前为首轮 BF2 实机 30 秒通过的实验基线。保留 local / cluster 两路异步计算和 worker 数值节点准备，新增原 owner 实读快照与唯一会话 / 接收端速率监测。当前 full 测试校验继续开启。

## 2026-10-24 首轮实机

诊断1792802095595529600-b16b7c65／计算1792802104603451700，共同30.0145197秒。local成功2276、负成本终态224、cluster成功324均完成原消费与匹配释放；2276快照 / 974402 DWORD一致、host geometry RPM=0。local全部引擎RPM仍有9108次。2281份已发布成功包 / 66172节点停止后独立数值wrong0；异常0、游戏存活、正常detach及恢复/worker退出通过。

cluster新增一次动态输入revision1→2重派的游戏覆盖。UUID及最终累计监测账通过；中间非空rate样例未保留，最终合法same_timestamp速率null，不能宣称逐样例速率实机已核。详情见 `docs/02_validation/ai-joint-snapshot-20261024/FIRST_GAME_CAPTURE.md`。不必重复本版同场景；后续优先常驻/地图生命周期及有效范围共享传输。

## 本轮变化

旧成功封包先由 host 用大量 RPM 重读几何，原 owner 提交时再逐字比较。本轮取消前一份重复几何读取：原 owner 在原最终回调的同一次 DWORD load 中比较原检查流，并把**实际读值**复制到共享槽位。所有原 GEN、当前配置 / cost、节点、owner / resource / 原生状态门通过后才标记快照完整并提交。host 先原样落盘已有 64 KiB proof，再按本地 expected descriptor 核身份、顺序与 actual。

未采用、字不符、受控读异常、STOP / 取消及后续 cost / node 门拒绝均不能记作完整验证。host 每请求 fresh GEN、全部当前成本读取和成本合读 VQE 保留；没有新增等待、busyloop、超时原生回退、slot 或为凑批延迟。

原 owner 仅允许明确的四数组 / 准确头字段 / GEN 绑定端点范围；局部 x86 SEH 只处理精确 safe-read EIP 的有限首次可继续读取异常，其它异常继续交系统。实际故障与原门完整性的定向结果见 历史资料 `REPORT.md`（未随包）。

## 严格适用条件

目标必须是已绑定 PID creation 的 32 位 WOW64 进程，fresh `GetProcessDEPPolicy` 查询成功且 **flags 精确为 0**。主控预检及 local lane 准备前均只读确认；查询失败、目标退出 / 身份变化或 flags 非零会在启用此候选前拒绝。

EXE 的 NX / NO_SEH / SafeSEH 文件标志不能代替实际进程策略。本候选不关闭 DEP、不改变目标保护，不修改系统策略或游戏 EXE。未满足时继续使用上一已测候选。

## 会话与监测

主控为每个 run 生成 UUID，每次 session / restart 再生成新 UUID，并绑定 PID / creation。lane 只消费已有身份；重复主控和未退出 lane 仍由独立 lease 拒绝。

`telemetry/AI_TELEMETRY.json` 是约 1 Hz 的真实累计快照，`AI_MONITOR.json` 是实际接收者消费后生成的速率视图。接收端默认拒绝超过 2.5 秒旧样本、明显未来时间、序列或时间倒退、累计计数回退及已退休会话迟到；拒绝不推进基线。身份变化、首样本、不完整快照和合法同 tick 状态更新会重置基线，速率为 null。只给累计事件 / 节点 / 字节求差率，不把在途数量当速率，不把停止后的旧文件永久当 live。

## 交付前人工验证

- 当前 104 项执行身份的 `normal / stop / local_terminal / restart` 四门人工回执已通过；restart 含同一目标两轮。
- 五个 session 合计 local 成功快照 136 份 / 8170 DWORD、负成本目标终态 18 次，cluster 成功采用 369 次；原消费 / 释放、恢复 / free、worker 退出及遥测字账闭合。
- normal 人工 session：local 36 份快照 / 2196 DWORD，geometry RPM=0；引擎 RPM 为成本的 108 次 / 1728B。GEN 是共享的 36 次 / 73728B；完整 pack reader 为 144 次 / 75456B，阶段未分类差额为零。
- 原 owner 35 项真实私有 x86 检查、host 四份保存包 / 13 边界、DEP 接受 / 拒绝门及身份速率 15 项各有独立收据。详情和精确路径见技术报告。
- 公开诊断→lifecycle 人工全链正式 30.0044675 秒通过：local 546 条成功采用 / 输出 / 释放、546 份快照 / 33306 DWORD；geometry RPM=0，完整当前成本仍读 1644 次 / 26304B；cluster 1277 条成功采用 / 输出 / 释放。548 份发布包 / 1096 节点事后数值核对 wrong=0，2 份未采用包的 proof 保留。异常0、target 存活、detach / 恢复 / worker 清理及最终 UUID / 速率账闭合。

这些是人工目标 / 组件证据，不是新的 BF2 游戏、长局、切图或性能验收。尚不能由此推断 FPS、净 CPU 节省或整个 AI 的迁出比例。

## BF2 实机入口

使用新薄入口：

`releases/candidate/ai-joint-snapshot-20261024/Run_Combined_AI_Test.cmd`

复用当前根目录 004E 桥 `G:/BF2/AIDLL.dll`，**无需替换 DLL**。按本轮独立测试方式关闭修改器 AI 增强和自定义配装，进入有 BOT 活动且未暂停的地图后运行。准备及事后核对另计，两路共同正式采集 **30 秒**；可发布较远移动 / 攻击、改向或“跟我来”。完成后回传最外层 `Results`。

这是有界参考测试，不是常驻产品开关。公开 30 秒人工启动链、帮助 / 非法参数入口和上述首轮 BF2 实机已通过。旧 structured 候选、游戏文件和旧 DOT 技术包保持原状。
