animationSystem.cameraSpring.use 1
animationSystem.cameraSpring.amplitude 0.03/0.02/0.03
animationSystem.cameraSpring.zoomDamping 2/3/4
animationSystem.cameraSpring.stiffness 10/10/10
animationSystem.cameraSpring.move 2/2/2
animationSystem.cameraSpring.look 1/1
animationSystem.cameraSpring.fire 0/0/20

rem *** Animations ***
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_changeFirerate.baf
animationManager.looping 0
animationManager.length 7
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_deploy_1.7s.baf
animationManager.looping 0
animationManager.length 1.7
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_fire.baf
animationManager.looping 0
animationManager.noiceFreq 3
animationManager.noiceAmplitude 0.002
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74_reload_2.7s.baf
animationManager.looping 0
animationManager.length 2.7
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_run.baf
animationManager.length 0.666667
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_run_prone.baf
animationManager.length 0.8
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74_sprint.baf
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_stand.baf
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_toprone.baf
animationManager.length 1
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_toprone_rev.baf
animationManager.length 1.2
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_tozoom1.baf
animationManager.length 0.15
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_tozoom.baf
animationManager.length 0.15
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_fire.baf
animationManager.looping 0
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_run.baf
animationManager.length 1.79167
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_stand.baf
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_zhuanghuang.baf
animationManager.looping 0
animationManager.looping 0
animationManager.length 0.15
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_run1.baf
animationManager.length 1.79167
animationSystem.createAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_stand1.baf

rem *** Bundles ***
animationSystem.createBundle changeFirerate
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.35
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_changeFirerate.baf

animationSystem.createBundle deploy
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.35
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_deploy_1.7s.baf

animationSystem.createBundle fire
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.001
animationBundle.fadeOutTime 0.05
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_fire.baf

animationSystem.createBundle reload
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.35
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74_reload_2.7s.baf

animationSystem.createBundle run
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_run.baf

animationSystem.createBundle run_prone
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_run_prone.baf

animationSystem.createBundle sprint
animationBundle.fadeInTime 0.9
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74_sprint.baf

animationSystem.createBundle still
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_stand.baf

animationSystem.createBundle still_prone
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_stand.baf

animationSystem.createBundle toProne
animationBundle.isLooping 0
animationBundle.fadeInTime 0.001
animationBundle.fadeOutTime 0.3
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_toprone.baf
animationBundle.addEvent effect:8

animationSystem.createBundle toProneReverse
animationBundle.isLooping 0
animationBundle.fadeInTime 0.001
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_toprone_rev.baf
animationBundle.addEvent effect:9

animationSystem.createBundle zoom_changeFirerate
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.35
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_changeFirerate.baf

animationSystem.createBundle zoom_fire
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.001
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_fire.baf

animationSystem.createBundle zoom_run
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_run1.baf

animationSystem.createBundle zoom_still
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_stand1.baf

animationSystem.createBundle ac_aim_enter_side
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_tozoom1.baf


animationSystem.createBundle zoom_normal_changeFirerate
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0.35
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_changeFirerate.baf

animationSystem.createBundle zoom_normal_fire
animationBundle.isLooping 0
animationBundle.abruptPlayback 1
animationBundle.fadeInTime 0.001
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_fire.baf

animationSystem.createBundle zoom_normal_run
animationBundle.fadeOutTime 0.2
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_run.baf

animationSystem.createBundle zoom_normal_still
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_stand.baf

animationSystem.createBundle ac_aim_enter_normal
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74n_tozoom.baf

animationSystem.createBundle ac_aim_transition
animationBundle.isLooping 0
animationBundle.fadeInTime 0
animationBundle.fadeOutTime 0
animationBundle.addAnimation Objects/Weapons/Handheld/usrif_mk47/Animations/1p/1p_ak74maimpoint_zoom_zhuanghuang.baf

rem *** Triggers ***
animationSystem.createTrigger Trigger zoom_still
animationTrigger.addBundle zoom_still

animationSystem.createTrigger MovementTrigger zoom_move
animationTrigger.addBundle zoom_run
animationTrigger.valueHolder 1p_zoom_move

animationSystem.createTrigger MessageTrigger zoom_fire
animationTrigger.addBundle zoom_fire
animationTrigger.message 1

animationSystem.createTrigger MessageTrigger zoom_changeFirerate
animationTrigger.addBundle zoom_changeFirerate
animationTrigger.message 8

animationSystem.createTrigger Trigger zoom_side
animationTrigger.addChild zoom_still
animationTrigger.addChild zoom_move
animationTrigger.addChild zoom_fire
animationTrigger.addChild zoom_changeFirerate

animationSystem.createTrigger Trigger zoom_normal_still
animationTrigger.addBundle zoom_normal_still

