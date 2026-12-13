# 联合人工宿主

`fixture_joint.cpp` 将 expanded local 与 pending cluster 的既有人工宿主合入同一进程、同一 mapped V022 image。资源、manager、engine、输出和 FP 检查状态分别位于 `local` / `cluster` namespace；两个宿主线程各自运行循环。两套 owner 因此可以同时绑定相同 PID、creation_ticks 和 module_base，安装互不重叠的窗口。

## 使用

```text
build_fixture.cmd
fixture_joint.exe RESULT.json 8 grow
```

第三参数支持 `normal`、`grow`、`empty`，用于 cluster 的输出 vector。stdout 第一行是单个 JSON：`{scope,local:{...},cluster:{...}}`；两份内部 metadata 保持原有字段。两线程均完成初始化后才发出 metadata，随后同时开始循环。

写出 `RESULT.json`、`RESULT.json.local.json`、`RESULT.json.cluster.json`。主结果只给双方退出码，详细错误计数及采用数分别在两份子结果；未安装外部 owner 时采用数为零。

## 覆盖和边界

- local 保留原人工 90ms ready→advance 窗口、双资源倒序消费、D9740 输出与释放校验。它只提供 local 同启协议覆盖，不模拟游戏调度。
- cluster 第一次 ready 后立即推进。接管时 raw1/pending 通过后续独立 simulation step（Sleep 1ms）推进；不使用 ready 后等待 30ms 的旧设计。
- cluster 维持原 DA550 追加、prefix、输出扩容、owner mismatch、matched release、下次 reset 和 FP 检查。
- local 的注入 stub 和 cluster 的八窗不重叠。共享 helper RVA `48090` 的两实现均为 bounded vector end=begin，局部初始化采用 local 版本。共享 image 在两线程结束后统一释放。
- cluster 使用映射的冻结 V022 原始代码；local D9740/D96B0 来自已有 excerpt。allocator/frontier 等 helper 仍为明确的人工替代；不构成完整原生搜索等价、游戏验收或收益证明。

## 本轮 baseline

1 秒 `grow` 无 owner 基线：双方退出码 0；cluster 130 次原生推进/消费/匹配释放、130 次 owner mismatch 拒绝和 reset，FP mask 63、wrong_fp 0。证据 `fixture_joint_baseline.json*`。同启外部 owner 结果由联合测试脚本另行记录。
