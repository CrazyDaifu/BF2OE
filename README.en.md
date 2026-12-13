# BF2OE · Battlefield 2 Original Engine Enhancer

[Download EXE and source](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [简体中文](README.md) · [Player guide](docs/user/guide.en.md) · [Changelog](CHANGELOG.md)

BF2OE is a Windows configuration tool for **Battlefield 2 1.5 B420 x86 single-player**. It supports first-person animation and aiming changes, movement, scopes, widescreen HUD adjustments, bots, kits and audio. The interface defaults to English. Use the language button at the top to switch to Chinese.

## Downloads

Under Release assets, download **BF2OE_R168.exe** for Windows and select your game installation.

**Developers** · Use [SETUP_AND_BUILD.cmd](HOTFIX.md) in this complete project. Only for the original R168 tag or old source archive, extract [BuildInputs.zip](https://github.com/CrazyDaifu/BF2OE/releases/download/R168/BF2OE_R168_BuildInputs.zip) next to `BUILD.cmd`. See [toolchain and game input instructions](docs/github-development/build-and-recovery.md) and [third-party notices](THIRD_PARTY_NOTICES.md).

Run these offline checks in a Git clone without installing the game:

```console
python -X utf8 -B build-tools/check_development.py source
python -X utf8 -B build-tools/check_development.py ai
```

See the [player guide](docs/user/guide.en.md) before applying changes.

## Where to look

| UI section | Options |
| --- | --- |
| 武器动作 | Aim behavior, reloads and alternate sights |
| 移动与操控 | Sliding, diving, vaulting and swimming |
| HUD 与镜片 | Scope magnification, effects and optional widescreen correction |
| AI增强 | Bot behavior, CPU scheduling and optional asynchronous pathfinding |
| 兵种与装备 · 资源与环境 | Kit customization, audio and game Python selection |
| 安装与恢复 | Re-read the installation or restore the original executable |

For a reproducible issue, include the R number, mod version, map, relevant options and the shortest sequence that triggers it. Remove personal paths and identifiers from attachments. See [private reporting](SECURITY.md) for sensitive issues.

## Development

**[AI handoff, ZIP changes, forks and pull requests](GITHUB.md#english-quick-route)**

Clone the repository for ongoing work. GitHub's automatic source downloads reflect the tag. The main branch can contain later development changes. Start with [the source map](START_HERE.md), [current configuration](docs/github-development/current-state.md) and [contribution guide](CONTRIBUTING.md). Most technical documentation is in Chinese.
