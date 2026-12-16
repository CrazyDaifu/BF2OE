# BF2OE · Battlefield 2 Original Engine Enhancer

**[Download the latest release](https://github.com/CrazyDaifu/BF2OE/releases/latest)** · [简体中文](README.md) · [Install and restore](docs/user/guide.en.md) · [Mod setup](docs/modding.md#english) · [Build](docs/BUILD.md#english) · [Changelog](CHANGELOG.md)

BF2OE lets you tune movement, optics, kits and bots in Battlefield 2 single-player. Try magnifying just the view inside a sight, changing how your character vaults, or adjusting how smoke affects bots. Results depend on your mod and its rendering setup.

**Windows · Battlefield 2 1.5 B420 x86 · Single-player**. The app starts in Chinese. Select **English** at the upper right. It remembers your choice.

## Which file do I need?

| Goal | Choose one file from [Releases](https://github.com/CrazyDaifu/BF2OE/releases/latest) |
| --- | --- |
| Play or change settings | **The EXE**. You need an installed copy of BF2. |
| Edit or build the project | **The `_Source.zip` kit**. It includes Python and project dependencies. You need the [Windows build tools](docs/BUILD.md#english). Building requires no game installation. |

The release notes list both SHA-256 hashes. The *Source code* links at the bottom are automatic tag snapshots.

![In-game optics showing enemy highlighting on the left and thermal imaging on the right](docs/images/optics.png)

*Examples from modded gameplay. Both effects require compatible optics and settings.* [See loadouts and diving](docs/screenshots.md)

## First run

1. Check that a single-player map loads, then close the game. Applying changes replaces `BF2.exe` and companion files. **BF2OE keeps no backup.** Copy any customized installation you want to preserve.
2. Run the EXE, choose **English** and check the full game path at the top. If you have several installations, select the intended one.
3. Try one group of settings first. Review pending changes, including defaults, apply them and start the game as usual.

| Try | UI section | What to check |
| --- | --- | --- |
| Reloads, alternate sights and inspections | Weapon actions | Custom actions need matching mod animations and profiles |
| Diving, sliding, vaulting and swimming | Movement & controls | Aiming resumes after the slide and weapon recovery finish |
| Scope magnification, thermal effects and widescreen correction | HUD & optics | Thermal effects need matching profiles. Widescreen correction starts off |
| Custom loadouts | Kits & equipment | Available equipment depends on the mod |
| Bot behavior and pathfinding | AI enhancement | Asynchronous pathfinding and AI computation separation are mutually exclusive |

For help, see the [player guide](docs/user/guide.en.md) or [report a problem](https://github.com/CrazyDaifu/BF2OE/issues/new/choose). Include the R number, mod version, map and steps to reproduce. Redact personal paths.

## Modding and development

- **Mod authors** · [First profile](docs/modding.md#english) · [Blank template](ProfileTemplates/weapon-template.ini) · [Example files](ProfileTemplates/WeaponOverlay/)
- **Developers** · [Offline build](docs/BUILD.md#english) · [Contribution guide](CONTRIBUTING.md#english) · [Documentation index](docs/README.md) (mostly Chinese)
- **AI assistants** · [Start here](START_HERE.md) · [ZIP edits, forks and pull requests](GITHUB.md#english-quick-route)

[Security](SECURITY.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
