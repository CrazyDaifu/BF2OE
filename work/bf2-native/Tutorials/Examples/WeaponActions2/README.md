# 当前武器动作配置

- `MCX_weapon.ini` 与 MCX 配套资源一致。
- `weapon-template.ini` 保留全部栏目，值均留空。

配置用 UTF-8 保存，文件名与武器的 `.tweak` 同名，放在该武器的 `BF2OE` 子目录。改完重启游戏。

从 `work/bf2-native` 运行 `python Tutorials/Source/build_weapon_actions_manual.py` 重新生成。加上 `--check` 只检查一致性。
