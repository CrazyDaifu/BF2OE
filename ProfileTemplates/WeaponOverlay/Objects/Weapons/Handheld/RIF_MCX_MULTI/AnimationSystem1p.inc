animationSystem.cameraSpring.use 1
animationSystem.cameraSpring.amplitude 0.03/0.02/0.03
animationSystem.cameraSpring.zoomDamping 3/3/4
animationSystem.cameraSpring.stiffness 60/60/60
animationSystem.cameraSpring.move 2/2/2
animationSystem.cameraSpring.look 1/1
animationSystem.cameraSpring.fire 0/0/50

rem *** Animations ***
rem R1 SCAR-derived common HIP draw; no optical operation
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf
animationManager.length 0.85
animationManager.looping 0


rem RELOAD R0 ordinary branch candidates, native timing owned by A
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_tactical.baf
animationManager.length 1.65
animationManager.looping 0

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_fast.baf
animationManager.length .98
animationManager.looping 0


rem COMMON DEPLOY D0: no mirror operation, same HIP mechanical draw

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf
animationManager.looping 0
animationManager.noiceFreq 3
animationManager.noiceAmplitude 0.002
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_reload_base.baf
animationManager.looping 0
animationManager.length 3.5
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf
animationManager.length 1.2
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf
animationManager.length 0.7
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf
animationManager.looping 0
animationManager.length 0.15
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_fire.baf
animationManager.looping 0
animationManager.length 0.208333
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf
animationManager.length 1.79167
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand.baf

rem *** Bundles ***

animationSystem.createBundle deploy
animationBundle.isLooping 0
animationBundle.fadeInTime 0.001
animationBundle.fadeOutTime 0.3
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf

animationSystem.createBundle fire
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.001
animationBundle.fadeOutTime 0.1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf



animationSystem.createBundle reload
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.4
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_reload_base.baf

animationSystem.createBundle run
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf

animationSystem.createBundle sprint
animationBundle.fadeInTime 0.22
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf

animationSystem.createBundle still
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf

animationSystem.createBundle zoom_fire
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.001
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_fire.baf

animationSystem.createBundle zoom_run
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createBundle zoom_still
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand.baf

animationSystem.createBundle zoomTransition
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.03
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf



rem MCX named resources: no new message bits; native M3 capability remains unsupported.
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand_alt.baf
animationManager.length 2.12500000
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_alt.baf
animationManager.length 2.12500000
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_hip_to_alt.baf
animationManager.length 0.65000000
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_hip_to_base.baf
animationManager.length 0.65000000
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_ads_to_alt.baf
animationManager.length 0.65000000
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_ads_to_base.baf
animationManager.length 0.65000000
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf
animationManager.length 0.15
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf
animationManager.length 0.30000000
animationManager.looping 0
animationSystem.createBundle ac_variant_hip_base
animationBundle.isLooping 1
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf

animationSystem.createBundle ac_variant_ads_base
animationBundle.isLooping 1
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand.baf




animationSystem.createBundle ac_MCXSEOFF_deploy_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .20
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf


animationSystem.createBundle ac_CQ300_reload_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.25
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_reload_base.baf

animationSystem.createBundle ac_CQ300_run_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf

animationSystem.createBundle ac_CQ300_sprint_base
animationBundle.fadeInTime 0.22
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf

animationSystem.createBundle ac_CQ300_stand_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf



animationSystem.createBundle ac_MCXSE_zoom_run_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createBundle ac_MCXSE_zoom_stand_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand.baf

animationSystem.createBundle ac_variant_hip_alt
animationBundle.isLooping 1
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand_alt.baf

animationSystem.createBundle ac_variant_ads_alt
animationBundle.isLooping 1
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_alt.baf




animationSystem.createBundle ac_MCXSEOFF_deploy_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .20
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf

animationSystem.createBundle ac_CQ300_fire_alt
animationBundle.abruptPlayback 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf

animationSystem.createBundle ac_CQ300_reload_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.25
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_reload_base.baf

animationSystem.createBundle ac_CQ300_run_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf

animationSystem.createBundle ac_CQ300_sprint_alt
animationBundle.fadeInTime 0.22
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf

animationSystem.createBundle ac_CQ300_stand_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand_alt.baf

animationSystem.createBundle ac_MCXSE_tozoom_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.03
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf

animationSystem.createBundle ac_MCXSE_zoom_fire_alt
animationBundle.abruptPlayback 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_fire.baf

animationSystem.createBundle ac_MCXSE_zoom_run_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createBundle ac_MCXSE_zoom_stand_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_alt.baf

animationSystem.createBundle ac_variant_hip_to_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_hip_to_alt.baf

animationSystem.createBundle ac_variant_hip_to_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_hip_to_base.baf

animationSystem.createBundle ac_variant_ads_to_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_ads_to_alt.baf

animationSystem.createBundle ac_variant_ads_to_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_variant_ads_to_base.baf

animationSystem.createBundle ac_MCXSE_zoom_stand_side
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_side_alt.baf

animationSystem.createBundle ac_MCXSE_zoom_run_side
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createBundle ac_MCXSE_zoom_fire_side
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.025
animationBundle.fadeOutTime 0.06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf




animationSystem.createBundle ac_enter_side_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf

animationSystem.createBundle ac_normal_to_side_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf

animationSystem.createBundle ac_side_to_normal_base
animationBundle.playBackward 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.18
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf


animationSystem.createBundle ac_enter_side_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf

animationSystem.createBundle ac_normal_to_side_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf

animationSystem.createBundle ac_side_to_normal_alt
animationBundle.playBackward 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.18
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf


animationSystem.createBundle ac_aim_enter_normal
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.03
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf

animationSystem.createBundle ac_aim_enter_side
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf

animationSystem.createBundle ac_aim_transition
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_normal_to_side.baf

animationSystem.createTrigger Trigger zoom_side_still
animationTrigger.addBundle ac_MCXSE_zoom_stand_side

animationSystem.createTrigger MovementTrigger zoom_side_move
animationTrigger.addBundle ac_MCXSE_zoom_run_side
animationTrigger.valueHolder 1p_zoom_move

animationSystem.createTrigger MessageTrigger zoom_side_fire
animationTrigger.addBundle ac_MCXSE_zoom_fire_side
animationTrigger.message 1

animationSystem.createTrigger Trigger zoom_side
animationTrigger.addChild zoom_side_still
animationTrigger.addChild zoom_side_move
animationTrigger.addChild zoom_side_fire


rem R5: side presentation preserves actual primary attachment variant.

animationSystem.createBundle ac_MCXSEOFF_deploy_side_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .20
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf

animationSystem.createBundle ac_CQ300_fire_side_base
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf




animationSystem.createBundle ac_CQ300_run_side_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf

animationSystem.createBundle ac_CQ300_sprint_side_base
animationBundle.fadeInTime 0.22
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf

animationSystem.createBundle ac_CQ300_stand_side_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf

animationSystem.createBundle ac_MCXSE_zoom_fire_side_base
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.025
animationBundle.fadeOutTime 0.06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf

animationSystem.createBundle ac_MCXSE_zoom_run_side_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createBundle ac_MCXSE_zoom_stand_side_base
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_side_alt.baf

animationSystem.createBundle ac_MCXSE_tozoom_side_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf


animationSystem.createBundle ac_MCXSEOFF_deploy_side_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .20
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_deploy.baf

animationSystem.createBundle ac_CQ300_fire_side_alt
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf




animationSystem.createBundle ac_CQ300_run_side_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_run.baf

animationSystem.createBundle ac_CQ300_sprint_side_alt
animationBundle.fadeInTime 0.22
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_sprint.baf

animationSystem.createBundle ac_CQ300_stand_side_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_stand.baf

animationSystem.createBundle ac_MCXSE_zoom_fire_side_alt
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.025
animationBundle.fadeOutTime 0.06
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_CQ300_fire.baf

animationSystem.createBundle ac_MCXSE_zoom_run_side_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_run.baf

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_side_alt.baf
animationManager.length 2.12500000
animationManager.looping 1
animationSystem.createBundle ac_MCXSE_zoom_stand_side_alt
animationBundle.fadeInTime 0.2
animationBundle.fadeOutTime 0.2
animationBundle.isLooping 1
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_zoom_stand_side_alt.baf

animationSystem.createBundle ac_MCXSE_tozoom_side_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf



rem R7 nonempty quick reload bundles: registered only, native branch not connected.
animationSystem.createBundle ac_CQ300_reload_fast_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0.1
animationBundle.fadeOutTime 0.15
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_tactical.baf


animationSystem.createBundle ac_CQ300_reload_fast_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0.1
animationBundle.fadeOutTime 0.15
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_tactical.baf



rem SIDE equal visual-duration proposal only, A must bind native gate and symmetricFOV
animationSystem.createBundle ac_MCX_balanced_enter_side_base
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .001
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf


animationSystem.createBundle ac_MCX_balanced_enter_side_alt
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .001
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_enter_side.baf



rem SIDE HIP mechanical fire with stableSIDE camera/root, A gated admission



rem *** Triggers ***
animationSystem.createTrigger Trigger zoom_still
animationTrigger.addBundle zoom_still

animationSystem.createTrigger MovementTrigger zoom_move
animationTrigger.addBundle zoom_run
animationTrigger.valueHolder 1p_zoom_move

animationSystem.createTrigger MessageTrigger zoom_fire
animationTrigger.addBundle zoom_fire
animationTrigger.message 1

animationSystem.createTrigger Trigger zoom
animationTrigger.addChild zoom_still
animationTrigger.addChild zoom_move
animationTrigger.addChild zoom_fire

animationSystem.createTrigger Trigger still
animationTrigger.addBundle still

animationSystem.createTrigger MovementTrigger move
animationTrigger.addBundle run
animationTrigger.valueHolder 1p_move

animationSystem.createTrigger MovementTrigger sprint
animationTrigger.addBundle sprint
animationTrigger.valueHolder 1p_sprint

animationSystem.createTrigger MessageTrigger fire
animationTrigger.addBundle fire
animationTrigger.message 1

animationSystem.createTrigger MessageTrigger reload
animationTrigger.addBundle reload
animationTrigger.message 2

