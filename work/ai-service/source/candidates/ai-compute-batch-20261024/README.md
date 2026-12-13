# Cluster compute expansion: variant29

本模块给下一版联合控制器提供 `payload.py`、`mailbox.py`、`realtime_reader.py`、`observer_timed.cpp`。原8处V022 hook及搜索worker算法不变，原生DA550按parent直到NULL，接管上限从201扩大到512；local D9740有201项原生截断，本模块没有扩大local链。

这是实际扩大外部搜索结果可提交范围；人工宿主已执行512项外部搜索回复、原DA550完整输出和匹配释放。原生搜索推进确实跳过，不能据此声称实际游戏已覆盖512项、CPU/FPS受益或原生frontier/x87全等。

## 布局

- `VARIANT=29`，申请0x490000、8槽×64KiB，均保持原大小。owner为LAA+TOP_DOWN，保留共同进程mutex和STOP/pin/quiescence。
- `MAX_NODES=512`，`NODES=0xC000`，每节点28B至0xF800；输出proof从`OUTPUT=0xF800`起512 DWORD，恰好至槽末。
- 原每字`(address,value)`改为连续范围`(address,count,value[count])`；只合并严格相邻地址，不跨空隙。`check_count +0x38`、新增`check_bytes +0x58`；字数至12288，字节至0xBF00。实际容量同时受二者约束。
- 原owner逐字比较完整选定搜索读集，不减少任何预期word；读取前检查总数、每块、对齐、PE32地址溢出和编码终点。采用、提交、释放的语义保持。

## 定向验证

`build.cmd`：MSVC x86 `/O2 /W4 /WX /MT /LARGEADDRESSAWARE`。

`test_compute.py`：201/202/320/512项实际异步采用，512 normal/grow/empty，六种x87 precision/sentinel；超512、改字、坏父链、空块、地址回绕、字节/字数越界、总字数不符、截断流均拒绝并恢复。private fixture映射冻结V022真实DA550/B33E0等字节，但分配/部分frontier helpers为有界替代，未运行BF2。

`replay_saved.py`：最新三轮273条实机旧包离线重编码，校验word集合、节点image及原DA550输出逐字保持；编码检查数据2002072→1148092B，少42.65%。仅为编码数据量，不是实际总通信或CPU/FPS收益。旧实机最长28项，不覆盖新长链范围。

`qualification.py`：只读 `identity()`/`require_validation()`，校验4项核心执行身份和15个定向native用例、六FP配置、273旧输入回放；联合controller负责其自身新传输/所有其他执行依赖及完整生命周期gate。

`compute-results`和`replay-results`存人工/离线回执。公开游戏入口由下一联合候选提供；不把本模块复制的研究`run.py`作为发布入口。

## 引用边界

中央AI:C436/C448原适用V021R2：分别是local201硬截断、cluster无201截断。V022 E896真实fixture直接执行对应输出字节作为本次版本证据，原生代码来源为冻结`releases/published/V022/AIDLL.dll`。本次没有写公共词典、游戏文件、冻结发行版或BF2OE增量包。
