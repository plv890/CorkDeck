# Credits and AI disclosure

## CorkDeck

**Maj0ra'sMask** ([@plv890](https://github.com/plv890) on GitHub) created CorkDeck and is responsible for its concept, design, product decisions, systems engineering and testing on hardware.

CorkDeck is an independently developed open-source gaming platform for Nintendo Switch, featuring a native Steam integration, a custom Steam compatibility layer, and a controller-first gaming interface. Built upon the Autorun (formerly Wine-NX) runtime, it extends that Windows compatibility foundation into a PC gaming environment running directly on Horizon OS.

CorkDeck began as a fork of Autorun. Its own parts include:

- the interface and the settings model, and built-in updates;
- a Steam client that signs in, downloads, installs and launches Steam games;
- its own Steam compatibility libraries;
- changes to the loader and to Wine's ntdll;
- performance work drawn from the creator's experience with PlayStation 3 and Xbox recompilation.

About a third of the Switch layer's code is now CorkDeck's own. Autorun's Wine port remains the foundation it is built on (see the last section). CorkDeck is not affiliated with or endorsed by Autorun or by any project listed below.

## Use of AI

CorkDeck's code and documentation were written mainly by AI coding agents (Anthropic Claude and OpenAI Codex / GPT) under the creator's direction. The results were checked with the project's host tests and on a real console. What was and was not verified is recorded in [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md). This applies to CorkDeck's own changes only.

## Projects CorkDeck is built on

**Running Windows software**
- [Wine](https://www.winehq.org) (LGPL-2.1-or-later)
- [FEX](https://github.com/FEX-Emu/FEX) (MIT)
- [Box64](https://github.com/ptitSeb/box64) (MIT)

**Graphics**
- [DXVK](https://github.com/doitsujin/dxvk) (zlib)
- [VKD3D-Proton](https://github.com/HansKristian-Work/vkd3d-proton) (LGPL-2.1)
- [Mesa](https://www.mesa3d.org) (MIT) with mesa-switch, and the Switch Mesa and libdrm_nouveau work by fincs, Subv and Jules Blok
- [LSFG-VK](https://github.com/PancakeTAS/lsfg-vk) (GPL-3.0-or-later)

**Console platform**
- libnx and devkitPro
- Atmosphère
- Hekate
- Horizon OC
- [libusbhsfs](https://github.com/DarkMatterCore/libusbhsfs)

**Steam and network**
- curl
- Mbed TLS
- wslay
- The Steamworks interface headers of [gbe_fork](https://github.com/Detanup01/gbe_fork), recorded at revision `7103add7ca6ef3ef8353279219880068f2494fc8`

  CorkDeck's local Steamworks compatibility library is a limited implementation built against these headers. It is not Valve's library and not a full Steam implementation. Its sources are in [horizon-wine/assets/steamworks/source](horizon-wine/assets/steamworks/source). Valve's own Steam runtime is never bundled: it is downloaded separately from Valve.

**Interface and libraries**
- SDL2 and SDL2_ttf
- FreeType and HarfBuzz
- libjpeg-turbo and libpng
- zlib and minizip
- bzip2 and xz
- The Manrope typeface (SIL Open Font License)

**Tools**
- llvm-mingw
- 7-Zip
- sphaira (HOME menu forwarders)

**References and inspiration**
- dolphin-nx
- tico-dolphin
- WineBox64 NX

The full list, with licence texts, is in [NOTICES.md](NOTICES.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The existing `AUTHORS` file, copyright statements and licence files remain authoritative for each project.

## Licences and trademarks

Wine-derived source keeps its LGPL-2.1-or-later licence. Dependencies and bundled components keep their own licences; no blanket replacement licence is applied.

Nintendo Switch, Steam, Steam Deck, SteamOS, Windows and other product names belong to their owners. No endorsement is implied.

---

## Thanks to Autorun

CorkDeck started as a fork of [Autorun](https://github.com/autorunhq/autorun) (formerly Wine-NX), a port of Wine to the Nintendo Switch's Horizon OS. Autorun gave CorkDeck both its inspiration and its base. Running Windows software on this console at all is the achievement of Autorun's author and contributors.

CorkDeck has grown far from where it started, but their port is still the foundation under it, and CorkDeck would not exist without it. Thank you. The history of the original project is kept in this repository's commit log, and its introduction is in [README.upstream.md](README.upstream.md).
