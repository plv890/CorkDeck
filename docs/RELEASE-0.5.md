# CorkDeck 0.5 Major Update

CorkDeck runs Windows games on a homebrew-capable Nintendo Switch under Atmosphère and Horizon OS. It builds on Wine, FEX and DXVK and adds a controller-friendly library and a Steam workflow.

## Download

`CorkDeck-0.5.zip` contains the installable package. Check its SHA-256 against `SHA256SUMS.txt`.

### Update from CorkDeck 0.3 series

Close CorkDeck, back up `switch/wine/wine-nx-runtime.nro`, and replace it with the file at the same path in the ZIP. Launch CorkDeck from HOME and check **Maintenance → About CorkDeck** for version 0.5. Keep the `switch/wine` folder so your library, settings, and sign-in carry over. To refresh the optional boot patches, follow the separate First set-up instructions and back up `atmosphere` and `bootloader` first.

### Fresh installation

Extract the ZIP and copy `switch` to the root of the SD card. If Autorun already uses `switch/wine`, rename that folder first. Hold R while opening a game to enter Homebrew Menu in full-memory mode, then start `wine-nx-runtime` and follow First set-up. The setup installs the HOME entry and downloads the Windows components. You need Atmosphère on emuMMC, Wi-Fi, and your own games.

## What changed since 0.3e

- **Steam compatibility.** CorkDeck can use Valve’s own Steam client runtime for additional launch scenarios on x86 and x64. This option requires a saved Steam sign-in that CorkDeck can open automatically. Games still depend on account ownership and their own signature checks. CorkDeck’s open startup libraries are built into the app. The app fetches Valve’s proprietary files from Valve when needed.
- **Installation and updates.** The setup boot components follow Atmosphère 1.12.2. Download and installation changes include a rebuilt curl transport, fixes to Steam install-script discovery, and improved handling of missing Direct3D 10/11 files for 32-bit DXVK.
- **Runtime.** Incorporates Autorun improvements and work from recompilation projects in graphics, memory management and CPU translation. Includes fixes to memory allocation and cleanup when games exit.
- **Language.** Choose a game language per program. Steam games can use translations included in their installed files. A fresh installation follows the 0.3 series interface defaults, including the console language selection. You can choose a game language per title and open Russian materials separately.

Game compatibility depends on the title, available memory and graphics requirements. Mirror’s Edge and Left 4 Dead can stall while loading. Dead Island Riptide Definitive Edition reaches graphics initialization through the x64 Steam launch path, then can exit after allocation failures on a standard-memory Switch. See the [installation guide](https://github.com/plv890/CorkDeck/blob/v0.5/docs/INSTALL.md) and [known limits](https://github.com/plv890/CorkDeck/blob/v0.5/docs/COMPATIBILITY.md).

## What was checked

Host tests: 111 passed, with one check skipped because it requires native AArch64 Linux. The ZIP was extracted to an empty directory and compared with the package manifest. A simulated update replaced only the NRO and preserved the settings, library, and sign-in files. On Nintendo Switch, development builds exercised both Valve client launch paths. The x64 check reached graphics initialization in Dead Island Riptide Definitive Edition.

## Authorship

CorkDeck is maintained by Maj0ra’sMask ([@plv890](https://github.com/plv890)) with contributions from AI coding agents. It is a fork of [Autorun](https://github.com/autorunhq/autorun). Wine and the other components retain their authors and licenses. See [Credits](https://github.com/plv890/CorkDeck/blob/v0.5/CREDITS.md).
