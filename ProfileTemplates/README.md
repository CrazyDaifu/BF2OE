# 武器 INI

- 空白模板包含全部可选栏，可下载[中文版](weapon-template.ini)或 [English template](weapon-template.en.ini)。修改器里的「空白 INI 模板」可按界面语言复制全文。
- [MCX INI](WeaponOverlay/Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini)与 [MK47 INI](WeaponOverlay/Objects/Weapons/Handheld/usrif_mk47/BF2OE/usrif_mk47.ini)是完整可用示例，全部可选栏以[空白模板](weapon-template.ini)为准。两把武器的配套动画图见 [WeaponOverlay 说明](WeaponOverlay/README.md)。

把 INI 保存为 UTF-8，放进武器的 BF2OE 子目录，文件名与 .tweak 同名。字段都可以留空，按各栏注释使用默认值；侧瞄准星留空会隐藏，省略该行才沿用默认。修改后重启游戏加载。

全局镜内放大开关优先。全局开启且识别到镜片时，`Lens.Magnification 1` 跳过武器倍率门槛，`Lens.Magnification 0` 禁用这把武器的放大。留空或省略时，武器实际倍率须高于全局「武器放大触发倍率」。

镜片识别与后处理独立于放大开关。开启镜片区域识别后，在武器 INI 填写 `Lens.PostProcess 2`，识别到镜片时会用带横纹的剪影高亮镜内可见的敌方步兵。默认橙色，可在修改器的「高亮颜色」设置中调整。

热成像色板可用 `Lens.ThermalPalette` 指定：`0` 白热、`1` 黑热、`2` 铁红；留空或省略时使用修改器的「默认色板」。没有实体镜片建模的武器可写 `Lens.FullScreenThermal 1`（仍需开启镜片区域识别等全局镜片功能）：ADS 动作完成后开始全屏热成像；若武器未设置 ADS 动作时长，则沿用原行为立即渲染；`0` 或留空关闭。这两项都只对 `Lens.PostProcess=1` 生效，且全屏热成像不影响 HUD/UI；它只是兜底，实体镜片正常时仍走镜内热成像，`Lens.PostProcess=2` 的敌人高亮方式不变。

动作名看动画图中的 createBundle，首次拔枪填 createTrigger 的名字。音效填已登记的 Sound 模板名。旧版 INI 改好后可用修改器的「配置离线预检」检查写法。

有时长栏的动作可以在下一行填写 `animationManager.length`。留空沿用原时长；检视直读 BAF 时按帧数除以 24。除检视外，时长可填 0.001–60 秒。侧瞄待机填写一轮的时长，侧瞄进退镜沿用主瞄入镜时长。非空仓和快换的装填时点随所选时长调整。

淡入淡出接在时长栏之后、音效之前。两项都可填 0–60 秒，留空沿用默认值，`0` 表示立即切换。动作留空时，其时长和淡入淡出均不生效；只有拔枪、非空仓和快换候选支持填 `off`。

[武器动作系统使用说明](../work/bf2-native/Tutorials/weapon-actions.html)
