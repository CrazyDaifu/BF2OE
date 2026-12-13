# BF2OE 从这里开始

**[Hotfix 构建指南](HOTFIX.md)** · 本工程已包含全部项目依赖。在 Windows 上运行 `SETUP_AND_BUILD.cmd`，无需另下补包。

把整个源码目录和下面这句话一起交给 AI。

> 先读根目录的 `START_HERE.md`，按里面的入口定位我的需求，再根据当前源码做修改和定向验证。

日常开发以中文为准。新增功能、界面文字、文档和更新说明无需同步翻译，也不要求多语言测试。仅在明确开展多语言工作时参考[R168 中英双语版](https://github.com/CrazyDaifu/BF2OE/releases/tag/R168)的完整工程。

## 上传更新与发起 PR

请 AI 接手时可直接使用下面这段话，补上仓库地址和任务。

> 阅读 `START_HERE.md`、`AGENTS.md` 和 `GITHUB.md`。原仓库是 https://github.com/CrazyDaifu/BF2OE。请完成【具体改动】，验证后推送到我的功能分支，向原仓库发起或更新 PR。返回提交号、PR 链接和检查状态，不合并。

只想更新本地副本、仅上传分支、处理已有 PR 或实际合并时，按[GitHub 操作指南](GITHUB.md)选择对应步骤。ZIP 中已做过的修改也能接续，无需从头重做。

## 先确认基线

- 当前轮次、ABI 和文件名见[开发基线](docs/github-development/current-state.md)。BF2OE 面向《战地 2》1.5 B420 x86 的单人游戏。精确版本与输出路径见 [版本配置](work/bf2-native/project.json)。
- C# WinForms 宿主负责界面、设置、预览和安装事务。原生组件在核验过的游戏基底上运行，HUD、镜片、AI 和音频按设置配套部署。
- 以解压后的目录为工作根。先读 [项目工作约定](AGENTS.md)，再按下面的表定位当前需求。历史聊天和旧开发目录只是参考资料。

## 按需求查源码

按界面名称读 [功能索引](docs/github-development/feature-overview.md)，按功能 ID 找 [九个工作区的实现与回归场景](docs/github-development/feature-routes.md)，按稳定键、C# 属性或原生字段查 [设置与写入组](docs/github-development/settings-map.md)。例如查异步寻路，先找 `ai.async.enabled`，再查所属的 `ai-enhancement` 和服务控制器。

| 要做什么 | 先看哪里 |
| --- | --- |
| 查功能、默认值和界面位置 | [功能索引](docs/github-development/feature-overview.md)、[设置注册表](work/bf2-native/settings-registry.json) |
| 改界面、设置回读、应用或恢复 | [宿主与设置](docs/github-development/host-and-settings.md)、[`work/bf2-native`](work/bf2-native) |
| 改武器动作、移动、HUD、镜片、AI 或音频 | [原生运行时与渲染](docs/github-development/native-and-rendering.md)。涉及原生入口时，先确认 [逆向词典](docs/reverse/README.md) 中的映像身份和验证范围。 |
| 改武器 INI | [共享解析器](work/native/action_core/WeaponProfileParser.h)、[空白模板](ProfileTemplates/weapon-template.ini)、[教程源](work/bf2-native/Tutorials/Source) |
| 想看一项改动怎么从设置走到验证 | [开发交接的三个示例](docs/github-development/README.md#三个接手示例)，覆盖 ADS 换弹默认值、武器 INI 和宽屏小地图。 |

## 定向验证与发版

GitHub Release 仅上传玩家 EXE 和完整工程 ZIP，校验值随正文发布。详见[附件规则](docs/github-development/package-checklist.md#github-release-附件)。

在 Git 检出目录用 [UPDATE.cmd](UPDATE.cmd) 查看本地已知的上游进度或比较指定分支。运行 `python -X utf8 -B build-tools/check_development.py plan` 查看当前改动涉及的模块和建议测试。运行 `python -X utf8 -B build-tools/check_development.py source` 做无需游戏输入的检查。其他入口见[按改动选择检查](docs/github-development/inputs-and-outputs.md#定向检查)。

- [输入、生成物和定向测试](docs/github-development/inputs-and-outputs.md) · [原生写入合同](work/bf2-native/feature-contracts.json) · [发版步骤](docs/github-development/package-checklist.md)
- 第一次接手可直接运行 `python -X utf8 -B build-tools/test_default_projection.py`。测试在临时副本将防穿模默认值从 20 调到 21 mm，核对 C#、ABI 和 C++，工作区设置保持原值。

## 验证与构建

日常修改走定向测试。使用包内构建基底和 Python，运行 `VERIFY.cmd`，无需用户提供原版游戏或运行时。用户明确要求构建 EXE 时运行 `SETUP_AND_BUILD.cmd`。详见[构建与恢复](docs/github-development/build-and-recovery.md)。

原标签 v5.2.0 的构建基线在全新解压目录通过了 52 项源码预检和 31 项核心检查，修改器启动、隔离安装的设置回读与原版恢复也已验证。9 项扩展检查未运行，实际游戏内效果待测。架构调整后的源码需单独复核完整构建。遇到游戏反馈时，先记下窗口显示的 R 编号、模组和复现步骤，再判断需要补哪一层验证。
