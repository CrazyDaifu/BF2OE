# 更新记录

## R188

- 多级变焦的滚轮切档新增两项可调选项：是否丢弃切档超出部分（默认开启）与每次切档等待时间（默认 0.30 秒，范围 0.00–5.00，步进 0.05）。开启丢弃时，切一档后丢弃全部累计量并开始等待，等待期间滚轮量丢弃，等待结束后即使持续滚动也可重新累计；关闭丢弃时，切档后扣减阈值并保留余量，累计达到阈值即可继续切档，等待时间完全不生效。只影响按住变焦键时的滚轮切档，不影响普通滚轮切枪；恢复默认会重置两项；修改在应用并重新启动游戏后生效。
  The multi-level zoom wheel now has two adjustable options: whether excess travel is discarded after a step (on by default) and the wait time after each step (0.30 seconds by default, range 0.00–5.00 in 0.05 steps). With discard on, a step discards all accumulated travel and starts the wait; wheel travel during the wait is discarded, and once the wait ends travel can accumulate again even while scrolling continuously. With discard off, a step subtracts the threshold and keeps the remainder, so reaching the threshold again changes another level, and the wait time has no effect. Only affects wheel zoom while the zoom key is held, not normal wheel weapon switching; restoring defaults resets both options; changes take effect after applying and restarting the game.

- 修正多级变焦与其他武器动作的联动：任意 ADS 档位下换弹保持当前档位与瞄准状态；可从任意主瞄档位进入侧瞄，返回时恢复原主档；多档主瞄的通用侧瞄未填 Aim.side.zoomFov 时统一使用 1× 腰射视野。高倍率下的第一人称动作、晃动与后坐幅度与第一档 ADS 一致；进入侧瞄时关闭全屏热成像，回到主瞄后恢复。
  Fixed multi-level zoom interactions: ADS reloads at every level keep the current level and aim state; side aim can be entered from any main sight level and returns to the previous main level; generic side aim uses the 1x hip-fire FOV when Aim.side.zoomFov is blank on a multi-level main sight. First-person weapon motion, sway and recoil keep the first-ADS amplitude at higher levels, and full-screen thermal turns off in side aim and returns on main aim.

- 多级变焦的滚轮切档阈值可在武器动作对话框调整：默认 2 格、范围 1–5；累计滚动达到阈值才切一档，一次连续手势最多切一档，继续切档需停顿约 0.3 秒或松开再按变焦键。只影响按住变焦键时的滚轮切档，不影响普通滚轮切枪；恢复默认会重置该值。
  The wheel zoom-step threshold is configurable in the weapon actions dialog: 2 notches by default, range 1–5. The wheel must accumulate the configured travel before one level changes, and one continuous gesture changes at most one level; the next step needs a pause of about 0.3 seconds or releasing and pressing the zoom key again. This only affects wheel zoom while the zoom key is held, not normal wheel weapon switching, and restoring defaults resets it.

- 武器动作新增「多级变焦（默认 V + 滚轮）」：在单击切换或按住瞄准时，ADS 中按住变焦键（默认 V）滚动滚轮，按武器原生档位放大或缩小；按住期间滚轮不切换武器，变焦键原绑定暂不生效。可在武器动作对话框更换按键；混合瞄准时不可用。单击切换瞄准下，ADS 中再次点击右键直接退出 ADS。退出 ADS 后按当前武器保留主瞄档位。
  Weapon actions add “Multi-level zoom (default V + wheel)”: with Click-to-toggle or Hold aim, hold the zoom key (default V) in ADS and scroll the wheel to step through the weapon's native zoom levels. While held, the wheel does not switch weapons and the key's original binding is suspended. The key is configurable in the weapon actions dialog; the option is unavailable with Hybrid aim. With Click-to-toggle aim, right-clicking again exits ADS directly. The main sight level is remembered per weapon after leaving ADS.

- 轮盘手势默认延长到 1.4 秒，从 1.1 秒起可接续下一条指令。「发现敌人」恢复更直接的指向，低帧率下抬手更平缓。
  Radial gestures now last 1.4 seconds by default and can chain into the next command after 1.1 seconds. Enemy spotting uses a more direct point, and the hand lifts more smoothly at low frame rates.

- 自定义配装增加地图装备选择器、跨筛选批量勾选、别名与分类。游戏内加入鼠标工具栏和装备目录导出。修正换队后整局授权丢失、暂停计时及恢复默认后的状态残留。
  Custom loadouts add a map equipment picker, multi-selection across filters, aliases and categories. In-game controls add a mouse toolbar and catalog export. Fixed round-wide unlocks after team switches, pause timing and stale state after restoring defaults.

- 减少宽屏 HUD 遍历的 CPU 开销。普通控件退出时跳过重复布局检查，越界小地图和淡变诊断改为按需采集。
  Reduced CPU overhead in widescreen HUD traversal. Ordinary controls skip redundant layout checks on exit, and diagnostics for out-of-bounds minimaps and fade transitions run only when needed.

- 开放式载具座位上使用个人枪械时，镜内放大、后处理和准星裁剪可随当前瞄具工作。
  In-scope magnification, post-processing and reticle clipping now follow the active sight when passengers use personal weapons from open vehicle seats.

- 热成像和敌人高亮会逐渐淡出已识别的倒地敌人。士兵和穿戴装备同步降温，救活后恢复。
  Thermal vision and enemy highlighting fade previously identified enemies after they go down. Soldiers and worn gear cool together, and their heat signature returns when revived.

- 改善同轴多层镜片与使用通用名称的瞄准准星识别。通用侧瞄切回主瞄时，主镜模交接完成即可刷新 HUD 准星。
  Improved recognition of coaxial lens layers and aiming reticles with generic texture names. When switching from generic alternate aim back to the main sight, the HUD reticle can refresh as soon as the main sight model takes over.

- 改善开镜换弹、拉栓和侧瞄切换时的附件错位，避免部分镜盖误跟随弹药移动。Ctrl+F10 增加附件相对枪身的姿态记录。
  Improved attachment alignment during ADS reloads, bolt cycling and side-aim transitions. Some scope covers no longer move with ammunition. Ctrl+F10 now records attachment poses relative to the weapon.

- 修正 MCX 等已配置武器在部分音频前端上误播空仓换弹的问题。换弹音效无法播放时，已验证的非空仓动作及装填时序仍可使用。
  Fixed configured weapons such as the MCX incorrectly playing the empty reload with some audio frontends. A verified reload with rounds remaining keeps its animation and timing when its sound cue is unavailable.

- 静音换弹仍推进原生音频状态。取消时停止该次已提交的自有音源，音效资源恢复后会在后续换弹重试。无声检视也会在切枪或失焦后及时取消。
  Silent reloads still advance the native audio state. Cancelling stops the custom cue submitted for that reload, and later reloads retry a cue once its resource becomes available. Silent inspections also cancel promptly after switching weapons or losing focus.

## R186

