# 专项测试

从工程根目录运行，先查[定向检查](../docs/github-development/inputs-and-outputs.md#定向检查)。各目录里的历史记录只说明当时的测试范围。

- [兼容性](compatibility/)和[Bot](bots/)含完整构建所用夹具。
- [兵种](kits/)、[装备切换](holster/)、[装备来源](kit-provenance/)、[回合](rounds/)与[弹药](ammo/)含离线用例，部分需要 GCC 或历史基准。
- [Python 规则](python/)和[诊断](diagnostics/)使用各自运行环境。
- [主程序与动作](../tests-495/)和[原生联合测试](../tests-unified/)仍在活跃开发，保留原入口。运行时动态加载的 AI 辅助模块随产品源码保存。
