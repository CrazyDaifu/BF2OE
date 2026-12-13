# R3 弹药分类与 HUD 身份闭合

## 修复范围

仅改变 `RoundAmmoRuntime.h`、`RoundAmmoDiagnostics.h` 与 Host 的 `AmmoSnapshotDecoder.cs`。没有新增游戏 Hook，没有改 CV、284 字节/version 1 快照 ABI、用户配置或弹药模板。

1. 修复 HUD 传入的 GenericFireArm 与弹药实际 owner 未闭合的问题。旧代码可从错误 consumer 读到另一把武器的合法账本；现在必须等于已经验证的 owner 的 `+0x170` 接口。该检查不把完整 weapon 指针误当接口，也不强制改用本地主武器。正常次武器、非当前武器和没有本地 actor 的有效 consumer 仍通过。
2. 修复选中武器持有过期 ammo 引用时，诊断把其他 owner 的账本标为 eligible、却没有有效 reserve 字段的矛盾。
3. HUD、诊断与写入准入共用有界分类入口。HUD 不再为读取备用量重复求和。诊断区分 live shared source、reverse shared target、无限弹匣、单槽原生机制、容量/当前/备用/槽数错误以及 consumer-owner mismatch。

## 不变的安全和机制边界

- 只有经过原有 session、DefaultAmmo vtable、双向 owner、Soldier parent/type、GenericFireArm query、有效库存遍历与 FireComp 等门的普通有限整匣池，可以进入写入账本。
- live `ammo+0x48`、声明共享名 `template+0x58`、已知反向共享目标、未知或未就绪类型继续拒绝。未扩大 sibling subtype 探测范围。
- `0x8F5798` 和其他未知组件仍在 RoundAmmo 分类入口直接拒绝。旅行者对保留槽 4..8 的既有窄只读检查没有修改，不能视为 ledger 写入支持，也未重新认定该 vtable 的中央身份。
- `reloadAmount==1` 的诊断可读备用 `count-1`，不把存储的 token 数值求和为子弹；写入和 HUD 都保留原生回退。其他非零值仍保持已有保守回退，不借本轮改变其运行机制。
- 没有把 `canBeRefilled` 当当前需求；没有依靠它授权写入或扩展 subtype。
- Fill 是唯一记账提交点；快速弃弹仍须既有 accepted/owned Play receipt；共享、infinite 与 owner 保护没有放松。整匣守恒核心、原生 vector Insert 分配、NeedSupply/Supply 双端适配、preview 只读、膛内阈值和无 CRT 路径保持不变。
- 诊断仍为 opt-in 最新一次快照，revision 只保护发布；底层引擎字段是顺序观察，不是原子生命周期证明。

## 定向验证

新增入口：`tests-unified/run_round_ammo_classification_u493.py`。依赖已安装的 Python、g++ 与 Unicorn；入口不会安装依赖，不打开 BF2 EXE/DLL，也不运行旧脚本。它重新编译作者自有的 freestanding i386 fixture，仅模拟该新生成 ELF。引擎 API 和对象生命周期均为明确替身。

常规执行：

    python tests-unified/run_round_ammo_classification_u493.py

如 Unicorn 安装在单独路径，按本机实际位置设置 `PYTHONPATH`，而不是依赖某个开发机绝对路径。

旧版反例复现（旧源仅作为只读输入，先复制少量头到临时夹具目录）：

    python tests-unified/run_round_ammo_classification_u493.py --baseline-probe --baseline-root <R2完整源码根>

本次结果：

- 旧源反例：错误 HUD consumer 被接受，reserve=60；错误选中 owner 被诊断 eligible。两项都已由替身实际复现。
- 新分类 fixture：122 项通过，覆盖合法接口、次武器/非当前 owner、错误 consumer、共享源/声明未绑定/反向共享、类型未就绪、repair/unknown subtype、infinite/单槽、坏 vector/容量/槽值、token 只读与最大有界配置。
- 关联 production-header fixture 分别通过：ordinary runtime 42、fast runtime 65、真实模板样本 34、opt-in snapshot 22。
- Native reason 与 Host 标签映射、固定 ABI 的静态合同检查：12 项通过。保留旧 reason 0..14，细分原因追加 15..23；兼容旧版混合原因标签，不改历史快照含义。

## 尚未验证

以上不是游戏运行，也不是引擎完整生命周期/网络同步证明。Windows/MSVC 全构建由整体 R3 集成流程负责；本目录的定向 fixture 不替代它。未重新执行或逆向任何 BF2 二进制。实际游戏 HUD、任意模组、死亡/拾取/复制/存档、所有 subtype 和网络路径仍不作新增兼容承诺。
