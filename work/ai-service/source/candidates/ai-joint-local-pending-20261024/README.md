# Local 严格异步 pending 联合候选

本候选把已准备地图中的一部分 local 寻路改为真正等待外部 worker：认领成功后，原 owner 保持 raw1/counter0，跳过原 `4B4E0` 扩展，直到外部结果被原 owner 接受。相比 CUT144，实质变化是减少这部分请求中原生搜索与 worker 的重复计算。cluster 沿用 CUT144 的外部搜索、禁用目标和不可达闭包路径。

仍使用根目录已有的 004E 派生桥 AIDLL、原共享映射、差分页发布和批次锁；无需重新部署 DLL 或修改 BF2.exe。V022 单 DLL 发行和 CUT144 实机基线保持不变。本候选已通过下述人工目标验证，尚无本候选的用户游戏回执。

## 准入与停止

local 仅认领同时满足以下条件的请求：

- 三层 ready 返回地址 RVA `481F3 / 46D26 / B43C8` 匹配；沿已确认 advance 返回点 `4B98D` 跳过本次原搜索。
- 原状态为 raw1、counter0，`maxiter=0`、`maxdepth=FFFFFFFF`。有限限额请求保持原生范围。
- 当前 tree、cost object、polygon count、polygon array、neighbor array 与本轮已复制 owned 地图描述符匹配。
- 独立 GEN 与 held 登记的 ready sequence、TID、resource、manager、owner、端点指针完整匹配。slot、指针或 token 单独相同不能认领另一代请求。

未准入请求沿现有原生路径；已经 held 的请求没有超时原生回退，也不在游戏线程忙等。原 owner 在等待、采用前及提交前核对身份；变化、无法安全保持 FP 状态、worker 不支持的结果、确定的 host 拒绝或队列满，均显式记录故障并协同 STOP。本轮实验随后沿原 owner 生命周期停止、恢复入口并释放资源，不猜测失败状态或伪造完成。

原消费者、取消、owner 匹配释放、成功路线转换和负目标终态保持原权责。held 只是主控元数据，不进入 JOB3/RES4 数学输入，不代表对象线程 pin 或完整地图 epoch。

## 状态账、计时和监测

新增 local `REQUEST_FLOW.json`，为每个观察到的请求保存派发、回复、排队、封包、发布、采用、拒绝或 STOP 尾部去向。先完成 owner 关闭，再排空全部 worker 回复，最后封账；不能把尾部未发布回复算成采用，也不能因正常 STOP 伪报 pending 故障。cluster 没有新增同款状态账。

`ADOPTION_REVIEW.json` 将 advance 间隔分为 `pending / adopted / native`，pending 不混入 native residual。间隔仍包含 hook 和调度，不是纯搜索 CPU 成本，也不是被省去工作的反事实测量。

实时监测新增 local held ready、实际等待 skip、故障、主控已识别 held 请求和 active held。最终计数读取已保存的原生 header，与消费/释放账及遥测核对；`held_ready` 与主控已标记请求允许因 STOP 尾部不同，不能强制相等。`active_held` 是停止前主控快照，不能据此判断卸载后的对象泄露。

测试阶段继续保留完整 ORS1/CST1、材料、路径、数值和 proof 校验。这里没有切换修改器最终发行的默认校验策略。

## 已验证范围

- 156 个执行输入、20 项组件资格和 13 个联合人工场景通过；另有 51 项私有 x86 原生检查、18 项 host 检查、16 项 local publisher 状态账检查。
- 最终公开入口人工目标两轮各 15 秒，共同正式时长 `30.082812` 秒：local 1926 成功，cluster 428 成功、427 禁用目标、428 不可达闭包；共 3209 次采用、原消费、匹配释放闭合。
- local held ready 1930，实际等待 skip 981，与人工目标真实 `B4150` 的 pending steps/polls 981 对齐；fault、GP/FP/PC/参数/状态错误均为 0。每轮有 2 个 STOP 尾部 held 未采用，状态账明确记录 publisher stopping 拒绝；两轮全部请求有去向，unclosed 为 0。
- 963 次带材料覆盖成功采用；1926 个 local 包、4815 节点的停止后数值复核错误为 0。两轮重新准备、监测速率证据、恢复释放、worker 退出、异常采集器 detach 和目标存活检查通过；人工 `child_import_failure` 按预期失败且采集器清理完成。

公开人工入口原件：`launcher-results/1792816186756042700/`。详情和证据边界见项目 `docs/02_validation/ai-joint-local-pending-20261024/REPORT.md`。

人工目标不等于真实地图、换图、长期稳定或性能验收。未宣称迁出全部 AI、全部 local 请求、精确复现原生搜索策略或获得 FPS 收益；材料/成本仍缺完整全图版本与 ABA 保证。

实机入口：`releases/candidate/ai-joint-local-pending-20261024/Run_Combined_AI_Test.cmd`。使用同一有 BOT 活动的未暂停地图，两轮各 15 秒，准备/复核另计；关闭修改器 AI 增强及自定义兵种配装，回传最外层 Results。保持根 004E，不自动整理或更新 BF2OE 技术包。
