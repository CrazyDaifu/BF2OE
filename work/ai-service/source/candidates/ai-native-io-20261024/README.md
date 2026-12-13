# Native owner controlled reads

本组件从已实机通过的 `ai-publisher-batch-20261024` 派生。只改 native owner 的受控读取与相应计数，不改变 PWB2 编码、批次顺序、lease/PIN、提交、退休、完整 packet/proof 或 AIDLL hook。

## 接线

使用本目录 `publisher_connection.py` 的 `Connection`，并把 `exe` 指向本目录 `local/observer_timed.exe` 或 `cluster/observer_timed.exe`。构造和 `call/call_many/finish/abort_transport` 签名与旧组件一致，variant 仍分别是 26/29。如果 joint 另存 owner exe，复制当前两个 exe 后在 joint 的执行身份中绑定它们。

`qualification.identity()` 返回本组件身份；`qualification.require_validation()` 只读现有回执，不发现或打开游戏，不重跑实验。

每个已验证响应增加：

```json
"remote_io": {
  "read_calls": 14,
  "read_requested_bytes": 344,
  "write_calls": 3,
  "write_requested_bytes": 65540
}
```

以上只是一个 publish 形状示意，精确值以响应为准。Connection metrics 累加为 `remote_read_calls/remote_read_requested_bytes/remote_write_calls/remote_write_requested_bytes`。字节是实际 API 调用的请求量；失败请求也计入，不伪称成功转移量。仅统计本次 PWB2 operation 内的 RPM/WPM，不包含 READY、owner 维护/安装/最终 dump、VirtualQueryEx、客户端自读和其他进程。

## 改动与时序

- allocation 每次仍现场 `VirtualQueryEx` 和 RPM 84B，但从这份 owned 头校验四个静态 identity 字段，删除对同字段的四次重复 DWORD RPM。
- publishing 仍先验证 allocation，随后重新 RPM `base+12..base+0x4f` 的 68B control 范围，检查 enabled、consumer、INSTALL、PIN、STOP。不复用外层 allocation 头、READY 或上一 operation 的 control。
- 检查八个槽时，每槽一次 RPM 12B 同取 state/cookie/resource；只有 READY/ADOPTED 才使用 resource 判重。没有跨槽假定一致快照。
- 原 cross-host Operation mutex 保持原位置，不把它称作 game-thread 锁。原有 game hook 的 state/退休变化仍可发生；各门均在原语义阶段现场读取。没有读未提交的请求数据，没有借用 live 数组并发计算。
- publish 每次仍完整 WPM 65532B payload，最后置 READY；harvest 每次仍完整 RPM 65536B proof，再复核 state/cookie 后置 EMPTY。初始及复用脏槽都会精确覆盖，不使用 shadow 差异写。

## 本次验证

人工 x86 高地址私有 allocation；没有附加 BF2。定向实调两 lane：

- 每 lane 八次 publish + 八次 harvest，对照 helper 的 RPM 从 380 次降到 192 次（少49.47%）；请求字节 528336→528608，略增272B。
- 同样 WPM 32次、524352B，八份64KiB proof逐字一致。两种 dirty 槽（初始全脏、回收后在原零区再污染）都精确覆盖。
- READY 后改变四项静态身份及 enabled/consumer/INSTALL/PIN/STOP，每项都明确拒绝且零写入。
- 整 allocation 暂设 NOACCESS 的真实 RPM 失败明确返回；PIN保留，恢复保护后下一次正常 publish/harvest/DONE 通过。
- 原 PWB2 边界曾在本组件快速通过一次；不重放旧数千包回放。没有新游戏、性能、FPS 或常驻切图验收。

真实 receipt 入口 `VALIDATION_CURRENT.json`。`baseline/` 是只增加同一 API 计数器的旧算法 helper，用于同数据人工对照，不作为接入 owner。

编译新 owner：`build_owners.cmd`；native 32位 LAA 和 TOP_DOWN 分配保持。codec DLL直接复用已资格化的旧组件，不重建也不修改它。
