# BF2OE · Battlefield 2 Original Engine Enhancer

Developed by **[CrazyDaifu](https://github.com/CrazyDaifu)** and **ChatGPT**.

[Download EXE and source](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [简体中文](README.md) · [Player guide](docs/user/guide.en.md) · [Changelog](CHANGELOG.md)

BF2OE is a Windows configuration tool for **Battlefield 2 1.5 B420 x86 single-player**. It supports first-person animation and aiming changes, movement, scopes, widescreen HUD adjustments, bots, kits and audio. For the bilingual interface and localization reference project, use [R168 English & Chinese](https://github.com/CrazyDaifu/BF2OE/releases/tag/R168). It defaults to English. Regular development is in Chinese and does not require translations.

## Downloads

Each release has two assets. Players download the Windows EXE. Developers download the complete project ZIP. Both SHA-256 hashes are in the release notes.

**Developers** · Choose `_Source.zip` (`_Standalone_Hotfix.zip` for R168) under [Releases](https://github.com/CrazyDaifu/BF2OE/releases/latest) or clone main. Run [SETUP_AND_BUILD.cmd](HOTFIX.md) with the Windows C++ toolchain. No BF2 installation, system Python or extra downloads are needed to build. See [third-party notices](THIRD_PARTY_NOTICES.md).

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