- 修正部分武器在轮盘手势起手、收手或移动中接续时的手腕突跳，改善前臂折叠时的旋转过渡。
  Fixed sudden wrist flips on some weapons when starting, ending, or chaining radial gestures while moving. Arm rotation is smoother when the elbow bends close to the shoulder.

- 更新 MCX 示例的首次上膛、换弹、翻镜、跑动和转趴动作，以及配套模型和声音。完整试玩包中的覆盖层需要成套使用。
  Updated the MCX example's initial chambering, reloads, magnifier movement, running and transitions to prone, along with the matching model and sounds. Use the complete overlay from the full test package.

- 自定义配装支持搜索、收藏、单栏恢复和条件批量编辑。规则编辑器增加预检，以及整局、连杀、限时和武器熟练度预设。
  Custom loadouts now support search, favorites, per-slot restore, and bulk condition edits. The rule editor adds validation and presets for round-wide, killstreak, timed, and weapon-proficiency rules.

- 异步局部寻路减少请求报文的重复复制，跳过无待处理项时的空回收和空预留。取消、退出、代次和容量校验沿用现有流程。
  Asynchronous local pathfinding now copies its request packet once and skips empty reclamation and reservation work. Cancellation, shutdown, generation, and capacity checks are preserved.

- 两个局部寻路工作进程同时空闲且当前重批次独占就绪时，可分摊该批请求，按原顺序合并并整批交付。
  When both local pathfinding workers are idle and a qualifying heavy batch is the only ready batch, they can share its requests. Results are merged in order and delivered as one batch.

- 改善部分武器开镜后起步、停步和开火时枪身突然前后跳动的问题。保留原有的行走起伏和射击后坐。
  Reduced sudden forward and backward shifts when starting to walk, stopping or firing while aiming. Native movement and firing recoil are preserved.

- 减少开镜拉栓和换弹时枪身的前后位移。独立瞄具使用的拉栓动作若偏离原瞄准位置，会校正偏移并减轻晃动。保留开火后坐和原生动作时序。
  Reduced forward and backward weapon movement while cycling the bolt or reloading in ADS. Bolt animations that start and end off-center on separate sight models now stay closer to the aiming position. Firing recoil and animation timing are preserved.

- 镜内放大的内外倍率过渡更平缓，过渡带内增加轻微暗角。调整过渡宽度时保留镜口边缘保护，热成像和敌人高亮不叠加暗角。
  In-scope magnification blends more smoothly toward the rim, with subtle darkening confined to the transition band. The rim guard stays in place when the transition width changes. Thermal vision and enemy highlighting do not get the darkening effect.

## R181

- 重做 11 个轮盘指令的 23 条默认手势，调整左手位置，减少与持枪右手和枪身的干涉。改进松指、回握、连续指令接续和低帧率回稳。默认一秒完成，进入、主体和退出分别为 180、550、270 毫秒，支持逐指令调节位置。
  Reworked all 23 default animations across 11 radial commands. The left hand has more clearance from the weapon and right hand. Improved finger release, regripping, chained gestures and settling at low frame rates. The default one-second gesture uses 180 ms to enter, 550 ms for the main action and 270 ms to return. Position can be tuned per command.

- 更新第一人称潜泳前进和冲刺动作。双手靠拢前伸、向两侧划水后从低位回收。
  Updated first-person underwater forward and sprint strokes. Both hands extend together, sweep outward and recover low.

- 更新 MCX 示例的双向翻镜、两条检视和两条非空仓换弹动作，保留双手与枪身的相对握持。新动作随示例覆盖层提供。
  Updated six MCX example animations for both magnifier directions, two inspections and two reloads with rounds remaining. Both hands retain their relative grip on the weapon. The updated assets are included in the example overlay.

- Ctrl+F10 增加冲刺仿真步、原生 Play 与两路采样权重，以及层级耗时和手模绘制前的骨谱对照。骨谱对照给出数值候选，实际提交来源仍以采集证据为准。
  Ctrl+F10 now records sprint simulation steps, native Play calls, and both weight sampling paths. It also reports hierarchy timing and compares bone matrices before hand draws. Matrix matches are numerical candidates. Actual submission provenance still requires supporting evidence.

- 改善多级附件、多片玻璃及高面数镜片的识别。用当前模型和实际镜口区分玻璃与全屏二维准星。F6 增加选中遮罩及候选信息，F7 可核对实际选区。
  Improved detection for nested attachments, multi-pane optics, and dense lens meshes. The current model and aperture help distinguish glass from full-screen 2D reticles. F6 adds selection diagnostics, and F7 shows the selected aperture.

- 改善开镜换弹时对隐藏枪身的识别，支持向后或侧向移开枪身的瞄具。独立旋转的镜片可保留原生瞄准角度，活动附件仍可随换弹动作移动。
  Improved ADS reloads for sights that move the weapon mesh backward or sideways. Independently rotated lenses can keep their native aiming angle while moving attachments follow the reload.

- 改善侧瞄、换弹和拉栓的姿态检查。遇到异常手臂变形时保留原生握姿，避免将整套手臂移向隐藏的枪身。扩展了对不同骨骼命名及额外前臂辅助骨骼的识别。
  Improved pose checks for alternate aiming, reloads and bolt cycling. The game keeps the native grip when an arm would distort and avoids pulling both arms toward a hidden weapon mesh. More bone naming variants and extra forearm helper bones are recognized.

- 离线武器配置检查会跳过动画图的注释块，注释中的 Bundle 或 Trigger 声明不会通过引用检查。
  The offline weapon profile checker skips comment blocks when validating Bundle and Trigger references.

- 修正 MCX 镜片附件可能阻止轮盘手势的问题。左臂和镜片附件可以在同一次骨架更新中独立显示，并按顺序恢复。
  Fixed an optic attachment conflict that could block radial gestures on the MCX. The left arm and optic attachment can render independently within the same skeleton update and are restored in order.

## R180

- 改善开镜时隐藏主枪身的武器在通用侧瞄和滑铲中的持枪位置。射击和拉栓沿用同一侧瞄参考，换弹切回主瞄时按枪模交接结果保留或归还临时姿态。
  Improved weapon positioning in generic alternate aim and during slides for weapons that hide the main mesh while aiming. Firing and bolt cycling share the same reference pose. When returning to the main sight during a reload, the pose follows the model handoff.

- 开镜换弹时，枪身更平缓地转动和回位。快速进退镜、拉栓接续和收枪取消保留动作衔接。瞄准时隐藏主枪身的武器采用轻晃表现，保持瞄准姿态。
  ADS reloads ease in and settle back on target more smoothly. Rapid sight changes, resumed bolt cycles and cancelled holsters carry through their current motion. Weapons that hide the main mesh retain their aiming pose with slight movement during reloads.

