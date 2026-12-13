# ai-joint-pipeline-20261024

有限联合实机候选：local variant26 + cluster variant29，最多4个计算worker、同一正式30秒窗口。沿用上一实机通过的搜索接管与原owner提交合同，新增native host路径准备和PWB2通信。

首轮实机已复核通过：共同30.0099204秒，2331次采用/原生输出/匹配释放，批量省2126次往返组；同数据payload较PWB1少64.48%。最新范围与边界见 `docs/02_validation/ai-joint-pipeline-20261024/FIRST_GAME_CAPTURE.md`。不需重复本版同场景，游戏性能未验。

用户入口：`releases/candidate/ai-joint-pipeline-20261024/Run_Combined_AI_Test.cmd`。
实施、定向回执及边界：`docs/02_validation/ai-joint-pipeline-20261024/REPORT.md`。

## 组件和构建来源

| 内容 | 实际来源 |
|---|---|
| local/cluster observer_timed.exe | `../ai-publisher-batch-20261024/local/` 和 `cluster/`；组件内CPP、batch_service.inc、publisher_wire.hpp、packet_codec.hpp与build_owners.cmd |
| PWB2 Python连接与x64 codec DLL | `../ai-publisher-batch-20261024/publisher_connection.py`、`packet_codec.dll`、build_codec.cmd；本目录adapter加载原组件，不单独复制DLL |
| local native owned plan | `../ai-native-plan-20261024/plan.py`、`native_plan.dll`；组件build.cmd，x64 `/fp:strict` |
| binary owned search workers | `../ai-worker-transport-20261024`；沿用已核的两路算法和服务 |
| cluster512 payload/mailbox/reader | `../ai-compute-batch-20261024`；64KiB槽、每lane0x490000申请不增加 |
| 停止后失败覆盖 | `../ai-failure-owned-20261024/failure_summarize.py`；纯数组输入，不访问游戏 |
| 人工宿主 | 本目录fixture_joint/fixture_joint_long源码；对应build_fixture.cmd、build_long_fixture.cmd |

两个observer是已通过组件验证的二进制副本，不是由本目录fixture构建命令生成。重建应先到组件目录构建，再明确复制这两个文件；变化后原身份回执自然不再匹配。普通运行只读现有验证回执，不自动重编译或重放测试。

## 验证入口

同一个bundled x64 Python，以 `-X utf8 -B` 执行：

- `test_partial_batches.py`：local非事务批次ledger分支。
- `test_cluster_partial.py`：抽取实际cluster控制块的分支检查。
- `test_lifecycle.py CASE`：九项真正native人工联合门。
- `test_long_joint.py normal|grow`：512节点实际采用／原生输出／匹配释放。
- `test_launcher.py`：公开lifecycle入口的三次有限重启。
- `test_diagnose.py`：真实collector四边界，AI部分为stub。
- `test_combined_entry.py`：真实collector、owner、worker及完整共同30秒；仅发现目标和地图输入替换为人工宿主。

实际执行身份由run.identity与组件qualifications绑定；BF2.exe不作哈希，使用PE、相关窗口和进程实例检查。AIDLL仍按V022 E896身份限定。不要用SOURCE或V021地址扩展当前允许范围。
