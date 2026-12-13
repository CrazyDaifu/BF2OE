# 联合AI：按请求动态区域输入

修复静态桥首轮游戏在cluster内容校验处提前停止的问题。复用根目录已安装的桥DLL `004E741D…D291`，本次更换项目里的测试控制器和动态payload，不需重装DLL。

## 改动

- 原游戏owner在请求ready时将当前cluster enabled复制成独立0/1向量；每个worker job独占自己的输入。准备期地图不再决定动态enabled。
- 每份输入绑定原ready sequence、resource、owner、TID、manager、tree、graph、selector、指针/数量及input_revision。
- 采用门检查实际消费字段：firstportal/degree、firstcost、enabled零/非零、portal XYZ/destination/polygon、实际weight读集等。未消费的cluster firstpoly/npoly和padding、portal邻接padding不参与比较。
- enabled变化：旧答案拒绝、原owner刷新覆盖层、控制器回收旧槽、同原请求/新revision重算。保持pending，无游戏线程等待或超时回退。最多8次重派；取消、不可变字段变化或不支持结果显式结束实验。
- 精确记录拒绝stage/address/expected/actual以及revision；30秒同轮报告同时汇总重算、旧回复、采用/输出/释放、共享通信与异常。

测试阶段校验开启。当前不是全地图epoch、失败搜索采用、无缝切图或性能验收。

## 入口

`releases/candidate/ai-joint-refresh-20261024/Run_Combined_AI_Test.cmd`。

保持修改器AI增强关闭，使用根目录桥DLL；自定义BOT配装继续关闭。进入有BOT活动、未暂停的地图后运行。8秒切回游戏，地图准备另计，正式共同30秒。正式窗口可先发布远距离移动/攻击，再改向或“跟我来”。回传最外层Results。

旧bridge测试入口无需重复。本候选无新的DLL部署或BF2OE增量包；需要恢复根目录DLL时沿原`releases/candidate/ai-joint-bridge-20261024/Restore_Previous_AIDLL.cmd`，须退出BF2后执行。
