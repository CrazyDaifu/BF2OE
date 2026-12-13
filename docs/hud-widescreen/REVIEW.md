# 当前 mod 的 HUD 锚点与 Shader 接入审阅

## 结论先行

- 原生完整模式可以按以下 **23 个来源明确的候选节点**设计布局层锚点；不是已经完成 BF2 实机验证。必须在原生未额外压扁的 HUD Shader 条件下使用，避免双重修正。
- **现有固定 0.75 Shader 的兼容模式尚不能安全启用**。16:9 是必要而非充分条件：同一个布局组可能混有不同绘制路径，缺少节点位移进入 Pos / World / 预变换字体的位置证据。不能把所有组统一加 133.333 就宣称完整兼容。
- Chat/IngameChatInput 已手工贴边，禁止再次移动；MedalArea 当前实际居中，不能套用上游右锚；MapSplit 同时包含小/大/指挥官地图，禁止整体右移。

## 资源来源与最小映射

`anchor_rules.json` 保留 archive SHA256、具体 parent、CON 路径和行号。`build_review.py` 从 `HudSetupMain.con` 递归追踪 run，而非把压缩包内闲置/备份 CON 全算进去。追踪到 138 个文件、7289 个节点；缺失 `Basic/HudElementsGameInfo.con`。存在两个大小写不同的 PlayerNames CON，精确入口指向大写 `HudSetupPlayerNames.con`，选择 x135/y460/119×60 版本，不误用小写备份 x150/y477。

### 左锚

| 节点 | 原父节点 | 来源 |
|---|---|---|
| BottomLeftStaticHud | BottomLeftStatic | GeneralHudSettings:47 |
| BottomLeftAnimateHud | BottomLeftAnimate | GeneralHudSettings:52 |
| VoipList | IngameHud | HudElementsVoipList:2，子 List x10 |
| PlayerNames | IngameHud | Vehicles/HudSetupPlayerNames:4 |

### 右锚

- `BottomRightAnimateHud`、`BottomRightStaticHud`（GeneralHudSettings:37/42）整体移动，禁止再次给其 ammo/health 等后代叠加偏移。
- `ItemSelectionHud`（Basic/HudElementsWeaponSelect:2，x658）；`VoipIcon`（HudElementsVoipList:18，图像 x757）。
- `MinSizeAlpha`、`MinSizeMap`、`TicketInfo`（SpawnInterface/HudElementsMap:26/34/41）。其中 TicketInfo 的展开地图计分条仍在右角，因此可锚右；这不等于移动大地图。
- `WarningIconBackground/WarningIcon`、`CloseToMedicBackground/CloseToMedic`、`CloseToRepairBackground/CloseToRepair`、`CloseToAmmoBackground/CloseToAmmo`、`CloseToMineBackground/CloseToMine`、`ParachuteBackground/ParachuteIcon`（Basic/HudElementsActionIcons:3–96）。这些是 IngameHud 的直接叶节点，位置成套靠右；只有在可移动包装容器或等价统一位置层时应用，不要每次累加原坐标。

### 特殊与保护

- `MapSplit → Minimap`（Map:8/14）：mini197/-300，max−122/−273，commander−161/−281（16–21）。**仅 mini 的 X**随右锚变化，mini map图像和边框必须同步。不得改 maxi/commander 或整个 MapSplit。
- `MedalArea`（ActionIcons:105）x335/宽129，接近中心400；上游 config 右锚不适用于当前mod。
- `Chat → IngameChat → ChatList`：Chat:6 手工x−135；IngameChatInput各控件亦含负坐标，如SayBg−123、SayAllLabel−142。与自定义FX重排结合已贴边，保持原样，不在native/compat模式作二次侧移。
- 部署、CommanderInterface、Scoreboard、通信轮盘、custom KillIconRow/IndiLine/HeadshotSplit、武器准星/瞄具容器保持中心，未知节点不动。名字带 Left/Right 不等于屏幕边锚。
- 上游 keep_stretched 的 TVFrame 各节点实际为1024×1024画面覆盖；WhiteOutScreen为800×600。它们需要独立全屏覆盖规则，不能归入侧移表；效果与clip必须实机验证。

## 两张截图提供的证据边界

已查看1600×900截图。当前常驻HUD的minimap和ammo右端约x1385而非1600，health约x209开始；kill/radio messages约x24已经贴边。部署图主要面板横向约x215–1385，保留居中。截图可以确认视觉位置问题与消息例外，但不能证明当前进程正在执行哪个FX缓存、某一draw的矩阵或点击矩形。

