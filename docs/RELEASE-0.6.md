# CorkDeck 0.6

This is the first release with built-in updates, so it is the last one you need to install by hand. It also brings a redesigned interface and the controller options requested in the issues.

## Updates from inside the app

CorkDeck now checks this repository for a newer stable release in the background. When one is out, it downloads the package. It checks the package against the SHA-256 digest GitHub publishes, then offers to restart into the new version. Cancel to keep the version you have.

- After a check that finds nothing new, it waits 24 hours before checking again.
- An update replaces only the launcher (`wine-nx-runtime.nro`) and the bundled 32-bit `dinput8.dll`. Your settings, saves, game library, custom keys and Steam sign-in stay as they are.
- Keep the launcher open while it downloads, and keep the console on power while it installs. If it cannot restart by itself, reopen CorkDeck from HOME.
- Manual updates still work as before.

## Controls (from the issues)

Thanks to @ilusionf4 for the suggestions in [#11](https://github.com/plv890/CorkDeck/issues/11). Set these under **Settings → Controls**, for all games or for one game:

- **Button layout (ABXY)** can match Xbox positions, match the Nintendo labels, or swap only A and B. CorkDeck's own menus keep the Nintendo layout.
- **Mouse sensitivity** sets how fast the stick moves the mouse, from 25% to 300% in steps of 25. Try 50% for finer control in menus; the default is 100%. Touch input and games with native analog gamepad support are not affected.

To leave a game, save first, then hold **+ and −** together for about a second. **Settings → Interface → Come back here when a program ends** decides whether you return to CorkDeck afterwards. A game that has stopped responding may still need to be closed from HOME.

## A redesigned interface

I reworked the interface to be easier to use with a controller:

- **One look everywhere.** Every screen has the same top bar and footer, and the button hints are always in the same order.
- **Motion.** Highlights glide from item to item, and lists and rows of cards scroll smoothly. The library tabs slide, and the recent games on Home open out to their wide picture. You can turn animations off under **Settings → Interface**.
- **Clearer focus.** Only game cards get a frame. In lists, the selected row is lit, and buttons light up when selected. Popup menus such as launch options and Manage match the rest of the interface.
- **Library.** L and R switch tabs and keep you in the list. Press Up from the tabs to reach search in the top bar.
- **Settings and Maintenance** now share one layout. Sections are on the left and short rows on the right, and the full description of the selected row is always in the same place below. Scrolling past the end of a section continues into the next one.
- **Sliders** for percentage settings: Left/Right to move, A to save, B to cancel, Y to reset. You can also tap the track.
- **Steam game pages** use the same layout as other game pages. Art now comes from where Steam actually stores it, so games whose plain cover links are broken show their real cover and header. A game with no art gets a neutral background instead of an enlarged icon.

## Settings

Graphics and translator settings now have general defaults that every game follows. A game's own settings change only what that game needs. Covered: frame rate limit, vertical sync, upscaling and its sharpness, frame generation, the CPU translator, four cores and thread synchronisation. Existing per-game settings are kept. Options that only make sense per game stay per game: renderer, DXVK variant and version, Steam engine, game language, own controls and lazy file views.

## Cleanup

I removed old screens and duplicated code paths that could no longer be reached, among them the old Steam library page and the old screen header. Download errors are now explained in plain words on the Downloads page.

## Credits

The credits screen in the app and [CREDITS.md](https://github.com/plv890/CorkDeck/blob/v0.6/CREDITS.md) now list what CorkDeck is built from today, including the newer Steam, network and update components. They say plainly that AI coding agents wrote code under my direction. The app shows CorkDeck's own logo. CorkDeck began as a fork of Autorun and has grown into a project of its own: its own interface, a Steam client that launches Steam games, its own libraries, loader changes and performance work. Autorun is thanked at the end, in its own section, for the inspiration and the base. Its Wine port is still the foundation.

## Installing 0.6

Download **CorkDeck-0.6.zip** and check it against `SHA256SUMS.txt`.

- **New installation:** follow the [installation guide](https://github.com/plv890/CorkDeck/blob/v0.6/docs/INSTALL.md).
- **Updating from 0.5b or earlier 0.5:** close CorkDeck and replace `switch/wine/wine-nx-runtime.nro`. If you skipped the 0.5b controller DLL, also copy `switch/wine/drive_c/windows/syswow64/dinput8.dll`. Keep the rest of your installation. From 0.6 on, later releases will arrive through the built-in updater.

## What was checked

The Switch NRO was built from the tagged source. The full host test suite passes: 112 passed, 1 skipped (`check_fex_cpu_features.py`, which needs native AArch64 Linux), 0 failed. These checks cover settings and their layering, button layout, sensitivity scaling, the update package and its recovery path, and the shell and Steam screens. The interface changes were tested on a real Nintendo Switch. The first update through the built-in updater can only be tested once a release after 0.6 is out.
