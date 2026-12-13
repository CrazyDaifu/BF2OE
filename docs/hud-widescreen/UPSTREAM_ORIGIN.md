# 上游源码参照来源

- 仓库：https://github.com/marekzajac97/BF2-HUD-fix
- 获取日期：2026-10-23；master文本快照，未锁定commit。
- 原文包括 `README.md`、`hud_config.txt`、`hudfix/` 下本包列出的选定源码；不是完整可构建上游仓库。
- 许可：随附原始 `LICENSE`（GNU GPL v3）；不要去掉来源/版权。复制或派生代码时按该许可处理。
- 用户提供的 `BF2UpgradePatch_1_5_0.2.7z` 没有C++源码。本快照为同族实现的参照，不证明它与该7z内ASI逐字节或逐分支对应。
- 原README里的第三方安装方式只作原文保存，不是本任务的安装指令；BF2OE复用自己的native载体。
- VA常量、指针链和结构字段须在实际产品canonical核实。HUD之外的FOV、水面、联机解锁及额外准星补丁不在本次合并范围。
