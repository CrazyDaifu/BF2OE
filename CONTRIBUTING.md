# 参与 BF2OE 开发

日常开发以中文为准。新增功能、界面文字、文档和更新说明无需同步翻译，也不要求多语言测试。仅在明确开展多语言工作时参考[R168 中英双语版](https://github.com/CrazyDaifu/BF2OE/releases/tag/R168)的完整工程。

[English summary](#english) · [开发入口](START_HERE.md) · [功能路线](docs/github-development/feature-routes.md)

## 提交问题

先搜索已有 Issues。启动失败、闪退和异常行为选故障报告。特定模组、渲染组件和环境差异选兼容性反馈。功能建议请给出具体使用场景及可观察的目标。涉及敏感信息时参阅 [SECURITY.md](SECURITY.md)。

## 提交改动

[GitHub 协作指南](GITHUB.md)覆盖下载 ZIP 后接续、直接推送、个人 Fork、创建和更新 PR、解决冲突以及维护者合并。交给 AI 时请注明目标仓库和希望执行到哪一步。

1. 从最新主线建立自己的分支。查看 [AGENTS.md](AGENTS.md)，定位实际入口和对应回归场景。
2. 先执行 `python -X utf8 -B build-tools/check_development.py plan` 查看影响。只提交相关文件，明确纳入新增源码、资源和测试。
3. 涉及功能时同步索引和技术路线。修改配置后按[更新与整合流程](docs/github-development/package-checklist.md#更新与整合)刷新投影。日常 PR 无需自行占用新的 R 编号。
4. 运行 `python -X utf8 -B build-tools/check_development.py source` 和对应专项检查。仅检查即将提交的版本可运行 `python -X utf8 -B build-tools/source_package.py check --staged`。
5. 在 PR 说明验证范围，列明尚未执行的测试和潜在回归。请勿提交游戏原件、临时目录、玩家存档、私人配置和原始日志。

## English

Read the [GitHub workflow](GITHUB.md#english-quick-route) for ZIP downloads and pull requests. Use a focused branch and describe the affected behavior. Read [START_HERE.md](START_HERE.md) and [the development checks](docs/github-development/inputs-and-outputs.md). Run `python -X utf8 -B build-tools/check_development.py source` in the Git checkout. Include test results and any untested scenarios. Leave release numbering to the maintainer. Never include personal logs, game originals or private settings.
