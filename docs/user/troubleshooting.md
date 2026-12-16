# 兼容性与常见问题

[玩家指南](guide.md) · [English](guide.en.md) · [反馈方式](../../CONTRIBUTING.md)

## 已知范围

| 场景 | 建议 |
| --- | --- |
| Windows、BF2 1.5 B420 x86、单人游戏 | 项目目标环境。每轮具体通过的测试以对应 Release 为准。 |
| 其他游戏版本、多人和带反作弊的服务器 | 不在本项目支持范围内。 |
| 第三方模组 | 模板、动画、HUD 和脚本可能改变功能表现。先在原版地图和目标模组分别复现。 |
| ReShade、DXVK、其他渲染替换 | 没有统一的兼容性结论。报告组件名称、版本和启用顺序。可在独立的原生渲染环境做对照。 |
| 帧率采样 | PresentMon 按需使用，需 x64 Windows 10 或更高版本。无法取得帧边界时，CPU 分项可能显示未知。 |

## 排查顺序

**只有源码，没有修改器。** 在 [最新 Release](https://github.com/CrazyDaifu/BF2OE/releases/latest) 的 Assets 中选择 `BF2OE_R编号.exe`。开发者选择发布正文列出的完整工程 ZIP。GitHub 自动生成的 Source code 是标签快照。

**程序无法启动或系统显示未知发布者。** 核对附件来源、文件名及校验值。无法确认来源时不要运行，也不要关闭安全软件。反馈时附提示原文和系统版本。

**找不到目标或显示不受支持。** 检查选择的是游戏目录的 `BF2.exe`，核对版本、基础资源和其他修改工具的使用情况。不要通过重命名其他版本的程序来强行应用。

**升级后设置发生变化。** 当版身份匹配时才回读保存值，其他目标可能显示新默认值。确认待应用项并重新应用，再重读磁盘状态。

**镜片、准星或 HUD 异常。** 记录武器、倍率、主侧瞄、分辨率、是否有渲染替换。分别测试首次开镜和重复开镜。低倍率可能没有放大，但仍可发生准星裁剪。必要时提供 F6 诊断中的 `diagnostic.hudClip` 和对应画面。

**Bot 烟雾遮蔽异常。** 确认设置已开启。记录手持烟类型、模组、地图、是否刚换图及 Bot 行为。查看游戏目录下的 `BF2OE/logs/BF2OE.Smoke.log`，只附相关片段。

**闪退或写入失败。** 记录窗口 R 编号、最后一步、报错原文、是否能稳定复现。应用中断时不要删除暂存目录。恢复范围见[升级和恢复](guide.md#升级和恢复)。

## 提交反馈

选择[故障](https://github.com/CrazyDaifu/BF2OE/issues/new?template=bug-report.yml)、[兼容性](https://github.com/CrazyDaifu/BF2OE/issues/new?template=compatibility.yml)或[功能建议](https://github.com/CrazyDaifu/BF2OE/issues/new?template=feature.yml)表单。贴出复现步骤、预期和实际表现。日志可能包含用户名、绝对路径和会话信息，先脱敏。不要公开提交完整转储、游戏文件、密钥或整个诊断包。敏感内容按[私下反馈说明](../../SECURITY.md)处理。
