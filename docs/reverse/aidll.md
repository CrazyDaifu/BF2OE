# AIDLL 原生接口与 AI 接线

AIDLL 地址使用模块 RVA。下列闪光弹窗口核对过 [stock、V021、V022 与 Async004E](README.md#二进制身份)，V022 寻路项以 V022 基底为准。生成的新异步桥应按构建收据辨认，旧研究样本只用于对应窗口。

## 闪光弹

| 词条 | 已核接口或条件 |
| --- | --- |
| AI:C509、EXE:X621 | AIDLL 选定 `0x56B40` 碰撞分支在 `0x56C07` 调 `0xDFA80`，经 wrapper `+4` 的武器槽 `+0xA8` 取得投掷标志。AL 为 0 时在 `0x56C0E` 早退。随后 `0x56C16` 调 `0xDF9F0` 经槽 `+0xA4` 读半径并和 0 比较。选定 EXE 表的两个槽分别读模板 `+0x02` 低字节和 `+0x20` float。 |
| AI:C510 | 通过前置条件后，从 `0xDFB10` 经武器槽 `+0x128` 转发名称，`0x56CDD` 提交字面量 `nshgr_flashbang`，`0x56CE8` 调 MSVCP71 `std::string == const char*`。该调用是完整、区分大小写比较。结果经 `0xB0870` 写目标相关对象 `+0x120`，后续 `0xA0E60` 的选定行为路径另经过门控才读取它。 |
| EXE:X622 | B420 的另一条投射物分类在 EXE VA `0x611CA0`。它按 `teargas`、`flashbang`、`molotovcocktail` 查区分大小写子串，首个匹配分别写对象 `+0x240=3/1/2`，全不匹配写 0。这套分类与上述 AIDLL 比较相互独立。 |

产品的 AI 增强在已验证 AIDLL 中局部扩展碰撞资格和名称匹配。武器模板名称包含小写 `flashbang`、配置有效 AI 模板及正的受闪半径时，`isThrown 1` 可以省略。距离、方向等后续条件继续参与。投掷权重决定 BOT 使用该装备的行为，配置受闪半径只为这条 AI 路径提供范围。武器模板、AI 模板和弹体名称需分别记录。 [当前实现](../../work/native/missing_texture_startup/ai_flashbang_name.hpp)

原门回放用四份 DLL 各六组受控输入。合成虚槽返回的 AL=0 时不读半径，普通有限半径必须为正，0、负值与 NaN 早退。回放止于后续门与名称比较前。动态对象使用的名称 getter、实际游戏中的模块配对、玩家视觉及 BOT 最终受闪均要用具体模组核实。

## V022、异步路径与生命周期

- AI:C496、C500–C502。V022 的任务分支使用各自时间额度以及 owner 队列。所列窗口有 0.3、0.025 等截取与稳定世代检查。看到某一任务分支比例后，应继续查真正的调度调用、预算更新和消费对象。
- AI:C497。V022 `0xB4150` 的 status 2 路径先复制或追加节点、查 owner 后释放，再清理调用槽。`0xB38C0` 从当前 outputPath 的第 0 行开始转为 40 字节路线记录，旧前缀也进入转换。排查重复路线时一起查 vector 旧内容、任务完成和 owner 生命周期。
- AI:C498、C499。V022 取三角面法向和顶点重构平面，`0x1241C0` 参与求参考点。描述符 `map.allowedHeightDiff` 在 `0x1F4D0` 的选定构造中注册。配置字段的语义应跟到实际消费和同一地图的路径数据。
- AI:C391、C399、C416、C417。所选碰撞处理注册、事件转发、威胁记录的生产和 BOT 列表消费各有门控。烟雾视觉覆盖的 renderer 变化需要单独核对 AI 事件是否仍按原条件生成。 [烟雾的渲染线索](hud-renddx9.md#后处理近景与烟雾)

产品链分为 AIDLL 基底、EXE 的路由与会话绑定、随包服务。同步、异步和回退各需验证，回退还要检查旧会话是否已释放。修改共享布局时同时检查生产端、消费端和产品构建收据。 [桥接构建](../../work/ai-service/source/candidates/ai-aidll-bridge-20261024/build_bridge.py) · [路由](../../work/native/missing_texture_startup/ai_route.hpp) · [配对测试](../../work/ai-parent-integration/test_binding_packaging.py) · [共享映射测试](../../work/ai-service/tests/test_preparation_shared_mapping.py)
