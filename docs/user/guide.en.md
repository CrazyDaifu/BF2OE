# Player guide

[Home](../../README.en.md) · [简体中文](guide.md)

## Install and verify

Use a working Windows installation of Battlefield 2 1.5 B420 x86 for single-player. Verify that the game and your mod can load a map before making changes. Some companion components need 64-bit Windows.

Download the **Full** ZIP and, when provided, `SHA256SUMS.txt` from the same release. In PowerShell, compare the hash for the exact file name. If it differs, stop and download again from the release.

```powershell
Get-FileHash -Algorithm SHA256 -Path .\BF2OE_R*_Full.zip
Get-Content -LiteralPath .\SHA256SUMS.txt
```

1. Close the game. Extract all files into a separate folder. Run the matching BF2OE executable. The tool requests administrator rights to update game files. Verify its source before granting access.
2. Confirm the R number in the title and the full path to `BF2.exe` at the top. Keep your own recoverable copy of any customized installation you want to preserve.
3. Review the pending changes at the bottom, including defaults, then use **应用修改** to apply. This can replace `BF2.exe` and update companion files for HUD, AI, audio and mod resources. Re-read the target and check a single-player map. You can close the configuration window for normal gameplay.
4. The game defaults to Python 2.3.4. Changing the runtime under **资源与环境** affects other mods in the same installation. Asynchronous pathfinding requires AI enhancement and is mutually exclusive with AI computation separation.

## Update and restore

Note your current R number and important settings. Extract the newer Full ZIP to a fresh folder and reselect the same game. A version mismatch can load new defaults. Review them before applying.

**恢复默认值** resets the settings draft. To restore the game executable, close the game, check the path, open **安装与恢复** and confirm **恢复原版**. This writes the bundled original and handles recognized private Python loader entries. Other resources have their own controls. It cannot recover a previously customized executable. There is no automatic backup.

If a write is interrupted, reopen the same target and keep the `BF2OE/.apply` folder intact until recovery completes.

## Troubleshooting

- For a missing executable, confirm you downloaded the Full attachment. GitHub's Source code archives are for developers.
- For a blocked launch, check the origin and hash. Do not disable security software. Report the exact message. The R166 executable was unsigned.
- Multiplayer and other game builds are outside the supported scope. Custom mods, ReShade and DXVK require separate checks. Compare the same map and options with a standard renderer when possible.
- For scope issues, include resolution, zoom level, sight mode and whether the issue occurs on first aim or re-entry. For smoke issues, include the map, mod and relevant lines from `BF2OE/logs/BF2OE.Smoke.log`.
- In Issues, include steps, observed behavior and the expected result. Redact usernames, full paths and session identifiers. Do not post full dumps or private logs. See [security reporting](../../SECURITY.md).
