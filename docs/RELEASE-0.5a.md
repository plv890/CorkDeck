# CorkDeck 0.5a Update

CorkDeck runs Windows games on a homebrew-capable Nintendo Switch under Atmosphère and Horizon OS. It builds on Wine, FEX and DXVK and adds a controller-friendly library and a Steam workflow.

## Download

`CorkDeck-0.5a.zip` contains the installable package. Check its SHA-256 against `SHA256SUMS.txt`.

### Update from CorkDeck 0.5

Close CorkDeck, back up `switch/wine/wine-nx-runtime.nro`, and replace it with the file at the same path in the ZIP. Launch CorkDeck from HOME and check **Maintenance → About CorkDeck** for version `0.5a`. Keep the `switch/wine` folder so your library, settings, and sign-in carry over.

### Fresh installation

Extract the ZIP and copy `switch` to the root of the SD card. If Autorun already uses `switch/wine`, rename that folder first. Hold R while opening a game to enter Homebrew Menu in full-memory mode, then start `wine-nx-runtime` and follow First set-up. The setup installs the HOME entry and downloads the Windows components. You need Atmosphère on emuMMC, Wi-Fi, and your own games.

## What changed since 0.5

- **Memory and stability.**
  - Anonymous `SEC_RESERVE` sections now allocate physical backing pages on demand instead of upfront, allowing large multi-gigabyte virtual address reservations (4.5 GiB+, addressing Issue #6) without failing with `STATUS_NO_MEMORY`.
  - General memory footprint reduced significantly across 32-bit and 64-bit workloads: FEX L2 lookup table disabled by default (`FEX_DISABLEL2CACHE = 1`), tighter default DXVK memory budgets (`d3d9.maxAvailableMemory = 512`, `dxgi.maxDeviceMemory = 768` with `enableGraphicsPipelineLibrary = True` preserved for smooth shader compilation), and reduced empty arena retention.
  - Lowered shader RAM cache eviction hysteresis (`< 96 MB / > 144 MB` instead of `< 192 MB / > 320 MB`) so hot shaders stay resident under memory pressure instead of flushing to zero.
- **Controller vibration and input.**
  - Added XInput controller vibration support using Nintendo Switch HD Rumble (Handheld, Joy-Con, and Pro Controller) with both global and per-title toggles in Settings (English and Russian, enabled by default).
  - Added `DIPROP_GUIDANDPATH` reporting in the Horizon DirectInput backend and mouse motion flush (`MOUSEEVENTF_MOVE_NOCOALESCE`) in `win32u`.
- **Upstream Autorun runtime, audio, and Box64 improvements.**
  - Audio: multichannel downmix to stereo on Horizon, float shared-mode mix format advertisement, frame-accurate stream buffer/position accounting, 64-bit scratch sizing, and FAudio resampling bounds fix.
  - Runtime and CPU: boosted application thread resource limit via Mesosphere, byte-range file locks in `ntdll`, fixed negative-timeout busy spin in `horizon_sock_ioctl_poll`, background scheduling priority for Mesa shader disk-cache/compiler workers, Box64 `POPCNT`/`CLFLUSH` feature advertisement, and AMD64 fault guest-state preservation.

See the [installation guide](https://github.com/plv890/CorkDeck/blob/v0.5a/docs/INSTALL.md) and [known limits](https://github.com/plv890/CorkDeck/blob/v0.5a/docs/COMPATIBILITY.md).

## What was checked

Host test suite passed with zero failures (with one check skipped because it requires native AArch64 Linux). Dedicated unit tests verified 4.5 GiB on-demand `SEC_RESERVE` reservations under AddressSanitizer/UBSan. The ZIP was extracted to an empty directory and compared with the package manifest, and a simulated update replaced only the NRO while preserving settings, library, and sign-in files. On Nintendo Switch, the release NRO (`9506e4f5…4ca5b`) was installed and verified by SHA-256, confirming improved memory headroom, shader RAM cache retention, frametime stability, and working HD Rumble vibration.

## Authorship

CorkDeck is maintained by Maj0ra’sMask ([@plv890](https://github.com/plv890)) with contributions from AI coding agents. It is a fork of [Autorun](https://github.com/autorunhq/autorun). Wine and the other components retain their authors and licenses. See [Credits](https://github.com/plv890/CorkDeck/blob/v0.5a/CREDITS.md).
