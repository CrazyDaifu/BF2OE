# BF2OE · Battlefield 2 Original Engine Enhancer

[Download the app and development package](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [简体中文](README.md) · [Player guide](docs/user/guide.en.md) · [Changelog](CHANGELOG.md)

BF2OE is a Windows configuration tool for **Battlefield 2 1.5 B420 x86 single-player**. It supports first-person animation and aiming changes, movement, scopes, widescreen HUD adjustments, bots, kits and audio. The same app includes Chinese and English. It starts in Chinese the first time. Use the buttons in the upper-right corner to switch languages. The app remembers your choice.

## Downloads and source

Players can download the EXE from [Releases](https://github.com/CrazyDaifu/BF2OE/releases/latest). Developers can extract the matching `_Source.zip` and run `SETUP_AND_BUILD.cmd`. The kit includes Python and all project inputs. Building requires the [Windows toolchain](HOTFIX.md) and no game installation. See [third-party notices](THIRD_PARTY_NOTICES.md).

Run these offline checks in a Git clone without installing the game:

```console
python -X utf8 -B build-tools/check_development.py source
python -X utf8 -B build-tools/check_development.py ai
```

Follow the [player guide](docs/user/guide.en.md) to verify, apply, update or restore.

## Where to look

| UI section | Options |
| --- | --- |
| Weapon actions | Aim behavior, reloads and alternate sights |
| Movement & controls | Sliding, diving, vaulting and swimming |
| HUD & optics | Scope magnification, effects and optional widescreen correction |
| AI enhancement | Bot behavior, CPU scheduling and optional asynchronous pathfinding |
| Kits & equipment · Resources & runtime | Kit customization, audio and game Python selection |
| Install & restore | Re-read the installation or restore the original executable |

For a reproducible issue, include the R number, mod version, map, relevant options and the shortest sequence that triggers it. Remove personal paths and identifiers from attachments. See [private reporting](SECURITY.md) for sensitive issues.

## Development

**[AI handoff, ZIP changes, forks and pull requests](GITHUB.md#english-quick-route)**

Clone the repository for ongoing work. GitHub's automatic source downloads reflect the tag. The main branch can contain later development changes. Start with [the source map](START_HERE.md), [current configuration](docs/github-development/current-state.md) and [contribution guide](CONTRIBUTING.md). Most technical documentation is in Chinese.
