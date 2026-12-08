# Altium Designer on Mac

Runs **Altium Designer 26** on an Apple Silicon Mac without a Windows virtual machine.
The approach follows [Recall](https://github.com/AsherJN/recall): a Wine built from the source
CodeWeavers publishes for CrossOver 26.3, running under Rosetta 2, with Direct3D 11 on Metal from
[DXMT](https://github.com/3Shain/dxmt), plus a set of Wine fixes made for Altium. It ships as
one self-contained Mac app with a set-up window that installs everything else.

This project is not made, endorsed or supported by Altium. It contains no Altium software: you
install Altium with your own account and licence through Altium's own installer.

## Status

Tested on an M5 Pro, macOS 27.2, with Altium Designer 26.12.2:

| Works | Notes |
|---|---|
| Install, sign-in, licensing at start-up | the licence lease is returned on exit (patch 15) |
| Schematic and PCB editing, 3D view, outputs, saving | Direct3D 11 through DXMT; Direct2D fixes (patches 6, 7, 9, 21, 23) |
| Mac window behaviour | one Dock icon, native title bar and full screen, smooth dragging, tiling (16–22) |
| Floating panels resize by their edges | patch 25 |
| Opening projects (File → Open Project) | patch 33 |
| Home page and other web content | Altium's bundled Chromium instead of Edge WebView2 (patch 30, see below) |
| 3Dconnexion SpaceMouse | bridge from 3DxWare for macOS (`spacemouse/`) |

Known gaps: idle CPU use of 30–40 % of a core; Microsoft Edge WebView2 itself cannot draw (it needs
DirectComposition), so Altium is set to use its bundled CefSharp browser; the app is not
notarised. Details of every finding are in [`docs/NOTES.md`](docs/NOTES.md).

## Using it

1. Build the app (below) or take a built `Altium-Designer-on-Mac-<version>.dmg`.
2. Drag **Altium Designer** to Applications and open it. Unnotarised: the first time, approve it
   in System Settings → Privacy & Security → Open Anyway.
3. The set-up window installs Rosetta, creates the Windows environment and runs Altium's
   installer. altium.com only hands out `AltiumDesignerSetup….exe` after you sign in, so the
   window opens the download page and then picks the installer up from Downloads by itself.
4. After that the app starts Altium directly. Hold **Option** while opening it to get the set-up
   window back: Settings (update Altium, display scaling, SpaceMouse, maintenance), Activity
   (what the set-up steps printed, and the log folder), Help and About.

Data lives in `~/Library/Application Support/Altium on Mac` (the Windows environment is
`prefix/`), logs in `~/Library/Logs/Altium on Mac`.

## Building

Needs Apple's Command Line Tools, and from Homebrew: `bison`, `mingw-w64`, `pkgconf`, `python3`.

```bash
packaging/make_release.sh --install
```

That builds Wine and its libraries from hash-checked sources with all patches applied, in
`/Users/Shared/altium-on-mac-build` (a neutral path so no personal folder names end up in the
binaries; about six minutes on an M5 Pro), the SpaceMouse pieces and probes, assembles
`Altium Designer.app`, runs the self-test and installs the app. Options: `--dmg <file>` writes a
disk image, `--neutral-icon` avoids Altium's icon (for a copy you share), `--rebuild` starts
Wine from scratch.

**DXMT** is not downloaded by the scripts. The app needs a DXMT build with Direct2D interop
(merged as DXMT PR 222, after release v0.80); the CI build of commit `0060b56d` was used. Put
the unpacked build where `packaging/make_app.sh` looks (`~/altium-wine/downloads/dxmt-0060b56d/…`)
or pass `--dxmt <dir>`.

`packaging/selftest.sh [--windows]` checks a built app in a throwaway environment: Direct3D 11
level, Direct2D interop, the crypto and network fixes, HTTPS, SpaceMouse, panel resizing, the
drawing fixes, and that Altium's installer starts.

## Layout

| Folder | What |
|---|---|
| `build/build_wine.sh` | builds Wine (CrossOver 26.3 source) and its libraries; `RELOCATABLE=1` for the app |
| `patches/` | the Wine fixes, applied in name order |
| `patches-experimental/` | work that is not in the build (cross-process Core Animation layer hosting) |
| `packaging/` | the app: launcher, SwiftUI set-up window (`setup/`), set-up engine (`support/engine.sh`), `make_app.sh`, `make_release.sh`, `selftest.sh` |
| `spacemouse/` | 3Dconnexion bridge: Mac helper + TDxInput COM stand-in for Altium |
| `probes/` | small Windows test programs used to find and check each fix (`probes/build.sh`) |
| `env/` | development scripts for a Wine environment in `~/altium-wine` (run, trace, benchmark) |
| `docs/NOTES.md` | the full investigation log |

## The Wine patches

| # | Fix |
|---|---|
| 1 | `start.exe` overflowed on Altium's long sign-in URL |
| 2 | Delphi reads the stack base through `gs:`; rewritten for macOS |
| 3 | `user32.InheritWindowMonitor` (delay-loaded by Altium) |
| 4 | dialogs owned by Delphi's hidden application window hid behind the main window |
| 5 | unpadded RSA decryption in bcrypt (Simbeor licence check; PCB crash) |
| 6 | Direct2D target on a DXMT swap chain (schematic was black) |
| 7, 9 | DirectWrite: keep font faces, cache transformed glyphs (schematic speed) |
| 8, 19 | opt-in frame statistics |
| 10–13 | Direct3D views hidden with their tab, clipped to their visible region, no flash on swap-chain re-creation |
| 14 | opt-in WinINet body trace (debugging) |
| 15 | `GetAdaptersInfo` lists real adapters only, so Altium returns its licence lease |
| 16 | Altium runs in the first process (one Dock icon) |
| 17, 18, 22 | window dragging by the window server, Mac title bar, frame reconciled after tiling |
| 20 | window images in the window's colour space (no per-repaint conversion) |
| 21, 23 | Direct2D: keep state across a frame, streamed buffers, glyph-run cache |
| 24 | clear unused margins of layered-window surfaces (splash-screen lines) |
| 25 | resize title-bar-less windows (floating panels) by their edges |
| 26 | scripted mouse/key events and in-process window snapshots for testing (`WINE_MAC_TEST_MOUSE`) |
| 27 | DirectComposition device for frame timing, so Edge WebView2's GPU process no longer crashes |
| 28 | clear the area under a Direct3D view when it goes away (panel slide stripes) |
| 30 | painting into another process's window reaches that window (Chromium's software compositor) |
| 31 | `GetAsyncKeyState` no longer runs window procedures (start-up crash right after installing) |
| 32 | opt-in activation log (`WINE_LOG_ACTIVATION=1`, on in the app; `=2` adds focus, stacks, Mac focus hand-overs) |
| 33 | destroying a hidden window that holds the focus moves the focus to its parent, as on Windows ("Control 'View…' has no parent window" after File → Open Project) |

## Licence

Not decided yet. The patches change Wine and are under Wine's licence (LGPL 2.1 or later). The
built app contains Wine, DXMT, MoltenVK, GnuTLS, Nettle, GMP and FreeType; their licence texts
are copied into the app (`Contents/Resources/licenses`).
