# 4.9.5 有界依赖检查

入口：`python -B build-tools/feature_relations.py`，最终产物检查加 `--built`。
负向回归：`python -B build-tools/test_feature_relations.py`。
影响提示：`python -B build-tools/feature_relations.py --changed work/bf2-native/settings-registry.json`。

范围仅覆盖清单登记的 settings、共享 Hook、姿态/输入意图、Profile、Host UI、资源计划、播放回执/弹药/显示时钟等关联；不是全项目自动依赖发现器，也不是所有功能开关组合的运行时兼容性求解器。这里的冲突检查针对声明的接口、构建所有权和写入范围，不保证能拦截所有行为冲突。`feature-relations.json` 登记接口、依赖、顺序、读写状态、所有者和测试路径（接口名是经审阅的声明，不能自动证明二进制调用约定），不复制设置字段表。影响闭包沿 requires、after 和写入→读取/共写关系传播；合法读写环不等于非法初始化顺序环。变更影响提示要求审查已知消费者，不要求消费者文件必须全部修改。可选且未使用依赖不会阻断；存在的依赖必须匹配接口。

设置字段仍以 settings-registry.json 为唯一来源；检查实际生成 JSON、C++ 成员/默认值与最终 C# word 位置、保留槽。内部 CV129 ABI 与稳定 EXE 设置持久化协议分别管理，产品版本不等于任何一种协议版本。关系清单不分配新偏移。以冻结 C2 的字段/类型/偏移/保留槽布局摘要防止同步改错多个生成物；标签和默认值不在此布局摘要内。

现有 verify_feature_contracts.py 继续检查实际注册的共享 Hook 所有者、参数范围与条件写入覆盖。最终 gate 读取实际 catalog.bfc，额外核验精确 baseline SHA/长度、每个 OwnedSite 的完整字节范围与 baseline pattern、条件字节长度。两个独立 OwnedSite 不能交叠；条件状态是同一所有权位置的替代字节，不误认为两个同时写入者。

资源检查读取真实 ZIP 的 meta/manifest.json，逐项检查路径、长度、SHA256、包内依赖。`mod:` 引用是运行时 MOD 外部前提，不能在构建时谎称已满足；未声明/未启用的外部资源不扫描。Profile 仍复用现有共享解析器和注册回执，不引入另一套 Profile 格式。

source_preflight 在构建前运行来源检查；最终 catalog、C# 和 ZIP 生成后再运行最终检查，失败不会进入发布打包。此处没有声称游戏写入为原子事务，也不代替已有应用前校验、回滚或真实游戏测试。测试在临时副本变异真实注册表生成物/资源包，包含缺依赖、错接口、顺序环、独占写入冲突、错字段、重叠范围、错 baseline、缺资源与未使用可选项。

## 源码优化阶段补充（不构建 EXE）

修改影响现在同时登记生产源文件与测试文件：改测试也会提示对应消费者，避免只换 mock 后忘记重审真实接口。输出 `reasons` 是首条传播路径的一组原因，`unmapped` 是未登记文件，**不会把未登记当作“无影响”或自动失败**。Windows 风格相对路径会归一化；注册的必要源码/测试文件缺失才阻断。`testRequirements` 区分便携夹具、Windows UI、需要已编译 native 的 ABI 检查；列出测试不等于已运行或已通过，source gate 不会自动触发 EXE 构建。

本次对真实漏检补关联：

| 边界 | 生产来源 | 必须审阅的测试 |
|---|---|---|
| 按值 field → 姿态操作 | runtime.cpp 的实际 accessor | test_495_sprint.py 借用 accessor，生产头编译，禁止引用 mock 掩盖按值赋值错误 |
| 物理键 → Hybrid/Toggle 有效意图 → 起身事务 | runtime.cpp / ProneSprint.h | 同一 sprint 夹具提取实际 HybridStep、ToggleStep、reset；不复制第三份模式语义 |
| actor/ring/epoch → 起身请求 | ActionCore.h / ActionFrameIdentity.h / EngineAdapter.h | sprint 身份切换消费者回归；引擎访问仍模拟，未声称完整身份集成测试 |
| 注册表前置文案 → 只读行 | settings-registry / generate_settings / MainForm | Verify494.cs 当前完整投影 + test_ui495_source.py |
| 两列 → 单一草稿与选中行 | MainForm FeatureColumnViews | Verify495Layout.cs 实际选择同步；源码字符串检查不能代替 WinForms 测试 |
| Profile / 资源计划 | 真实 Parser/Policy/Registration + Host ProfilePreflight/ResourcePlanner | 既有 Profile 和设置检查；仍按可选功能条件规划资源 |

