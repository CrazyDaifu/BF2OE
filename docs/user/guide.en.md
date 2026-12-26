# Player guide

[Home](../../README.en.md) · [简体中文](guide.md)

## Install and verify

[Current release](https://github.com/CrazyDaifu/BF2OE/releases/latest) · [Gameplay examples](../screenshots.md) · [Update and restore](#update-and-restore)

Use a working Windows installation of Battlefield 2 1.5 B420 x86 for single-player. Verify that the game and your mod can load a map before making changes. Some companion components need 64-bit Windows.

Download the player EXE from GitHub Releases. Compare its SHA-256 with the release notes using the exact file name. Download it again if the hash differs. The standalone project ZIP is for development.

```powershell
Get-FileHash -Algorithm SHA256 -Path .\BF2OE_R178.exe
```

1. Close the game and run BF2OE. The tool requests administrator rights to update game files. On first launch it starts in Chinese. Select **English** in the upper-right corner. The app remembers your choice.
2. Confirm the R number in the title and the full path to `BF2.exe` at the top. Keep your own recoverable copy of any customized installation you want to preserve.
3. Review the pending changes at the bottom, including defaults, then use **Apply changes** to apply. This can replace `BF2.exe` and update companion files for HUD, AI, audio and mod resources. Re-read the target and check a single-player map. You can close the configuration window for normal gameplay.
4. The game defaults to Python 2.3.4. Changing the runtime under **Resources & runtime** affects other mods in the same installation. Asynchronous pathfinding requires AI enhancement and is mutually exclusive with AI computation separation.
5. **Bot trajectory optimization (experimental)** under **AI enhancement** is off by default. Apply the change and restart the game. It works with or without asynchronous pathfinding. Unsupported trajectories keep the original calculation.
6. **Debug hotkeys** under **Live monitoring** controls F6, F7, F8, F9, and Ctrl+F10. It is off by default. Enable and apply it before starting the game when you need diagnostics.

## Update and restore

Note your current R number and important settings. Run the newer EXE and select the same game installation. A version mismatch can load new defaults. Review them before applying.

**Restore defaults** resets the settings draft. To restore the game executable, close the game, check the path, open **Install & restore** and confirm **Restore original**. This writes the bundled original and handles recognized private Python loader entries. Other resources have their own controls. It cannot recover a previously customized executable. There is no automatic backup.

If a write is interrupted, reopen the same target and keep the `BF2OE/.apply` folder intact until recovery completes.

## Troubleshooting

For compilation errors, use the [build guide](../BUILD.md#english). For game issues, choose [bug report](https://github.com/CrazyDaifu/BF2OE/issues/new?template=bug-report.yml) or [mod compatibility](https://github.com/CrazyDaifu/BF2OE/issues/new?template=compatibility.yml).

- For a missing executable, check that you downloaded the player EXE. GitHub's Source code archives are for developers.
- For a blocked launch, check the origin and hash. Do not disable security software. Report the exact message.
- Multiplayer and other game builds are outside the supported scope. Custom mods, ReShade and DXVK require separate checks. Compare the same map and options with a standard renderer when possible.
- For scope issues, include resolution, zoom level, sight mode and whether the issue occurs on first aim or re-entry. For smoke issues, include the map, mod and relevant lines from `BF2OE/logs/BF2OE.Smoke.log`.
- In Issues, include steps, observed behavior and the expected result. Redact usernames, full paths and session identifiers. Do not post full dumps or private logs. See [security reporting](../../SECURITY.md).
