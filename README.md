# BF2OE · 战地 2 原生引擎增强器

**[下载最新版](https://github.com/CrazyDaifu/BF2OE/releases/latest)** · [English](README.en.md) · [安装与恢复](docs/user/guide.md) · [模组适配](docs/modding.md) · [文档目录](docs/README.md) · [更新记录](CHANGELOG.md)

BF2OE 让你在原版或模组的单人地图里调整动作、镜片、兵种装备和 Bot 行为。可以只放大镜内画面、调整翻越与滑铲，或给不同模组设置烟雾遮蔽。可用效果取决于模组的资源和渲染方式。

适用 **Windows · Battlefield 2 1.5 B420 x86 · 单人游戏**。同一程序内置中英文，首次启动默认中文，右上角切换后会记住选择。

## 我该下载哪个文件？

| 目的 | 在 [Release](https://github.com/CrazyDaifu/BF2OE/releases/latest) 里选择 |
| --- | --- |
| 玩游戏、调整设置 | **只下载 `.exe`**，需要已安装的 BF2 |
| 修改或编译工程 | **只下载 `_Source.zip`**，已含 Python 和项目依赖。准备好 [Windows 编译工具链](docs/BUILD.md) 即可构建，无需安装游戏 |

下载后可对照发布正文中的 SHA-256。页面底部的 *Source code* 是 GitHub 自动生成的标签快照。

![模组实机画面，左为镜内敌人高亮，右为热成像](docs/images/optics.png)

*模组实机示例。两种镜内效果都需要匹配的瞄具和配置。* [查看自定义兵种与潜水画面](docs/screenshots.md)

## 第一次使用

1. 先确认原有游戏能进入单人地图，再退出游戏。BF2OE 会改写所选安装的 `BF2.exe` 和配套文件，**不会备份已有改动**。需要保留的自定义安装请先自行复制。
2. 运行修改器，核对顶栏完整路径。有多份安装时，选择你要使用的那份。
3. 先试一组功能。查看底栏的待应用项，包括默认开启的项目，确认应用后按平时的方式启动游戏。

| 想尝试什么 | 去哪里找 | 使用前留意 |
| --- | --- | --- |
| 调整换弹、主侧瞄切换和检视 | 武器动作 | 专用动作依赖模组的动画和配置 |
| 飞扑、滑铲、翻越和游泳 | 移动与操控 | 滑铲与回枪结束后才能再次开镜 |
| 镜内放大、热成像、宽屏适配 | HUD 与镜片 | 热成像需要配套配置，宽屏修复默认关闭 |
| 自定义兵种和装备 | 兵种与装备 | 装备选择取决于模组资源 |
| 调整 Bot 寻路和行为 | AI 增强 | 异步寻路与 AI 运算分离互斥 |

查看[全部功能与默认值](docs/github-development/feature-overview.md)。遇到问题先查[兼容性与排错](docs/user/troubleshooting.md)，再[提交反馈](https://github.com/CrazyDaifu/BF2OE/issues/new/choose)。请附 R 编号、模组版本、地图和复现步骤，隐去个人路径。

## 制作模组或参与开发

- **模组作者** · 从[单个配置示例](docs/modding.md)开始，再看[空白模板](ProfileTemplates/weapon-template.ini)和[配套资源](ProfileTemplates/WeaponOverlay/README.md)。
- **开发者** · [独立构建](docs/BUILD.md) · [代码与功能路线](docs/github-development/README.md) · [贡献指南](CONTRIBUTING.md)
- **AI 接手** · [先读 START_HERE.md](START_HERE.md) · [已有 ZIP 修改、同步、上传与 PR](GITHUB.md)

[安全反馈](SECURITY.md) · [第三方组件](THIRD_PARTY_NOTICES.md)
