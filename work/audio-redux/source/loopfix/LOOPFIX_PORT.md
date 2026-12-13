# BF2 LoopFix 迁移到官方 1.25.2 Win32

2026-10-18。输入为官方 1.25.2 `soft_oal.dll`，SHA-256 `606CF8B4C22C7AE00813585279AC045115907BC66D1483EB26355907021EA4B0`。输出长度仍为 4,071,950 字节，SHA-256 `ED37B0E044F1F9E4541BEE857F80BDB6AF2907943019D7CD178B9D9F64A913FA`。

在新文件重新定位，未复用 1.25.1 偏移。仅以下八个字节变化：

| 语义 | 文件偏移 | STATIC_VA，首选基址 0x6F200000 | 原字节 | 新字节 |
|---|---|---|---|---|
| Unqueue 的循环标志拒绝分支 | 0x3C9C8 | 0x6F23D5C8 | 0F 85 8D 02 00 00 | 90 90 90 90 90 90 |
| processed getter 的循环归零分支 | 0x4D06D | 0x6F24DC6D | 75 10 | 90 90 |

## 定位依据

`alSourceUnqueueBuffers` 导出位于 0x6F23E630，内部实现起点 0x6F23D550。0x6F23D5B4 的 streaming type=0x1029 检查保留；0x6F23D5C4 检查 `[source+0x69]`，0x6F23D5C8 跳到 0x6F23D85B 的错误构造。错误块引用 `Unqueueing from looping source {}`（0x6F4C7CF8），返回 AL_INVALID_VALUE。

`alGetSourcei` 位于 0x6F24E240，调用整数 GetProperty 模板 0x6F24D710。0x6F24D758 使用 jump table 0x6F4CA790，以 param-0x1001 索引；AL_BUFFERS_PROCESSED=0x1016 对应 0x6F24DC50。0x6F24DC69 检查同一 source+0x69，0x6F24DC6D 的短跳转跳过正常 streaming/processed 计算并返回预置零值。移除该跳转后仍保留 streaming、初始状态和正常计数检查。

定向反汇编见 `loopfix-unqueue-disasm.txt`、`loopfix-getter-disasm.txt`。所有 VA 均为 STATIC_VA，不是进程采样地址。

## 入口与验收范围

`patches/apply-loopfix-1.25.2.ps1` 检查输入哈希、两处原字节及固定输出哈希，生成 `artifacts/openal-soft-1.25.2-loopfix-baseline/BF2OpenAL.dll`。候选静态审查确认与官方文件恰好只有这八字节差异，176 项导出名称/ordinal 保留。

修复语义与旧 handoff 相同：检查移除也适用于仍播放的循环声源，不能说只影响停止后的队列。本轮未加入其他调音、HRTF 或资源改动。循环的 BF2 实机验收由用户进行，旧 handoff 回执不计入新版本验收。
