# 开发包与发版流程

目标是在原开发机和旧缓存均不可用时，从指定 GitHub 提交及公开或授权的配套来源恢复、修改并完成一次重建。开发快照与本地构建的玩家包分别核对。

## 开发与发版用哪份源码

- 日常开发在本仓库的 `main` 接续。改动有交集时先核对在途差异。开发包的入口、固定输入和生成目录按 [构建输入与输出](inputs-and-outputs.md) 维护。
- 只交付开发快照时，从已提交的 `main` 导出源码 ZIP，检查归档和干净目录预检。记录源码提交及 ZIP 的 SHA-256。
- 用户要求发新版时，先提交代码、版本配置和更新说明，用同一提交做源码导出及完整构建。验证通过后给该提交打新标签，记录源码 ZIP、玩家包及各自的验证范围。

内部历史标签 `v5.2.0` 对应构建提交 `7dfc412`，公开仓库从 R167 开始发布。已交付的 5.2.0 R160 及更早成品和标签保留原名。

从 R161 起，每次交付不同成品使用下一个 R 编号。窗口、更新说明和测试回执使用同一编号，Git 标签只写当轮编号。普通 Release 标题同标签，R168 的展示标题单独注明双语版。玩家包与源码包分别记录提交和 SHA-256。内部 `ProgramVersion`、ABI 和运行时指纹继续承担兼容校验。详见[输出对照](inputs-and-outputs.md)。

## 打包范围

| 收录 | 核对内容 |
| --- | --- |
| 当前源码和生成器 | 保留 `BUILD.cmd`、`VERIFY.cmd`、`requirements-build.txt`、`build-tools/` 及各组件的生产源码。重点核对动态载入的瞄准工具、生成头、HLSL 支持文件、AI 工作者源码以及生成目录里实际属于输入的文件。 |
| 继续开发用的资料 | 保留当前设置注册表、原生/宿主契约、[逆向索引](../reverse/README.md)、武器教程和空白 INI、可分发的示例及验证夹具。记录实际需要的游戏版本、测试边界与模组依赖。 |
| 运行时及上游 | 保存配套两个 OpenAL 组件及其对应编辑源码、许可和说明，AI 私有 Python、BF2-CPython 2.7 与 PresentMon 连同各自的来源和维护方式。OpenAL 源码、组件和最终 AudioRedux 容器分别管理。 |
| 唯一资产 | R24 的原版 M4 碰撞资源由导入器从游戏档案提取。本地恢复快照保留 40 个动作输入和配套生成方法。对其中 18 个旧 BAF 及第三方武器、UI、美术、贴图和音效，逐项核对来源及能否再发布。 |
| 可再生成的内容 | `dist/`、`build-logs/`、`work/artifacts/`、`work/ai-service/prepared/` 等输出从干净副本重建。按实际入口检查固定输入。清查旧压缩包和失败后残留的文件，以免把中间态当作开发材料。 |

开发包须完整收录项目依赖、构建解释器、离线 wheels、游戏基底及预处理输入。检查[精确输入](recovery-inputs.json)的路径、大小和 SHA-256。不得要求下载者从其他版本找文件。

## 功能文档核对

新增或调整功能时同步 [行为索引](feature-overview.md) 和 [实现路线](feature-routes.md)。更改注册表后先运行设置生成器，更新功能合同及关系表中的接口版本，再运行 `python -X utf8 -B build-tools/generate_settings_map.py`。日常只读核对使用 `--check`，无需导入游戏。源码 ZIP 检查也会从包内数据重新推导对照表，并检查两份索引的功能 ID。行为描述与游戏效果仍需按改动复核。

## 更新与整合

提交到 GitHub、个人 Fork 和 PR 的具体操作见[协作指南](../../GITHUB.md)。`UPDATE.cmd` 用于取回上游改动，向远程上传使用 `git push`。

