# 联合AI：禁用目标的失败终态

承接`ai-joint-refresh-20261024`。上一游戏因目标cluster1051禁用、worker返回尚未支持的disconnected而主动停止。本候选补充有独立原生依据的窄域`disabled_goal`，不把一般disconnected/limit直接当原生失败。

## 行为

- worker检查合法ID与有限XYZ后，只有`start != goal && owned_enabled[goal] == 0`才返回disabled_goal，0扩展，证书读集仅目标enabled。起终同cluster及禁用起点不误判。
- 原owner核同generation/owner/TID/manager/graph/端点、raw1/iteration0、revision与typed输入，再重读当前goal仍0才写raw3；不构造路径，不修改原result/counter/容器。
- 原B33E0处理失败、原47F90匹配释放和下一请求reset继续执行。terminal采用/原生消费/释放与成功采用/输出/释放分别统计。
- 提交前目标重新启用时拒绝旧终态，沿已有覆盖层刷新和新revision重算；保持pending，不改走超时原生回退。其它无法提交的结果仍明确结束实验。
- 测试校验保持开启；静态桥DLL、两路四worker和共享映射机制复用。

这是以提交时目标仍禁用为依据的fail-fast策略，不声称保持原生未来可能重开放目标的完整调度时序。

## 实机

无需换DLL。继续根目录`G:/BF2/AIDLL.dll`已装004E桥候选，修改器AI增强关闭、自定义BOT配装关闭。

进有BOT活动、未暂停的地图，运行`releases/candidate/ai-joint-terminal-20261024/Run_Combined_AI_Test.cmd`。8秒切回游戏，准备另计，正式共同30秒；可发布远移动/攻击，再改向或“跟我来”。回传最外层Results。

一次同时检查两路成功计算、禁用目标终态、目标重开放时刷新、共享通信、取消/复用、恢复和异常。没发生的分支按未覆盖报告。原生25项、worker边界、host12项、联合normal/stop/goal_terminal已经通过；这是人工/离线验证，游戏与性能待测。具体见`docs/02_validation/ai-joint-terminal-20261024/REPORT.md`。

本次没有游戏文件写入或BF2OE增量包。恢复根目录DLL仍使用旧bridge目录的`Restore_Previous_AIDLL.cmd`，退出BF2后执行。