- 专用侧瞄在装备就绪后重新检查资格，切换瞄具时保留符合条件的开镜换弹动作。确认射击动画仍在播放时先暂缓，切枪或另起换弹可取消等待。Ctrl+F10 记录瞄准切换时的动作处理结果。
  Dedicated alternate sights are checked again once the weapon is ready. Sight switches preserve eligible ADS reload animations and wait while a confirmed firing animation is still playing. Changing weapons or starting a new reload can cancel the wait. Ctrl+F10 records the sight switch decision.

- 改善行走、倾斜换弹和部分遮挡时的镜口识别。主瞄遮罩与侧瞄准星分别核对。武器有独立侧瞄玻璃时可使用 _BF2OELENS_SIDE 标记适配裁剪。
  Improved aperture tracking while walking, during tilted reloads and under partial occlusion. Main-sight masks and alternate-sight reticles are checked separately. Use _BF2OELENS_SIDE to mark independent alternate-sight glass for reticle clipping.

- 修正切装、输入中断或入水后旧翻越表现继续恢复的问题。骨架结构失效后会重新确认骨骼身份，避免复用旧角色的姿态资格。
  Fixed stale vault recovery after changing weapons, losing input or entering water. Bone identities are checked again after a skeleton structure becomes invalid, so old pose permissions are discarded.

- 直接引用检视 BAF 时，离线预检与游戏内加载采用同一套文件大小、动画轨道和骨号校验。主窗口的功能控件、帮助和默认值按稳定功能键匹配。
  Offline checks and in-game loading now apply the same file size, animation track and bone index validation to direct inspect BAFs. Main-window controls, help and defaults are matched by feature key.

## R179

- 「游戏实时观测」新增「调试快捷键」总开关，默认关闭。关闭时不轮询 F6、F7、F8、F9 或 Ctrl+F10，也不维护按键采样历史。
  Added a Debug hotkeys switch under Live monitoring, off by default. When off, BF2OE skips polling F6, F7, F8, F9 and Ctrl+F10 and keeps no capture history for them.

- 改善混用不同手臂比例动画时的拉栓接续和侧瞄持握，减少切换瞄准时的手部错位。缺少必要动画轨道时保留原生动作。
  Bolt cycling and side aim preserve the live grip when clips use different arm proportions. Incomplete animation tracks fall back to native motion.

- 轮盘手势会检查左手是否正在持物。确认左手被占用时仍执行指令和语音。匍匐与主运行时共用骨架识别，检测到使用中的活动附件时优先保留原生匍匐动作和贴地修正。
  Radial gestures check for items held in the left hand and keep commands and voice lines active when the hand is occupied. Crawling uses the same skeleton check as other actions and retains native motion with ground alignment when moving equipment parts are detected.

- 修正 ShaderRedux Vulkan V1 的 Reset 转接使宽屏 HUD 预检误拒的问题。宽屏 HUD 默认关闭。
  Fixed a ShaderRedux Vulkan V1 Reset wrapper that caused widescreen HUD preflight to reject a compatible renderer. Widescreen HUD remains off by default.

- 「AI 增强」新增默认关闭的「Bot 弹道预测优化（实验）」。支持的轨迹只积分预测所需的高度，普通和异步 AIDLL 均可使用。
  Added Bot trajectory optimization (experimental) under AI enhancement. It defaults to off and integrates only the height needed to predict supported trajectories with either AIDLL mode.

## R178

- 短腕骨架可按原生臂长显示轮盘手势与游泳摆臂，手腕和手指沿用角色原有姿态。仅右腕连接不同的角色也可使用左手翻越撑扶。
  Short-wrist rigs can follow gesture and swimming motions while retaining native arm lengths and hand poses. A different right wrist attachment alone no longer disables left-hand vault support.

- 匍匐动作改善兼容 CND 等使用短腕骨架的角色，保留原生动作和镜头并修正贴地。标准骨架替换匍匐动作时，按爬行方向和动画进度保留武器原有的镜头节奏。
  Prone animation improvements now apply ground alignment on short-wrist rigs such as CND while retaining native motion and camera animation. Replacement crawls on standard rigs retain the weapon's authored camera motion by direction and animation phase.

- CND 等使用直连腕骨的角色可触发步兵翻越，使用翻越位移与镜头，持握沿用原生姿态。
  Characters with direct wrist attachments, including CND, can vault with native weapon grip and the usual vault movement and camera motion.

- 「移动与操控」新增「无限奔跑耐力」，位于「奔跑方向」下方。默认开启，可关闭。单人对局中陆地奔跑不消耗耐力，跳跃和潜水照常。
  Added Infinite Sprint Stamina below Sprint direction in Movement & controls. It is on by default and can be turned off. On-land sprinting in single-player uses no stamina. Jumping and diving follow their usual rules.

- 通用收枪完成且原生确认已切到新装备时，修正仍停在旧装备栏的原生 HUD 选中行。
  After a completed generic holster switch, synchronize the native HUD selection if it still points to the previous equipment slot.

- 改善多片、偏心和部分遮挡时的镜口识别。GPU 以当前模型与实际镜口闭合证据选择区域，并让放大、准星裁剪和后处理复用同帧结果。
  Improved aperture detection for multilayer, off-center, and partially occluded optics. Magnification, reticle clipping, and post-processing share the aperture verified from the current model and frame.

- 开发诊断加入 AI 视线调用栈分析、动画取样与资源退役回放，以及已有 WinDbg TTD 轨迹的分析入口。游戏内继续使用原生视线和动画取样。
  Developer diagnostics now include AI sight stack analysis, animation sampling and resource-lifetime replays, and analysis for recorded WinDbg TTD traces. The game continues to use native sight checks and animation sampling.

## R177

- 「前置特性」新增 ShaderRedux Vulkan 后处理通信说明，列出 V1 回调所支持的功能和原版 DX9 的接入方式。
  Prerequisites now lists the ShaderRedux Vulkan post-processing bridge, the effects supported by its V1 callbacks, and the stock Direct3D 9 path.

- 士兵、装备和载具沿用游戏原着色器生成镜内热源遮罩。扩展 PS2、透明裁切和自定义深度由原生绘制处理，遮挡仍按当帧场景深度判断。
  Soldiers, gear, and vehicles use the game's original shaders to produce the in-lens heat mask. This retains native extended PS2 behavior, alpha cutouts, custom depth, and scene occlusion.

- 镜片识别复用原版和 ShaderRedux V1 已验证的世界清深。关闭准星裁剪时，无玻璃镜口仍可通过 HUD 识别。副交换链保留主画面的帧状态，F6 可分别查看清深、热源入队、遮罩生成和合成结果。
  Optic detection uses verified world depth clears from stock rendering and ShaderRedux V1. Glassless apertures can still be detected through the HUD with reticle clipping off. Secondary swap chains preserve main-frame state, and F6 reports clear, queue, mask, and composite outcomes separately.