[UPDATE.cmd](../../UPDATE.cmd) 适用于 Git 检出目录。它使用[项目解释器](../../build-tools/select_python.cmd)运行 [git_update.py](../../build-tools/git_update.py)。解压版没有 Git 历史，更新时请将新源码解压至另一个空目录，保留原有修改。

| 在仓库根目录执行 | 行为 |
| --- | --- |
| `UPDATE.cmd` | 离线比较本地已有的上游引用。未配置上游时列出本地工作树。 |
| `UPDATE.cmd 分支名或提交号` | 离线比较双方从共同基线起的改动，适合主会话检查功能分支。 |
| `UPDATE.cmd --fetch` | 从已配置的上游获取提交并预览，不更新工作文件。 |
| `UPDATE.cmd --apply` | 重新获取上游，只在允许快进时更新当前分支。分叉、未提交的已跟踪改动、同路径本地文件都会阻止更新。 |

`state` 表示提交关系，`current` 和 `ahead` 无需快进，`fast-forward` 表示提交历史允许快进，`diverged` 需单独整合。查看 `incoming`、`localCommitsChanged`、`staged`、`unstaged` 和 `overlaps`。同路径改动提示需要审阅，不能据此断言存在文本冲突。其他工作树尚未提交的内容不会出现在分支比较里。

1. 长时间并行开发可用独立工作树。功能会话提交自己的文件，主会话比较分支后整合。更新工具不创建分支、自动暂存、变基或推送。
2. 开始新一轮时，更新 [project.json](../../work/bf2-native/project.json) 的 `BuildOutputSubdirectory` 和 [CHANGELOG.md](../../CHANGELOG.md) 顶部的 `## R编号`。玩家包的更新说明直接读取该文件。改注册表时先更新原生及宿主投影。
3. 运行下面的同步命令。审阅差异，用 `git add -- 文件名` 逐项纳入需要交付的新增文件。检查命令读取 Git 索引中的路径和工作区当前内容，列出未跟踪资料。同时存在暂存和未暂存改动时，另从索引生成内存归档校验待提交内容。只检查待提交版本时执行 `python -X utf8 -B build-tools/source_package.py check --staged`，不会提交、更改工作文件或对外交付。未跟踪的 Markdown 不自动收录，其他未跟踪文件需逐项处理。不要把本机任务书或构建输出加入提交。

```cmd
python -X utf8 -B build-tools/source_package.py sync
python -X utf8 -B build-tools/check_development.py source
```

## 从确定提交导出

完成整合提交后，在干净的主线或选定提交的检出目录运行。导出不调用构建工具。需要同时交付玩家包时，从同一提交的独立副本按授权构建，核对构建刷新过的合同和组件描述。产品输入若有修正，重新整合后再配对交付。

```cmd
python -X utf8 -B build-tools/source_package.py export
```

[导出器](../../build-tools/source_package.py)固定当前 HEAD，按[开发基线](current-state.md)命名。在仓库上一级生成一份源码 ZIP 和同名 JSON，记录提交、SHA-256、文件数和链接数。已有同名文件时停止。临时验证可用 `--output-dir` 指向空的临时目录。测试中间快照留在临时目录，保留 R166 已交付原件。

- 与本地提交逐文件核对可运行 `python -X utf8 -B build-tools/source_package.py verify 路径.zip --commit 提交号`。允许 GitHub 使用不同的顶层文件夹名。外层 ZIP 压缩不同不影响成员内容比较。
- 只有 ZIP 时，使用可信检出目录里的 `python -X utf8 -B build-tools/verify_source_zip.py 路径.zip`。检查文件结构、直接依赖、资源、文档和 CRC。与提交逐文件比对另需 Git 历史。
- 仅解压本次开发包，清除外部解释器覆盖，运行 `VERIFY.cmd`。不得复制其他工程的输入或依赖游戏目录。

AI Python 更新后，按仓库相对路径的 UTF-8 字典序逐文件累加路径、零字节与文件 SHA-256 原始摘要，对合并结果计算 SHA-256，更新 `build-tools/ai-python.sha256`。公开导出同时检查标准库和运行组件，避免只带主程序。

