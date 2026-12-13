# HUD、镜片与 RendDX9

BF2.exe 地址用首选 VA，RendDX9.dll 地址用 RVA。[身份表](README.md#二进制身份) 列出模块基址和哈希。以下只引用对应路径与窗口，不能仅凭 renderer 的文件名沿用地址。

## HUD 投影和小地图

| 词条 | 查证点与用途 |
| --- | --- |
| EXE:X620 | `0x7AE6B9` 调用 `0x7AD450`，选定 HUD 投影设置给出 800×600。开关场景或 HUD 视图时需重新核实投影及节点。单个静态调用窗不能判定调用频率。 |
| EXE:X620 | 小地图 `0x777DC0` 的 event 0 把 mini reset 组复制给 target，event 2 使用大地图组。两路均可清 `+0x690/+0x691/+0x692`，三字节相同不足以区分地图状态。 |
| EXE:X620 | 小地图 current rect 在 `+0x0C/+0x10/+0x14/+0x18`，target pos 在 `+0x780/+0x784`、target size 在 `+0x778/+0x77C`，mini reset pos 在 `+0x788/+0x78C`、size 在 `+0x798/+0x79C`。`0x77D148/0x77D178` 更新把 target Y/X 分别加 300/400 转入画布空间，当前矩形还受平滑变化影响。 |
| EXE:X546、RDX:RC183 | PictureNode 收到已经累加父级偏移的矩形，再生成顶点包。Transform 遍历和最终渲染顶点分属两个坐标域，不能把父级偏移直接等同于 shader 执行后的屏幕偏移。 |
| RDX:RC145 | 对所列 stock 和 redux024 窗口，renderer 查询名为 `HudManager` 的服务，并保存指针。选定回调同时检查旗标与指针。节点在 HUD 重建后需重新解析。 |

在宽屏问题中，先查小地图主体、坐标点位、旗帜与分数、相关文字各由哪个容器或提交路径控制。仅改地图 rect 可能使周边元素继续按旧坐标提交。当前代码入口见 [布局](../../work/native/widescreen_hud/layout_policy.hpp)、[地图配套元素](../../work/hud-product/component/src/map_companion.hpp) 和 [地图分组保护](../../work/hud-product/component/src/wide_map_group_guard.hpp)，离线核对见 [HUD 纠正测试](../../build-tools/test_hud_corrective.py)。不同模组、分辨率以及步兵和载具 HUD 应用实机画面另查。

18 个所列 EXE HUD 窗口在 B420、O150-REF 一致。原生节点、生命周期及配对样本的细节可直接从 [HUD 生命周期](../hud-widescreen/lifecycle_evidence.md) 和 [Shader 坐标证据](../hud-widescreen/shader_coordinate_evidence.md) 继续查。历史文档里的 Mode 1 与早期候选方案用于解释研究过程，当前宿主使用关闭 0 和配对纠正 2。

## 准星引用与 QuadDrawer

- EXE:X153、X155、X619。选定初始化把 manager 发布至 `0xA10890`，其 vehicle-information 在 `manager+0x130`，该对象 `+0xA0` 被注册为 `GuiIndex`。选定已匹配的 WeaponHud 对象通过表槽 `+0x30/+0x38` 读取 `+0xD4/+0xD8`，由本地武器及 HUD 更新链选择。`0x7ACBBC` 是选定 PictureNode 主图提交窗口。模组配置的实际图块索引和有效性仍查自己的资产。
- RDX:RC183。所列五份 renderer 的选定窗口一致。MemeTexture 候选表 `0x20B29C` 的两个入口为 `0x89190`、`0x89D10`。后者按 `+0x48` 容量与 16 分流，返回 `+0x34` 内嵌地址或其指针。`0x891BB` 将输入交给 QuadDrawer `0x8BC80`。
- RDX:RC183。`0x8BC80` 附近从屏幕顶点 x/y 减 0.5。`0x8BFA6` 按 packet 首指针选择直接生成六顶点或 CPU 裁切，`0x8C5FE` 起处理边界及交点插值。`0x8BBB9` 绑定的 View 有单位矩阵证据，World 和 Projection 来自当前 camera。`0x8D0EA` 的选定 flush 上传队列，状态决定无纹理、纹理或 mask pass。

ADS 准星裁剪需把原生当前准星与当前光学视图配对，侧瞄独立使用自己的有效准星。缩小镜口、打开热成像与裁剪指定 Picture 是不同操作。保留镜片细节的输入限镜片图层。 [瞄准模式与 HUD](../../work/native/action_core/AimModeHud.h) · [镜内效果策略](../../lens-mvp/source/lens_effect_policy.hpp)

## 后处理、近景与烟雾

| 词条 | 已核原生行为与应用边界 |
| --- | --- |
| RDX:RC075 | `post+0x164==1` 与 `0xA580` 的条件参与默认输出选择，后续 `0x51770` 还有空引用、状态和时间等早退。常规 `0x864F0` 调用可来自 `0x51A9A` 或 `0x51B03` 的不同支路。爆炸、受伤帧排查应同时观察场景目标、已有后处理和 HUD 阶段。 |
| RDX:RC075 | `0x310E3` 读取 `renderer+0x6A8`，零跳 `0x3112B`，位于条件姓名牌绘制前。泳屏借这个窄入口做 HUD 前合成，匹配主窗、近景标志和设备取用窗口。外部渲染器合成后可能继续改色，须在相应版本上单测。 |
| EXE:X626、RDX:RC174/RC177 | 本地 Soldier 被原生 stow 隐藏后，选定 ObjectDrawer 会按对象 `+4` flags 与 `+0x38` mesh 引用过滤。`0xF8120/0xF81F0` 只在通过时进入几何虚槽。16 个联合合成用例分为 8 个完全在视锥中及 8 个部分相交。后者只到复核列表，前者到 SkinnedMesh Draw 门，均未执行完整 GPU 绘制。 |
| RDX:RC089、RC179 | Type0 的 `0x17A4B0` 按粒子中心扩 AABB，`0x180F0E` 早退可跳过 `template+0x148` 的留边，视觉粒子尺寸可以超过该留边。选定 renderer 的计数和视距影响更新或启动，旧戳比较存在回绕反例。包围盒、发射行为、视觉覆盖和 AI 遮挡不能用同一个数字代替。 |

产品入口见 [镜片组件](../../lens-mvp/source/component.cpp)、[世界热遮罩](../../lens-mvp/source/world_thermal_mask.hpp)、[泳屏边界](../../lens-mvp/source/swim_postprocess_boundary.hpp) 和 [烟雾运行时](../../work/native/particle_gas/live.hpp)。世界遮罩要以当前场景目标和深度证明复用资格，设备 Reset/ResetEx 后重新创建对应资源。编辑镜内后处理时，实机同时检查受伤、爆炸、拥挤人物、烟雾和侧瞄准星，区分镜片识别、遮罩生成与合成先后。
