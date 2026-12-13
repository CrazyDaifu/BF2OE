# 武器 INI

- [空白模板](weapon-template.ini)包含全部可选栏。修改器里点「空白 INI 模板」可复制全文。
- [MCX 示例](WeaponOverlay/Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini)包含已填好的配置。配套动画在同一个 WeaponOverlay 目录。

把 INI 保存为 UTF-8，放进武器的 BF2OE 子目录，文件名与 .tweak 同名。字段都可以留空，按各栏注释使用默认值；侧瞄准星留空会隐藏，省略该行才沿用默认。修改后重启游戏加载。

开启镜片区域识别后，在武器 INI 填写 `Lens.PostProcess 2`，识别到镜片时会用带横纹的剪影高亮镜内可见的敌方步兵。默认橙色，可在修改器的「高亮颜色」设置中调整。

动作名看动画图中的 createBundle，首次拔枪填 createTrigger 的名字。音效填已登记的 Sound 模板名。旧版 INI 改好后可用修改器的「配置离线预检」检查写法。

有时长栏的动作可以在下一行填写 `animationManager.length`。留空沿用原时长；检视直读 BAF 时按帧数除以 24。除检视外，时长可填 0.001–60 秒。侧瞄待机填写一轮的时长，侧瞄进退镜沿用主瞄入镜时长。非空仓和快换的装填时点随所选时长调整。

淡入淡出接在时长栏之后、音效之前。两项都可填 0–60 秒，留空沿用默认值，`0` 表示立即切换。动作留空时，其时长和淡入淡出均不生效；只有拔枪、非空仓和快换候选支持填 `off`。

[武器动作系统使用说明](../work/bf2-native/Tutorials/weapon-actions.html)