## 首次公开前

1. 在本地开发仓库执行 `python -X utf8 -B build-tools/public_check.py`，检查已提交的 HEAD。追加 `--history` 可扫描 HEAD 可达的历史对象。工具只报告路径和对象短号，覆盖常见密钥格式、个人目录和私有文件名。它不会扫描所有压缩层，第三方 Python 中的构建路径和示例会单列。
2. 若早期提交保留了本机记录，保留开发仓库的历史，在仓库外**首次**执行 `python -X utf8 -B build-tools/public_check.py --snapshot ../BF2OE-Public.git`。该命令从当前提交筛选源码和素材，保留配套运行文件及差分数据，建立全新的本地裸仓库，历史从一个初始提交开始。目标必须尚不存在。不会创建 GitHub 仓库或上传。
3. 从裸仓库克隆到新的空目录，确认公开副本有 `PUBLIC_BUILD.md` 且不含旧提交，再在公开副本运行 `public_check.py --history` 和 `check_development.py source`。初始提交号与内部仓库不同。后续沿用公开历史，按已审阅的文件差异同步，避免合并旧的私有历史或反复重建初始提交。
4. 首次上传前确认要使用的 GitHub 目标，在非公开环境先验证 Actions。只从公开副本选择要推送的分支及标签。不要整库镜像内部仓库。

## GitHub Release 附件

每轮只上传两个文件。常规 Release 标题只用 R 编号。R168 的标签仍为 `R168`，展示标题为 `R168 · 中英双语版 / English & Chinese`。

每轮正式构建使用同一个中英双语 EXE，首次启动默认中文，后续按已保存的选择显示。新增或修改界面、提示和内置帮助时，按[本地化维护](localization.md)同步两种语言并检查受影响入口。对外更新说明同步中英文。内部开发文档以中文为准。

| 附件 | 内容 |
| --- | --- |
| `BF2OE_R编号.exe` | 已验证的玩家主程序 |
| `BF2OE_R编号_Source.zip` | 独立完整工程，含源码、项目资源、游戏构建基底、Python 和离线依赖。只需此 ZIP 和 Windows 编译工具链。 |

R168 保留已发布的完整工程名 `BF2OE_R168_Standalone_Hotfix.zip`。R167 是历史源码发布。GitHub 自动生成的 Source code 快照不计入手动附件，也不能代替完整工程。

1. 核对公开提交与构建分支的产品差异、版本、组件和主程序哈希。公开提交与内部构建提交分别记录。用干净的公开标签检出目录执行下例，将示例编号和输入路径换成当轮实际值。

```cmd
python -X utf8 -B build-tools/source_package.py export --output-dir ../source-R177
python -X utf8 -B build-tools/release_gate.py --tag R177 --source ../source-R177/BF2OE_R177_Source.zip --exe ../BF2OE_R177.exe --player ../BF2OE_R177_Full.zip --report ../result.json --out ../release-R177
```

干净构建须提供同轮本地 Full ZIP 作为 `--player` 校验输入。脚本核对构建报告及包内提交号、主程序、实际内嵌组件、原生指纹、布局和静态资源。构建会重新生成原生指纹，提交前的历史指纹不代表新编译结果。Full ZIP 不上传。历史无提交号的工作区成品只能按原有指纹核对流程处理，省略 `--player`。

2. 仅上传生成的 `assets/` 目录里的 EXE 和工程 ZIP。用外层 `RELEASE.md` 作为正文，保留两条 SHA-256。中英文同步说明主要更新和验证边界。构建报告缺少 `sourceCommit` 时，保留原值并披露。另行比对实际构建输入、公开工程和成品内嵌资源，无法确认配对时停止发布。不要附加校验文件、说明、补丁、运行库、内部 Full ZIP、构建报告或诊断包。缺件时修复完整工程，依照版本规则交付。工作流的 `--source-check-only` 只做本地演练。
3. 在草稿和发布后各核对一次附件数量、名称与正文哈希。可运行 `gh release view R177 --json assets,body`。下载回验，完整工程单独解压运行 `VERIFY.cmd`，不得借用其他版本的文件。

