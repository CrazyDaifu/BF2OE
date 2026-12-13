# 每请求 endpoint 材料更新

本组件仅处理已有ready观察中start/goal polygon的material字节变化。它不修改共享owned地图、不添加热RPM、不关闭原检查；每请求最多两项材料覆盖随JOB3/RES4传递并完整回显，host用同一ready绑定的临时owned几何封包，原owner仍检查整条采用路径的实际字节和CST1全部成本。

## 合同

`material_overrides=[{polygon,before,after}]` 为必需字段，空值为 `[]`。polygon按升序、唯一，最多2项，只能是该请求start/goal；before必须是冻结row的material，after须在冻结cost table内且不同于before。类型必须是整数，不接受bool、额外键、重复、乱序或noop。

仅ready row的material可变化：degree、region、first严格不变，ready selected cost bits必须逐bit等于冻结成本表的after项。相同polygon作为两endpoint时只留一项；两次观察不一致拒绝。manager/tree/request/GEN/cost object身份及配置检查保持原门，未增加“材料变了就放行”的通用分支。

更新只代表endpoint观察，不是完整材料/cost/map epoch。中间polygon变化、ready后再次变化仍可被原owner路径门拒绝；未使用区域的变化和全图最优性没有被证明。成本表内容或地址结构变化仍由CST1/SessionGuard拒绝并按当前协议STOP/重新准备。没有新增一般失败证书，负目标仍走原有限current-state certificate和live owner终态门。

## 接线与复制

- `controller.py::Tracker` 保持原构造/`process/receive/summary` API；兼容ready和配置全部检查完成后才给r写material_overrides，提交job和回复都严格校验。摘要不再保留历史“No reply installed”描述。
- local Service/worker选择相邻 `ai-worker-material-20261024`，其JOB3/RES4逐项回显材料覆盖，负目标按overlay goal material选成本。旧worker缺回显直接拒绝。
- local plan选择本目录 `plan.py`；`build_plan/load_geometry/metrics/close/validation_spans` 保持调用接口。它重派生ready覆盖并核r/reply一致，未patch请求复用原geometry；有patch时只复制polygons一次为bytearray，改指定material字节，其余raw对象复用。临时视图不继承旧context state、不缓存整图变体，返回plan后释放，不改原geometry。
- mailbox/owner继续选已验owned-cost host与owner CST1。新plan的path_contexts包含after row，expected comparison stream自然携带该值；成功封包仍只fresh GEN，没有成本或材料预读RPM。
- local_review使用new plan重建expected，其他字段/actual证明不松。root应在publication/proof记录保存完整patch用于独立对账。
- 停止后数值复核选择 `numeric_review.py::review(folder)` 与 `ReviewError`。它保留旧worker_prepared_review的清理门和journal流程，只将旧native数学的输入geometry按同一request ready绑定patch；旧native DLL仍独立计算全部节点字节，新worker不充当自己的oracle。临时native geometry使用后立即关闭。离线ctypes输入转immutable bytes所需额外复制不在live路径。

继承的旧 `_echo/validate_current` debug调用形状不适用于材料候选，不作为本组件入口；当前live/local_review不调用它们。全校验继续使用request-bound build_plan、原owner实际ORS1/CST1及上述post-stop独立numeric_review，不把缺少旧debug接口支持写成关闭校验。

新增live plan metrics为 `material_plan_calls/material_patched_requests/material_patched_polygons/material_polygon_copy_bytes`；它们表示实际封包准备/复制，不是采用量、RPM或FPS。基础worker准备metrics继续保留，host native_build_ns仍0。当前地图每份有patch的请求复制约1.36MB polygons，虽然不缓存变体，不能把本功能称零开销。

## 当前定向证据

纯门 `qualification.require_validation()`；回执 `fixture-results/1792809962004719700/RESULT.json`。测试消费上一实机10份实际endpoint_row_changed输入：9个goal和1个start，均polygon3962/material0→1，结构不变、成本-1→+1；新Tracker全部准入并把patch写入job，无新增reader调用。

9组边界覆盖degree/region/first/cost/tree/cost object仍拒绝，材料超表、缺失/超量/错误before/noop/非endpoint/bool/额外键/重复覆盖、缺回显、两endpoint排序、same-polygon冲突与未patch零复制等。

仅三条代表重新运行新worker以验证host新接线：11867/11871/12337（分别29/78/13节点，含start角色）。新plan节点字节与独立旧native数学全部相同；expected row材料为1，owned cost不变，GEN-only pack与CST1 expected准备通过，worker QUIT/exit0。没有重复worker组件已通过的10份完整worker矩阵或运行游戏。本组件单独测试不替代联合原owner采用/消费/释放和用户游戏验收；这些由新root候选回执记录。
