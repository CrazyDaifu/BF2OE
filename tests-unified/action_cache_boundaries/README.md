# 动作参考缓存与矩阵边界：R2 后小范围优化

## 结论

本次没有将中央 X548/X550/X558 的已知原生边界宣称为当前产品的实机故障。实际源码核对结果：

- `RootReadAssetFrame` 使用整数帧读取入口，不是共享时间/loop sampler；本次不触碰引擎 `+14/+18/+1C/+20` 缓存，也不添加无关的 loop key。
- `PoseMul` 已使用独立局部结果返回，赋回 lhs/rhs 都安全。仅补注释和测试，没有替换成 alias 敏感的原生 out-parameter 乘法。
- 同步显示借还已有 outermost/thread/pose/definition/count/hash 边界及逆序归还。本次测试现有实现，不重写借还。
- 发现实际重复工作：endpoint HIP morph 活跃时，同一 hierarchy 内重复 `DefaultSideBasis` 会重复采 70 个 AIM 骨，即使 phase 与已锁定的 morphValue 完全相同。

## 最小生产改动

1. `DefaultSidePresentation.h`：私有 `DefaultSideBasisCache` 增加 `aimMorphValue`，记录生成 AIM 缓存时使用的 morph 值。重建条件从“morph 仍活跃”改为“endpoint 的实际 morph 值改变”。原有 context/generation/HIP/AIM/endpoint/phase/valid 失效逻辑不变。
2. 同一函数一次取得 phase，所有骨与记录的缓存键使用同一个值，避免重复读取状态。
3. `UniversalRigidPose.h`：仅说明 `PoseMul` 独立结果的 alias 合同。

没有新增显示时钟、等待帧、duration 补足或全骨冻结；不改输入/机械事件/原生 mixer 排序、五槽淘汰或 `DefaultSideQueueAssets/DefaultSideTryQueuePair` 有限配对准入。新增字段是文件内 static 私有缓存，不是对外诊断或配置结构，CV129 不变。

## 自写有限验证

运行：

```
python tests-unified/action_cache_boundaries/run_portable.py
python tests-unified/action_cache_boundaries/run_portable.py --core <冻结R2源码>/work/native/action_core
ASAN_OPTIONS=detect_leaks=0 python tests-unified/action_cache_boundaries/run_portable.py --sanitize
```

runner 只读取生产函数，写入临时 C++ 文件并编译运行本次自写 harness。不会执行上传的 EXE/DLL、旧验证脚本或原始机器指令 fixture。生产缓存、矩阵乘法、借还、显示时钟函数直接从指定源码提取；仅用标准数学函数替换 MSVC x86 三个内联数学汇编，并使用明确的线程/QPC/骨资源/x64字段适配替身。

结果：

| 范围 | 冻结 R2 | 候选 |
|---|---:|---:|
| 定向边界断言 | 84 通过，6 个新优化成本断言失败 | 90/90 通过 |
| 240 hierarchy × 3 consumers 的合成数值轨迹 digest | `57b97540` | `57b97540` |
| 上述轨迹整数帧 sampler 替身调用数 | 21,770 | 10,850 |
| 上述轨迹 phase 取值次数 | 19,578 | 720 |
| ASan + UBSan | 本次未跑基线 sanitizer | 90/90 通过，无报告 |

六个旧失败只证明重复采样或重复 phase 取值未达到新的优化目标，不是六个旧视觉故障。调用次数下降只代表此合成路径，不能换算为游戏帧率收益。轨迹 digest 对比只是本 portable harness 的有限相同浮点结果，不是 native bit-exact 或渲染结果验收。

覆盖：

- 固定 phase、不同 morphValue，最后一步 morph 刷新后退役；同 hierarchy 内时钟变化不推进已锁定 morph。
- 新 HIP/AIM、context、owner generation、endpoint 模式、显式失效；被中断 morph 从当前值连续接起；缺失辅助骨与必要骨的现有处理。
- 不同 skeleton 可复用相同参考资源，但旧 skeleton 无法取得新 scope 的写权；这类缓存本来不采 live skeleton，不为减少命中而虚加无关 skeleton 键。
- 非交换矩阵 lhs/rhs/both alias、in-place inverse、同源/目标 PoseCorrect 与分离结果一致。
- SIDE→Root→Mirror→Lower 各层借用后逆序归还；重入、异线程、骨架/pose/definition/count 漂移、末骨 NaN、raw hash 变化、所有 70×72 原始字节与每记录尾 8 字节边界。

默认 LeakSanitizer 在此宿主 ptrace 环境报“不支持”，因此复跑仅关闭 leak 检测，保留 AddressSanitizer 和 UndefinedBehaviorSanitizer；本 harness 不分配自有堆对象。原失败及限制不冒充 sanitizer 全部默认配置通过。

## 自审与未证范围

已对照冻结 R2 逐段复核这两个生产文件，确认 queue/retarget/morph 时钟/借还函数实现未改，只有上述缓存条件与注释发生变化。稀疏骨仍按原实现不合成未有来源的姿态。

保持原本资源生命周期假设，不声称解决同地址资源内容被任意热改而不更新 context/generation 的问题；没有新增对资产全体数据的 hash 或每帧扫描。原生整数帧 sampler、x86 编译产物、游戏实例/跨线程真实竞争、SEH 异常恢复、完整 mixer/IK/palette 和实际手感，本 harness 均未验证。Windows 构建由统一构建任务负责，仍需候选实机验证，不把 R2 已正常回执移用于本候选。