animationSystem.createTrigger Trigger normal
animationTrigger.addChild still
animationTrigger.addChild move
animationTrigger.addChild sprint
animationTrigger.addChild fire
animationTrigger.addChild reload

animationSystem.createTrigger SwitchMessageTrigger ac_aim_mode
animationTrigger.addChild zoom_side
animationTrigger.addChild zoom
animationTrigger.addBundle ac_aim_transition
animationTrigger.message 16

animationSystem.createTrigger SwitchMessageTrigger root
animationTrigger.addChild ac_aim_mode
animationTrigger.addChild normal
animationTrigger.addBundle ac_aim_enter_normal
animationTrigger.message 4

rem MCX first-person prone transitions. Native specialMoves dispatch owns playback.
animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_sprint_toprone.baf
animationManager.length 1.7
animationManager.looping 0
animationSystem.createBundle mcx_sprint_toprone
animationBundle.isLooping 0
animationBundle.fadeInTime 0.06
animationBundle.fadeOutTime 0.3
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_sprint_toprone.baf

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_toprone.baf
animationManager.length 1.1
animationManager.looping 0
animationSystem.createBundle mcx_toprone
animationBundle.isLooping 0
animationBundle.fadeInTime 0.06
animationBundle.fadeOutTime 0.3
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_toprone.baf

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_toprone_rev.baf
animationManager.length 1.2
animationManager.looping 0
animationSystem.createBundle mcx_toprone_rev
animationBundle.isLooping 0
animationBundle.fadeInTime 0.06
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_toprone_rev.baf

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_zoom_toprone.baf
animationManager.length 0.7
animationManager.looping 0
animationSystem.createBundle mcx_zoom_toprone
animationBundle.isLooping 0
animationBundle.fadeInTime 0.12
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_zoom_toprone.baf

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_zoom_toprone_rev.baf
animationManager.length 1.2
animationManager.looping 0
animationSystem.createBundle mcx_zoom_toprone_rev
animationBundle.isLooping 0
animationBundle.fadeInTime 0.12
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_zoom_toprone_rev.baf

animationSystem.createTrigger Trigger fromProne_zoom
animationTrigger.addBundle mcx_zoom_toprone_rev

animationSystem.createTrigger Trigger fromProne_normal
animationTrigger.addBundle mcx_toprone_rev

animationSystem.createTrigger Trigger stillToProne_zoom
animationTrigger.addBundle mcx_zoom_toprone

animationSystem.createTrigger Trigger stillToProne_normal
animationTrigger.addBundle mcx_toprone

animationSystem.createTrigger Trigger sprintToProne
animationTrigger.addBundle mcx_sprint_toprone

animationSystem.createTrigger SwitchMessageTrigger fromProne
animationTrigger.addChild fromProne_zoom
animationTrigger.addChild fromProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger stillToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger forwardToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild sprintToProne
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger backwardToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild sprintToProne
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger leftToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild sprintToProne
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger rightToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild sprintToProne
animationTrigger.message 4

animationSystem.createTrigger Trigger specialMoves
animationTrigger.addChild fromProne
animationTrigger.addChild stillToProne
animationTrigger.addChild forwardToProne
animationTrigger.addChild backwardToProne
animationTrigger.addChild leftToProne
animationTrigger.addChild rightToProne

animationSystem.createTrigger Trigger startup
animationTrigger.addBundle deploy

animationSystem.createTrigger Trigger completeTree
animationTrigger.addChild root
animationTrigger.addChild startup
animationTrigger.addChild specialMoves


rem Tactical R3 profiles only; original resources retained
animationSystem.createBundle ac_MCX_reload_tactical_double_base
animationBundle.isLooping 0
animationBundle.fadeInTime .08
animationBundle.fadeOutTime .15
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_fast.baf

animationSystem.createBundle ac_MCX_reload_tactical_double_alt
animationBundle.isLooping 0
animationBundle.fadeInTime .08
animationBundle.fadeOutTime .15
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_reload_fast.baf

rem Existing wrapper registrations must change length2.0 to1.2 individually; do not duplicate createAnimation.



rem MAIN exit forward: exact reverse existing entering tracks, keep entry unchanged
animationSystem.createBundle ac_MCX_exit_main_base
animationBundle.playBackward 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .10
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf

animationSystem.createBundle ac_MCX_exit_main_alt
animationBundle.playBackward 1
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime .10
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCXSE_tozoom.baf



rem optionalU7 one-animation single-bundle standalone triggers; never attachroot/startup

animationSystem.createAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_weapon_deploy_first_u7.baf
animationManager.length 1.3
animationManager.looping 0
animationSystem.createBundle ac_MCX_weapon_deploy_first_u7
animationBundle.isLooping 0
animationBundle.fadeInTime .06
animationBundle.fadeOutTime .001
animationBundle.addAnimation Objects/Weapons/Handheld/RIF_MCX_MULTI/Animations/1p/1p_MCX_weapon_deploy_first_u7.baf
animationSystem.createTrigger Trigger ac_weapon_deploy_first
animationTrigger.addBundle ac_MCX_weapon_deploy_first_u7

