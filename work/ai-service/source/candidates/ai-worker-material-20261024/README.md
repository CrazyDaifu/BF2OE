# 请求级 endpoint 材料快照 worker

2026-10-24，从冻结 `ai-worker-prepared-20261024` 新建。成功搜索策略、数值表达式/float32存储点、owned配置、线程池和有限负目标证书保持；新增每请求材料 overlay。没有修改游戏、旧worker/候选或发布包。

## 合同与接线

`service.Service`、`Clock`、`submit(batch_id,jobs)`、`drain()`、`finish()`、`metrics()` 保持既有调用方式。输入/回复新增：

```python
material_overrides = [dict(polygon=3962, before=0, after=1)]
```

最多2项，按polygon严格递增且不重复，只能指本请求start/goal，before必须等于冻结polygon行材料，after小于冻结cost_count，before与after必须不同。字段精确为polygon/before/after，均uint32；空列表表示静态基线。每条值均复制到排队请求，回复实际wire echo必须与request_id/generation及完整列表一致；不从结果缺失字段推断补丁。Service负目标goal_material/goal_cost_bits按本请求overlay选表，不能使用baseline goal_material直接颁发证书。

产品Tracker必须先用真实ready核degree/region/first未变、选定cost bits与冻结表一致，再创建该列表；worker没有读取游戏或证明当前ready真实性的能力。原owner全部GEN/owner/status/当前路径/成本/CST1/寿命门继续保留。cost表本身冻结，不支持任意cost值热改、非endpoint材料、拓扑或区域变化；准备后地址重配仍须STOP/fresh准备。其它地图材料未变和完整epoch仍未闭合。

新wire tag为 **JOB3/RES4**，transport为 `binary-material-v4`；拒绝旧JOB2/RES3，不回退。JOB3每job在原JOB2的定长字段与owned sets之后追加u32 patch_count、逐项3个u32。RES4每job在request_id/generation之后回传同样count/triples，然后为原RES3字段。prepared canonical44B展开、每节点20B数值wire、基址0x10000均不变。worker只收到owned文件和值，不收到live进程或slot指针。

组件允许1..4个worker线程；主联合仍需维持local2+cluster2、总数最多4，不能按service数量独立扩张。cluster worker/协议没有本组件变更。host plan和Tracker接线为相邻 `ai-local-material-20261024`，本组件本身不提供成功封包或live采用权限。

## 并发与结构

Graph预计算只依赖几何/邻接的portal中点与offset，不缓存按材料加权的边。prepared::Geometry保存raw数组与冻结cost表，也没有材料权重缓存。

每job持自己的const只读overlay：搜索的current材料边成本、destination筛选、goal负成本判断，以及数值准备的prepared::context全部经同一解析器。Graph、prepared_geometry及其raw rows均不被修改；没有每job复制整个地图，最多顺序检查2项。same-polygon分支仍先于负目标判断，负start既有行为和alternate/region配置不改变。线程池完成后再发送结果，job向量和owned图寿命保持原合同。

## 定向资格

`qualification.require_validation()`只读9项当前源码/二进制身份及回执；当前 `fixture-results/1792809749801786200/RESULT.json`。x86 LAA、/fp:strict真实worker已构建并运行，没有重跑旧联合或实机测试。

- 8类synthetic：goal0→1开放、goal1→0负目标、start开放/关闭、双endpoint、same-polygon、owned alternate/region、96请求同batch四线程混合及后续空overlay批。
- 同batch分别保持空补丁/开放/两endpoint和不同flag/mode；与12组物理修改owned文件的冻结旧worker逐字段比较，后续空补丁仍按基线失败。输入文件字节保持，数值节点与独立Python oracle逐字一致207节点。
- 最新用户实机原件选5份静态输入：成功长度2/14/32/158及1份negative_goal。status/path/steps/cost/计数/完整prepared节点与旧worker完全一致，空列表完整echo。
- 最新实机10个endpoint material0→1拒绝请求离线重放，全为found，节点数29/78/31/13/22/27/31/19/27/17；与分别物理修改的冻结旧worker一致，独立F32 oracle逐字核294节点。这是保存输入模型验证，尚非这10条路线的新游戏采用或视觉验收。
- 13类client畸形在enqueue前拒绝；7种绕过Python的实际native wire畸形拒绝且不产生RES4，含baseline冲突、成本越界、非endpoint、no-op、过量、重复及旧tag。另实际回复patch echo腐坏被decoder拒绝，线程0/5拒绝。

worker模型仍为global-min/FIFO double，不宣称原生双层frontier/x87逐位等价。普通blocked/disconnected/limit没有扩大为可采用终态。新增覆盖的价值是让真实endpoint材料开放/关闭能进入一致的owned计算，通信搬运和post-stop分析不计成更多游戏重运算类别；无净CPU/FPS结论。
