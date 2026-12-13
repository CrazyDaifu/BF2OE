# AI异步cluster实验候选

已完成人工验证，等待本版实机。主动延后已支持请求的原生推进，用raw1/pending保留请求，外部结果就绪后原线程采用；不在游戏线程等待IPC。

运行 releases/candidate/ai-cluster-pending-20261023/Run_Async_Cluster_AI.cmd，默认8秒切回+8秒准备后正式30秒，保持BOT活动/未暂停，发几次移动命令，回传Results。

完整验证、失败退出与边界：docs/02_validation/ai-cluster-pending-20261023/REPORT.md。
协议：本目录PAYLOAD_PROTOCOL.md。修改器接入：docs/00_handoff/BF2OE_AI_OFFLOAD_INTEGRATION_20261023.md。

本版尚未实机；无FPS收益结论；旧冻结发行版和游戏磁盘文件未修改。不要同时运行其他观察/采用候选。
