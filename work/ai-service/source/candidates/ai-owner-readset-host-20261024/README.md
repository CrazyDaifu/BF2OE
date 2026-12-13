# Owner readset host

新的 local 成功封包组件。仅取消 host 对 selected geometry / endpoints 检查流的现场 RPM；fresh GEN、完整当前 cost、原检查流编码、节点、原 owner 采用前的全部门保持。原 owner 在最终检查的同一次 DWORD load 中把实际值写入槽位证据区，host 在已有 proof harvest 落盘后核对这些值。

这将 full host 内容核对移到采用之后；采用之前仍由原 owner 原序比较。没有新增回合、等待、busyloop、超时回退或 worker live 读取。**必须与新的 owner producer 一起接入，不能单独接到旧 payload。**

## 接口

```python
packet = mailbox.pack_plan(plan, request, reader, allocation_base, slot_index=0)
expected = mailbox.prepare(plan, request, packet)  # 本地纯数据；每次 publication 独立

# 保存 packet 并按原流程 publish；slot entry 保留 expected。
# harvest 时先把实际 proof 原封不动落盘，再校验：
snapshot = mailbox.verify_snapshot(proof_bytes, expected)
```

- `pack_plan` 与原签名一致。GEN table 真读一次、成本对象 / 指针 vector / 当前所有成本值真读，成本合读的 fresh VQE 不关闭。只有 geometry RPM 循环删除。
- `prepare` 从原 plan spans 与本包 fresh GEN 给出的 endpoint 指针重建有序 expected words，核对 packet 中原检查流，再保存本地副本。它不读取或修改游戏、proof。
- `verify_snapshot` 核原稳定头、原检查流顺序、新地图 descriptor 与 owner 的实际值。采用的 proof 必须完整，所有元数据 / 身份 / 计数 / 无故障状态匹配；不得用 expected 补出 actual。
- 未采用 proof 返回 `verified=False` 与故障诊断；未执行或部分捕获不算完整验证。未采用但声称 complete 会拒绝。
- `metrics()` 保留旧统计并新增分阶段 callback 和 snapshot 统计；`close(reader)` 保留 query handle 显式释放。

`prepare` 返回的本地 descriptor 包含 bytes 与 tuple，供同一 publisher slot entry 保存，不是要发到游戏或写入报告的 JSON 对象。最终 `verify_snapshot` 返回值可写入 JSON。

## 与 owner 对齐的布局

| 槽位 offset | 内容 |
|---|---|
| `0x9000..0xD000` | 最多 4096 个按原检查顺序复制的 actual DWORD |
| `0xD000..0xD040` | 16 个 DWORD 输出元数据 |
| `0xD040..0xD060` | host 唯读输入：四个 counts，再四个 pointers；顺序 `polygons, vertices, vertex_indices, neighbors` |
| `0xD060 / 64 / 68 / 6C / 70` | first_bad_index / expected_bad / actual_bad / captured_count / SEH_active |

元数据 16 字顺序：`magic, version, word_count, complete, cookie, resource, tid, ready_sequence, owner, manager, tree, check_bytes, fault_code, fault_address, fault_eip, status`。

`magic=0x3153524F`（ORS1）、version=1。已采用必须 complete=1、status=1、captured_count=word_count、故障 / first_bad / SEH_active 全零。owner 只在原最终门全部通过后设置 complete。

status：0未完成、1完整、2字不符、3精确读指令异常、4不安全范围、5地图 descriptor 不符。进入 geometry 前身份全绑定；更早拒绝的全零 metadata 单独返回 `not_attempted`。已复制但后续 owner 门拒绝返回 `incomplete`。失败状态保持 complete=0，host 也核其身份 / 代数及计数后才返回故障诊断。异常是否确实来自合法精确 EIP、正确恢复 flags / 栈 / GP / FP，以及采用前全部原门，属于 producer 与 joint 的独立资格，不由 host 模型测试替代。

新输入 packet 相比旧版只允许 `D040..D060` 的 32B descriptor 不同；actual、输出 metadata、诊断区初始为零。原首 256B、checks、cost、nodes、配置及其它字节保持一致。

## 定向验证

```powershell
cmd /c source\candidates\ai-owner-readset-host-20261024\build.cmd
python -X utf8 -B source/candidates/ai-owner-readset-host-20261024/test_host.py
```

4 份既有实机保存 packet（22 / 116 / 5 / 16 节点）通过：新 packet 除上述 32B 外整 64 KiB 精确相同，原首 256B 全同。host 所有 reader callback 只访问 GEN table 和成本阶段；原 geometry 检查涉及的不同页为 84 / 358 / 24 / 60，仅作为同输入原读取结构推导，没有重跑旧 packer / oracle。

私有 x86 fixture 实际 `ReadProcessMemory` 每包 4 次 / 2168B，另实际 VQE 1 次：GEN 2048B 一次、cost object 16B、vector 36B、records 68B。正式 GEN 在共享映射中，所以对应正式成功 host 引擎 RPM 是成本的 3 次 / 120B；这仍需 joint 实机计数验证。没有将 callback / shared 读再次加进 RPM。

13 个定向边界覆盖 adopted 元数据 / descriptor / 诊断 DWORD 的独立突变、cookie / 身份 / 首末 actual / 顺序突变、未采用不算通过、失败诊断身份及后续门拒绝、fresh GEN 与完整成本、不可读成本和原异常传播。host proof 测试明确为从 owned source 逐字读出 actual 的协议模型，不是原生 owner / SEH 验证，也不是游戏、CPU / FPS 验收。

`qualification.require_validation()` 只读当前匹配身份收据；不启动 fixture 或游戏。正式使用仍要求新的 producer 与联合流程资格通过。
