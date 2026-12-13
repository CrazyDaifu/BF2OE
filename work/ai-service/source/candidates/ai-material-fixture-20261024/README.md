# 端点材料变化的双lane原生人工目标

本新组件从已验cost版 `fixture_joint.cpp` 继承同进程/同004E映像的local、cluster宿主，只新增有界材料变化场景。原owner/CST1、桥DLL、已验cost候选及游戏文件均不改。local保留真实B4150→46C70→48120→47E70 request caller、原失败消费及匹配release/reset；原有明确的首请求、容器、输出helper边界保持，不代表完整游戏调度器、原生allocator或AI算法等价。

CLI：

```text
fixture_joint.exe <result-stem> <total-host-seconds> <mode>
```

stdout仍输出原兼容metadata，`<stem>.local.json` / `<stem>.cluster.json` 为原结果；新增 `<stem>.local.json.material.json` 保存材料阶段、cookie、翻转/恢复和形状记录。cluster使用原normal场景。

## 四个定向模式

local是三polygon链0→1→2，成本表material0=-1、material1=+1，2=.75、3=1.5。除nonendpoint场景外，resource0始终目标polygon1（正常成功），resource1目标polygon2（被改变的端点）。这样block模式仍可同时证明成功路径和负目标终态。

| mode | 准备输入 | 正式request ready前变化 | 联合门预期 |
|---|---|---|---|
| `endpoint_material` | goal2 material0/-1 | goal2→1/+1 | request1含 `{polygon:2,before:0,after:1}`，worker/plan/原owner实际成功采用、输出、释放 |
| `endpoint_material_block` | goal2 material1/+1 | goal2→0/-1 | request0继续成功；request1含1→0、有限negative_goal采用及原失败消费/释放 |
| `endpoint_material_after_ready` | goal2 material0/-1 | 先0→1；等待该resource的真正READY packet后改回0 | 成功packet对旧material1的expected失效，被原owner原比较拒绝；不把过期结果当成当前结果 |
| `nonendpoint_material` | 两resource均目标2；中间poly1材料1 | 仅中间poly1→2，端点不变 | endpoint overrides不得吸收中间变化，原geometry wordcheck拒绝旧路径 |

只改polygon row第1字节material；degree、region、first及其他行字节不变。resource1不再因旧`localTerminalMode && which1`而恒写raw3：人工native advance和失败消费分支都根据本mode当前目标材料/成本决定，正向reopen可实际走成功链。

## 准确阶段与等待

不按时间猜准备/正式。每次request前从004E Control读取active_local/local_base，再核该base的 `BF2HSP01`、variant26、ENABLE1、INSTALL2、STOP0；首次观察到这次正式启用后才改变材料，处于准备/armed阶段不变。Control完全inactive之后恢复准备材料，支持下一轮fresh快照。header/control/slot读取用私有进程内ReadProcessMemory，映射撤下时读取失败只表示没有有效正式信号。

after_ready只在resource1推进前检查八个原pool槽，最多等待700ms；必须state READY2、resource匹配、cookie非零才改一次并保存该cookie。随后紧接原advance，不依赖worker快慢猜测是否已发布。未看到匹配READY不翻转，结果中after_ready_flips=0，不能称该边界已触发。

sidecar有prepared/target_goal_material、formal_activations、material_switches、inactive_resets、after_ready_flips、matching_ready_cookie、shape_preserved，以及逐次 `{cycle,polygon,before,after,cookie,phase}`。只有新联合packet/proof回执能证明外部路径/终态采用；sidecar自身不作采用证明。

worker/host的新有界schema为 `material_overrides=[{polygon,before,after}]`：最多2、polygon排序唯一、仅start/goal、before同冻结row、after在完整cost表内、禁止no-op；空列表也须完整echo。fixture不实现或放宽此协议，仍由新worker/host验证；原owner按实际row和完整CST1成本读取验证。

## 独立资格与联合接线

`build_fixture.cmd` 用x86 `/NXCOMPAT:NO` 构建。`qualification.require_validation()` 核5项当前组件文件；当前 `fixture-results/1792809903759593300/RESULT.json` 四种mode的私有实际x86双lane自检通过，local GP/FP/PC/args/state均0、FP组合mask63，cluster GP/FP0；准确材料byte翻转、inactive原字恢复、形状保持和after_ready cookie记录通过。

该自检的formal header和READY marker是**测试程序显式给出的人工阶段刺激**，没有安装AI dispatcher，外部采用必须为0；两lane执行的是保留的原native消费/释放。它证明新fixture的阶段控制，不冒充新AI通过。`test_fixture.py` 只读写自己创建、PID/creation绑定的私有子进程。

主控新 `ai-joint-material-20261024` 应直接使用本exe，分别跑reopen/block正向联合门，并断言真实published patch请求、对应成功或负终态采用/原输出消费/匹配释放、ORS1+CST1全通过及停止后数值oracle；本组件不修改root执行源码。stale/nonendpoint属于拒绝/未采用边界，可作为补充定向门，不要求被误当成完整正向窗口或游戏验收。