- 镜片和热源 GPU 目标按设备能力和资源预算分配，支持符合条件的 3440×1440 和 4K 画面。界面已移除旧 CPU 遮罩刷新间隔和分辨率。
  GPU resources for optics and heat masks are allocated according to device support and memory usage, including eligible 3440×1440 and 4K views. The obsolete CPU mask interval and resolution controls were removed.

## R176

- 奔跑方向默认设为全向奔跑。恢复该项默认设置时也会选中全向奔跑。
  Omnidirectional sprint is now the default sprint direction, including when that setting is reset.

- 普通模式默认使用 GPU 识别当前帧的镜口，改善多层、复杂网格和镜口偏心时的识别。放大、ADS 准星裁剪、热成像和敌人高亮各自判断是否绘制，关闭放大仍可使用裁剪和后处理。F8 在强制放大与普通模式间切换。
  Normal mode now detects the current frame's aperture on the GPU, with better handling of layered optics, complex meshes, and off-center apertures. Magnification, ADS reticle clipping, thermal vision, and enemy highlighting are evaluated separately. Clipping and post-processing remain available with magnification off. F8 toggles forced magnification.

## R175

- 膛内留弹的弹匣容量上限可在武器动作系统中调整，含所填数值，默认仍为 75 发。
  The weapon action settings now let you adjust the inclusive magazine capacity limit for chambered-round retention. It still defaults to 75 rounds.

- 空白武器 INI 的 `rem` 注释随界面语言显示，预览、复制、导出和内置教程使用同一份译文。
  The blank weapon INI uses English comments in the English interface, including preview, copy, export, and the built-in guide.

- 改善 F8 强制模式下的镜口识别。部分缺少独立玻璃的瞄具可用当前帧的镜框和透明几何辅助定位。镜口偏离屏幕中心时，GPU 搜索候选位置，再按原分辨率验证轮廓。普通模式沿用现有放大策略。
  Improved aperture detection in F8 forced mode. For some sights without separate glass geometry, the frame and transparent geometry can help locate the aperture. The GPU searches for off-center candidates and validates the outline at full resolution. Normal mode keeps its existing magnification policy.

## R174

- 减少宽屏 HUD 在处理普通图像和文字、画布及矩阵时的重复读取。控件变化时回到原布局路径，并补充设备恢复诊断。
  Reduced repeated reads when laying out common HUD images and text and checking canvas and matrix data. Changed controls fall back to the original layout path, and device recovery has additional diagnostics.

- 镜内热成像和敌人高亮接入 ShaderRedux + DXVK 的 V1 世界清深回调。热源遮罩只在同帧清深成功后用于镜内合成。ShaderRedux DXVK 需使用提供 V1 回调的配套版本。
  In-lens thermal vision and enemy highlighting support the ShaderRedux + DXVK V1 world-depth callbacks. The optic uses a heat mask only after the matching depth clear succeeds in the same frame. Use a ShaderRedux DXVK build that provides V1 callbacks.

- F8 强制放大新增模型镜口试用。当前枪模、光学瞄准分支和 GPU 镜口校验通过时，部分无透明玻璃的镜筒和空环也可参与放大。普通模式继续沿用现有识别路径。
  F8 forced magnification now includes an experimental model-based aperture path. Some opaque scope tubes and open rings can magnify when the current weapon model, optic branch, and GPU aperture pass validation. Normal mode uses the existing recognition path.

- F8 强制模式下的 F7 诊断可用 GPU 检查镜口是否闭合、是否超出镜片尺寸限制，并记录当前瞄具的归属线索。
  In F8 forced mode, F7 diagnostics can use the GPU to check whether the sight aperture is closed or exceeds the lens size limit, and record evidence linking it to the current sight.

- 改善部分非标准第一人称骨架的开镜换弹兼容性。无法确认手臂连接时保留原生手部动作。
  Improved ADS reload compatibility with some nonstandard first-person skeletons. The original hand animation is preserved when the arm chain cannot be verified.

- 潜水和出水水滴支持通过 ShaderRedux + DXVK 的 V1 HUD 前回调接入。原版 BF2 沿用自己的渲染入口。
  Underwater effects and surfacing droplets can use the optional ShaderRedux + DXVK V1 pre-HUD callback. Stock BF2 uses its existing render entry.

- 膛内留弹默认适用于原生弹匣容量 7–75 发的武器，含两端。低容量阈值仍可调整，武器 INI 可明确启停。
  Chambered-round retention now defaults to a native magazine capacity of 7–75 rounds, inclusive. The low-capacity threshold remains adjustable, and weapon INIs can explicitly enable or disable retention.

- 修正 MCX 翻镜时镜片与瞄准姿态之间的角度偏差。
  Fixed a slight alignment error when flipping the MCX optic.

- 修正部分机枪在通用侧瞄开火时枪身翻转、手臂遮挡视野的问题。
  Fixed an issue where some machine guns rotated sharply and the arms blocked the view when firing in generic side aim.

- AI 增强可在同一个站姿 Bot 的五探针批次内复用符合条件的根包围盒相交区间，减少水平移动中的重复计算。原生候选顺序和最终碰撞判定继续沿用。
  AI enhancement can reuse a verified root bounds interval within one standing bot’s five-probe batch, reducing repeated work during horizontal movement. Candidate order and final collision results still follow the original engine.

- AI 性能采样新增远距 Bot 的分项判定原因、网格局部性、空候选和五探针复用计数，便于判断实际开销和收益。
  AI performance captures now break down distant-bot probe decisions, mesh locality, empty candidates and five-probe reuse to help diagnose cost and benefit.

## R173

- 改善部分机枪在通用侧瞄下开火时枪身突然横移、停火后弹回的问题。保留原生射击节奏、后坐和弹链运动。
  Reduced sudden sideways movement when starting and stopping fire in generic side aim on some machine guns. Native firing cadence, recoil and belt motion are preserved.

- 全屏瞄具在移动、射击和拉栓时保留已确认的识别结果。改善拉栓或换弹途中退镜再开镜时的手臂遮挡，并减少同一瞄具的重复识别。
  Full-screen sights retain their verified classification during movement, firing and bolt cycling. This reduces repeated checks and helps keep arms out of view when aiming again during a bolt cycle or reload.

- 缩短部分瞄具切换后的镜内放大等待。当前帧确认是同一场景中的新镜片绘制后，K1 和普通材质可提前重新识别镜口。证据不足时沿用原保护期。
  Reduced the wait for in-lens magnification after some sight switches. Both K1 and standard material paths can verify the new aperture early when the current frame confirms a new lens draw in the same scene. Otherwise, the existing protection window applies.

- 改善大装备列表的滚动，并解除额外装备记录的固定 256 项限制。出生后逐栏核对实际装备。侧栏的 [X] 表示当前不可用，[!] 表示上次部署未确认装上，保留选择以便重试。
  Improved scrolling in large loadout lists and removed the fixed 256-record limit for extra equipment. Each slot is checked after deployment. [X] means unavailable, and [!] means the equipment was not confirmed on the last deployment. Your selection is retained for another attempt.

