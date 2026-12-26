# 镜片识别、发布与合成时序

## 方案与审阅结论

R178 三份记录的实际提交分别在 386、345、391，诊断在 394、353、399。各有七笔开启深度写入的绘制，不能将后一次诊断当作先前合成的实际输入。以当前目标、深度、视口、武器实例和渲染阶段共同决定何时发布。禁止固定序号偏移、武器白名单、跨帧像素复用或同步读取 GPU 来做普通帧决策。

1. P0 识别先登记。保留实际表面和独立刻线的原生绘制前入口，深度型镜口只保存本场景的归属、种子和候选，不因发现镜筒就占用已合成状态。清深、目标冲突、场景结束和 Reset 使待处理状态失效。
2. P1 统一时机。存在独立刻线时优先在其原生着色前取深度。主目标有可验证 ADS HUD 时纯镜框等到首笔准星，没有该入口的纯镜框沿用可验证的本次绘制。中间目标在切换之前处理，未知目标不接替。用缺失刻线和延后闭孔测试防止回归。
3. P2 GPU 仲裁。保留同一材质内 2–4 组镜片的独立通道。跨绘制只合并尚未发布、同武器同视图的透明定位线索，按通道评估与当前闭孔的支持程度，手动标记优先。已执行原生颜色绘制后禁止回滚或重新排序。限制额外绘制和纹理，单镜片不做跨批次缓存。
4. P3 共用回执。F6/F7 记录实际采用的阶段、候选和绘制序号，主动 F7 导出消费前原尺寸遮罩，区分空、超限、读取失败和已提交。单独保留早期探测，截图不冒充最终显示。用双后端像素、HUD、相机、热源、手动标记和目标切换测试验收。

不构建正式 EXE，不部署，不操作游戏。隔离测试只创建临时 DLL。

## 实现与实测边界

P0–P1 使用当前场景的 pending、绑定信息和候选通道。只有原生确认的实体表面、手动贴图、配对刻线、受验证的中间目标或当前 HUD 可以触发各自的提交路径。纯镜框在主目标且 ADS HUD 有效时先登记；刻线未出现时允许在 HUD 重新取得模型种子。无可靠阶段证据不在 EndScene 强行覆盖已绘制的 HUD。已发布的遮罩不会被后来的候选倒放覆盖。

P2 最多同时记录四笔不同的透明绘制。位置支持分数按通道计算，不能把几张零散贴图拼成完整证据。GPU 第一候选未通过时可在纵向验证阶段使用另一笔独立支持的候选，模型种子仍保留双向遮挡恢复。既有单材质内多片竞争和手动绑定检查保留。新增成本随实际候选数增加，最多多三次私有几何重放，不增加正常帧 GPU 同步读回或确认等待帧。该版本没有整机 CPU 或首帧时延结论。

P3 记录说明

- sceneReceipt.candidateOrdinal、maskOrdinal、maskStage、supportDraws 记录候选与提交阶段。candidateOrdinal 是本帧最早登记的线索，maskOrdinal 是发布时的帧内索引绘制计数。F7 的 selectedMask.ordinal 使用本次捕获自己的绘制计数，不能与前两项直接比对。submitted 是颜色合成提交数，不能证明最终显示。
- 主动 F7 的 selectedMask 保存选中的原始物理遮罩状态、尺寸、序号、有效像素和边界。捕获成功且非空时生成 selected-mask.png。黑色为镜外，白色为镜内。它不含用户缩放、柔化和后续颜色处理。捕获只读当时提交的 GPU 纹理，按原有总字节预算执行，CPU 写线程展开区间并编码。apertureProbe 仍是早期独立诊断。区分 not_selected、captured、empty、over_limit、budget、read_failed、save_failed。
- 系统 D3D9、独立 DXVK 各 54 个场景计数通过，另验 48 次历史回放、迟到镜框、纯镜筒 HUD 延后、主候选缺口与第二候选接替、实际遮罩导出、标记绑定、裁剪和后处理。迟到镜框仅镜内改变 105 像素，两组错位次选分别导出 625 可见像素。场景回执与 Reset/Ex、生命周期 128、联合 Reset 208 和源码预检 56 通过。

~~~powershell
py -3.13 -B tests-unified/test_lens_aperture.py --mod G:/BF2/mods/bf2 --dxvk G:/Battlefield2/BF2ShaderRedux/archive/retired-daily-20261222/bin/d3d9_dxvk.dll --captures G:/Battlefield2/BF2ShaderRedux/temp/Vulkan-RC1-NativeLensResolve
py -3.13 -B tests-unified/test_lens_scene_receipt.py
py -3.13 -B tests-unified/test_ads_sight_lifecycle.py
py -3.13 -B tests-unified/test_joint_reset.py
~~~

## 游戏内复测

R178 的三份旧记录只用于定位时序差异。新版先用同一 SCAR3 实测，普通开镜取 F6，再以 F8 配合 F7 和同次画面对照。有独立刻线时查 `sceneReceipt.mask=model_tube_before_overlay` 和 `maskStage=before_overlay`，没有刻线时查首笔准星绘制前是否取得当帧遮罩。再分别查受击时的中间目标、手动标记与普通玻璃。结合 `selectedMask` 和 `selected-mask.png` 判断各效果实际采用的镜口。全帧性能与游戏最终画面仍待验证。
