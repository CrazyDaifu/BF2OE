# Local 取消退休竞态修复候选

修复 local pending 首轮实机中 request 2101 的假故障：原生已经处理真实取消并匹配释放，packet 返回合法 `retired_unused` proof10；主控尚未消费取消环事件，仍将请求视为 active held，提前停止了整轮。原件见项目 `docs/02_validation/ai-joint-local-pending-20261024/FIRST_GAME_CAPTURE.md`。

本候选只修改 joint Publisher 对已验证退休 proof 的分类和 local 状态账，不修改 native/host Tracker/worker、004E 静态桥 DLL 或 BF2.exe。严格 caller、prepared owned map、默认 limits、GEN/held 门、原 owner 采用和完整测试校验保持。selected held 仍只是一部分 local 请求；已有 cluster 计算和 CUT 路径沿用。

## 修复范围

只有完整通过原有 terminal/snapshot/proof 校验，并满足 state5/reason10、attempts0、committed0、skip0、`consume_post_count=0`、`release_count=0`、`proof_error=0` 的“未尝试采用即已退休”记录，才结束 packet 并记 `native_retired_unused`，不触发 `_abort_held`。

保留 `reject_reason=10` 与 `reason=retired_unused`，新增 proof 标记 `native_retired_unused`、Publisher 同名独立计数以及 local flow 同名状态。它不计入外部结果的采用、消费或匹配释放成功数；也不直接写 Tracker 的 `r.retired/canceled`，不补造环事件。原生 proof 证明 packet 已安全退休，不能由主控暂时没看见 cancel 否认该终态。

真正的 owner 拒绝仍协同 STOP，包括其它失败原因，以及带采用尝试或异常状态的 reason10。unsupported 结果、队列满、配置/身份异常的 active held 请求仍无超时原生回退。本修复不增加忽略所有拒绝的开关。

## 验证与使用

19项Publisher定向检查、4组真实原件回放、13类联合场景和公开入口两轮30.128819秒人工测试通过，156执行输入/20组件匹配。真实126包重放为116成功、9终态、1正常退休，无误STOP、状态账闭合；公开人工目标3230结果消费释放闭合。构建验证见 `docs/02_validation/ai-joint-cancel-race-20261024/REPORT.md`。

首次完整游戏回执 `1792818016747729900` 两轮共同30.0858909秒通过：local3058成功＋366负目标、cluster394成功，3818结果原消费释放闭合；20次真实取消退休及同资源后续新代全部正确收尾，59次等待跳过、故障0。完整校验、监测及8次prepare/formal恢复释放通过。本候选成为最新完整两轮实验基线；相同正常场景无需重复。游戏原件和限制见 `docs/02_validation/ai-joint-cancel-race-20261024/FIRST_GAME_CAPTURE.md`。材料覆盖、cluster失败/闭包及动态刷新本局未触发；不提供FPS结论。

仍使用根004E DLL，保持本次已验执行源。测试条件为关闭修改器AI增强及自定义配装、同一活动未暂停地图；V022单DLL公开发行及BF2OE技术包不变。

入口：`releases/candidate/ai-joint-cancel-race-20261024/Run_Combined_AI_Test.cmd`。本候选替代上一轮local-pending测试入口，不覆盖其执行源或失败记录。

不宣称修复已消除所有竞态、迁出全部 AI、精确等价原生搜索、换图/长期稳定或获得 FPS 收益；不自动整理 BF2OE 技术包。