- 修复原版 Python 2.3.4 下逐级解锁在首次有效击杀后可能停止的问题，内置和自定义逐级规则均受益。
  Fixed a Python 2.3.4 issue that could stop progressive unlocks after the first qualifying enemy kill. This applies to built-in and custom progressive rules.

- 新增默认关闭的「配装界面启用条件」。启用预设后，本局进行满 3 分钟或本地击杀 50 名敌人即可开放配装界面，两项可调。暂停不计时，进度在新局重置。
  The new Loadout access preset is off by default. When enabled, it opens the editor after three minutes of round play or 50 local enemy kills. Both thresholds are adjustable. Paused time is excluded, and progress resets on a new round.

- 修复异步寻路助手初始化失败后，退出对局可能卡在「正在中断连接」的问题。资源映射创建前发生失败时，助手会在确认本局已停止且未创建映射后完成清理。寻路助手按生成的字段偏移读取配置，并继续核对配套版本与结构。
  Fixed a case where leaving a match could get stuck on Disconnecting after an asynchronous pathfinding helper failed to initialize. If the failure occurs before mapping allocation, the helper cleans up after verifying that the session has stopped and no mapping was created. The helpers use generated field offsets and still check configuration layout and component pairing.

- 游戏 Python 版本详情和安装确认窗口会说明升级到 Python 2.7 的兼容风险，以及切回原版 2.3.4 的入口。
  The game Python details and installation dialog now explain the compatibility risks of Python 2.7 and where to switch back to stock Python 2.3.4.

- 更新 MCX 和 MK47 的配套 INI，恢复主瞄与侧瞄切换时的倍率差。
  Updated the supplied MCX and MK47 INI files to restore the magnification change between main and side aim.

## R172

- 世界深度清除失败时，镜片会丢弃当帧的热源遮罩和场景底图，避免随后的绘制继续使用未确认的数据。F6 也会清除该帧的热源遮罩就绪标记。
  If the world depth clear fails, lens effects discard the frame's heat mask and saved world scene. F6 also clears the heat mask readiness flag for that frame.

- 镜片识别适配了部分模组地图使用的超远第一人称投影。对于其它裁面设置，本帧深度分界成功且近景视图可用时，会核对当前投影，切图后依据当前视图重新判断。F6 增加当帧第一条因投影被拒的绘制记录，便于排查识别失败。
  Lens recognition supports the very distant first-person projection used by some mod maps. For other clipping-plane settings, it can validate the current near-view projection after a successful world depth clear, provided that the near view is available. It uses the new view after a map change. F6 records the first draw rejected by the projection check in each frame to help diagnose misses.

- 翻越时在共同根空间求解肩、肘和手腕，抬手和回握接近伸展上限时逐步收小位置修正，掌向单独过渡。侧瞄收尾和拉栓共用连续旋转处理。ADS 换弹握姿接近原有松手上限时会逐渐放松。
  Vaulting solves shoulder, elbow and wrist motion in the same root space. The position correction tapers near full arm extension during the reach and regrip, while palm orientation blends independently. Side-aim exits and bolt actions share continuous rotation blending. ADS reload grip correction tapers near the existing release limit.

- 单片段逐发换弹期间，如果原动画实例仍在播放且保镜意图有效，经过准备状态时可继续保持瞄准。覆盖 bf2 模组 SCAR-H 的复现路径。
  A single-clip staged reload can keep ADS through its preparation state while the original animation is still playing and the ADS hold remains valid. This covers the reproduced SCAR-H path in the bf2 mod.

## R171

- 全屏 2D 瞄具在逐发换弹时也可沿用轻微晃动，换弹中重新开镜会复核当前镜模。改善通用侧瞄对重复动画引用和不同进退镜时长的兼容性，减少异常附加骨骼导致的换弹收尾和拉栓姿态跳变。
  Full-screen 2D sights can now retain subtle motion during staged reloads. Re-entering ADS checks the current sight model again. Generic side aim supports repeated animation references and independent entry and exit times. Invalid auxiliary bones are less likely to interrupt reload and bolt-action transitions.

- 清理镜片识别和手动标记页面的过时提示。
  Removed outdated guidance on lens recognition and manual marking.

- 支持 CND 所用的 0.04 第一人称近裁面。镜片候选、跟随、近景判断和 F7 采集共用投影校验，同时保留默认 0.01 近裁面的支持。
  Lens candidate selection, tracking, first-person detection and F7 capture now share a projection check that accepts both CND's 0.04 near plane and the stock 0.01 near plane.

- 镜内放大按镜片在屏幕上的大小调整边缘过渡，减轻大镜片的残留亮环。默认 25% 过渡下，常规边缘预留为半径的 12.5%，大镜片最高为 20%。保留原遮罩和中央倍率。F6 新增大镜片预留参数，随附源码工具仍可读取旧记录。
  In-lens magnification adjusts the edge transition to the lens's on-screen size to reduce remaining bright rings on large lenses. With the default 25% transition, the regular reserve is 12.5% of the radius and the large-lens reserve reaches 20%. The mask and center magnification are preserved. F6 adds the large-lens reserve field, and the source tool still reads older captures.

## R170

- 独立烟雾遮蔽的默认时长上限从 30 秒延长到 90 秒，已保存的上限继续生效。实际遮蔽仍受烟雾寿命、延迟及提前关闭限制。新增 3 × 3 × 3 米网格。「运行状态」中可查看已匹配模板的烟雾尺寸、寿命、匹配网格和预计有效时长。
  Independent smoke occlusion now defaults to a 90-second cap instead of 30 seconds. Saved caps are retained. Actual occlusion still depends on smoke lifetime, start delay and early shutdown. A 3 × 3 × 3 m grid is now available. The status view lists dimensions, lifetime, selected grid and expected active time for each matched template.

- 将镜内放大的边缘过渡统一到各条合成路径，减轻镜口亮环。已经内缩的遮罩只扣减一次内缩量，重绘沿用首绘的过渡参数。F6 增加遮罩路径、缩放比例和边缘预留系数。源码附离线汇总工具。
  In-lens magnification now applies the same edge transition across composite paths to reduce bright rings. An existing inset is counted once, and redraws use the same transition settings as the first draw. F6 records the mask path, region scale and edge reserve fraction. The source tree includes an offline summary tool.

- 改善 PW M2A1 停步或换弹后的通用侧瞄衔接。动画队列确认为空时可用已核对的待机姿态补足。通用侧瞄在满足条件时以共同父骨骼调整装备，保留实时握姿。通用侧瞄与 ADS 换弹可按实际腕骨父链适配已验证的 70 槽骨架。
  Generic side aim now handles the PW M2A1 coming to a stop or completing a reload more reliably. A verified idle pose can fill in when the animation queue is confirmed empty. When eligible, generic side aim moves the weapon through a common parent bone, preserving the live grip. Generic side aim and ADS reload account for the actual wrist parent chains on validated 70-slot rigs.

