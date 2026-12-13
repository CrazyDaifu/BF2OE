# local 当前负成本终点的失败终态

2026-10-24，新候选组件。未改游戏文件、冻结 V022 或旧实机候选；不得把本目录人工结果当实机或 FPS 收益。

## 新增计算域

worker 明确返回 `negative_goal` 后，原游戏 owner 只接纳：当前 start/goal 不同、config2C/30 都为零、当前 selected goal cost 是有限严格负值、同一请求 generation/owner/manager/goal node，raw1 且 iteration0。原 owner 按真实 goal polygon material 找当前 selected cost vector 的 record，并重新比较 record pointer 与完整 float bits；准备图的 -1 本身不构成采用证据。

采用只将 raw status 写3，不写 result、不构造 fake chain、不更改 OPEN/CLOSED/scratch，也不新增 local hold。随后保持原普通 B4150 失败消费及 owner 匹配释放。材料/成本重开放或变化、已经推进、取消/代际变化、配置变化、未知 caller 均拒绝该终态，local 原生继续。`disconnected`、limit 和一般 blocked 不接管。

这是与 cluster disabled_goal 相同边界的**当前状态 fail-fast 策略**。它改变原生搜索继续等待未来材料开放的机会，不能描述成完整原生搜索时序等价、全地图 revision 或 frontier/FPU 等价。该策略域已由本轮产品主代理确认。

## ABI

- 外层保持 variant26、9个原窗口、`SIZE=0x490000`，现有根目录静态桥 DLL 无需改动。
- 64KiB slot 原成功布局保持；原 `+64..78` 仍为6个 XYZ DWORD。
- 未用头 `+C4=NGT1`、`+C8=1` 标记终态。
- 没有 fake node 的 `slot+4400` 区保存 material、cost bits、当前 record、terminal_consumed、result_before、observed_raw、release PC、goal row、owner 写入的 expected release PC。
- `GEN+1C` 在旧 local payload 中未用。新组件只将它用作已闭合 caller 资格，不表示 hold：ready 原 SP 的 `+8=module+481F3`、`+28=module+46D26`、`+60=module+B43C8` 全匹配才写1；代际提交仍最后写 sequence。读取前确认范围不越 TEB StackBase。未知链不会接管终态。
- 成功采用、成功 fake-chain release、普通事件环与静态桥外层协议保持原范围。

独立接口 `terminal_mailbox.py`：

```python
packet = pack_terminal(request, answer, reader, allocation_base, slot_index=0)
is_terminal(packet)
decoded = decode_terminal(proof)
verify_terminal(proof, answer=None)
```

`verify_terminal` 对采用要求 raw3、terminal_consumed/skip/release 各1、零路径输出、原 result 保留，以及实际 release PC 等于原 owner 写入的 `module+B43FD`。成功 `pack_plan` 继续由独立成功 mailbox 负责。新 reject reason12 为目标输入变化/重开放，13为终态证书，14为未闭合 caller。

## 定向验证

`build_fixture.cmd` 构建隔离 x86 fixture，`test_native.py` 运行22项检查，结果见最新 `fixture-results/*/RESULT.json`，`qualification.require_validation()` 绑定当前5项执行身份。

- 实际 E896 preferred-base 只映射 PE 原件；实际 D9435→D944F/D945A/D961E、D4530、DA680 和零常量在本机 x86 进程执行。允许分支的末端分类器是明确的 synthetic helper；不运行未知 frontier。-1及最小负 subnormal 拒绝；+1/±0不拒绝。
- 新 owner payload 真正执行采用、拒绝、release 观测分支；材料/成本重开放、已经 advance、配置、GEN、goal ID、未知 caller 和非有限/负零不采用。所有这些分支检查非返回 GP、x87/XMM/MXCSR 保存。
- 该独立 fixture 的 ready stack 是在真实线程栈中建立的有限合成 caller 帧，只检查资格门，不宣称原函数完整 call chain 已验；联合 fixture 应由原 `B4150→46C70→48120→47E70` 产生三个真实 return PC。
- 原 raw3 wrapper/consumer/matched-release 16项有限原字检查复用 `ai-failure-owned-20261024` 原件，本组件不重跑整套旧矩阵。完整 allocator/全消费者/真实导航服务不是本目录验证范围。

## 资料来源与 usage 状态

本轮实际查询 `show AI:C495`，已证实 BYTE/STATIC，适用 V022 E896 SHA256 `E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81`，PE32/i386，地址均 RVA，preferred VA 为 `10000000+RVA`。关键入口 D9370/D944F/D945A、DA680、4B4E0/4B6BA；未跨 EXE/AIDLL 身份套用。

本项目 `research/ai-heavy-compute-20261021/NEGATIVE_GOAL_CONTRACT.md`、`NAV_SNAPSHOT_NATIVE_SCHEMA.md` 提供负成本先于 goal 判断、同 polygon 与 config 例外、字段布局及动态未来等待边界。实机 request25927 的 blocked→原生 raw3 仅为新研究线索，不是一般 blocked 等价证明。

本轮只 query/show 消费中央资料，未登记中央事前 usage 预期，也未写中央 usage/claim/DB；不追补历史预期。新 fixture 原件留本组件；公共 usage 提交与 writer 依中央 registry/既有 main 路由，由产品主代理汇聚处理，不重复计票。
