# 持续观察流 → 持久 AI 空间服务（候选）

这是诊断 producer 适配与离线集成入口，不读游戏内存，不调用引擎，也不把结果用于游戏动作。

## 已实现

- `observation_stream.py`：复用现有 `temp/runs/async-ai-capture-20261020/snapshot_adapter.py` 的输入校验；跨批保持当前观察成员 token，成员消失/重新出现或 epoch变化时不复活旧token。非法批次不提交内部状态。此依赖仍是已有候选脚本，尚未提升为产品运行组件。
- `pack_stream.py`：规范化 JSONL → `B2STRM01` wire；顺序、scope、时钟、重复/退役token、数量、坐标及诊断边界校验。
- `run_integration.py`：连续观察 → adapter → wire → 持久 thread/process service，并用独立 Python 全对扫描检查每个实际完成批次。先将坐标量化为wire的float32，避免把精度差异误报为算法错误。

观察token只说明生产者报告的连续成员身份。若同source_key对应的原生对象在两次采样之间被回收/复用且未报告间隙，本适配器不能检测；它不是native generation、alive或安全对象句柄。观察成功也不证明覆盖全部实体。

worker输入不含source_key或原生地址；host侧保留token→source_key映射仅供诊断。旧的sample ID不再跨批冒充持久身份。新stream UUID隔离适配器会话，native service另有自己的session，二者含义不同。

## 执行

先构建相邻的 `source/candidates/ai-spatial-service-20261020/build.cmd`。

```powershell
python -B -m unittest discover -s source/candidates/ai-observation-stream-20261020 -p 'test_*.py'
python -B source/candidates/ai-observation-stream-20261020/run_integration.py --fixture --out-dir temp/runs/ai-persistent-service-20261020/new-run
```

可改用 `--input <raw-observations.jsonl>`；输入仍经过原adapter的profile门禁，不因本服务支持持续批次而放行当前EXE2907。`--allow-fixture`只允许人工样本，不认证真实采集声明。

## Wire v1

little endian：header `<8sII>`为`B2STRM01,1,batch_count`；每批 `<IIIIQQ>`为epoch、sequence、entity_count、source_scope、原capture_start_ns/end_ns；每行 `<IIff>`为observation_token、team、x、z。scope1=fixture，2=runtime_external_observation。数量1..10000批、每批0..256行。

UUID不写入wire；输入流UUID一致性由packer检查，本次native执行的session由Service生成。两个进程模式可能接收不同子集的批次，不能强求结果列表完全相同；只比较每个实际完成结果与它自己的原始批次。

## 验证边界

20项Python定向检查通过。96批人工连续流已实际贯通两种持久worker，详情在 `temp/runs/ai-persistent-service-20261020/integration/RESULT.json`。driver人为配置worker延迟并在tick之间Sleep、结尾drain；提交/接收API本身不等待，但整段driver不是生产游戏回调，也不用于性能结论。

原capture时间原样传递，与本地QPC transport时间分开；`Ready`仅传输就绪，未验证结果是否还适合当前游戏状态。没有实际BOT资格、原生候选等价、原生成本替换或游戏性能收益。
