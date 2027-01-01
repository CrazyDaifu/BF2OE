# 设置与原生写入对照

从 [技术路线](feature-routes.md) 选功能，再用稳定键或 C# 属性搜索本页。生成源为 [设置注册表](../../work/bf2-native/settings-registry.json) 和 [功能合同](../../work/bf2-native/feature-contracts.json)。

共 60 个启用条件，57 个目录模块，221 个持久键，11 个固定键。原生配置 CV150，偏移单位为字节。

## 功能如何启用

条件按注册表原值表示。固定项会归一化。实际行为还取决于父项、互斥模式、当前对象和资源。写入组按合同 Owners 反查，同组内多个功能需联合回归。横线表示没有直接登记的组。

| 功能 ID | 条件 | 新草稿 | 写入组 |
| --- | --- | --- | --- |
| `ads-fov-timing` | `ads-fov-timing.enabled == true` | 关 | slide-dive-fov, player-fov-update |
| `ads-mouse` | `ads-mouse.mode == 1` | 开 | ads-mouse |
| `ads-reload` | `ads-reload.enabled == true` | 开 | modern-reload, input-binding, grenade, reload-visual, presentation-shared, ads-reload-root, resource-startup, native-startup |
| `ads-speed` | `ads-speed.mode == 1` | 开 | weapon-visual, ads |
| `ai-commander` | `ai-commander.enabled == true` | 开 | ai-commander |
| `ai-enhancement` | `ai-enhancement.enabled == true` | 开 | smoke-mount, native-startup, ai-enhancement |
| `aim-mode-switch` | `aim-mode-switch.enabled == true` | 固定开 | aim-mode-hud, zoom-lod-shared, slide-dive-fov, input-binding, grenade, ads, resource-startup, equipment-receive-shared |
| `audio-enhancement` | `audio-enhancement.enabled == true` | 关 | native-startup, audio-enhancement |
| `bot-affinity` | `bot-affinity.enabled == true` | 关 | bot-affinity |
| `coop-bot-cap` | `coop-bot-cap.enabled == true` | 固定开 | resource-startup |
| `crawl` | `crawl.enabled == true` | 开 | crawl, resource-startup |
| `custom-kit` | `custom-kit.enabled == true` | 关 | resource-startup, custom-kit, kit-receive-shared, custom-kit-progression, custom-kit-lifecycle-bootstrap, kit-destruct-shared |
| `debug-hotkeys` | `game-observation.debug-hotkeys.enabled == true` | 关 | native-startup |
| `diagonal-sprint` | `movement.sprint-direction-mode == 1` | 关 | direction |
| `direct-switch` | `direct-switch.enabled == true` | 关 | switch |
| `dynamic-crosshair` | `dynamic-crosshair.enabled == true` | 开 | native-startup, dynamic-crosshair |
| `equipment-lifecycle` | `equipment-lifecycle.enabled == true` | 固定开 | zoom-lod-shared, quick-fast, resource-startup, equipment-lifecycle, equipment-receive-shared |
| `fine-rpm` | `fine-rpm.enabled == true` | 固定开 | fine-rpm |
| `fire-ads` | `fire-ads.enabled == true` | 固定开 | input-binding, grenade, reload-visual, fire-ads |
| `first-person-transition` | `first-person-transition.enabled == true` | 开 | first-person-transition |
| `force-recoil-return` | `force-recoil-return.enabled == true` | 开 | force-recoil-return |
| `fullscreen-native-error` | `fullscreen-native-error.enabled == true` | 开 | fullscreen-native-error |
| `generic-holster` | `equipment-lifecycle.generic-holster.enabled == true` | 开 | — |
| `health-regen` | `health-regen.mode != 0` | 开 | health-regen, health-regen-kill-skip-delay |
| `hold-aim` | `input.aim.mode == 1` | 关 | — |
| `hold-reload-idle` | `hold-reload-idle.enabled == true` | 固定开 | input-binding, weapon-visual, inspect, grenade |
| `hud-widescreen` | `hud-widescreen.mode != 0` | 关 | native-startup |
| `hybrid-aim` | `input.aim.mode == 2` | 开 | — |
| `hybrid-crouch` | `input.crouch.mode == 1` | 开 | — |
| `hybrid-sprint` | `input.sprint.mode == 1` | 开 | — |
| `infantry-swim` | `infantry-swim.enabled == true` | 开 | — |
| `infantry-vault` | `infantry-vault.enabled == true` | 开 | — |
| `infinite-sprint-stamina` | `movement.infinite-sprint-stamina == true` | 开 | — |
| `jetpack` | `jetpack.enabled == true` | 关 | jetpack-skydive, input-binding |
| `jump-fire` | `jump-fire.enabled == true` | 开 | jump-fire |
| `large-address` | `large-address.enabled == true` | 固定开 | — |
| `lens-magnification-prototype` | `lens-magnification-prototype.enabled == true` | 开 | slide-dive-fov, native-startup, lens-fov-probe, lens-disable-mod-postprocess-zoom |
| `mcx-chamber` | `mcx-chamber.enabled == true` | 固定开 | modern-reload, resource-startup, mcx-chamber |
| `melee-fast` | `melee-fast.enabled == true` | 关 | quick-fast, reload-visual |
| `missing-texture-fallback` | `missing-texture-fallback.enabled == true` | 开 | missing-texture-fallback, native-startup |
| `modern-reload` | `modern-reload.enabled == true` | 固定开 | modern-reload, input-binding, grenade, reload-visual, resource-startup, mcx-chamber, round-ammo |
| `mouse-fix` | `mouse-fix.mode == 1` | 固定开 | mouse-fix |
| `omni-sprint` | `movement.sprint-direction-mode == 2` | 开 | input-binding, omni, direction |
| `persistent-weapon-crosshair` | `persistent-weapon-crosshair.enabled == true` | 开 | persistent-weapon-crosshair |
| `prone-dive` | `prone-dive.enabled == true` | 开 | slide-dive-fov, slide-dive-movement, slide-dive-impact, input-binding |
| `prone-reload` | `prone-reload.enabled == true` | 固定开 | reload |
| `quick-fast` | `quick-fast.enabled == true` | 开 | quick-fast, reload-visual |
| `quick-grenade` | `quick-grenade.enabled == true` | 开 | input-binding, return, grenade |
| `quick-melee` | `quick-melee.enabled == true` | 关 | input-binding, return, grenade |
| `radial-gestures` | `radial-gestures.enabled == true` | 开 | presentation-shared, radial-gestures |
| `real-equipment-drop` | `real-equipment-drop.enabled == true` | 开 | real-equipment-drop, resource-startup, kit-receive-shared, equipment-receive-shared, kit-destruct-shared |
| `slide` | `slide.enabled == true` | 开 | slide, slide-dive-fov, slide-dive-movement, slide-dive-impact, weapon-visual, resource-startup |
| `smoke` | `smoke.enabled == true` | 关 | — |
| `sprint-fire` | `sprint-fire.enabled == true` | 开 | sprint-fire |
| `toggle-crouch` | `input.crouch.mode == 2` | 关 | — |
| `toggle-sprint` | `input.sprint.mode == 2` | 关 | — |
| `two-weapon` | `two-weapon.enabled == true` | 关 | two-weapon |
| `vehicle-ai-spawn` | `vehicle-ai-spawn.enabled == true` | 开 | vehicle-ai-spawn |
| `weapon-multi-zoom` | `weapon-multi-zoom.enabled == true` | 开 | weapon-multi-zoom |
| `weapon-unlock` | `weapon-unlock.enabled == true` | 开 | weapon-unlock |

