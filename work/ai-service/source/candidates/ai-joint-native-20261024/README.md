# ai-joint-native-20261024

首轮实机已简要复核通过：共同30.0155912秒、1393次采用/输出/匹配释放，native封包1160/1160。范围见 `docs/02_validation/ai-joint-native-20261024/FIRST_GAME_CAPTURE.md`，不要求重复相同测试。

从首轮实机已通过的 `ai-joint-pipeline-20261024` 新建。当前54项执行身份，local/cluster仍variant26/29，原游戏接管范围、payload、worker、输出/释放与有限生命周期不变。

新增：

- `../ai-native-mailbox-20261024/mailbox.py`、`backend.py`、`native_mailbox.dll`：local纯数据封包与原有读取／比较流程转native；显式绑定已有native plan helper。
- `../ai-native-io-20261024/publisher_connection.py`、`packet_codec.dll`及两lane `observer_timed.exe`：owner现场控制头/槽位批读、真实API请求计数；PWB2格式和完整packet/proof保持。

本目录local/cluster observer是上述组件的二进制副本。构建来源分别为组件 `build.cmd` / `build_owners.cmd`；不要用本目录fixture构建命令覆盖实际owner。

`run.require_validation()` 只读组件定向回执与本版normal/stop两门，复用上一pipeline已有故障、重启及collector设计证据，不重新运行旧整套。54项身份及本轮结果见 `docs/02_validation/ai-joint-native-20261024/VALIDATION_CURRENT.json`。

正常短检查local36/cluster86采用输出释放；主动停止local12/cluster28，均恢复/free，原寄存器/FP人工宿主检查通过。本版未再重跑三轮launcher、512长链或完整30秒人工collector；它们沿用未改部分的旧证据，不能写成新版本又跑过一次。

公开入口 `releases/candidate/ai-joint-native-20261024/Run_Combined_AI_Test.cmd`，一次正式30秒。当前测试校验保持开启；未来BF2OE默认关闭额外内容校验，debug监测再开启，见 `docs/04_development/AI_OFFLOAD_VALIDATION_MODES.md`。