- 改善翻越、滑铲退出、游泳和下潜的显示计时，并调整翻越时的掌心运动曲线。动作的物理时序沿用原有规则。
  Vaulting, slide exits, swimming and diving use more precise visual timing. The vault palm motion curve has also been adjusted. Gameplay timing follows the existing rules.

## R169

- 修改器提供中文和英文。首次启动默认中文，窗口右上角可切换语言，后续启动沿用上次选择。内置武器动作教程随界面语言切换。
  The modifier supports Chinese and English. Its first launch defaults to Chinese. Use the buttons at the top right to switch languages. The app remembers the last choice and uses it for the built-in weapon action guide.

- 普通模式的镜内放大默认触发门槛降至 1.6×。按全局门槛时，武器的实际倍率须高于该值。
  The default trigger for normal in-lens magnification is now 1.6×. When the global threshold applies, the weapon's actual magnification must exceed it.
- 普通镜内放大和 ADS 准星裁剪可在缺少材质回调时，从当帧 D3D9 绘制识别镜片。GPU 复核可见区域与闭合边界。零作用范围缩放时，受支持的路径在首次确认后直接使用全分辨率行遮罩。热成像和敌人高亮仍依赖兼容的场景绑定。
  Ordinary in-lens magnification and ADS reticle clipping can identify the lens from the current D3D9 draw when material callbacks are unavailable. The GPU checks the visible aperture and closed boundary. At zero region scaling, supported paths use the full-resolution row mask as soon as the aperture is confirmed. Thermal imaging and enemy highlighting still require compatible scene bindings.
- K1 的内侧过渡沿镜片各方向的边缘平滑收住放大，减轻镜缘亮缝。保留原遮罩和中央前景。F6 可分别查看直接识别和过渡网格配对的候选及尝试次数。
  K1 now tapers magnification more smoothly near the lens edge to reduce bright seams, retaining the original mask and central foreground. F6 reports candidate and attempt counts separately for direct recognition and transition-mesh matching.
- 全局开启镜内放大时，武器 INI 的 `Lens.Magnification 1` 可跳过武器倍率门槛，`0` 关闭该武器的镜内放大。留空或省略时沿用全局门槛。
  With global in-lens magnification on, `Lens.Magnification 1` bypasses the weapon magnification threshold, while `0` disables magnification for that weapon. Leaving the setting blank or omitting it uses the global threshold.
- 改善热成像和敌人高亮的热源识别，并减少同帧遮罩生成中的重复检查。敌人高亮只标记可确认的敌方步兵和穿戴装备，热成像可按设置纳入载具等热源。F6 的 `diagnostic.thermal` 分别记录热源入队、遮罩就绪和合成提交。
  Thermal imaging and enemy highlighting use improved heat-source recognition and perform fewer repeated checks while building the mask for the current frame. Enemy highlighting marks verified enemy infantry and worn gear. Thermal imaging can include vehicles and other heat sources according to its settings. The F6 `diagnostic.thermal` section reports queued heat sources, mask readiness, and composite submissions.
- 独立烟雾遮蔽支持中文安装路径，可按模组解析武器或投射物模板别名。新增手动尺寸、垂直偏移、寿命与最大遮蔽时长设置，扩充大尺寸网格，并改善嵌套烟雾和晚到资源挂载的处理。更新后请重新应用烟雾资源。
  Independent AI smoke occlusion supports installation paths containing Chinese characters and resolves weapon and projectile template aliases per mod. It adds manual size, vertical offset, lifetime, and maximum occlusion duration settings, adds larger grids, and improves handling of nested smoke effects and late resource mounts. Reapply the smoke resources after updating.
- 命令轮盘手势默认开启，可单独关闭。关闭时轮盘照常发送原生命令，手势过渡和位置设置继续保留。
  Command rose gestures are on by default and can be turned off separately. The rose still sends native commands, and gesture transition and position settings are retained.

## R168

中英双语测试版。首次运行默认英文，点击窗口顶部的“中文”即可切换，保留安装路径和待应用设置。常见错误和 AI 性能报告也有英文说明。

Bilingual test build. Switch between English and Chinese without losing pending changes. English is the default and now covers common errors and AI performance reports.

## R167

**首次公开源码** · 收录 BF2 单人增强源码、项目素材和离线测试，新增 GitHub 协作指南。完整构建需另备输入，本次不含玩家程序。

**First source release** · BF2 single-player enhancements, project assets, offline tests and a contribution guide. Extra inputs are required for a full build. No playable build is included.

## R166

- 独立烟雾遮蔽从公共 `BF2OE/resources/Smoke.zip` 加载网格，通过 BF2 虚拟目录 `bf2oe_fog_v1` 挂载。设置仍保存在 `smoke-v1/settings.bin`，旧散文件留存。新版的手持烟、换图及 Bot 视线遮挡待实机复测，可查看 `BF2OE/logs/BF2OE.Smoke.log`。
- 修复旧 K1 识别路径在低倍率下没有持续跟踪已确认镜片的问题。准星按当帧投影裁剪，镜片偏离中心或透明绘制换序时仍可跟踪。临时过渡玻璃不会建立跟踪。
- F6 新增 `diagnostic.hudClip`，可区分遮罩发布、准星绘制提交、身份或 HUD 索引不符，以及回退。无需读回 GPU 像素。

## R165

- 修复武器倍率未达到放大触发门槛时，或放大仍在等待相机许可时，ADS 准星裁剪可能间歇失效的问题。已确认的镜片按当帧原始遮罩裁剪，透明绘制换序时重新校验。
- 独立烟雾遮蔽从实际游戏目录加载公共网格脚本，避免注册依赖 `@ROOT@` 展开。补充资源、脚本、引擎游标和碰撞网格校验的分阶段日志。原版手持烟的 Bot 视线遮挡待实机复测。

## R164

- 取消镜筒边缘遮挡保护，继续使用原始前景和独立的准星裁剪。
- 「镜内效果-放大」现在管理作用范围和内侧过渡宽度，默认分别为 0% 和 25%。旧版重建采用新默认值，当版支持手动调整。热成像、敌人高亮和 ADS 准星裁剪使用原始镜片区域。
- 普通模式的武器触发门槛默认 1.7×，实际武器倍率须严格大于门槛。当版支持保存手动门槛，也可用「恢复倍率关联」重新计算。
- 全屏镜换弹领取最近一次稳定 ADS 绘制已验证的投影，避免在换弹回调里因为其他绘制阶段的视图被拒绝。
- 独立烟雾遮蔽可在下一模拟步重新核对晚到的烟雾模板，并沿用初次启动时刻计算剩余时间。新增逐地图烟雾诊断日志，记录手持烟绑定、补登记和遮蔽代理创建结果。

## R163

