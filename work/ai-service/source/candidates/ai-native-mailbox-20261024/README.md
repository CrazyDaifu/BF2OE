# Native local mailbox packer

`mailbox.py` 保留原 `pack_plan(plan,request,reader,allocation_base,slot_index=0)`、常量、`slot_address`、`decode`、`REASONS` 及检查流辅助接口。新联合lane可将 `run.mailbox` 替换为本模块，并将 `_PLAN_HELPER` 显式绑定已核 `ai-native-plan-20261024` 模块；默认helper同样指向它，没有旧Python plan/packer fallback。

## 本次迁移

x64 `native_mailbox.dll` 完成generation table匹配、节点字段/finite/链校验、selected DWORD聚合/冲突检测、排序与连续区间编码、按4KiB页分组比较、完整cost vector/record核对、配置keys校验及64KiB封包。布局和全部检查保持；原游戏owner仍重复自己的验证、提交和匹配释放。

Python只组装owned seed、缓存span字节，并通过回调执行原 `reader.read(address,size)`。没有引入新的游戏访问方式、线程、内核接管范围或关闭校验的开关。read异常原类型/信息抛回Python；native校验失败直接暴露，无fallback。

`metrics()` 包含封包调用/成功数、seed_encode_ns、native_call_ns、reader_calls/bytes/callback_ns、检查字/编码字节和span seed缓存。**native_call_ns包含reader回调，不可与reader_callback_ns相加冒充纯native CPU。** 回调和输出buffer仅本次调用存活；span seed缓存最多8192项纯owned bytes，随lane进程退出释放。

## 已做的简略验证

- `build.cmd`：VS x64 `/O2 /W4 /WX /MT /LD` 通过。
- 最终 `REPLAY_RESULT.json`：最新pipeline实机保存的2037份packet，64182节点、943359检查字，64KiB逐字节一致；244697次reader地址/大小/顺序与旧实现完全一致。generation和live读区由保存packet构造受控fixture，**没有重读游戏，也不是新的实机验收**。
- `BOUNDARY_RESULT.json`：12项相关边界，包括高/低地址、有效配置、冲突、字及编码字节容量、generation drift、非有限node、cost内容/向量边界、无序keys、read异常和短读。拒绝类型/信息与原实现一致。
- 64个受控reader样本三轮封包中位：旧45.1847ms，新25.737ms，约0.570倍。它衡量host封包，不含真实RPM开销，也不代表游戏CPU、延迟或FPS收益。

`qualification.identity()/require_validation()` 绑定上述两份当前回执，纯读。旧候选、游戏文件及中央词典没有改动。
