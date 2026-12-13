# ai-joint-bridge-20261024

从实机通过的ai-joint-native派生，首次将静态AIDLL桥与共享映射接入联合计算。公开入口见 `releases/candidate/ai-joint-bridge-20261024/README.md`。

组件：

- `../ai-aidll-bridge-20261024/`：V022追加native无CRT代码、17个永久dispatch／原指令trampoline、版本化控制表与显式映射OPEN/CLOSE。
- `../ai-bridge-owner-20261024/`：x86 LAA原生owner。冷路径操作Control；formal buffer本地映射，非buffer地址保留RPM。Frozen只切表，不在Frozen内创建目标控制线程。
- `../ai-shared-mailbox-20261024/`：x64共享访问DLL、Python reader与publisher兼容接口；publisher无子进程。
- 本目录：准备、两lane worker管理、共同QPC起点、最终排空及报告。控制器仍为Python，formal payload仍按目标地址生成到映射，尚未变成完整自包含产品运行时。

当前61项执行身份、五项新联合门见 `docs/02_validation/ai-joint-bridge-20261024/VALIDATION_CURRENT.json`。`run.require_validation()`只读新门及有效旧组件回执；不启动游戏。定向人工入口 `test_lifecycle.py normal|stop|restart|prepare|controller_loss_active`。

游戏测试仍保持校验。未来BF2OE普通模式关闭额外内容比对／debug开启的约定不变；必要生命周期同步不能随debug关闭。本阶段未扩大失败搜索、完整map epoch、其余AI内核范围。
