# BF2OE · 战地 2 原生引擎增强器

由 **[CrazyDaifu](https://github.com/CrazyDaifu)** 和 **ChatGPT** 共同开发。

**[Hotfix 构建指南](HOTFIX.md)** · 本工程已包含全部项目依赖。在 Windows 上运行 `SETUP_AND_BUILD.cmd`，无需另下补包。

[下载 EXE 和源码](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [English](README.en.md) · [玩家指南](docs/user/guide.md) · [兼容性与排错](docs/user/troubleshooting.md) · [更新记录](CHANGELOG.md)

BF2OE 为 **《战地 2》1.5 B420 x86 单人游戏**提供第一人称动作、移动、镜片、HUD、AI 和音频增强。使用 Windows 图形界面选择功能，应用后按平时的方式启动游戏。

## 先看这里

每轮 Release 提供两个附件，SHA-256 写在发布正文中。玩家下载 **BF2OE_R编号.exe**，运行后选择游戏安装目录。

需要英文界面或多语言开发参考，请下载[R168 中英双语版](https://github.com/CrazyDaifu/BF2OE/releases/tag/R168)。该版默认英文，点击窗口顶部的“中文”即可切换。

**开发者**下载[最新发布](https://github.com/CrazyDaifu/BF2OE/releases/latest)中的完整工程 ZIP，或克隆 main。已含构建基底、Python 和离线依赖，构建无需安装 BF2。详见[构建说明](docs/github-development/build-and-recovery.md)。

在 Git 克隆目录运行以下命令，无需游戏文件：

```console
python -X utf8 -B build-tools/check_development.py source
python -X utf8 -B build-tools/check_development.py ai
```

应用前请查阅[安装、升级与恢复](docs/user/guide.md)。应用会写入所选安装的 `BF2.exe` 及配套资源，工具不保存原有文件的备份。

## 可以调整什么

| 功能 | 从哪里开始 |
| --- | --- |
| 瞄准、换弹和主侧瞄切换 | 「武器动作」。特定动画和瞄具需要模组配套。 |
| 滑铲、飞扑、翻越和游泳 | 「移动与操控」。滑铲和回枪均结束后才能再次开镜。 |
| 镜内放大、热成像与宽屏适配 | 「HUD 与镜片」。宽屏适配默认关闭，热成像需要相应的武器配置。 |
| Bot 行为和寻路 | 「AI增强」。异步寻路默认关闭，和 AI 运算分离互斥。 |
| 自定义兵种、Python 运行环境、音频 | 「兵种与装备」及「资源与环境」。游戏 Python 版本需单独确认。 |

查看[完整功能与默认设置](docs/github-development/feature-overview.md)。模组、自定义 HUD 及第三方渲染组件的表现需分别验证。遇到问题先查[常见问题](docs/user/troubleshooting.md)，再通过 Issues 提交复现步骤。

## 参与开发

**[下载后交给 AI：同步、上传与发起 PR](GITHUB.md)** · [可直接使用的任务示例](START_HERE.md#上传更新与发起-pr)

即使已在 ZIP 解压目录修改，也可以先比对原包，再把改动提交到自己的分支。

- 先读 [START_HERE.md](START_HERE.md) 和[当前开发基线](docs/github-development/current-state.md)。主线可能包含上一次交付后的开发改动。
- 完整工程选 `_Source.zip`，R168 选 `_Standalone_Hotfix.zip`。GitHub 的 Source code 是标签源码，长期开发建议克隆仓库。已有 Git 副本可用 [UPDATE.cmd](UPDATE.cmd) 预览上游差异。
- [构建与恢复](docs/github-development/build-and-recovery.md) · [功能路线](docs/github-development/feature-routes.md) · [原生证据](docs/reverse/README.md) · [贡献指南](CONTRIBUTING.md) · [发布流程](docs/github-development/package-checklist.md)

[第三方组件](THIRD_PARTY_NOTICES.md)