## 持久键如何传递

默认值使用保存单位。原生列为成员名和偏移，横线表示没有直接 DWORD 槽，仍可能经静态条件、宿主或资源生效。归属列沿用注册表，包含共用字段。

仅保存或保留原生偏移的例子见 [兼容键及保留槽](host-and-settings.md#兼容键及保留槽)。

| 稳定键 | C# 属性 | 默认值 | 原生成员 @ 偏移 | 归属 |
| --- | --- | --- | --- | --- |
| `ads-fov-timing.delay-percent` | `AdsFovDelayPercent` | `40` | `adsFovDelayPercent` @ 456 | ads-fov-timing |
| `ads-fov-timing.enabled` | `AdsFovTimingEnabled` | `false` | `adsFovTimingEnabled` @ 452 | ads-fov-timing |
| `ads-mouse.mode` | `AdsMouseMode` | `1` | `adsMouseMode` @ 132 | ads-mouse |
| `ads-mouse.percent` | `AdsMousePercent` | `100` | `adsMousePercent` @ 136 | ads-mouse |
| `ads-reload.anti-clip-angle-cap-millidegrees` | `AdsReloadAntiClipAngleCapMilliDegrees` | `2000` | `adsReloadAntiClipAngleCapMilliDegrees` @ 512 | ads-reload |
| `ads-reload.anti-clip-depth-mm` | `AdsReloadAntiClipDepthMm` | `5` | `adsReloadAntiClipDepthMm` @ 276 | ads-reload |
| `ads-reload.anti-clip-enabled` | `AdsReloadAntiClipEnabled` | `true` | `adsReloadAntiClipEnabled` @ 508 | ads-reload |
| `ads-reload.anti-clip-plane-mm` | `AdsReloadAntiClipPlaneMm` | `20` | `adsReloadAntiClipPlaneMm` @ 272 | ads-reload |
| `ads-reload.blend-ms` | `AdsReloadBlendMs` | `180` | `adsReloadBlendMs` @ 280 | ads-reload |
| `ads-reload.depth-percent` | `AdsReloadDepthPercent` | `50` | `adsReloadDepthPercent` @ 260 | ads-reload |
| `ads-reload.enabled` | `AdsReloadEnabled` | `true` | `adsReloadEnabled` @ 248 | ads-reload |
| `ads-reload.plane-percent` | `AdsReloadPlanePercent` | `20` | `adsReloadPlanePercent` @ 256 | ads-reload |
| `ads-reload.roll-cap-millidegrees` | `AdsReloadRollCapMilliDegrees` | `3000` | `adsReloadRollCapMilliDegrees` @ 268 | ads-reload |
| `ads-reload.roll-percent` | `AdsReloadRollPercent` | `20` | `adsReloadRollPercent` @ 264 | ads-reload |
| `ads-speed.mode` | `AdsMode` | `1` | `adsMode` @ 40 | ads-speed |
| `ads-speed.percent` | `AdsPercent` | `200` | `adsPercent` @ 44 | ads-speed |
| `ai-commander.enabled` | `AiCommanderFix` | `true` | — | ai-commander |
| `ai-enhancement.enabled` | `AiEnhancementEnabled` | `true` | `AiEnhancementEnabled` @ 468 | ai-enhancement |
| `ai.async.debug-enabled` | `AiAsyncDebugEnabled` | `false` | `AiAsyncDebugEnabled` @ 668 | ai-enhancement |
| `ai.async.enabled` | `AiAsyncEnabled` | `false` | `AiAsyncEnabled` @ 664 | ai-enhancement |
| `ai.budget-factor-permille` | `AiBudgetFactorPermille` | `300` | `AiBudgetFactorPermille` @ 472 | ai-enhancement |
| `ai.collision.far-bot.enabled` | `FarBotCollisionPrecisionEnabled` | `false` | `FarBotCollisionPrecisionEnabled` @ 676 | ai-enhancement |
| `ai.follow.enabled` | `AiFollowEnabled` | `true` | `AiFollowEnabled` @ 476 | ai-enhancement |
| `ai.trajectory.enabled` | `AiTrajectoryEnabled` | `false` | `AiTrajectoryEnabled` @ 780 | ai-enhancement |
| `aim-mode-switch.default-crosshair-enabled` | `DefaultSideCrosshairEnabled` | `true` | `defaultSideCrosshairEnabled` @ 672 | aim-mode-switch |
| `aim-mode-switch.default-direction-limit-enabled` | `DefaultSideDirectionLimitEnabled` | `true` | `defaultSideDirectionLimitEnabled` @ 636 | aim-mode-switch |
| `aim-mode-switch.default-direction-limit-millidegrees` | `DefaultSideDirectionLimitMilliDegrees` | `4000` | `defaultSideDirectionLimitMilliDegrees` @ 640 | aim-mode-switch |
| `aim-mode-switch.default-horizontal-mm` | `DefaultSideHorizontalMm` | `0` | `defaultSideHorizontalMm` @ 592 | aim-mode-switch |
| `aim-mode-switch.default-lowering-mm` | `DefaultSideLoweringMm` | `35` | `defaultSideLoweringMm` @ 560 | aim-mode-switch |
| `aim-mode-switch.default-max-magnification-permille` | `DefaultSideMaxMagnificationPermille` | `1500` | `defaultSideMaxMagnificationPermille` @ 564 | aim-mode-switch |
| `aim-mode-switch.default-roll-millidegrees` | `DefaultSideRollMilliDegrees` | `30000` | `defaultSideRollMilliDegrees` @ 568 | aim-mode-switch |
| `aim-mode-switch.enabled` | `AimModeSwitch` | `true` | `aimModeSwitch` @ 128 | aim-mode-switch |
| `audio-enhancement.enabled` | `AudioEnhancementEnabled` | `false` | `AudioEnhancementEnabled` @ 552 | audio-enhancement |
| `bot-affinity.enabled` | `BotAffinity` | `false` | — | bot-affinity |
| `chamber.capacity-maximum` | `ChamberCapacityMaximum` | `75` | `chamberCapacityMaximum` @ 772 | mcx-chamber |
| `chamber.capacity-threshold` | `ChamberCapacityThreshold` | `6` | `chamberCapacityThreshold` @ 580 | mcx-chamber |
| `coop-bot-cap.enabled` | `CoopBotCapEnabled` | `true` | — | coop-bot-cap |
| `crawl.enabled` | `CrawlEnabled` | `true` | `crawlEnabled` @ 304 | crawl |
| `crawl.mode` | `CrawlMode` | `1` | `crawlMode` @ 308 | crawl |
| `crawl.slot-1-mode` | `CrawlSlot1Mode` | `1` | `crawlSlot1Mode` @ 312 | crawl |
| `crawl.slot-2-mode` | `CrawlSlot2Mode` | `1` | `crawlSlot2Mode` @ 316 | crawl |
| `crawl.slot-3-mode` | `CrawlSlot3Mode` | `1` | `crawlSlot3Mode` @ 320 | crawl |
| `crawl.slot-4-mode` | `CrawlSlot4Mode` | `0` | `crawlSlot4Mode` @ 324 | crawl |
| `crawl.slot-5-mode` | `CrawlSlot5Mode` | `0` | `crawlSlot5Mode` @ 328 | crawl |
| `crawl.slot-6-mode` | `CrawlSlot6Mode` | `0` | `crawlSlot6Mode` @ 332 | crawl |
| `crawl.slot-7-mode` | `CrawlSlot7Mode` | `0` | `crawlSlot7Mode` @ 336 | crawl |
| `crawl.slot-8-mode` | `CrawlSlot8Mode` | `0` | `crawlSlot8Mode` @ 340 | crawl |
| `custom-kit.action-text-color` | `CustomKitActionTextColor` | `-1` | `customKitActionTextColor` @ 444 | custom-kit |
| `custom-kit.background-color` | `CustomKitBackgroundColor` | `1580323` | `customKitBackgroundColor` @ 396 | custom-kit |
| `custom-kit.background-opacity` | `CustomKitBackgroundOpacity` | `78` | `customKitBackgroundOpacity` @ 392 | custom-kit |
| `custom-kit.bot-mode` | `CustomKitBotMode` | `0` | `customKitBotMode` @ 384 | custom-kit |
| `custom-kit.editor-document` | `CustomKitEditorDocument` | `""` | — | custom-kit |
| `custom-kit.enabled` | `CustomKitEnabled` | `false` | — | custom-kit |
| `custom-kit.header-color` | `CustomKitHeaderColor` | `-1` | `customKitHeaderColor` @ 412 | custom-kit |
| `custom-kit.header-opacity` | `CustomKitHeaderOpacity` | `-1` | `customKitHeaderOpacity` @ 416 | custom-kit |
| `custom-kit.hint-text-color` | `CustomKitHintTextColor` | `-1` | `customKitHintTextColor` @ 440 | custom-kit |
| `custom-kit.include-enemy-equipment` | `CustomKitIncludeEnemyEquipment` | `true` | `customKitIncludeEnemyEquipment` @ 368 | custom-kit |
| `custom-kit.launcher-x` | `CustomKitLauncherX` | `420` | `customKitLauncherX` @ 376 | custom-kit |
| `custom-kit.launcher-y` | `CustomKitLauncherY` | `572` | `customKitLauncherY` @ 380 | custom-kit |
| `custom-kit.meta-text-color` | `CustomKitMetaTextColor` | `-1` | `customKitMetaTextColor` @ 436 | custom-kit |
| `custom-kit.name-mode` | `CustomKitNameMode` | `1` | `customKitNameMode` @ 388 | custom-kit |
| `custom-kit.panel-offset-x` | `CustomKitPanelOffsetX` | `0` | `customKitPanelOffsetX` @ 404 | custom-kit |
| `custom-kit.panel-offset-y` | `CustomKitPanelOffsetY` | `0` | `customKitPanelOffsetY` @ 408 | custom-kit |
| `custom-kit.restrict-class` | `CustomKitRestrictClass` | `false` | `customKitRestrictClass` @ 372 | custom-kit |
| `custom-kit.sidebar-color` | `CustomKitSidebarColor` | `-1` | `customKitSidebarColor` @ 420 | custom-kit |
| `custom-kit.sidebar-opacity` | `CustomKitSidebarOpacity` | `-1` | `customKitSidebarOpacity` @ 424 | custom-kit |
| `custom-kit.slot-text-color` | `CustomKitSlotTextColor` | `-1` | `customKitSlotTextColor` @ 428 | custom-kit |
| `custom-kit.text-color` | `CustomKitTextColor` | `-1` | `customKitTextColor` @ 400 | custom-kit |
| `custom-kit.unlock-rules` | `CustomKitUnlockRules` | `""` | — | custom-kit |
| `custom-kit.weapon-text-color` | `CustomKitWeaponTextColor` | `-1` | `customKitWeaponTextColor` @ 432 | custom-kit |
| `direct-switch.enabled` | `DirectSwitch` | `false` | `directSwitch` @ 52 | direct-switch |
| `dynamic-crosshair.enabled` | `DynamicCrosshairEnabled` | `true` | `dynamicCrosshairEnabled` @ 576 | dynamic-crosshair |
| `equipment-lifecycle.enabled` | `EquipmentLifecycleEnabled` | `true` | `equipmentLifecycle` @ 448 | equipment-lifecycle |
| `equipment-lifecycle.first-deploy-trigger-mode` | `FirstDeployTriggerMode` | `1` | `firstDeployTriggerMode` @ 632 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.ads-roll-millidegrees` | `GenericHolsterAdsRollMilliDegrees` | `20000` | `genericHolsterAdsRollMilliDegrees` @ 604 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.duration-ms` | `GenericHolsterDurationMs` | `600` | `genericHolsterDurationMs` @ 596 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.enabled` | `GenericHolsterEnabled` | `true` | `genericHolsterEnabled` @ 588 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.lowering-exponent` | `GenericHolsterLoweringExponent` | `3` | `genericHolsterLoweringExponent` @ 624 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.lowering-mm` | `GenericHolsterLoweringMm` | `650` | `genericHolsterLoweringMm` @ 612 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.pitch-millidegrees` | `GenericHolsterPitchMilliDegrees` | `20000` | `genericHolsterPitchMilliDegrees` @ 600 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.retreat-exponent` | `GenericHolsterRetreatExponent` | `2` | `genericHolsterRetreatExponent` @ 628 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.retreat-mm` | `GenericHolsterRetreatMm` | `280` | `genericHolsterRetreatMm` @ 616 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.rotation-lead-percent` | `GenericHolsterRotationLeadPercent` | `22` | `genericHolsterRotationLeadPercent` @ 620 | equipment-lifecycle |
| `equipment-lifecycle.generic-holster.screen-roll-millidegrees` | `GenericHolsterScreenRollMilliDegrees` | `13000` | `genericHolsterScreenRollMilliDegrees` @ 608 | equipment-lifecycle |
| `fine-rpm.enabled` | `FineRpm` | `true` | `fineRpm` @ 104 | fine-rpm |
| `fire-ads.enabled` | `FireAdsEnabled` | `true` | `fireAdsEnabled` @ 252 | fire-ads |
| `first-person-transition.enabled` | `FirstPersonTransitionEnabled` | `true` | — | first-person-transition |
| `force-recoil-return.enabled` | `ForceRecoilReturnEnabled` | `true` | `forceRecoilReturnEnabled` @ 644 | force-recoil-return |
| `fullscreen-native-error.enabled` | `FullscreenNativeErrorEnabled` | `true` | — | fullscreen-native-error |
| `game-observation.debug-hotkeys.enabled` | `DebugHotkeysEnabled` | `false` | `DebugHotkeysEnabled` @ 784 | debug-hotkeys |
| `handheld-ammo.counting-mode` | `HandheldAmmoCountingMode` | `1` | `handheldAmmoCountingMode` @ 584 | modern-reload |
| `health-regen.delay-ms` | `HealthRegenDelayMs` | `5000` | `healthRegenDelayMs` @ 164 | health-regen |
| `health-regen.kill-skip-delay.enabled` | `HealthRegenKillSkipDelayEnabled` | `false` | `healthRegenKillSkipDelayEnabled` @ 500 | health-regen |
| `health-regen.mode` | `HealthRegenMode` | `1` | `healthRegenMode` @ 160 | health-regen |
| `health-regen.segment-ms` | `HealthRegenSegmentMs` | `800` | `healthRegenSegmentMs` @ 168 | health-regen |
| `hold-reload-idle.enabled` | `HoldReloadIdle` | `true` | `inspectMode` @ 92 | hold-reload-idle |
| `hold-reload-idle.threshold-ms` | `InspectMs` | `350` | `inspectMs` @ 96 | hold-reload-idle |
| `hud-widescreen.mode` | `HudWidescreenMode` | `0` | `hudWidescreenMode` @ 660 | hud-widescreen |
| `infantry-swim.enabled` | `InfantrySwimEnabled` | `true` | `swimEnabled` @ 760 | infantry-swim |
| `infantry-swim.stamina-duration-seconds` | `SwimStaminaDurationSeconds` | `15` | `swimStaminaDurationSeconds` @ 764 | infantry-swim |
| `infantry-vault.enabled` | `InfantryVaultEnabled` | `true` | `vaultEnabled` @ 708 | infantry-vault |
| `infantry-vault.hand-dip-millidegrees` | `VaultHandDipMilliDegrees` | `6000` | `vaultHandDipMilliDegrees` @ 744 | infantry-vault |
| `infantry-vault.hand-lower-mm` | `VaultHandLowerMm` | `75` | `vaultHandLowerMm` @ 736 | infantry-vault |
| `infantry-vault.hand-raise-millidegrees` | `VaultHandRaiseMilliDegrees` | `18000` | `vaultHandRaiseMilliDegrees` @ 748 | infantry-vault |
| `infantry-vault.hand-retreat-mm` | `VaultHandRetreatMm` | `60` | `vaultHandRetreatMm` @ 740 | infantry-vault |
| `infantry-vault.hand-roll-millidegrees` | `VaultHandRollMilliDegrees` | `4000` | `vaultHandRollMilliDegrees` @ 752 | infantry-vault |
| `infantry-vault.hand-shift-mm` | `VaultHandShiftMm` | `45` | `vaultHandShiftMm` @ 732 | infantry-vault |
| `infantry-vault.landing-drop-mm` | `VaultLandingDropMm` | `420` | `vaultLandingDropMm` @ 728 | infantry-vault |
| `infantry-vault.landing-rise-mm` | `VaultLandingRiseMm` | `220` | `vaultLandingRiseMm` @ 724 | infantry-vault |
| `infantry-vault.max-height-mm` | `VaultMaxHeightMm` | `1700` | `vaultMaxHeightMm` @ 716 | infantry-vault |
| `infantry-vault.min-height-mm` | `VaultMinHeightMm` | `500` | `vaultMinHeightMm` @ 712 | infantry-vault |
| `infantry-vault.reach-mm` | `VaultReachMm` | `1020` | `vaultReachMm` @ 720 | infantry-vault |
| `input.aim.mode` | `AimMode` | `2` | `aimMode` @ 8 | hold-aim, hybrid-aim |
| `input.aim.threshold-ms` | `AimMs` | `180` | `aimMs` @ 12 | hold-aim, hybrid-aim |
| `input.crouch.mode` | `CrouchMode` | `1` | `crouchMode` @ 32 | toggle-crouch, hybrid-crouch |
| `input.crouch.threshold-ms` | `CrouchMs` | `180` | `crouchMs` @ 36 | toggle-crouch, hybrid-crouch |
| `input.sprint.mode` | `SprintMode` | `1` | `sprintMode` @ 16 | toggle-sprint, hybrid-sprint |
| `input.sprint.threshold-ms` | `SprintMs` | `180` | `sprintMs` @ 20 | toggle-sprint, hybrid-sprint |
| `jetpack.enabled` | `JetpackEnabled` | `false` | `jetpackEnabled` @ 176 | jetpack |
| `jetpack.fast-fall-acceleration` | `JetpackFastFallAccel` | `35` | `jetpackFastFallAccel` @ 200 | jetpack |
| `jetpack.fuel-ms` | `JetpackFuelMs` | `4000` | `jetpackFuelMs` @ 180 | jetpack |
| `jetpack.horizontal-speed` | `JetpackHorizontalSpeed` | `10` | `jetpackHorizontalSpeed` @ 192 | jetpack |
| `jetpack.recharge-delay-ms` | `JetpackRechargeDelayMs` | `2000` | `jetpackRechargeDelayMs` @ 212 | jetpack |
| `jetpack.recharge-ms` | `JetpackRechargeMs` | `2000` | `jetpackRechargeMs` @ 184 | jetpack |
| `jetpack.rise-percent` | `JetpackRisePercent` | `100` | `jetpackRisePercent` @ 188 | jetpack |
| `jetpack.turn-ms` | `JetpackTurnMs` | `220` | `jetpackTurnMs` @ 196 | jetpack |
| `jump-fire.enabled` | `JumpFireEnabled` | `true` | `jumpFireEnabled` @ 652 | jump-fire |
| `large-address.enabled` | `LargeAddressAware` | `true` | — | large-address |
| `lens-magnification-prototype.enabled` | `LensMagnificationPrototypeEnabled` | `true` | `LensMagnificationPrototypeEnabled` @ 464 | lens-magnification-prototype |
| `lens.ads-reticle-clip-enabled` | `LensAdsReticleClipEnabled` | `true` | `LensAdsReticleClipEnabled` @ 700 | lens-magnification-prototype |
| `lens.disable-mod-postprocess-zoom.enabled` | `LensDisableModPostProcessZoomEnabled` | `true` | `LensDisableModPostProcessZoomEnabled` @ 532 | lens-magnification-prototype |
| `lens.enemy-highlight-color` | `LensEnemyHighlightColor` | `16737294` | `LensEnemyHighlightColor` @ 756 | lens-magnification-prototype |
| `lens.final-magnification-coefficient-permille` | `LensFinalMagnificationCoefficientPermille` | `1100` | `LensFinalMagnificationCoefficientPermille` @ 544 | lens-magnification-prototype |
| `lens.fov-compensation-percent` | `LensFovCompensationPercent` | `100` | `LensFovCompensationPercent` @ 520 | lens-magnification-prototype |
| `lens.fov-coupling.enabled` | `LensFovCouplingEnabled` | `true` | `LensFovCouplingEnabled` @ 516 | lens-magnification-prototype |
| `lens.fov-transition-ms` | `LensFovTransitionMs` | `0` | `LensFovTransitionMs` @ 524 | lens-magnification-prototype |
| `lens.magnification-permille` | `LensMagnificationPermille` | `1500` | `LensMagnificationPermille` @ 480 | lens-magnification-prototype |
| `lens.mask-refresh-frames` | `LensMaskRefreshFrames` | `2` | `LensMaskRefreshFrames` @ 528 | lens-magnification-prototype |
| `lens.mask-resolution-mode` | `LensMaskResolutionMode` | `1` | `LensMaskResolutionMode` @ 536 | lens-magnification-prototype |
| `lens.maximum-component-extent-percent` | `LensMaximumComponentExtentPercent` | `80` | `LensMaximumComponentExtentPercent` @ 548 | lens-magnification-prototype |
| `lens.minimum-magnification-permille` | `LensMinimumMagnificationPermille` | `1600` | `LensMinimumMagnificationPermille` @ 484 | lens-magnification-prototype |
| `lens.preserve-details.enabled` | `LensPreserveDetailsEnabled` | `true` | `LensPreserveDetailsEnabled` @ 496 | lens-magnification-prototype |
| `lens.region-recognition-enabled` | `LensRegionRecognitionEnabled` | `true` | `LensRegionRecognitionEnabled` @ 696 | lens-magnification-prototype |
| `lens.region-scale-percent` | `LensRegionScalePercent` | `0` | `lensRegionScalePercent` @ 504 | lens-magnification-prototype |
| `lens.spatial-edge-transition-percent` | `LensSpatialEdgeTransitionPercent` | `25` | `LensSpatialEdgeTransitionPercent` @ 540 | lens-magnification-prototype |
| `lens.thermal-blackhot-contrast-percent` | `LensThermalBlackHotContrastPercent` | `100` | `LensThermalBlackHotContrastPercent` @ 800 | lens-magnification-prototype |
| `lens.thermal-blackhot-detail-percent` | `LensThermalBlackHotDetailPercent` | `35` | `LensThermalBlackHotDetailPercent` @ 808 | lens-magnification-prototype |
| `lens.thermal-blackhot-strength-percent` | `LensThermalBlackHotStrengthPercent` | `100` | `LensThermalBlackHotStrengthPercent` @ 804 | lens-magnification-prototype |
| `lens.thermal-contrast-percent` | `LensThermalContrastPercent` | `100` | `LensThermalContrastPercent` @ 684 | lens-magnification-prototype |
| `lens.thermal-detail-percent` | `LensThermalDetailPercent` | `35` | `LensThermalDetailPercent` @ 692 | lens-magnification-prototype |
| `lens.thermal-enemy-only` | `LensThermalEnemyOnly` | `true` | `LensThermalEnemyOnly` @ 768 | lens-magnification-prototype |
| `lens.thermal-palette` | `LensThermalPalette` | `2` | `LensThermalPalette` @ 680 | lens-magnification-prototype |
| `lens.thermal-strength-percent` | `LensThermalStrengthPercent` | `100` | `LensThermalStrengthPercent` @ 688 | lens-magnification-prototype |
| `lens.thermal-toggle-key` | `LensThermalToggleKey` | `84` | `LensThermalToggleKey` @ 812 | lens-magnification-prototype |
| `lens.thermal-whitehot-contrast-percent` | `LensThermalWhiteHotContrastPercent` | `100` | `LensThermalWhiteHotContrastPercent` @ 788 | lens-magnification-prototype |
| `lens.thermal-whitehot-detail-percent` | `LensThermalWhiteHotDetailPercent` | `35` | `LensThermalWhiteHotDetailPercent` @ 796 | lens-magnification-prototype |
| `lens.thermal-whitehot-strength-percent` | `LensThermalWhiteHotStrengthPercent` | `100` | `LensThermalWhiteHotStrengthPercent` @ 792 | lens-magnification-prototype |
| `mcx-chamber.enabled` | `McxChamberEnabled` | `true` | `mcxChamberEnabled` @ 556 | mcx-chamber |
| `melee-fast.draw-percent` | `MeleeDrawPercent` | `0` | `meleeDrawPercent` @ 120 | melee-fast |
| `melee-fast.enabled` | `MeleeFast` | `false` | `meleeFast` @ 112 | melee-fast |
| `melee-fast.recover-percent` | `MeleeRecoverPercent` | `0` | `meleeRecoverPercent` @ 124 | melee-fast |
| `melee-fast.return-percent` | `MeleeFastPercent` | `150` | `meleeFastPercent` @ 116 | melee-fast |
| `missing-texture-fallback.enabled` | `MissingTextureFallbackEnabled` | `true` | `MissingTextureFallbackEnabled` @ 460 | missing-texture-fallback |
| `modern-reload.enabled` | `ModernReload` | `true` | `modernReload` @ 100 | modern-reload |
| `modern-reload.fast-reuse-percent` | `FastReloadReusePercent` | `150` | `fastReloadReusePercent` @ 704 | modern-reload |
| `mouse-fix.mode` | `MouseFix` | `1` | `mouseFix` @ 24 | mouse-fix |
| `movement.infinite-sprint-stamina` | `InfiniteSprintStamina` | `true` | `infiniteSprintStamina` @ 776 | infinite-sprint-stamina |
| `movement.shared-impact-speed-mps` | `SlideImpactSpeedMps` | `20` | `slideImpactSpeedMps` @ 172 | slide, prone-dive |
| `movement.shared-trigger-speed-milli-mps` | `SharedTriggerSpeedMilliMps` | `5000` | `sharedTriggerSpeedMilliMps` @ 208 | slide, prone-dive |
| `movement.sprint-direction-mode` | `DirectionMode` | `2` | `omniSprint` @ 28 | diagonal-sprint, omni-sprint |
| `persistent-weapon-crosshair.enabled` | `PersistentWeaponCrosshairEnabled` | `true` | `persistentWeaponCrosshairEnabled` @ 656 | persistent-weapon-crosshair |
| `prone-dive.duration-ms` | `DiveDurationMs` | `900` | `diveDurationMs` @ 216 | prone-dive |
| `prone-dive.enabled` | `DiveEnabled` | `true` | `diveEnabled` @ 204 | prone-dive |
| `prone-dive.fov-percent` | `DiveFovPercent` | `30` | `diveFovPercent` @ 232 | prone-dive |
| `prone-dive.horizontal-cap-milli-mps` | `DiveMaxHorizontalSpeedMilliMps` | `36000` | `diveMaxHorizontalSpeedMilliMps` @ 228 | prone-dive |
| `prone-dive.speed-percent` | `DiveSpeedPercent` | `280` | `diveSpeedPercent` @ 220 | prone-dive |
| `prone-dive.vertical-speed-milli-mps` | `DiveVerticalSpeedMilliMps` | `5500` | `diveVerticalSpeedMilliMps` @ 224 | prone-dive |
| `prone-reload.enabled` | `ProneReload` | `true` | `proneReload` @ 48 | prone-reload |
| `quick-fast.draw-percent` | `QuickDrawPercent` | `0` | `quickDrawPercent` @ 84 | quick-fast |
| `quick-fast.enabled` | `QuickFast` | `true` | `quickFast` @ 76 | quick-fast |
| `quick-fast.recover-percent` | `QuickRecoverPercent` | `0` | `quickRecoverPercent` @ 88 | quick-fast |
| `quick-fast.return-percent` | `QuickFastPercent` | `150` | `quickFastPercent` @ 80 | quick-fast |
| `quick-grenade.enabled` | `QuickGrenade` | `true` | `quickGrenade` @ 60 | quick-grenade |
| `quick-grenade.threshold-ms` | `GrenadeMs` | `180` | `grenadeMs` @ 64 | quick-grenade |
| `quick-melee.enabled` | `QuickMelee` | `false` | `quickMelee` @ 68 | quick-melee |
| `radial-gestures.enabled` | `RadialGesturesEnabled` | `true` | `radialGestureEnabled` @ 344 | radial-gestures |
| `radial-gestures.enter-percent` | `RadialGestureEnterPercent` | `20` | `radialGestureEnterPercent` @ 364 | radial-gestures |
| `radial-gestures.exit-percent` | `RadialGestureExitPercent` | `30` | `radialGestureExitPercent` @ 348 | radial-gestures |
| `radial-gestures.offset-x-mm` | `RadialGestureOffsetXMm` | `0` | `radialGestureOffsetXMm` @ 352 | radial-gestures |
| `radial-gestures.offset-y-mm` | `RadialGestureOffsetYMm` | `0` | `radialGestureOffsetYMm` @ 356 | radial-gestures |
| `radial-gestures.offset-z-mm` | `RadialGestureOffsetZMm` | `0` | `radialGestureOffsetZMm` @ 360 | radial-gestures |
| `real-equipment-drop.enabled` | `RealEquipmentDropEnabled` | `true` | `realEquipmentDropEnabled` @ 236 | real-equipment-drop |
| `real-equipment-drop.mass-milli` | `RealEquipmentDropMassMilli` | `10000` | `realEquipmentDropMassMilli` @ 284 | real-equipment-drop |
| `real-equipment-drop.natural-motion-enabled` | `RealEquipmentDropMotionEnabled` | `true` | `realEquipmentDropMotionEnabled` @ 300 | real-equipment-drop |
| `real-equipment-drop.physics-duration-ms` | `RealEquipmentDropPhysicsDurationMs` | `2500` | `realEquipmentDropPhysicsDurationMs` @ 240 | real-equipment-drop |
| `real-equipment-drop.side-velocity-milli` | `RealEquipmentDropSideMilli` | `1500` | `realEquipmentDropSideMilli` @ 292 | real-equipment-drop |
| `real-equipment-drop.spin-gain-milli` | `RealEquipmentDropSpinGainMilli` | `6000` | `realEquipmentDropSpinGainMilli` @ 296 | real-equipment-drop |
| `real-equipment-drop.total-duration-ms` | `RealEquipmentDropModelDurationMs` | `20000` | `realEquipmentDropModelDurationMs` @ 244 | real-equipment-drop |
| `real-equipment-drop.up-velocity-milli` | `RealEquipmentDropUpMilli` | `3500` | `realEquipmentDropUpMilli` @ 288 | real-equipment-drop |
| `slide.camera-height-percent` | `SlideCameraHeightPercent` | `30` | `slideCameraHeightPercent` @ 156 | slide |
| `slide.duration-ms` | `SlideDurationMs` | `1200` | `slideDurationMs` @ 144 | slide |
| `slide.enabled` | `SlideEnabled` | `true` | `slideEnabled` @ 140 | slide |
| `slide.fov-percent` | `SlideFovPercent` | `30` | `slideFovPercent` @ 152 | slide |
| `slide.speed-percent` | `SlideSpeedPercent` | `220` | `slideSpeedPercent` @ 148 | slide |
| `smoke.enabled` | `SmokeEnabled` | `false` | — | smoke |
| `smoke.end-lead-ms` | `SmokeEndLeadMs` | `1000` | — | smoke |
| `smoke.mesh-radius-meters` | `SmokeMeshRadiusMeters` | `200` | — | smoke |
| `smoke.min-axis-mm` | `SmokeMinAxisMm` | `3000` | — | smoke |
| `smoke.min-lifetime-ms` | `SmokeMinLifetimeMs` | `4000` | — | smoke |
| `smoke.start-delay-ms` | `SmokeStartDelayMs` | `1000` | — | smoke |
| `smoke.target-mod` | `SmokeTargetMod` | `"bf2"` | — | smoke |
| `smoke.user-names` | `SmokeUserNames` | `""` | — | smoke |
| `sprint-fire.enabled` | `SprintFireEnabled` | `true` | `sprintFireEnabled` @ 648 | sprint-fire |
| `two-weapon.enabled` | `TwoWeapon` | `false` | `twoWeapon` @ 56 | two-weapon |
| `vehicle-ai-spawn.enabled` | `VehicleAiSpawn` | `true` | `vehicleAiSpawn` @ 108 | vehicle-ai-spawn |
| `weapon-multi-zoom.enabled` | `WeaponMultiZoomEnabled` | `true` | `WeaponMultiZoomEnabled` @ 816 | weapon-multi-zoom |
| `weapon-multi-zoom.key` | `WeaponMultiZoomKey` | `86` | `WeaponMultiZoomKey` @ 820 | weapon-multi-zoom |
| `weapon-multi-zoom.wheel-discard-excess` | `WeaponMultiZoomWheelDiscardExcess` | `true` | `WeaponMultiZoomWheelDiscardExcess` @ 828 | weapon-multi-zoom |
| `weapon-multi-zoom.wheel-step-wait-ms` | `WeaponMultiZoomWheelStepWaitMs` | `300` | `WeaponMultiZoomWheelStepWaitMs` @ 832 | weapon-multi-zoom |
| `weapon-multi-zoom.wheel-threshold` | `WeaponMultiZoomWheelThreshold` | `2` | `WeaponMultiZoomWheelThreshold` @ 824 | weapon-multi-zoom |
| `weapon-unlock.enabled` | `WeaponUnlock` | `true` | — | weapon-unlock |

由 [generate_settings_map.py](../../build-tools/generate_settings_map.py) 生成。修改注册表后更新投影，再运行该脚本。传入 `--check` 只核对，不写入。
