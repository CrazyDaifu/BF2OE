# 扩大 AI 寻路计算迁移：variant26

本轮按用户优先级扩大可派发、可实际采用的 A* 请求类型，通信优化后置。不是完整 AI 迁移，也没有新的 FPS/CPU 收益结论。冻结 V022 不变。

## 新增范围

1. manager+2C 的替代终点集合、manager+30 的允许区域集合：复制为 owned key 数组，worker 执行候选过滤与终点判断。允许到达替代终点而不必到原始目标 polygon，末段成本仍按真实目标 XYZ 计算。每集合最多512项。
2. 已开始但未完成的搜索也可采用外部完整结果：不限于 iteration=0；只接受仍 pending、同请求代际且无限迭代/深度的晚采用，保留原 iteration。有限上限请求的晚采用保持原生。
3. 负成本起点可以向可通行邻居逃离：按原生分支使用 edge=-1 和相应累计规则；负成本候选仍被过滤。没有增加负 goal 直接失败捷径。

worker 保持最多4线程、owned地图输入；原owner验证并调用原D9740生成输出。配置采用时验证当前树大小及每个 owned key，配置树重建为相同键可采用，同大小换键不可采用；不保存旧节点地址供采用。8槽，每槽64KiB，最多201节点，原检查流容量4096字保持。

## 已执行的定向验证

- 37项原生人工宿主矩阵：201节点、3053检查字、6组FP环境、重复复用、取消/释放/清理、旧cookie、stop/ack、畸形检查流、配置变化、已完成状态、晚采用有限上限等。
- worker 14项边界用例，通过真实 Service 客户端在1/2/4线程运行，含负起点、负最终成本、替代终点、空白名单、过滤顺序和代际不匹配。
- 新链路真实接通 owned snapshot → JOB2 worker → plan → Publisher → native owner → 原D9740：
  - pending + 非空配置：52采用/52输出/52释放，iteration=17保持。
  - 替代终点：50采用/50输出，三polygon图0→1→2在1结束，真实目标仍为2。
  - 负起点：52采用/52输出/52释放。
  - 原生基线：0外部派发；强制停止竞态：9采用/9输出并正确退出。
- 启动前回执门已通过。原生payload/owner/mailbox身份与矩阵回执匹配。

这些是人工宿主/离线结果。D9740为实际原生代码，vector辅助和搜索/pool重置使用受限替身，不宣称完成实际游戏分配器与长局验收。

## 实机测试

运行 releases/candidate/ai-path-expanded-20261023/Run_Expanded_AI.cmd。
默认8秒切回游戏并准备地图，之后正式采集30秒。保持有BOT活动、未暂停；采集时发布几次移动/跟随命令。完成后回传整条 Results 路径。
不需要替换磁盘DLL。程序临时安装九处AIDLL观察/采用入口，结束恢复并核回读、释放临时内存。若出现“恢复未确认”，退出BF2后反馈日志。
不校验或记录BF2.exe哈希；依赖V022-E896 AIDLL身份与入口字节。

结果位于 temp/runs/ai-path-expanded-20261023。ADOPTION_REVIEW.json 的 expanded_coverage 分别记录晚采用、配置集合、替代终点和负起点实际覆盖；零覆盖只说明本场景没遇到，不等于功能失败。

## 保留边界与后续

- 实机尚待本候选反馈。上一compact AB没有CPU净收益，本轮不将采用数量当作AI CPU迁移比例。
- 配置复制的前后重读和采用时集合检查不是严格epoch/ABA证明；完整地图/material/cost写者版本仍未闭合。worker不读取live数组或直接写IPIMobile。
- 局部A*之外的cluster A*（4B6E0/46610）图输入、节点WORD布局和pool生命周期尚未闭合，不套用当前假节点链。
- 本轮未优化RPC/控制器开销。下一方向继续扩大真正粗重的搜索类型，待合同闭合再接入，而非仅提高派发统计。

## 原件

配置机制：research/ai-heavy-compute-20261021/ASTAR_CONFIG_EXTENSION_CONTRACT.md。
worker回执：source/candidates/ai-path-expanded-20261023/worker-extension-results/1792746961913473700/RESULT.json。
生命周期：fixture-results/1792747090835258200 与1792747141168077400。
集成：integration-results/1792747491110725300、1792747505563078400、1792747526373225400-44128、1792747505562082000、1792747505549447100。