## Shader 坐标域与阻塞

`PortedMenuShader.fx:27–34`启用k=12/16=.75；`:247`与`:327`先缩Pos.x，`:312`等随后乘World/View/Proj。

- QuadWithTexture/tex(:674)→vsFFPChat；masked(:691)→vsFFPMasked：缩x。
- notex(:657)和QuadCache→vsFFP：不缩x。
- PortedFontShader.fx:19–27 直接透传HPos；SwiffMenu使用自己的WorldView/预变换路径。
- Chat shader :256起有依颜色、alpha、负坐标触发的额外重排；:293起还有旋转节点特例，不能认为所有异常都是0.75造成。

原基线提供hudBuilder命令封装、lens D3D draw代理，但没有引擎HUD CPU节点遍历/批处理的实现：`lens-mvp/source/delegates.hpp:136` SetTransform直接转发，:173–176多种Draw直接转发；现有 DrawIndexedPrimitive 截获是镜面处理，不能据此将CON节点映射到HUD draw。**CON的Split/Transform/Text/Picture类型本身无法证明祖先平移是在顶点绝对坐标里还是独立World矩阵里。** 同一容器统一移动在布局层是正确方向，却不足以证明经过不同后处理路径后仍对齐。

已证明的公式（以中心0的800宽基准，锚点A=−400/0/+400）：

```
target = A + k*(x-A)
若补偿在缩放前：t = A*(1-k)/k，即16:9为±133.333
若补偿在缩放后：t = A*(1-k)，即16:9为±100
```

二者不可混用。对于未缩放notex或HPos路径，再应用同样的前置t会过移。兼容模式须先确认每个候选组各类draw位置、字体、背景、clip与鼠标坐标域，不能靠逐顶点sign(x)/alpha猜锚点。k=.75只匹配16:9；16:10、21:9及未知FX必须拒绝固定系数兼容，不能声称自适应。

## 完成 mode2 所需最小证据

对 health/ammo、minimap+ticket、部署按钮各取一个组：记录节点基准/试验位移前后的顶点Pos、World平移、technique、字体HPos、scissor/clip，以及可点击区域四角。辨别位移进入GPU前/后哪条路径，确认同一控件未混不同锚点批次；再确定统一布局接口是否能同步所有路径。一次抓包至少含同组纹理图像、文本、无纹理底板，不能只有截图或仅tex draw。部署中心不应为了修边缘被改动。

## 验证

执行 `python hud-widescreen-review/build_review.py` 和 `python hud-widescreen-review/test_rules.py`。后者验证23个规则/保护节点/PlayerNames精确来源、4:3/16:9/16:10/3440×1440原生侧边margin不变、两种补偿域等式、混合pass反例与固定系数aspect限制。全部通过。**没有构建EXE、没有游戏运行、没有Shader编译或资源写回；不是实机验收。**

## 追加：受伤血迹 / 暗角全屏覆盖层（16:06）

已查看 `image(20261023-160501).png`：1365×769图中血色暗层左右硬边约x172与x1191，约1019px/1365≈74.7%，与整体x×0.75效果相符。截图小地图在左下，原技术包截图在右上，因此不能直接断定相同mod版本/加载CON。像素只支持现象，不证明该层节点身份。

对加载图及整个Menu_server.zip的CON搜索blood/hurt/injury/damage/hitdirection：

| 确证节点 | 定义 | 为什么不能当作截图血层 |
|---|---|---|
| HitDirection | HudElementsHit.con:4–12；IngameHud；210,-270,370,600；Ingame/Player/Icons/Hud/hitIndicator.tga；HitDirectionAngle旋转；HitDirectionShow；0.1s进入/2s退出/AlphaShowEffect | 是370宽旋转方向指示，不是确证全屏血迹。没有图像内容或draw身份可把二者等同 |
| WhiteOutScreen | Basic/HudElementsPlayer.con:598–601；IngameHud；0,0,800,600；无texture声明；白色1,1,1,1；BlindingLightDamageShow/Alpha | 明确闪光伤害白屏，非血纹理 |

未找到可确证的全屏Blood/Hurt节点，不能仅以hit/damage名称通配扩大。血迹可能来自截图mod的其他HUD资源、动态生成节点或后处理；此处不推定其中任何一个。需要该截图使用的CON与对应纹理路径，或记录到该draw的texture/technique/vertices/matrix，才可加入可信白名单。

### 独立 FullScreenStretch 策略