animationSystem.createTrigger MovementTrigger zoom_normal_move
animationTrigger.addBundle zoom_normal_run
animationTrigger.valueHolder 1p_zoom_move

animationSystem.createTrigger MessageTrigger zoom_normal_fire
animationTrigger.addBundle zoom_normal_fire
animationTrigger.message 1

animationSystem.createTrigger MessageTrigger zoom_normal_changeFirerate
animationTrigger.addBundle zoom_normal_changeFirerate
animationTrigger.message 8

animationSystem.createTrigger Trigger zoom_normal
animationTrigger.addChild zoom_normal_still
animationTrigger.addChild zoom_normal_move
animationTrigger.addChild zoom_normal_fire
animationTrigger.addChild zoom_normal_changeFirerate

animationSystem.createTrigger SwitchMessageTrigger ac_aim_mode
animationTrigger.addChild zoom_side
animationTrigger.addChild zoom_normal
animationTrigger.addBundle ac_aim_transition
animationTrigger.message 16

animationSystem.createTrigger RandomTrigger rnd_idle

animationSystem.createTrigger IdleTrigger idle
animationTrigger.addChild rnd_idle
animationTrigger.idleTime 5/15

animationSystem.createTrigger Trigger still_stand_t
animationTrigger.addChild idle
animationTrigger.addBundle still

animationSystem.createTrigger Trigger still_crouch_t
animationTrigger.addChild idle
animationTrigger.addBundle still

animationSystem.createTrigger Trigger still_prone_t
animationTrigger.addChild idle
animationTrigger.addBundle still_prone

animationSystem.createTrigger PoseTrigger still
animationTrigger.addChild still_stand_t
animationTrigger.addChild still_crouch_t
animationTrigger.addChild still_prone_t
animationTrigger.addChild still_prone_t

animationSystem.createTrigger MovementTrigger move_stand_t
animationTrigger.addBundle run
animationTrigger.valueHolder 1p_move

animationSystem.createTrigger MovementTrigger move_crouch_t
animationTrigger.addBundle run
animationTrigger.valueHolder 1p_move

animationSystem.createTrigger MovementTrigger move_prone_t
animationTrigger.addBundle run_prone
animationTrigger.valueHolder 1p_move

animationSystem.createTrigger PoseTrigger move
animationTrigger.addChild move_stand_t
animationTrigger.addChild move_crouch_t
animationTrigger.addChild move_prone_t
animationTrigger.addChild move_prone_t

animationSystem.createTrigger MovementTrigger sprint
animationTrigger.addBundle sprint
animationTrigger.valueHolder 1p_sprint

animationSystem.createTrigger MessageTrigger fire
animationTrigger.addBundle fire
animationTrigger.message 1

animationSystem.createTrigger MessageTrigger changeFirerate
animationTrigger.addBundle changeFirerate
animationTrigger.message 8

animationSystem.createTrigger MessageTrigger reload
animationTrigger.addBundle reload
animationTrigger.message 2

animationSystem.createTrigger Trigger normal
animationTrigger.addChild still
animationTrigger.addChild move
animationTrigger.addChild sprint
animationTrigger.addChild fire
animationTrigger.addChild changeFirerate
animationTrigger.addChild reload

animationSystem.createTrigger SwitchMessageTrigger root
animationTrigger.addChild ac_aim_mode
animationTrigger.addChild normal
animationTrigger.addBundle ac_aim_enter_normal
animationTrigger.message 4

animationSystem.createTrigger Trigger startup
animationTrigger.addBundle deploy

animationSystem.createTrigger Trigger fromProne_zoom
animationTrigger.addBundle zoom_still

animationSystem.createTrigger Trigger fromProne_normal
animationTrigger.addBundle toProneReverse

animationSystem.createTrigger SwitchMessageTrigger fromProne
animationTrigger.addChild fromProne_zoom
animationTrigger.addChild fromProne_normal
animationTrigger.message 4

animationSystem.createTrigger Trigger stillToProne_zoom
animationTrigger.addBundle zoom_still

animationSystem.createTrigger Trigger stillToProne_normal
animationTrigger.addBundle toProne

animationSystem.createTrigger SwitchMessageTrigger stillToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger forwardToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger backwardToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger leftToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger SwitchMessageTrigger rightToProne
animationTrigger.addChild stillToProne_zoom
animationTrigger.addChild stillToProne_normal
animationTrigger.message 4

animationSystem.createTrigger Trigger specialMoves
animationTrigger.addChild fromProne
animationTrigger.addChild stillToProne
animationTrigger.addChild forwardToProne
animationTrigger.addChild backwardToProne
animationTrigger.addChild leftToProne
animationTrigger.addChild rightToProne

animationSystem.createTrigger Trigger completeTree
animationTrigger.addChild root
animationTrigger.addChild startup
animationTrigger.addChild specialMoves

