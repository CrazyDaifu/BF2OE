# 历史迁移记录

这里保存 5.2.0 源码基线 `dfc8ce4` 中的旧迁移工具、清单、测试和注册表测试片段。原工具从 R9 等历史状态迁移动作图，只接受清单列出的中间版本。当前 MCX 和 R24 容器均已超出其输入范围。文件按资料保留，原路径相对当时的 build-tools，不能用于恢复当前输入。

当前使用 [原版导入](../../prepare_inputs.py)、[R24 验证](../../verify_resource_pack.py) 和 [注册表测试](../../../tests-495/test_weapon_profile_registration.py)。历史迁移需要相应版本的源码和素材。