## 内部完整包校验

R166 及更早版本已交付，保留原件。新发布检查要求使用后续 R 编号。下面以 R167 为示例，实际编号按最后交付情况顺延。

1. 在**将要发布的 Git 历史**中完成整合。先运行 `python -X utf8 -B build-tools/release_gate.py` 检查编号与更新记录。此命令不验证玩家包。用 `source_package.py export` 从这个提交导出源码。
2. 用同一提交的干净 Git 克隆和随包输入。获明确构建指令后才执行完整构建。构建开始时如有未提交文件、外部教程覆盖，或结束时出现预期生成物以外的已跟踪变化，报告将缺少有效的 `sourceCommit`。此时核对差异，重新从干净提交构建，不手填提交号。
3. 核对成品并确定本地标签后，在该标签对应的检出目录运行下例。将路径改成实际位置。不要在构建刷新了合同的目录重新导出源码。

```cmd
python -X utf8 -B build-tools/release_gate.py --tag R167 --source ../BF2OE_R167_Source.zip --player dist/BF2OE_R167/BF2OE_R167_Full.zip --report build-logs/result.json --out ../release-R167
```

检查器核对本地标签、HEAD、源码成员及提交、构建结果、主程序和配置检查器哈希、诊断布局、包内身份与更新说明。玩家包的静态成员按已核验源码逐项比对，缺件、多余文件、说明或模板过期都会中止。通过和跳过的测试不可重复或相互矛盾。目标目录必须尚不存在。发布标题用同一 R 编号，正文使用生成的 `RELEASE.md` 并补充实机结果和已知问题。内部 Full ZIP 留在本地。不要上传内部构建报告、诊断 ZIP、暂存文件或本地路径。

[标签检查工作流](../../.github/workflows/release-check.yml)只核对源码、公开历史、标签与模拟数据，不上传成品。手动在分支上运行时跳过标签核对。真实玩家包必须在本地完成配对检查。

## 发布前验收

1. 在没有旧工作树、兄弟项目、缓存和游戏私有覆盖的 Windows 环境，从实际 GitHub 提交克隆。如果交付源码 ZIP 或 Release 附件，另用相同下载入口恢复一次，确认模型、动画和工具等大型文件已经取得实际内容。
2. 按 [构建与恢复](build-and-recovery.md) 准备 MSVC 和 SDK。使用随包 Python 和基底，执行`VERIFY.cmd` 和 `BUILD.cmd`，检查导入身份、编译日志以及最终包完整性。
3. 在恢复的源码里修改一处可以回读的设置或可观察行为，重新构建。用单独的自有测试安装验证首次打开、应用多个非默认值、退出重开回读、恢复内置原版。保留安装验证的实际结果。
4. 按 [版本配置](../../work/bf2-native/project.json) 核对本版版本号、轮次、EXE 文件和产品属性、窗口标题、包名与源码提交。按许可证和来源复查发布清单，记录下载入口、提交哈希、配置、输入及产物身份。
5. 单列每级验证的结果。源码验证用于核对当前源码输入，集成构建覆盖编译与配对，扩展验证覆盖明确执行的夹具，安装读回和游戏测试各有结果。发布记录中注明未跑的层级。

实机回归可按功能选关键场景。侧瞄检查换弹中的双向过渡和枪模，轮盘检查 SCAR、奔跑和撤销条件，游泳检查水线、装备收放、出水画面和水下电台，HUD 检查宽屏小地图及周边元素，热成像检查受伤、爆炸和多人同屏。入口见 [原生运行时与渲染](native-and-rendering.md) 和 [宿主与设置](host-and-settings.md)。
