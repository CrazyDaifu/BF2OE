# 第一人称骨架与持握兼容

CND 和原版的第一人称骨架都使用 70 槽，左右腕仍在 7、33。原版腕骨挂在 6、32，CND 则挂在 4、30。仅凭槽数、父链或定义地址会误认同父链换槽的骨架，也会在定义地址复用时误拒新角色。CND M24 另有跨资源持握差异。腰射待机和普通拉栓的腕部局部平移约 290 毫米，开镜待机和消息 32 的 `zoom_shift` 约 114 毫米。混用这两套局部矩阵会改变握点。

## 骨架身份与短腕

本地输入阶段确认相机、根骨、装备和左右肩臂腕九个角色，首次遇到新身份立即观察，名称读取失败后约 250 毫秒重试。显示再次核对角色序号、骨架实例、局部缓冲、骨定义及各槽名称 ID 和父链。固定槽写入需要完整确认，只有核心骨位可解析时仍可供相应的语义读取使用。翻越、泳手与入水收枪使用当前身份，确认不足时保留原生显示。

短腕转换将局部腕骨展开到完整链求解，再按当帧被跳过的辅助骨折回原生父骨。辅助骨继续参与袖管蒙皮，零混合权重沿用原姿态。[身份缓存](../../work/native/action_core/FirstPersonRigResolver.h) · [短腕转换](../../work/native/action_core/ArmRetarget.h) · [翻越](../../work/native/action_core/VaultPresentation.h)

R180 后，语义骨位可接受额外的命名变体。防穿模距离计算按验证过的父链读取每侧最多 8 节，单侧局部矩阵异常时舍弃该侧结果，另一侧仍可提供距离依据。固定槽写入继续要求规范名称、槽位与父链。枪身校正以当帧原生姿态为基准。侧瞄或拉栓候选出现异常局部变形、整套姿态被拉向隐藏枪身时，优先还原受影响的局部修正。开镜换弹的隐藏枪身表现仍须验证有效待机参考与当前动作事务。 [姿态保护](../../work/native/action_core/PoseSafety.h) · [握姿保护](../../work/native/action_core/GripSpace.h)

## 轮盘手势的左手占用

`defibrillator` 和 `explosives_c4` 是已验证的快速跳过项，对应双手分持的起搏器和左手持 C4。其他装备在手势首个稳定帧可据原生部署动画和当前部件关系确认左手独持或双手分持。判断要求有持续随动及另一只手离开的证据。仅凭站立时的相对距离无法确认。右手独持和证据不足时继续使用原轮盘条件。取消视觉手势时原生指令与语音照常。[轮盘入口](../../work/native/action_core/RadialGestureP1.h) · [部件归属检查](../../work/native/action_core/HeldPartPolicy.h)

## CND M24 拉栓与镜内保持

短腕或源姿态与当前握持不相容时，仅临时调整共同根骨 Root1，让装备达到既有显示目标，并保留原生子骨、握点和附件动作。显示结束后归还原局部姿态。稳定开镜且未被瞄准切换打断的拉栓仍走原生播放。镜内保持须有本次瞄具凭据。[拉栓接续](../../work/native/action_core/BoltAimPresentation.h) · [拉栓回退](../../work/native/action_core/BoltFallbackPresentation.h) · [镜内保持](../../work/native/action_core/ScopedReloadPresentation.h) · [持握空间](../../work/native/action_core/GripSpace.h)

## 借用片段与匍匐载荷

跨片段借用会检查片段头的轨道表、索引映射和资源身份。臂段局部位移长度差超过 3∶2 时保留实时握姿，枪身通过 Root1 达到目标。长度接近仍需原有的动作和姿态检查。私有射击与待机分别验证本动作所需轨道和反向映射，缺少必要镜头、手部或机械轨道时使用原生动作。[侧瞄表现](../../work/native/action_core/DefaultSidePresentation.h) · [专用射击](../../work/native/action_core/WeaponFirePresentation.h) · [专用待机](../../work/native/action_core/WeaponSteadyPresentation.h)

独立匍匐载荷通过 `CrawlRigQuery` 向主运行时的 `BF2OECrawlRigShape` 查询当前本地骨架。集成脚本填写指针并登记 PE32 HIGHLOW 重定位。后续正式构建须配套重编两端。短腕保留原生匍匐动作与镜头，只处理贴地。标准骨架的替换片段仅接管手臂。已经观察到参与绘制的附件若有独立于枪身的动作，沿用原片段并贴地。附件检查每方向取五个样点，可能遗漏样点之间的短促运动。[镜头与分派](../../work/crawl/directional.cpp) · [附件](../../work/crawl/crawl_parts.hpp) · [指针集成](../../work/integrate_crawl_payload.py)

## 定向验证与实机复测

从仓库根目录运行骨架、轮盘和 ADS 生命周期夹具。骨架的 `--game` 可选，传入已安装原版和 CND 的游戏目录时会额外读取真实骨架。夹具只生成临时测试 DLL。

~~~powershell
python -B -X utf8 tests-unified/test_first_person_rig.py --game $GameRoot
python -B -X utf8 tests-495/test_radial_gesture_aim_guard.py
python -B -X utf8 tests-unified/test_ads_sight_lifecycle.py
~~~

本轮主线复跑骨架 962 项、轮盘 229 项、ADS 生命周期 128 项，原生运行时通过 x86 对象编译。真实 M24 资源离线覆盖普通模型、侧瞄各 41 个拉栓相位和两组镜内装备位置，短腕左右握点偏移均低于 0.02 毫米，并核对显示目标和逐字节归还。M24 回放使用本机模组资产，角色与镜内凭据由夹具提供。本轮另复跑侧瞄和拉栓 1,150 项、匍匐 123 项、SCAR 镜头 7,536 组。主运行时与独立匍匐载荷通过隔离 DLL 编译，回调指针和单项 HIGHLOW 重定位通过字节核对。

游戏内先对照 CND M24 稳定开镜拉栓、拉栓中进退镜和侧瞄接续，核对握点及镜头回位。轮盘用起搏器、左持 C4、右持 C4 和普通步枪对照。短腕翻越另查撑扶、袖管及回握。
