# 模组适配 · 从一个 INI 开始

[首页](../README.md) · [English](#english) · [完整模板](../ProfileTemplates/weapon-template.ini) · [配置字段说明](../ProfileTemplates/README.md)

先选一件已经能在单人地图正常载入的游戏装备。下面的示例只改该装备的镜内画面，便于确认模组是否读到了配置。使用独立测试副本，保留原配置。

1. 在修改器中开启全局镜内放大。选择一个已能看到镜内放大效果的瞄具，记录原来的画面。
2. 找到模组中该装备的 `.tweak`。例如文件叫 `Example.tweak`，就在同级的 `BF2OE` 子目录放入 UTF-8 文件 `Example.ini`。若已有同名文件，只修改对应行。
3. 在 INI 中写入下列内容，重启游戏，回到相同地图和装备检查效果。

```ini
Lens.Magnification 0
```

预期这件装备的镜内放大关闭。删除示例行或恢复原值后重启。字段留空时沿用全局倍率门槛。值为 `1` 时可跳过倍率门槛，仍需开启全局开关并成功识别镜片。

**没有变化？** 先用修改器里的「配置离线预检」检查写法，再检查文件是否误存为 `.ini.txt`、文件名和实际加载的资源路径是否一致。语法通过后仍需在模组里验证。[排错与反馈](user/troubleshooting.md)

## 扩展到已有模组

- [MCX 配置](../ProfileTemplates/WeaponOverlay/Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini)与 [MK47 配置](../ProfileTemplates/WeaponOverlay/Objects/Weapons/Handheld/usrif_mk47/BF2OE/usrif_mk47.ini)可对照阅读。示例依赖模组中的现有资源。合并前先读[配套说明](../ProfileTemplates/WeaponOverlay/README.md)。
- 在修改器里打开「武器动作说明」，或下载工程后用浏览器打开 [中文教程](../work/bf2-native/Tutorials/weapon-actions.html)。GitHub 上的 HTML 文件默认显示源码。
- 自定义 HUD 先阅读[宽屏说明](HUD_USER_GUIDE.md)。对比原版和目标模组时保持相同的分辨率和渲染组件。

## English

Choose an existing in-game item whose sight already shows magnification inside the lens. Leave global lens magnification enabled. In a test copy of your mod, find the item's `.tweak` file. For `Example.tweak`, create a UTF-8 profile at `BF2OE/Example.ini` beside it. If a profile exists, edit only the matching line.

Set `Lens.Magnification 0`, restart BF2 and check the same sight on the same map. Magnification inside that lens should disappear. Restore the old value and restart to undo the test. An empty value follows the global threshold. A value of `1` skips the threshold but still requires global magnification and successful lens detection.

Check the filename, extension and loaded path if nothing changes. Use the built-in profile checker to catch syntax errors. Open the [English HTML manual](../work/bf2-native/Tutorials/weapon-actions.en.html) locally in a browser. The [sample profiles](../ProfileTemplates/WeaponOverlay/) depend on existing mod assets. [Report compatibility issues](https://github.com/CrazyDaifu/BF2OE/issues/new?template=compatibility.yml).
