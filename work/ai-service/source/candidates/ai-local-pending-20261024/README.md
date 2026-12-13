# local严格异步pending候选

在已验local ORS1/CST1/NGT1 owner采用代码上新增有界pending准入。保留004E永久桥、variant26、9个原入口、0x490000分配与全部原slot布局；无需修改/部署AIDLL或BF2.exe。

## 原owner合同

只在三层ready返回地址481F3/46D26/B43C8匹配、GEN完整、raw1/counter0、maxiter0/maxdepthFFFFFFFF且当前tree/cost/count/polygon/neighbor描述符属于已owned名单时，登记held。未准入请求保留原生范围，有限限额不迁移。

GEN B000..B7FF的+1C仍只是旧eligibility。独立B800..BBFF是64×16字节held表，按GEN槽对应：ready sequence最后提交，再绑定TID/resource/manager。ready重用及owner匹配取消/实际release_clear清held，错owner不能清。

header HLD1：ACTIVE60、COUNT64、68起最多4条20字节地图描述符，READY_COUNT B8、SKIP_COUNT BC、FAULT C0/RESOURCE C4/REASON C8、MAGIC CC。host只读本地共享表，用`hold_state.configure_hold/read_header/read_state/match_state`，不查询引擎对象。

ready原MOV[ESI],1在PUSHFD/PUSHAD后同一hook内重放一次，然后登记GEN/held，尾部不重复MOV。没有插入game callback；held登记在ready事件提交前完成。新增逻辑仅整数，不更改FP状态。

kind3在旧adopt前核held身份/状态，在成功/NGT1提交前再次核；变更记录FAULT，保留等待并由主控协同STOP。无回复/未采用的held保持raw1/counter0，沿既有4B98D skip，不忙等、不超时走原搜索。原SUB/FSTP只重放一次。noFX时已held也skip并FAULT4；非held仍保留旧行为。显式STOP进入已有原owner恢复生命周期，不代表新增timeout fallback。

SKIP_COUNT只记录实际held等待/失败保护而跳过原4B4E0的advance；pre-adopt与final校验不加数，found/raw2及NGT1/raw3采用不计等待。worker不支持状态、长度或host失败的协同STOP规则在配套host/joint实现，本组件没有猜测失败或伪造路径。

## 已执行的定向验证

`fixture-results/1792815859630070400/RESULT.json`：51项实际私有x86检查，17项输入身份pure gate读回通过。包含六FP模式、多次raw1等待→真实ORS1/CST1 owner成功采用；NGT1 raw3；错误/匹配owner取消；三层错caller、unowned、finite limits不准入；held后owner/manager/counter/limits/descriptor/GEN变化；旧回复与代次复用；实际完整noFX skip；GP、x87 deadline/存活值、MXCSR/XMM、FS和ESP。

私有测试seam在旧owner检查之后、完整最终held verifier之前变更iteration/limits，实际拒绝并保持complete0/result。强制noFX分支只存在保存的私有image。私有native_search/after-advance是受限continuation；release原returnPC作为明确测试输入提供，不能把它称作完整B4150导航/47DE0消费者或游戏验收。完整原消费者/退出/fresh重启由joint fixture另验。

首次定向测试发现并修复pending扫描next与map循环next标签重名；现新Code拒绝重复label。测试packet的未导出常量引用也已修正。失败原件保留，没有升级为成功。

当前kind3为3991字节（4KiB内），ready1788、release1316；NGT1 helper2742字节在C000..CFFF，owner-success6901字节在D000..F3FF。生成器检查每段容量。

没有新增全图epoch/ABA/线程pin、worker失联活锁检测或完整native搜索策略等价声明。保护沿用原ORS1/CST1范围，新增ready/pending对象读取不被解释为全局安全读。当前等待最终联合与用户实机结果；原生预算/限额、冻结发行和已有执行源保持。
