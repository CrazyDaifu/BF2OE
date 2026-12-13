# HUD 比例修正（2026-10-25）

## 第二轮：当前实现（13时更新，以下优先于后面的第一轮历史）

- 纠正真实 Map 来源漏判：Map vtable 为 EXE+0x530188，其 +0x54 实际槽必须仍为
  EXE+0x42D340（共用已配对 Transform Draw）。此前只认 +0x535ec8，Map 顶层的
  append 被误判非 GUI。这是确定的代码覆盖缺口；不等于最新实机画面已经通过。
- 真实 fast +6 append 逐段保留 POSITION，上传前逐字核对，完整同源 GUI 多 quad
  若每段政策/矩阵一致，只做一次原范围 DrawPrimitive。混合普通/整屏/overscan、
  未知几何、上传变化或缺来源仍原样保留；不分割 draw，不放宽 shader/D3D 保护。
- 本轮不扩展 slow +3 多边形。新增多 quad 路由只接受全 fast；既有单 quad 与 Tick
  路由保留。slow 多 quad GUI 保留数记录于 CanvasDetail +12（原 reserved）。
- Map 采样按实际 Map 类与配对 scope，不误读 MinSizeMap/MinSizeAlpha 的 Split 字段，
  也不扫描未知树。map scopeMask 的 bit2 表示真实 Map，bit3 表示已验证 mini target 状态。
- V3 原有最后96字节（page地址+1956）为一个可选 MapAppendDetail，size96/version1/
  magic0x3141504d。包含最近所选 map 关联批次的采样时刻、draw/generation低32位、
  count、fast6/slow3、map顶点数、provenance、政策、XY范围、viewport、源/目标XY系数。
  采用两秒观察窗内较大 map 批次，一条记录，不采 shader/纹理，不把子图元总量当完整地图艺术证据。
- Host Reader 读取两段可选尾部并沿现有日志刷新落盘；首次 map、政策/计数类别变化及
  过期会触发日志，旧 helper 明示 unavailable，没看到 Map 明示 not-observed，超过5秒
  明示 stale-last-observed。所有记录都称 last-observed，不冒充当前地图状态。
  Controller、MainForm、旧 V1–V3 结构/尺寸、导出、协议6均未变。

### 当前定向验证与一次本机取样

云端 g++：Map配对scope正例/错误Draw槽及不相关类反例；124个FakeCOM场景
（含同政策多quad一次提交、混合/slow/上传改写/错误来源拒绝）；单quad数学及V3尾部
seqlock/时效测试通过。Host Reader/日志门新增对应C# fixture，需本机编译运行；云端无C#编译器。

本机重新构建部署本轮匹配的helper+Host后，新进程保持小地图可见并让修改器进行一次
现有HUD状态刷新（约2–5秒）。现有HudRuntimeMonitor.log应出现：

- canvasPolicy=gui:准入/成功,full:准入/成功,overscan:准入/成功；
- mapSample=last-observed、scopeMask=12（mini）、count、fast6、slow3、policy、
  provenance、submitted、restored、rawXY、sourceXY、selectedXY。

1600×900时普通GUI目标系数应为 |X|=.001875、|Y|=.003333333。若Map为slow-preserved
或mixed-preserved，继续针对该真实路径；若来源完整且提交成功，比较原始XY范围/输出
系数后再定位剩余图形问题，不将全局Canvas成功数当地图已修。

## 第一轮历史：仅单四边形（下面的“>6不扩展”已被第二轮替代）

本次修复对应实机 `tick=submitted`、普通 HUD 全部被 `canvas-geometry`
拒绝的覆盖缺口。模式2仍使用原生800×600、layout OFF，不启用模式1，不修改
共享入口、原生布局、鼠标、Shader 文件或其他功能。

## 实际行为

- 完整 GUI 来源、逐段同源矩阵、一次上传票据、上传前 POSITION 一致性、实际
  stream/declaration、shader 和主 backbuffer/深度写入/stencil 保护条件全部保留。
- 仅完整六顶点批次：四个唯一同深度顶点、两个非退化同绕序三角形、共享对角线、
  凸边界，才构成 `GeneralGuiQuad`；包含旋转矩形/平行四边形，不放行任意几何。
- 普通 quad 使用与既有 Tick 相同的高度等比例 POSITION 数学，但拥有独立准入类型，
  不伪造 Tick 来源。末端 POSITION 从原输入重建，不在旧宽屏 POSITION 上再缩放。
- 精确整屏优先保留原 `FullCanvas` 分支及半像素对齐。真实凸边界覆盖整个原生视窗
  的 overscan 使用原800×600投影保持覆盖，不以包围盒代替覆盖证明。
- 普通多 quad（>6顶点）不扩展；不拆批、不猜 UV/scissor、不修改其他 shader 输出。
  既有全 Tick 多来源批次策略不变。

## 监控（旧 ABI 不变）

`Canvas` 总计现包含普通 GUI、精确整屏、overscan。既有 Snapshot V1/V2/V3
尺寸/版本/偏移以及协议6均不变。`HudMonitorPageV3` 原有零填充尾部新增可选
`CanvasPolicyDetail`，在 **page 导出地址 +1892**，长度64字节，同一 seqlock 保护：

- `+0 size=64`, `+4 version=1`, `+8 magic=0x31475148`, `+12 reserved=0`；
- `+16 admitted[3]`、`+40 corrected[3]`，各元素为小端 uint64；
- 下标依次为普通GUI、精确整屏、overscan；`corrected` 只统计成功 draw 且还原成功。

因此 page 地址相对的普通 GUI `admitted` 为1908、`corrected` 为1932；整屏为1916/
1940，overscan为1924/1948。旧 Host 界面仍显示 Canvas 汇总；新明细可由只读监控
读取。头部缺失代表旧组件不支持明细，不能解释成零。

## 本轮验证与范围

- `gui_quad_test`：比例数学、同原Tick行、旋转/斜切、精确整屏、overscan、真实覆盖、
  非有限/异深度/绕序/退化/凹形/缺证据等拒绝。
- `corrective_apply_test`：113个 FakeCOM 场景，包括新普通quad/overscan一次提交、
  shader与常数还原、缺上传/上传改写/错误来源拒绝、真正完整12顶点批次保留原状；
  原Tick及精确整屏和设备故障保护回归。
- `hud_monitor_v3_test`、`batch_math_capture_test` 和既有入口/准入源码接线检查通过。

以上不是 Windows 编译、游戏或视觉通过。左右边缘 HUD 会向中心内收；本轮修的是
单 quad 宽高比例，不是宽屏锚点/鼠标布局。多 quad、非凸/复杂遮罩仍可能不修正；
UV/PS 的独立宽屏或遮罩行为不在本次覆盖范围。