把 `edge-anchor`、`center`、`fullscreen-stretch` 分开；全屏血边与暗角不是中心等比图片，不能使用cover裁切（会裁掉血边），也不应套±delta平移单边锚规则。对确证覆盖层保持完整UV范围、原混合方式、受伤强度、淡入淡出和旋转语义，只把整个覆盖矩形边缘映射到viewport四边；顶部/底部也保边缘，不能裁切取中间。

- **mode1 / 普通HUD Shader**：在原生宽画布C=600W/H中，将确证800×600全屏基准映射到x=−(C−800)/2,y=0,w=C,h=600；同层clip必须对应新范围。未知原始尺寸、旋转方向指示、镜框保持原样。不额外补偿0.75。
- **mode2 / 已知0.75 Shader**：独立确认该覆盖层经过哪条缩放路径。若确证绝对中心顶点在Shader前被x×k，先把中心相对x扩1/k，使最终左右边恢复±400；对于16:9 k=.75，全屏基准800宽预扩为1066.667（左右各133.333）。**这是整层宽度逆缩放，不是把边缘HUD整体偏移。** 若位移/缩放发生在World之后或HPos独立路径，公式需要按实际矩阵重推，不得仅凭CON套入；仍禁止native宽画布与该补偿叠加。
- 不改变scene/FOV、不修改其他HUD，不改变texture UV和原opacity。若未来采用专用draw标记，必须保证同一覆盖层完整批次、独立于文本/图标，不以像素位置或颜色猜测身份。

### 现有FX没有可靠的血层专用豁免

PortedMenuShader.fx:242–247 的 alpha==0.01 例外是markers专用，绕过位置缩放后**把alpha强制成1**。不能给血迹套这个哨兵，会破坏受伤强度及淡出；masked路径:327仍无条件缩放。当前源码无blood/hurt/damage命名分支。兼容应靠确证覆盖层的布局/绘制分类保留opacity，而不是借现有alpha hack。

本次可把FullScreenStretch作为独立规则类型及验收要求；**截图血层的具体节点仍未确证，不虚填规则，不宣称已修复。** 最小验收：受伤弱/强/淡出均贴四边，无中央硬矩形；普通HUD不变；4:3、16:9、16:10分别校验，不把固定.75声称为所有比例可用。

作者显式适配的最小方案：复用现有HUD规则配置的节点白名单形式，增加一条 `fullscreen_stretch <parent> <node>` 声明（具体语法待实现接口统一），作者明确指定“非等比拉伸铺满、无裁切、保UV及opacity/fade”；不新建配置框架，不使用alpha/颜色哨兵。仅在节点、父级和支持绘制路径均匹配时生效，否则记录未支持并保持原样；当前未确证血层不能预填此条。

## 追加：用户确认 TV 弹边框全屏拉伸（16:11，取代此前仅800宽放行建议）

用户已明确七个原版TV边框应维持全屏拉伸。因此不能因1024尺寸把它们排除，但也不能把width直接设C或只加2delta；应保持原屏幕映射同比横向伸展。

七个节点（源行）：Ah1zTVFrame(Ah1zCoPilot:32)、F15TVFrame(F15CoPilot:16)、F18TVFrame(F18CoPilot:25)、HavocTVFrame(HavocCoPilot:37)、Su30TVFrame(Su30CoPilot:17)、Su34TVFrame(Su34CoPilot:17)、Z10TVFrame(Z10CoPilot:21)，都是`0 0 1024 1024`，纹理均为 `Ingame/Vehicles/Icons/Hud/Air/Attack/F15/LaserGuided/laserFrame.tga`。

父链全为：Picture → 一至两层 CoPilot/TV Split → VehicleHuds Split → GlobalHud Split → Global。没有祖先Transform，没有23项锚点表中的祖先。七份CON未见对此链额外setNodePos/Size、move/scale效果、PictureBorder/TextureSize的裁剪声明。引擎根原点和clip仍由native适配验证负责，CON不代替反汇编证明。

以原800宽画布为参考：`s=C/800; x'=s*x−delta; width'=s*width`，y、height、UV和opacity/fade保持原值。对于已包含父偏移的临时rect，只补局部x的`(s−1)*localX−delta`，不要把父原点再乘s。七个节点localX都是0，所以均为x减delta，宽1024乘s。

保留原UV映射时，原可见横向比例800/1024，新比例为`C/(1024*C/800)=800/1024`，因此数学上保持原可见纹理部分，并非把整张纹理压入屏内。原贴图未提供，不能断定超出800的224像素就是透明padding，也不能确认纹理内部血边/黑边位置；同比映射无需凭空假定padding。此为沿原可见画面的非等比全屏拉伸，不额外crop，不影响独立居中准星。
