# Worker 数值准备与统一运行结构

新候选 `ai-joint-structured-20261024`，保留已实机的根目录 004E AIDLL 桥和两路原 owner 协议，不需要安装新 DLL。

2026-10-24：首轮实机共同30.014秒通过，local1606成功＋67终态、cluster251成功共1924项对应消费/释放，1606包42807节点数值wrong0，实时监测对账及恢复/退出/异常采集通过；见 `docs/02_validation/ai-joint-structured-20261024/FIRST_GAME_CAPTURE.md`。本版无需重复同场景。跨独立run的遥测nonce唯一性列为后续缺口，本局通过不扩大到持续/跨run接入。

用户首测遇到的lifecycle导入冲突已修复；遥测改为私有精确加载，入口资格/coverage不再依赖裸模块名。91项当前身份及完整诊断→lifecycle人工30秒链通过，诊断失败也会在清理后返回非零。仍使用下方原CMD，详见 `docs/02_validation/ai-joint-structured-20261024/CMD_IMPORT_FIX.md`。

本轮把 local 门户中点、距离/坡度成本、binary32 节点准备移入原 worker 池；host 只作结构/拓扑验证、整数重定位与提交。统一组件选择同时供启动、运行身份和验证门使用；增加真实 1Hz 会话/lane 遥测，最终与采用/消费/释放账对齐。

这是进一步迁移此前 host 上的准备计算，没有新增一类被替代的游戏 AI 内核。两路总计算线程上限仍为 4。测试校验保持开启；worker 数值独立核对放在采集停止后，不在 live publisher 重算。

入口：历史资料 `Run_Combined_AI_Test.cmd`（未随包）。准备另计，共同正式 30 秒，随后自动停止、恢复、排空、核对。关闭修改器 AI 增强及自定义兵种配装，保持 BOT 活动地图。回传最外层 Results。

运行中的小快照为每轮 `telemetry/AI_TELEMETRY.json`，独立于事后样例；缺失/陈旧显示未知，清理与线程退出只认真实回执。当前是研究候选，尚未合并 BF2OE，也未实现无缝切图或普通模式关闭昂贵校验。

实现、定向验证和结果边界见 历史资料 `REPORT.md`（未随包）。上轮已交付 DOT 的 ZIP 保持不变，不自动生成新技术包。
