# Compatibility and known limits

These results describe the furthest point observed in each recorded check.

| Game / feature | Recorded result | Scope |
| --- | --- | --- |
| Call of Duty 4 | Interrupted download resumed, installation completed, intro logos reached | Final 0.2; gameplay not checked |
| Fallout 3 | Launcher and main menu reached | Final 0.2; gameplay not checked. Use Fallout3Launcher.exe; its PLAY button needs the cursor |
| Catlateral Damage | Main menu reached | Earlier development builds |
| Dishonored | Intro and main menu reached, about 24 FPS in the menu | Final 0.2; gameplay not checked. Crashes observed in earlier builds with TSO disabled |
| Assassin's Creed (Steam, x86) | Runs on DX9 and DX10 (44–49 FPS in DX9 with 0 GPU errors on 0.5b NVK GPFIFO fix); verified on Atmosphère 1.12.3 with software cursor overlay | 0.5b; extended gameplay still being tested |
| Mirror's Edge (Steam, x86) | Tutorial runs at ~32 FPS avg / 49 FPS max on 0.5b after Steam `SocketThread` CPU fix (down from 84% CPU burn to <0.5%) | 0.5b; first campaign level loading stall still under investigation |
| Dishonored (Steam, x86) | Intro, main menu, and gameplay area reached smoothly with DXVK GPL enabled and reduced memory footprint | 0.5a / 0.5b |
| Library and Steam uninstalled tab | Opened successfully | Verified through 0.5b |

Full playthroughs were outside the scope of these checks.

## Open compatibility issues (as of 0.5b)

| Title / Engine | Observed result on Nintendo Switch |
| --- | --- |
| Mirror's Edge (x86) | Tutorial runs smoothly (~32 FPS avg on 0.5b). Loading the first campaign level can still stall. |
| Left 4 Dead (x86) | The Valve client starts and the game passes the earlier Steam startup error. Loading can stall. |
| Dead Island Riptide Definitive Edition (x64) | The Valve client starts and the game reaches graphics initialization. Can exit after memory allocation failures on a standard 4 GiB Switch. |
| Unity 6 IL2CPP games (x64, Issue #9) | Under investigation: hangs on a black screen after `GameAssembly.dll` loads. Awaiting `[STALL]` thread stacks. |

## Other launch limits

Games that were examined and do not run, with the reason. This list grows from bug reports: if a game fails for you, open an [issue](https://github.com/plv890/CorkDeck/issues) with its log (see the steps in [Installation](INSTALL.md), Developer mode) and it is looked into and added here.

| Game | Result | Reason | Can it be fixed in CorkDeck |
| --- | --- | --- | --- |
| Call of Duty: Black Ops (Steam) | Exits without showing a frame | Steam protects it with Custom Executable Generation: the files Steam serves contain a placeholder program, and the real one is built for each owner by Valve's servers and delivered only through the Steam client, which runs Valve's own code on the machine first | An owned copy and normal delivery by Valve are required. Verify the result per title |
| 3DMark (Steam) | Does not start | Needs the Steam client and a separately installed system-information service; Windows installers do not work in this environment | Not planned |

Game ownership and signature checks remain in effect.

- The underlying cause of SD session closures remains unresolved. Recovery is implemented, but covers may remain missing for that session. Recovery during gameplay is unverified.
- The restart/cancel download dialog was exercised on a console with a download made to fail twice.
- Some screens retain English text or the earlier layout.
- Downloads may need to be resumed from the game page after restarting the app.
- Updating an existing game installation in place is not implemented as a validated transaction.
- Some games crash with `0xC0000005`. Turning off x86 TSO can improve speed in specific games but has caused crashes in others; leave it enabled unless you are checking a particular game.
- Docked behaviour and long sessions have not been validated. Since 0.3 CorkDeck does not set clocks at all; a profile that 0.2 stored in Horizon OC is left for you to reset there.
- Only Microsoft Visual C++ 2015-2022 is added automatically. Older Visual C++ runtimes, DirectX helper libraries, .NET and XNA are named as missing but not installed.
- The Windows components are downloaded from the upstream project's DLL repository, at one fixed revision that this version was tested with. If that repository goes away, a new installation cannot complete First set-up.
- First set-up and a few older screens are in English only.
- Legacy Steam titles need Valve's own `Steam.dll`. It is not in the package; since 0.3b CorkDeck downloads it from Valve's update server the first time such a game is started (exercised on a console with 0.3e).
- Since 0.3b a Steam game is installed from the file sets the account is licensed for, and files of 4 GiB and more are written as multi-part files. The first was checked on a console; no game with a file that large has been installed on one yet.
- Automatic CorkDeck updates are unavailable.

Recorded host checks for 0.5b: **110 passed, 1 skipped (`check_fex_cpu_features.py`, requires native AArch64 Linux), 0 failed**.

0.5b was verified on a Nintendo Switch running Atmosphère 1.12.3 + Horizon OC 2.6.2 (boot patches recognized, 32-bit x86 game launch, Vulkan/DXVK software mouse cursor overlay, 0 NVK `0xd5c` / `DEVICE_LOST` errors, and Steam `SocketThread` CPU fix).