- 首次开镜及退镜重开时，合格镜片可在正式锁定前用当帧 GPU 证据显示。改进镜片偏移和排序变化时的跟随，部分复杂选区可用行摘要完成校验，减少裁剪图读回。
- 全屏镜 ADS 换弹进场时可领取后台已经完成的识别结果。Ctrl+F10 日志 v3 记录识别入口和姿态发布结果。
- 修正按站姿、蹲姿或卧姿选开火动作的武器在通用侧瞄开火时错用主瞄姿态。开火后是否可以重新开镜由原生拉栓状态决定。
- 滑铲末段回枪延长到 450 ms，仍在滑铲和回枪都结束后放行开镜。

## R162

- 主瞄镜片可在通用侧瞄切回时当帧复查。GPU 遮罩结合当帧深度改善镜缘亮缝，作用范围默认改为 −8%，保留已保存的显式值。
- ADS 换弹仅在 C867 渲染器确认当前类 2D 瞄具的遮罩和透明层时轻晃。普通立体镜或识别未就绪时沿用正常换弹。简化路径保持瞄准待机及有效准星骨骼。
- 滑铲末段提前回到普通持枪姿态，物理滑铲和回枪都结束后放行开镜。通用侧瞄待机按腰射动画自身时长循环。
- 宽屏 HUD 适配默认关闭。减少 HUD 诊断日志及布局遍历的重复工作，优化 AI 局部和分区寻路。
- Ctrl+F10 诊断 v2 记录当前动作层、双腕与装备的姿态。在同一次动作失败中保留先记录的原因。简化姿态归还及安装事务的重复读取。

## R161

- 窗口标题、文件名、更新说明及发布标签统一使用 R 编号。
- 镜片过渡选区可由 GPU 直接确认。首次开镜、偏心跟随和滑铲后开镜可使用各自的探测规则，F6 会分别记录行摘要读回与 GPU 选区结果。
- 镜内热成像新增默认开启的「只显示敌方」，可在后处理设置中关闭。
- 烟雾遮蔽改用公共网格。根据当前模组的烟雾效果模板生成遮蔽，附加距离、投放延迟和提前消散参数生效。
- ADS 换弹按实际模型和待机握持关系分流。完整持枪姿态可稳定持枪臂，简化瞄具保留瞄准姿态和镜模，只加入轻微的换弹晃动。
- 新增第一人称动作调度诊断，记录动画更新、骨架完成、绘制和提交，供实机对照。

## 5.2.0 R160 测试版

- 镜片较晚出现在画面时，从第一帧可探测的绘制开始安排快速复查。多层镜片回到中心后，重新核对选区。
- 有成功识别记录的同一主瞄，可在正常镜片就位前用当帧可见的过渡玻璃先做镜内放大，再交接到正式镜片。
- 滑铲期间禁止开镜，动作结束后恢复瞄准输入。

## 5.2.0 R159 测试版

- 通用侧瞄从腰射与主瞄合成时，保留当帧原生的手与枪的相对姿态，沿用既有枪身轨迹和枪模交接。
- 支持 M24 这类拉栓动画只覆盖部分骨骼的武器在侧瞄中接续原生拉栓。
- 改善镜片首次识别和重复开镜的响应。检测已有记录的偏心镜片时，以当前轮廓和原生遮挡生成镜内可见区域。

## 5.2.0 R158

### 新增

- 独立开发包，包含构建入口、功能索引、原生技术资料和接手说明。
- 从支持的原版安装导入 BF2 与 AIDLL 基底，并读取原版 M4 碰撞资源。

### 改动

- 兵种界面包、AI 桥接核心和服务端必需的原生辅助组件从当前源码生成。
- AI 运行包按产品入口收录在用的原生工具，随包校验其依赖。

## 5.1.14 R157

- 改善轮盘手势的姿态交接、冲刺续播和 SCAR 准入。
- 出水后镜头保留短时水斑和擦痕。水下声音更低沉，阵营无线电和近身播报按游泳状态控制。

## 5.1.13 R156

修复换弹期间主瞄和通用侧瞄双向瞬切。枪模、瞄准姿态和准星随当前过渡交接，支持中途反向和换弹恰好结束时的衔接。

轮盘标点命中敌人时也会请求发现敌人手势。左手等武器回到正常持握后再动作。奔跑中先收住第一人称摆臂，移动速度保持不变。

## 5.1.12 R155

匍匐动作改善的默认方案为「替换匍匐动作」。装备栏 1–3 默认替换匍匐并贴地，4–8 默认沿用原版。

ADS 换弹沿用原生枪模、镜口和准星。武器有独立主瞄枪模时，等原生镜模就位再校正换弹姿态。

## 5.1.11 R154

修复 FY-JS 等武器持续主瞄开火后拉栓偏离瞄准基线的问题。保持主瞄时沿用原生拉栓、枪模和镜内 HUD，切瞄时仍能接续拉栓。

ADS 换弹防穿模补偿默认开启，额外平面偏移上限默认为 2.0 厘米，前后偏移上限默认为 0.5 厘米。

## 5.1.10 R153

改善开镜换弹时的手部与枪械配合。简化的瞄准枪模缺少活动部件时，换弹期间借用完整枪模，结束后恢复。

ADS 换弹防穿模补偿的平面偏移上限默认为 1.5 厘米，前后偏移上限默认为 2.5 厘米。

左键点选数值框或下拉选项后，滚轮才会改值。控件失去焦点后需要重新点选。

## 5.1.9 R152

恢复独立镜模武器主瞄与通用侧瞄之间的双向动作过渡。枪模和瞄具 HUD 随姿态交接。

狙击枪拉栓时切换瞄姿，画面接着播放本轮动作。需要完整枪模展示活动枪栓时，等拉栓画面结束再交还镜模。

完善零延时开镜的枪模判定，以及宽屏 HUD 对原版指南针循环补画配置的兼容。

## 5.1.8 R151

「模组原有后处理内镜放大」已移至「镜内效果-放大」的「模组兼容」。开启镜片区域识别后，可以单独屏蔽模组的后处理放大。

通用侧瞄在中途改向和快速重入时接续上一帧确认的枪姿。枪模在对应姿态就绪后切换，支持由原生确认的空仓完整枪模。

## 5.1.7 R150

修正 FY-JS 从腰射直接恢复通用侧瞄时的闪帧。第一人称枪姿从腰射采样开始，并按侧瞄相位过渡，避免原生主瞄样本把枪拉到眼前。

## 5.1.7 R149

修正 FY-JS 等采用独立主瞄模型的武器进入通用侧瞄时可能出现的贴脸闪帧。腰射直进保留完整枪模，漏采样时沿用已确认的枪姿。主瞄转侧瞄按实际播放姿态接续，换模与姿态在同一帧确认。

更新界面、状态和错误提示，补齐武器动作、游泳、镜片、烟雾和 AI 功能的使用说明。武器教程、空白 INI 与一键复制内容同步，随包提供更新后的宽屏 HUD 适配和 AI 性能采样说明。

## 5.1.6 R148

