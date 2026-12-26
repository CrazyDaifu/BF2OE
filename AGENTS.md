# 接手 BF2OE

当前轮次和配置见[开发基线](docs/github-development/current-state.md)，目标 BF2 1.5 B420 x86。项目总入口见 [START_HERE.md](START_HERE.md)。包内目录为工作根，源码和复现所需的说明集中在此，历史会话和原开发机仅作补充资料。

## GitHub 协作

涉及下载工程后继续开发、上传改动、Fork、发起或更新 PR、审查及合并时，先读根目录 [GITHUB.md](GITHUB.md)，核对用户目标、原仓库、写入仓库和目标分支。先判断当前目录是源码 ZIP 解压副本还是 Git 克隆。只有 ZIP 时保留用户文件，将本次差异移到原仓库的克隆分支上。上传后核对远程提交号，发起 PR 后返回实际链接和检查状态。发起合并请求、执行合并和发布版本是三个独立操作。

## 改动从哪里进

- 修改器入口、设置和安装在 [work/bf2-native](work/bf2-native)。界面分类查 `MainForm.WorkspaceCatalog.cs`，稳定设置键与默认值查 `settings-registry.json`。界面和待应用审阅用同一份设置草稿。应用前冻结目标与草稿，通过现行事务写入。
- 原生游戏端在 [work/native](work/native)。条件写入和 hook 归属查 `work/bf2-native/current-catalog-definition.json` 和 `feature-contracts.json`，涉及 B420 内部函数先查 [原生证据](docs/reverse/README.md)，核对映像、原字和 ABI。
- 第一人称武器、瞄准、轮盘、翻越与游泳主要在 `work/native/action_core`。配套 INI 使用 [共享解析器](work/native/action_core/WeaponProfileParser.h) 和 [教程源](work/bf2-native/Tutorials/Source)，三者随语法同步。
- 渲染分两块。HUD 看 [work/hud-product](work/hud-product)，镜片与水下像素处理看 [lens-mvp/source](lens-mvp/source)。AI 异步服务的正式打包入口是 [prepare_product_runtime.py](work/ai-service/prepare_product_runtime.py)，其调用指出正式组件所在的候选目录。

## 验证与交付

- 按 [构建说明](docs/github-development/build-and-recovery.md) 建立环境。日常做定向源码检查和相关夹具。用户明确要求构建 EXE 时运行完整 `BUILD.cmd`，核对最后的验证报告和玩家包。
- 应用由宿主从已校验原版重建。游戏写入只用明确指定的测试副本或用户授权的目标。当前应用事务的暂存只用于本次失败恢复，恢复原版使用宿主内置原版。
- 更新轮次时修改 `project.json` 的输出目录和根目录 `CHANGELOG.md`，再执行 `python -X utf8 -B build-tools/source_package.py sync`。按[发版流程](docs/github-development/package-checklist.md)逐项纳入新增源码。正式源码包从已整合提交导出。
- 核对源码、原生指令回放、渲染夹具和实机各自证明了什么。保留用户改动。构建输出、试验文件和日志留在 `temp/`、`build-logs/` 或 `dist/`，正式更新按版本标签固定提交。

## 开发语言

每轮正式构建使用同一个中英双语 EXE，首次启动默认中文，后续按已保存的选择显示。新增或修改界面、提示和内置帮助时，按[本地化维护](docs/github-development/localization.md)同步两种语言并检查受影响入口。对外更新说明同步中英文。内部开发文档以中文为准。

## GitHub 发布

每次 Release 只上传一个玩家 EXE 和一个独立完整工程 ZIP。两项 SHA-256 写入发布正文。使用[发版检查](docs/github-development/package-checklist.md#github-release-附件)生成的 `assets/`，上传后核对附件数量和内容。

## 独立开发包

发布开发包时遵循 [PUBLIC_BUILD.md](PUBLIC_BUILD.md)。下载者只需一个开发包和 Windows 编译工具链。新增依赖随包入库并更新输入清单，使用干净解压目录验证。

## 候选与回流

准备试玩前先冻结可追溯的候选提交。按[交付步骤](docs/github-development/package-checklist.md#试玩与正式交付)核对同一成品。公开贡献合并后按文件回流开发仓库，保留两边的历史。测试路径见[专项索引](tests/README.md)。
