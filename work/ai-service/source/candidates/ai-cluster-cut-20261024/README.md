# CUT1 原 owner 验证器

variant29与8个原cluster入口不变。新增kind2只接受零节点CUT1，逐行读取live selected portal目的地，独立证明含start且排除goal的集合闭合，前后核enabled与COV1。最终再核raw1/iteration0、对象/管理器、GEN/held、端点、图描述符和COV序号/revision；通过后才complete1/status1和raw3，沿已有原消费/匹配释放。

代码区：SAFE_READ1000、SEH1100、fault1300、adopt A000..AFFF、GEN B000..EFFF、闭包 F000..F8FF、最终门 F900..FFFF。生成器逐段检查容量，不与slot C000位图混淆：slot相对映射基址410000起，代码和slot是不同地址空间区域。

定向回执 `fixture-results/1792813449105362300/RESULT.json`，47类私有x86检查。包括六种FP状态、错误/匹配释放、字段/bitmap/范围/边数、enabled重开、GEN取消/复用、实际NOACCESS/GUARD/decommit读故障及恢复。8192节点/65536条边实际遍历通过，实际65537条边拒绝。

测试专用IMAGE seam在闭包和原最终门之间改变cancel/iteration/owner/GEN/held/endpoint/graph，执行完整最终检查后拒绝；旧typed在扫描phase4后拒绝仍complete0。另在已push ECX的边界读路径制造实际SAFE_READ访问故障，核FS/ESP/GP/FP恢复。seam只存在于明确保存的私有测试image，不进入产品生成器。异常handler flags/未知EIP/写异常过滤及IN_PAGE是合成合同测试，不能当实际磁盘故障。

资格入口 `qualification.require_validation()` 绑定当前source与fixture身份。当前测试未访问BF2；不是游戏采用、完整native frontier或FPS验收。新增保护只覆盖精确SAFE_READ读取，不扩展到旧cluster所有load；沿用已资格DEPflags0，未改变策略。