武器 INI 支持逐动作设置淡入淡出。首次拔枪、侧瞄待机、检视、主侧瞄切换、翻镜、合镜、非空仓换弹和快换可填写动作时长。侧瞄进退镜沿用主瞄入镜时长。内置教程和一键复制模板已更新。

水下加强缺氧画面和声音效果，出水污渍及边缘模糊约 3 秒退净。潜水时收起通信轮盘并暂时关闭主动喊话，保留溺水喘气。

改善通用侧瞄准星和烟雾遮蔽范围计算。自定义闪光弹的 AI 受闪判断支持省略 isThrown，配置方法见使用说明。

## 更早版本

通用侧瞄的枪模随当帧姿态交接。有独立主瞄模型的武器在主瞄和侧瞄之间同步换模，腰射直接进侧瞄时保持完整枪模。

镜内热成像按当前画面的实际绘制量记录热源，减少人数多时人物和装备高亮忽隐忽现。实体遮挡沿用同帧深度。

潜水消耗原生体力条，满体力默认可潜 15 秒。体力耗尽后每秒扣 10 点生命，出潜后恢复体力。溺水扣血确认后播放喘气，水下人声的低通和混响随潜水状态调整。

通用侧瞄完善换弹与拉栓交接，姿态、准星、FOV 和枪模跟随同一开镜级数。

翻越使用起跳处支撑面计算高度并复查落脚。新默认高度 0.50–1.70 米，1.20 米起要求向前输入。

潜水缺氧时画面逐渐加重暗角和对比；普通受伤和死亡保留原生语音事件。

修正 battle333 左下地图周边整组重复贴边，点位、旗帜和罗盘沿用模组原布局。通用侧瞄的进退与站走过渡连续衔接。

修正浮水收枪被空骨骼槽中断。加强潜水波纹、模糊和晕影。单手装备和双手分持工具翻越时保留原生持握姿态。

通用侧瞄沿当前站、蹲、趴姿态选择移动动画。烟雾资源状态按实际覆盖的已安装模组逐项核对。

手持武器弹药计数移至「兵种与装备」。镜片区域识别、镜内放大和镜内后处理各有独立入口。

浮水沿用原版画面，接近入水时增加收枪过渡。潜水加强水下波动，出水时水滴逐渐淡出。

翻越左手从屏幕外回握，入画前逐步转掌。修正通用侧瞄准星和闪光弹名称兼容。

匍匐动作改善和快捷装备移至「移动与操控」。侧栏恢复图标。

R142 在原版 RendDX9 上加入潜水后处理，包含轻微波纹、柔焦和青色调。主动下潜且眼睛越过水线后渐入，浮出水面后渐出。普通浮水沿用原版画面。开启步兵游泳即可使用，镜片功能可独立关闭。

医疗包和起搏器翻越时，双手带着装备让位、随身体移动，并在落脚后归位。

R141 恢复装备收起后的第一人称泳手显示，水面浮游沿用原版。翻越时，手雷左手保持收起，医疗包由双手托住，起搏器电极板随各自的手移动。

自动定位保留手选路径。底栏单列维护和烟雾资源重试。撤销会联动其它设置时，审阅页先显示具体变化。

R140 中，BF2.exe 缺失或严重损坏时，可从「安装与恢复」选择游戏目录并恢复内置原版。镜片效果、快捷装备和固定武器能力按用途整理，现有设置继续沿用。

翻越左手回握延长至 320 毫秒，右手在落脚前稳枪。落脚时镜头短促下压，再回正。烟雾弹等投掷装备闲置时也可翻越，拉环或投掷中沿用原操作。

新版主窗口按任务组织功能。顶栏选择游戏文件并显示磁盘状态，正文编辑设置草稿，底栏打开待应用项并确认。专用参数与诊断窗口从相关页面打开。游戏 Python 可在「资源与环境」的「游戏 Python 版本」中切换。

步兵翻越默认开启，可在「移动与操控」单独关闭或配置。可调障碍高度、探测距离、越墙后的落脚高差和右手动作。单人站姿面向矮墙或低平台，按原跳跃键。普通跳跃上升阶段可以再按一次接翻越，开镜时先退镜。

R137 扩大固定汽车、箱体和垃圾箱的落脚检测范围。镜头随左手撑扶左倾至 6°，落地前回正。右手先把枪送回握点，左手随后合握。

XM4 在原版切换镜片绘制顺序时可重新验证当前遮罩。原版后处理将已验证的镜片画面转到主输出时，保留对应区域的热成像。

R135 补上耳鸣效果直接写到最终画面时的镜内热像保护，以及人物分阶段绘制时的热源识别。

R136 允许已确认的 XM4 镜片在短暂失配后下一帧重新验证，并限量保存连续开镜时的热像中断诊断。

R137 修正爆炸触发耳鸣并切换渲染目标时，镜内热像因等待旧目标而短暂消失的问题。

5.0.7 将换渲染目标时的当帧镜片重验用于内镜放大、热成像和准星裁剪。开启镜片区域识别后，武器 INI 填写 Lens.PostProcess 2 可在识别到镜片时启用镜内敌人高亮。剪影带横纹，透烟但受实体遮挡，默认橙色，可在「HUD 与镜片」中调色。

翻越左手从画面左下方开始独立回握，手指最后合拢。修正正常跳跃可能漏记起跳，影响空中接翻越的问题。

步兵游泳默认开启。普通入水沿用原版水面游动，按住下蹲或卧倒主动下潜。潜水中松键缓沉，按住跳跃上浮，回到水面后恢复原版水面游动。

翻越回握从屏幕左下方之外开始，入画前提前转掌，靠近握点时收指。翻越准入以当前步兵和实际物理状态为准。

镜内敌人高亮的亮纹宽度减半。渲染目标与镜片绘制范围同时变化时，用当帧镜片重新验证。

闪光弹名称兼容随 AI 增强启用。自定义武器的命名、AI 模板和 Bot 受闪范围见使用说明。

修改器仅回读与当前构建匹配且完整的设置。原版或旧版目标打开后显示本版默认值，点击应用才重建。

旧模组若在 ClientArchives.con 中挂载 BF2OE.HudWidescreen.Shaders.zip，可按需手动整理该挂载。

宽屏 HUD 适配默认关闭，镜内放大默认开启。

武器动作设置集中在「武器动作系统」。使用说明提供 MCX 案例和可一键复制的空白 INI 模板。开火沿用原生动作选择，旧 INI 中的 `Action.fire.hip` 和 `Action.fire.main` 需要删除。首次拔枪、普通拔枪和翻镜可分别指定音效，侧瞄 FOV 留空时跟随当前主瞄。

武器 INI 的 `Hud.crosshair.side` 直接填写原生准星编号，留空或填 `off` 时隐藏，省略该行则使用侧瞄默认设置。`Crawl.mode` 留空跟随全局和装备栏，`0` 关闭，`1` 使用原动作贴地，`2` 使用真实匍匐动作。
