# 按需帧采样工具

随本项目分发 Intel PresentMon **2.3.1 standalone console**，不安装 PresentMon Service、驱动或 overlay。只在用户开始一次 AI 性能采样时启动，随机独立 ETW session，结束后保存退出。基础 CPU 采样仍可独立使用；此可选组件仅在 x64 Windows 10+ 尝试启动。权限不足、启动失败或缺帧数据均保留原因，不自动提权。

- [官方 release](https://github.com/GameTechDev/PresentMon/releases/tag/v2.3.1)
- [官方二进制](https://github.com/GameTechDev/PresentMon/releases/download/v2.3.1/PresentMon-2.3.1-x64.exe)
- [官方命令行和字段说明](https://github.com/GameTechDev/PresentMon/blob/v2.3.1/README-ConsoleApplication.md)
- [官方 Vulkan / Other 边界说明](https://github.com/GameTechDev/PresentMon/blob/v2.3.1/README.md#analyzing-opengl-and-vulkan-applications)
- [官方字段计算源码](https://github.com/GameTechDev/PresentMon/blob/v2.3.1/PresentMon/OutputThread.cpp)

下载文件大小 421312 字节，SHA256 `364e5d98d4d134bd54dd25c22ed2ca2f4883f8bc3ed6502bee0c151e3436d30c`，本机 Authenticode 验证 `Valid`，签名主体 Intel Corporation。保留官方 MIT 许可证于 `PresentMon-LICENSE.txt`。选择该版本是为了使用小型、独立的公开 console 二进制，避免引入共享服务安装。

默认采集应用的 `MsBetweenPresents`（含未显示的 Present），各 swapchain 和 runtime 独立计算。平均 FPS = `1000*N/sum(frameMs)`；1% / 0.1% Low = `1000 / 最慢 ceil(N*0.01 / 0.001) 个间隔的平均值`，分别至少需要 100 / 1000 个间隔；不是 P99/P99.9 的倒数。分位数采用 nearest rank。

`TimeInQPC` 与 CPU JSONL 的 QPC 时基对齐；仅完整位于相同 PID、creation 的 CPU 采样端点内的帧间隔进入统计。已验证 AI 状态的 `emittedUtc` 按观察点 QPC/UTC 映射分段；跨状态边界的间隔只计全窗口，未知或历史状态单列。采样本身可继续至 60 秒，即使 AI 服务在 21 秒时报错。逐帧 CSV 保留完整数据，HTML 预览每个 bin 保留峰值，最多 1200 点。

CPU帧跨度、Busy、Wait 只读取 `MsBetweenAppStart` / `MsCPUBusy` / `MsCPUWait`，要求各字段有效且完整处于采样 / 状态窗口。它们是 PresentMon 根据 Present 边界推导的墙钟估计，包含调度与等待，**不是纯 CPU 执行耗时**。Vulkan / DXVK 通常报告 `Other`；该路径没有可靠 runtime 边界，本项目将全部 CPU 帧字段记为 `unknown`，不会把缺失的 Wait 或 Present 间隔冒充真实 CPU 耗时。原始 CSV 继续保留。

命令行需加 `-Frames`，例如 `Collect-AIPerformance.ps1 -TargetPid <PID> -ExpectedCreation <FILETIME> -Seconds 60 -Frames`。修改器窗口默认勾选帧采样。报告包含 `presentmon.csv`、`presentmon.log`、`frame-summary.json`、`frame-times.csv` 和 `frames.html`，与 CPU、AI 状态和可选 WPR 调用栈一起保存。
