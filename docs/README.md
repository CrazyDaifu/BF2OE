# BF2OE 文档目录

[首页](../README.md) · [English](../README.en.md) · [下载](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [更新记录](../CHANGELOG.md)

| 我想做什么 | 先看这里 | 需要更多细节 |
| --- | --- | --- |
| 安装、升级或恢复 | [玩家指南](user/guide.md) · [English](user/guide.en.md) | [兼容性与排错](user/troubleshooting.md) |
| 查一个开关的作用 | [功能与默认值](github-development/feature-overview.md) | [设置键与写入组](github-development/settings-map.md) |
| 给模组写配置 | [第一个 INI](modding.md) · [English](modding.md#english) | [模板与示例](../ProfileTemplates/README.md) |
| 排查画面和卡顿 | [宽屏 HUD](HUD_USER_GUIDE.md) | [AI 性能采样](AI_PERFORMANCE_USER_GUIDE.md) |
| 编译修改器 | [独立构建](BUILD.md) · [English](BUILD.md#english) | [输入与恢复](github-development/build-and-recovery.md) |
| 定位代码 | [开发索引](github-development/README.md) | [按功能找源码](github-development/feature-routes.md) · [原生证据](reverse/README.md) |
| 让 AI 接手 | [任务入口](../START_HERE.md) | [项目约定](../AGENTS.md) · [语言维护](github-development/localization.md) |
| 提交改动 | [贡献指南](../CONTRIBUTING.md) | [ZIP 转 Git、上传与 PR](../GITHUB.md) · [发布规则](github-development/package-checklist.md) |

## 工程根目录怎么读

- `VERIFY.cmd` 做预检，`SETUP_AND_BUILD.cmd` 完成预检后构建，`BUILD.cmd` 是构建入口。`UPDATE.cmd` 供 Git 克隆预览上游变化。
- `work/` 放宿主、原生运行时和配套组件。`lens-mvp/` 放镜片与渲染实现。`build-tools/` 放构建脚本、离线依赖和检查工具。
- `ProfileTemplates/` 提供模组配置示例，`diagnostics/` 放诊断工具。`tests-*/` 和 `*-validation/` 按功能保存测试与验证资料。部分目录沿用历史版本名，当前版本以[开发基线](github-development/current-state.md)为准。