`fixtureBindings` 只验证指定夹具声明借用的实际 provider 文件和函数签名仍关联；会拦截签名漂移、引用 mock 替换签名的已知回归，不声称通用证明任意测试没有伪造行为。完整正确性仍依赖生产头编译与实际回归。ActionCore 中未接入生产调用的 Coordinator/PendingIntentSlots 原型不作为“已生效统一仲裁器”登记；常驻输入采样不等于强开可选动作。

新增的关联不等于新增可开关特性：精确播放成员回执（RootPlayedMember）、动作 owner、RoundAmmo 读写/快照、PresentationClock 显示时间是已存在的机制。清单给出 `coverageNotes`：真实 owner 生产头已有专测（见下文）；Bolt 提取测试不能代替所有 Reload 消费者；弹药/显示消费者夹具仍使用身份替身。没有专测的边界明确记录缺口，而不是借一个无关测试冒充验证。

动态准星依赖 renderer attachment，后者由条件共享 `native-startup` 安装；新窄测试负责注册表→生成表达式的消费者组合，**全部消费者关闭仍应关闭**。这与必装 Hook 不同。`aim-mode-hud` / GenericHolster SideZoomLod 此前最窄拆为 `zoom-lod-shared`：只管一个 setZoomLod 位点；最新五项固定策略使 AimModeSwitch 恒定可用，旧谓词被证明折叠为 true（见末节），不据此修改其它可选玩法。

`reviewedConditionalGroups` 只列本轮已审阅的条件共享组名；所有者与表达式仍从原 registry/contracts 读取，不增加第二套消费者表。源码门禁检查这些组的所有者一致、source/current 投影一致、不能误标 mandatory 或丢失条件。历史 source/current 含不同语义的其它组不套用此规则。消费者组合及单个 Hook site 边界由对应窄回归测试负责；此检查不是任意布尔表达式求解器。

UnifiedDisplayScope.h 已纳入显示链的来源映射；它的线程/嵌套/恢复顺序由真实读取该生产体的现有 cache 与 SIDE/Bolt 夹具覆盖，不再让该修改静默落入 unmapped。

## Owner / 单点 LOD 本轮集成

`ActionBareOwner.h`、`NativeIdentityCell.h`、`ActionOwnerSession.h` → `test_owner_lifecycle.py` 已登记，夹具直接编译三份生产头，19项覆盖同址身份更替、成员切换、空/失效引用、component/context、引用保留/释放等。原“完全无 owner 专测”结论已撤销；引擎内存与 Get/Free/field/method 仍为适配替身，不证明并发、x86 ABI或所有真实消费者生命周期。

`zoom-lod-shared` 同时关联跨平台 `test_lod_shared_dependency.py`（8组合、精确stock/site所有权、生产装配条件）及 Linux `run_lod_shared_linux.py`（实际SideZoomLod生产头、引擎/身份替身）。此前两个已审条件组已按新授权迁移（见下）：native-startup仍条件共享，zoom-lod-shared归入固定策略；本轮不运行最终built gate，不以旧产物当当前结果。

## 五项固定可用策略（最新授权）

仅 registry `fixedFeaturePolicy.fields` 中五个既有键固定为其批准值；其它可选 bool 不得顺带全开。源码gate从这份单源键表映射property，以保守常量折叠证明标记的11个共享组只靠固定值即可为真；未固定的变量保持未知，不赋true。

`zoom-lod-shared` 已退出 `reviewedConditionalGroups`，转由固定策略合同检查原表达式、current=true和owner一致性；保留单site边界窄测试。`native-startup` 保留条件合同，DynamicCrosshair仍可关闭。玩法固定与mandatoryInfrastructure基础常驻是不同分类，不能互相偷换。

内部设置语义20不改变CV129/644B/161words或稳定键/偏移。Verify494的“全部关闭”现在指输入仍全部关闭，经真实ValidatedSettings克隆归一后仅五项恢复，raw保持原值、其余可选仍关；真实PE逐组核验必装site。另以生产SettingsRecord.ReadPayload验证18/19/20旧关值读取及FORCED_REQUIRED_FEATURE来源。上述C#测试需下一次授权构建后执行，本次源码通过不冒充已运行。旧EXE原先关闭的事实不能由规范化snapshot抹掉，UI应根据来源显示需要应用。
