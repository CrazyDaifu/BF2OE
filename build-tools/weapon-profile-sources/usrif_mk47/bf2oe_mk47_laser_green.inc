rem 原版 BF2 兼容配置，采用原版小光斑贴图。
ObjectTemplate.create SpriteParticleSystem em_BF2OE_MK47_LaserGreen
ObjectTemplate.createdInEditor 1

rem 绘制粒径上限为 0.0088，按原版 glow 贴图的光晕范围调窄。
ObjectTemplate.particleMaxSize 0.0088
rem 枪口附近从 80% 粒径开始，沿光束逐渐恢复到上限。
ObjectTemplate.sizeGraph 0/0/2.4/0.8
rem 曲线末项控制最淡处的不透明度。0.10 表示 10%。
ObjectTemplate.transparencyGraph -1.8/2.7/0/0.10
rem 每秒发射的粒子数。
ObjectTemplate.emitFrequency 80

ObjectTemplate.showInFirstPerson 1
ObjectTemplate.showInThirdPerson 0
ObjectTemplate.emitPrio High
ObjectTemplate.lodDistance Medium
ObjectTemplate.qualityLevel Low
ObjectTemplate.emitterType Standard
ObjectTemplate.isLocalSystem 1
ObjectTemplate.noRotationFromParent 0
ObjectTemplate.emitRadius 0/0/0
ObjectTemplate.emitRangeX CRD_NONE/0/0/0
ObjectTemplate.emitRangeY CRD_NONE/0/0/0
ObjectTemplate.emitRangeZ CRD_UNIFORM/0/0/0
ObjectTemplate.randomRadialDirection 360
ObjectTemplate.radialDirection 0
ObjectTemplate.preWarmTime 0
ObjectTemplate.emitTime 0
ObjectTemplate.emitDelay 0
ObjectTemplate.isLooping 0
rem 发射初速较低，近枪处粒子排列更密。
ObjectTemplate.emitSpeed 6
ObjectTemplate.emitDirection 0/1/0
ObjectTemplate.timeToLive 12
ObjectTemplate.randomTimeToLive 0
ObjectTemplate.windAffectionFactor 0
ObjectTemplate.forceToWaterSurface 0
ObjectTemplate.waterSurfaceOffset 0.03
ObjectTemplate.rotationGraph 0/0/0/1
ObjectTemplate.alignRotationToSpeed 0
ObjectTemplate.gravity 0.5
ObjectTemplate.gravityGraph 0/0/0/1
ObjectTemplate.airResistanceGraph 0/0/0/1
ObjectTemplate.emitSpeedGraph 0/0/0/1
ObjectTemplate.randomSpeed 0
ObjectTemplate.randomDirectionAngle 0/0/0
ObjectTemplate.airResistance 0
ObjectTemplate.collisionEnable 1
ObjectTemplate.collisionSpeedAlongNormal 0.7
ObjectTemplate.collisionSpeedAlongPlane 0.8
ObjectTemplate.randomSize 0
ObjectTemplate.randomIntensity 0
ObjectTemplate.lightMapIntensityOffset 1
rem 提亮光芯，光晕边缘由原版贴图自然淡出。
ObjectTemplate.color1 0.04/1.4/0.04
ObjectTemplate.color2 0.04/1.4/0.04
ObjectTemplate.colorBlendGraph 0/0/1/0
ObjectTemplate.alphaCull 0
ObjectTemplate.particleType Additive
ObjectTemplate.drawOrder Front
ObjectTemplate.randomRotation 0
ObjectTemplate.randomRotationSpeed 0
ObjectTemplate.rotationSpeed 0
ObjectTemplate.pivotOffset 0/0
ObjectTemplate.selfShadowIntensity 1
ObjectTemplate.particleShaderType 0
ObjectTemplate.textureName objects\effects\textures\small_singles\glow
ObjectTemplate.animationEnable 0
ObjectTemplate.animationSpeed 0
ObjectTemplate.animationPlayOnce 0
ObjectTemplate.setAnimationFrameWidthRelative 1
ObjectTemplate.setAnimationFrameHeightRelative 1
ObjectTemplate.animationRandomizedStartFrame 0
ObjectTemplate.animationFrameCount 1
ObjectTemplate.animationFrameCountX 1

ObjectTemplate.create EffectBundle e_BF2OE_MK47_LaserGreen
ObjectTemplate.hasMobilePhysics 0
ObjectTemplate.addTemplate em_BF2OE_MK47_LaserGreen
rem 把粒子本地 Y 轴转到原枪口方向，用它控制轴向加速。
ObjectTemplate.setRotation 0/90/0
ObjectTemplate.setStartOnEffects 0
ObjectTemplate.setStopOnEffects 0
ObjectTemplate.timeToLive CRD_NONE/-1/0/0
ObjectTemplate.randomAgeFactor CRD_NONE/1/0/0
ObjectTemplate.startAtCreation 1
ObjectTemplate.speedFromPhysics 0
