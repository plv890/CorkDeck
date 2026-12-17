# CorkDeck 0.5b Update

CorkDeck runs Windows games on a homebrew-capable Nintendo Switch under Atmosphère and Horizon OS. It builds on Wine, FEX and DXVK and adds a controller-friendly library and a Steam workflow.

## Download

`CorkDeck-0.5b.zip` contains the installable package. Check its SHA-256 against `SHA256SUMS.txt`.

### Update from CorkDeck 0.5 / 0.5a

Close CorkDeck, back up `switch/wine/wine-nx-runtime.nro`, and replace it with the file at the same path in the ZIP (also copy `switch/wine/drive_c/windows/syswow64/dinput8.dll` to enable the new **Gamepad mode** options). Launch CorkDeck from HOME and check **Maintenance → About CorkDeck** for version `0.5b`. Keep the `switch/wine` folder so your library, settings, and sign-in carry over.

If you updated your Switch to **Atmosphère 1.12.3** (and optionally **Horizon-OC 2.6.2**), reopen **Maintenance → First set-up** to apply the updated 1.12.3 boot patches (back up your `atmosphere` and `bootloader` folders first).

### Fresh installation

Extract the ZIP and copy `switch` to the root of the SD card. If Autorun already uses `switch/wine`, rename that folder first. Hold R while opening a game to enter Homebrew Menu in full-memory mode, then start `wine-nx-runtime` and follow First set-up.

## What changed since 0.5a

- **Atmosphère 1.12.3 & Horizon-OC 2.6.2 boot patches (Issue #5):**
  - Updated bundled `mesosphere.bin`, `loader-stock.kip`, and `loader-hoc.kip` for Atmosphère 1.12.3 (HOS 23.6.0) and Horizon-OC 2.6.2 (CUST revision 7, KIP version 262).
- **Software mouse cursor over OpenGL and Vulkan/DXVK (Issue #8):**
  - Direct OpenGL (`winnx_opengl.c`) and Vulkan/DXVK (`vulkan.c`) swapchains now draw CorkDeck's software mouse arrow directly over the frame without transparent-box artifacts, fixing games that rely on the Windows system cursor.
  - Added **Input → Mouse cursor** (global and per-title) with **Automatic**, **Always show**, and **Always hide**.
- **First set-up fresh-install fix (Issue #7):**
  - `corkdeck_ca_install` now creates `sdmc:/switch/wine/corkdeck` before writing `cacert.pem`, and `CURLE_SSL_CACERT_BADFILE` is reported as an SD card I/O error instead of "GitHub unreachable".
- **GPU stability & Steam CPU usage:**
  - Soft-chunked Switch NVK GPFIFO submissions (`<= 512` entries, default inflight watermark `1024`) to prevent `result=0xd5c` submission pressure and `VK_ERROR_DEVICE_LOST` crashes across DX9/DX10/DX11/OpenGL workloads.
  - Fixed Steam `SocketThread` ~84% CPU busy-spin in `horizon_sock_ioctl_poll`.
- **New compatibility settings & diagnostics:**
  - **Graphics → DirectX 10** (Off hides `d3d10*.dll` so dual DX9/DX10 launchers start in DirectX 9).
  - **Input → Gamepad mode**: **Standard (Xbox 360)** (with Windows 7 `Controller (XBOX 360 For Windows)` naming), **XInput only**, and **Legacy DirectInput (classic)** (right stick on `Z/Rz`, `LT/RT` as digital buttons for older games).
  - Enhanced `[STALL]` diagnostics with thread names and x86 guest call stacks.

See the [installation guide](https://github.com/plv890/CorkDeck/blob/v0.5b/docs/INSTALL.md) and [known limits](https://github.com/plv890/CorkDeck/blob/v0.5b/docs/COMPATIBILITY.md).

## What was checked

- Full host test suite (`builds/host_tests.py`): **110 pass / 1 skip (`check_fex_cpu_features.py`) / 0 fail**.
- Clean ZIP extraction and simulated NRO update verified against manifest (`133` files, no private data).
- Verified on Nintendo Switch running **Atmosphère 1.12.3 + Horizon-OC 2.6.2**: boot patches recognized cleanly, 32-bit x86 game launched cleanly, software cursor overlay visually verified over DXVK/Vulkan swapchain, NVK GPFIFO fix confirmed `0` `0xd5c` / `DEVICE_LOST` errors, and Steam `SocketThread` CPU burn eliminated.

## Authorship

CorkDeck is maintained by Maj0ra’sMask ([@plv890](https://github.com/plv890)) with contributions from AI coding agents. It is a fork of [Autorun](https://github.com/autorunhq/autorun). Wine and the other components retain their authors and licenses. See [Credits](https://github.com/plv890/CorkDeck/blob/v0.5b/CREDITS.md).
