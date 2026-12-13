# Owned 成本表与批次通信候选

2026-10-24已完成两轮BF2实机，共30.0811084秒；本版125项身份作为后续实验基线。local1880成功＋349终态、cluster255成功，共2484结果的原消费/输出/释放闭合；1880几何/成本witness一致，1881发布成功包62586节点独立数值wrong0。成本success-pack RPM/VQE0、批锁及完整恢复通过，collector AV0/detach/游戏存活。详细报告 `docs/02_validation/ai-joint-cost-20261024/FIRST_GAME_CAPTURE.md`。无需重复本版正常同场景，下方人工与待用户说明为先前记录；后续开发从新candidate派生。

从已通过两轮实机的 `ai-joint-session-20261024` 派生。local/cluster搜索、RES3节点数值准备、有限失败终态及最多4worker保持；本轮进一步降低已迁移链的准备/通信重复工作，并增加迁移覆盖分析。不是新增一种搜索算法已迁移的声明。

地图冻结准备增加成本begin/end/capacity与ordered record pointers，沿用同次读取的成本值。成功封包不再逐请求读取活成本对象/vector/records或调用VQE，仍读取fresh GEN。原owner保留采用前全成本比较，并对新增成功校验的三层读取使用精确PC故障保护；同一次实际load生产CST1，完整proof回收后与owned预期比较。

相同cost object下begin/end或record地址重配，即使位值相同，也拒绝旧描述并请求协同STOP，需要完整停止后fresh准备。capacity单独增长不强制相等，保留原actual end<=actual capacity语义。此描述不是完整地图epoch或线程pin。保护仅覆盖新增success校验的读取，既有ready观测和原游戏后续读取仍有其原范围，不能承诺损坏指针的整个引擎可恢复。

publisher每个Connection持有一个操作互斥句柄，一批最多16项共一次获取/释放；每项仍检查目标存活和原生协议门。逐项响应顺序、失败前缀、STOP、PIN/DONE、dirty-page发布与每份完整64KiB proof保持。锁次数单独计数，不将API次数减少直接解释为CPU或FPS收益。

本轮测试保持full校验，含ORS1、CST1、原生输出/匹配释放、停止后独立数值oracle及真实速率证据。新执行代码只在本目录与新组件中，004E桥、游戏文件、冻结发行、上一已验源和BF2OE技术ZIP未改。

## 用户综合测试

入口 `releases/candidate/ai-joint-cost-20261024/Run_Combined_AI_Test.cmd`。复用根目录已部署的004E AIDLL，不需换DLL；关闭修改器AI增强与自定义兵种配装，进入同一张有BOT活动、未暂停的地图。

默认两轮各正式15秒，总正式30秒；轮间完整恢复/释放、fresh准备与重启，准备及复核时间另计。可分别发布远距离移动/攻击，再改向或“跟我来”。本次同时核成本descriptor/CST1、零成功封包成本RPM、批锁、两路采用与释放、重启和监测。回传最外层Results。

测试中不切图/重载。仍要求准确PID/creation和实际WOW64/DEP flags0，不改变目标执行保护。上一session入口保持可用。

## 人工验证已完成，游戏待用户测试

最终125项执行身份匹配五类联合场景：normal、stop、local_terminal、resident_restart、prepare。公开诊断→lifecycle入口 `launcher-results/1792808505276006000/RESULT.json` 两轮共同正式30.1056321秒：local546/cluster1279成功采用=输出=释放，546份几何/成本witness核对通过；550发布成功包1100节点的停止后独立数值wrong0。成功封包成本RPM/VQE均0。

四条formal连接共3663项操作/3118批，锁获取/释放各3122次（含4次attach），句柄创建/关闭各4次；全部完整proof实读119865344B、payload复制19792748B。速率有效段18/17，各两lane原counter witness通过；AV0、目标存活、正常detach、恢复/free/worker退出与fresh重启通过。迁移账计数核对通过，原因未记录的未发布请求保持unknown，不补成原生已完成。

组件定向、13份实际proof→协同STOP模型、五项迁移分析模型及两轮既有游戏原件回放均通过；真实CMD帮助0/非法参数2、子导入失败清理后非零通过。精确资格 `VALIDATION_CURRENT.json`，报告 `docs/02_validation/ai-joint-cost-20261024/REPORT.md`。本段为人工目标，尚无本候选游戏/CPU/FPS验收。

更多计算迁移的优先级与实际边界见 `docs/04_development/AI_OFFLOAD_NEXT_20261024.md`。正常产品额外校验OFF/debug ON、无缝切图、长局和配装开启不由本轮测试自动验收。
