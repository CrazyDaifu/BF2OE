# 本地化维护

常规发布只有一个中英双语 EXE。对外更新说明、界面、提示和内置帮助同步维护中英文，定向检查受影响入口。内部技术文档使用简体中文。

主界面右上用「中文」和 `English` 切换。首次启动默认中文，语言选择写入 `%LOCALAPPDATA%\BF2OE\language.txt`。[UiLanguage.cs](../../work/bf2-native/Host/Localization/UiLanguage.cs) 管理偏好和控件显示。切换时就地刷新，保留当前安装和待应用草稿。

- 静态界面文案以中文原文为键，英文保存在 [EnglishText.cs](../../work/bf2-native/Host/Localization/EnglishText.cs)。修改正文时同步更新两种语言。列表与下拉框保留原值，在显示时翻译。
- [DynamicErrors.cs](../../work/bf2-native/Host/Localization/DynamicErrors.cs) 翻译宿主已知的动态提示。错误中的路径、文件名、设置键和用户文本按原值显示。第三方和系统异常的细节沿用原文。
- [AiPerformanceText.cs](../../work/bf2-native/Host/Localization/AiPerformanceText.cs) 与 [帧报告脚本](../../diagnostics/AIPerformance.Frames.ps1) 管理采样窗口和 HTML 报告。字段名、采样数据、武器 INI 指令和规则源码保持各自的原格式。
- [教程源](../../work/bf2-native/Tutorials/Source) 是内置武器动作教程的维护入口。空白 INI 预览、复制、导出和教程共用[中文模板](../../ProfileTemplates/weapon-template.ini)与[英文模板](../../ProfileTemplates/weapon-template.en.ini)。修改字段时同步两份模板。英文模板只翻译 `rem` 注释，指令、顺序和留空状态保持一致。

修改本地化时，在两种语言下查看改动的入口。发版核对首次默认中文、切换英文及重启后回读。窗口布局和偏好可用 [WinForms 定向夹具](../../tests-495/test_bilingual_ui.py) 验证。它在项目临时目录编译 DLL，复用已有构建输入和只读游戏路径，并检查按钮、最小窗口、下拉显示、草稿及偏好回读。脚本的 DPI 用例使用模拟缩放。动态报错和性能报告分别由 [错误夹具](../../tests-495/test_dynamic_errors.py) 和 [性能报告夹具](../../tests-495/test_ai_performance_localization.py) 验证。
