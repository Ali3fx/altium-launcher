<p align="center">
  <img src="docs/assets/icon.png" width="128" height="128" alt="Altium Launcher icon">
</p>

<h1 align="center">Altium Launcher</h1>

<p align="center">
  <b>Run Altium Designer on an Apple Silicon Mac, without a Windows virtual machine.</b>
</p>

<p align="center">
  <a href="https://github.com/Ali3fx/altium-launcher/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Ali3fx/altium-launcher?label=release"></a>
  <img alt="macOS 15 or later on Apple Silicon" src="https://img.shields.io/badge/macOS-15%2B%20%C2%B7%20Apple%20Silicon-black">
  <a href="LICENSE"><img alt="Licence: LGPL 2.1 or later" src="https://img.shields.io/badge/licence-LGPL--2.1--or--later-blue"></a>
  <a href="https://github.com/Ali3fx/altium-launcher/actions/workflows/checks.yml"><img alt="Checks" src="https://github.com/Ali3fx/altium-launcher/actions/workflows/checks.yml/badge.svg"></a>
</p>

<p align="center">
  <img src="docs/assets/window.png" width="420" alt="The Altium Launcher window, ready to open Altium Designer">
</p>

Altium Launcher is a Mac app that installs and runs **Altium Designer 26** on Apple Silicon. Inside
is a Wine built from the source CodeWeavers publishes for CrossOver 26.3, running under Rosetta 2,
with Direct3D 11 on Metal from [DXMT](https://github.com/3Shain/dxmt) and forty-five Wine fixes
made for Altium. The approach follows [Recall](https://github.com/AsherJN/recall).

> [!IMPORTANT]
> Altium Launcher is not made, endorsed or supported by Altium. It contains no Altium software:
> you install Altium Designer with your own Altium account and licence, through Altium's own
> installer.

<p align="center">
  <img src="docs/assets/demo-pcb-3d.gif" width="840" alt="Rotating Altium's Mini PC example board in 3D on a Mac">
</p>
<p align="center"><sub>Altium's bundled Mini PC example board, recorded on an M5 Pro MacBook Pro.
More clips and figures under <a href="#performance">Performance</a>.</sub></p>

## Features

- **One app to set it all up.** The window installs Rosetta, creates the Windows environment, and
  runs Altium's installer (it picks up `AltiumDesignerSetup….exe` from Downloads by itself).
- **Altium Designer as a real Mac app.** An **Altium Designer** app with Altium's own icon appears
  in Applications; open it from there, Launchpad or the Dock. One Dock icon, a native title bar,
  full screen, smooth window dragging and tiling.
- **Opens Altium's files from the Finder.** Double-click a `.PrjPcb`, `.PcbDoc`, `.SchDoc` or any
  other file type Altium registered, choose Open With, or drop files on the Dock icon. If Altium is
  still starting, the file opens once its main window is up.
- **⌘Q quits Altium properly.** ⌘Q, Quit in the menu and in the Dock close Altium as its close
  button does: it asks about unsaved changes and returns its licence lease.
- **Behaves like a Mac app when things go wrong.** If Altium crashes, a Mac alert offers the log
  instead of Wine's crash dialog; opened from the disk image, Altium Launcher offers to move itself
  to Applications.
- **Mac shortcuts, if you want them.** Command-Z, X, C, V and A always work, and
  Command-Shift-Z redoes. With **Use Mac shortcuts** on in Settings, Command acts as Ctrl
  everywhere in Altium (Command-S saves) and the left Option key is Alt.
- **Fast drawing.** Schematic, PCB and 3D views use Direct3D 11 and Direct2D on Metal.
- **Calm windows.** Start-up, tab switches and panels keep their picture until the new one is
  drawn, instead of flashing black or white.
- **3Dconnexion SpaceMouse** support through 3DxWare for macOS.
- **Settings in one place:** updating Altium, display scaling, keyboard shortcuts, SpaceMouse,
  logs, maintenance, and **Uninstall**, which moves Altium, its environment and the logs to the
  Trash.
- **Updates itself:** Altium Launcher › Check for Updates… downloads a new release, checks its
  signature, replaces the app and opens it again.

## Install

**1. Download and copy the app.** Get the newest `Altium-Launcher-<version>.dmg` from
[Releases](https://github.com/Ali3fx/altium-launcher/releases/latest), open it and drag
**Altium Launcher** to Applications.

**2. Open it once past macOS's check.** The app is not notarised by Apple, so macOS blocks it the
first time. Open **System Settings › Privacy & Security**, scroll down to the message about
Altium Launcher and click **Open Anyway**. This is needed once.

**3. Let the window prepare the Mac.** It walks through three steps and shows one button at a time:
Rosetta (Apple's translator for Intel programs), a private Windows environment (a folder, about a
minute), then Altium's installer.

<p align="center">
  <img src="docs/assets/step-1-rosetta.png" width="250" alt="Step 1: Install Rosetta">
  <img src="docs/assets/step-2-environment.png" width="250" alt="Step 2: Create Windows Environment">
  <img src="docs/assets/step-3-download.png" width="250" alt="Step 3: Download the Installer">
</p>

**4. Download Altium's installer and run it.** altium.com hands out the installer only after you
sign in, so **Download the Installer** opens that page in your browser. Save
`AltiumDesignerSetup….exe` to Downloads; the window notices it and offers **Install Altium
Designer**. Altium's installer opens in its own window: sign in with your Altium account and follow
its steps (it downloads several GB).

<p align="center">
  <img src="docs/assets/step-4-install.png" width="250" alt="The installer was found in Downloads: Install Altium Designer">
  <img src="docs/assets/step-5-installing.png" width="250" alt="Altium's installer is running in its own window">
  <img src="docs/assets/step-6-ready.png" width="250" alt="Ready: Open Altium Designer">
</p>

**5. Open Altium Designer.** When the installer closes, the window says **Ready** and an
**Altium Designer** app is in Applications. Open it from there, Launchpad or the Dock, like any
app. Altium Launcher is only needed again for settings and updates.

> [!TIP]
> On the installer's last page, untick **Launch Altium Designer** and open Altium from the
> **Altium Designer** app instead. An Altium started by the installer runs, but under the
> installer's name and Dock icon until you reopen it.

**Updating Altium.** Download the newer `AltiumDesignerSetup….exe` and choose
**Settings › Update or Reinstall…** in Altium Launcher; your settings and licence stay. The update
offered inside Altium itself is new in this version and has had little testing.

**Offline installer.** Altium's offline package is untested: unpack it and pick its `Installer.exe`
with **Choose Installer…**.

**Requirements:** an Apple Silicon Mac, macOS 15 or later, about 10 GB of free disk space, and your
own Altium Designer licence. Developed and tested on macOS 27 with Altium Designer 26.12; older
macOS versions are untried.

**Where things are:** the Windows environment and Altium live in
`~/Library/Application Support/Altium Launcher` (Altium's C: drive is `prefix/drive_c`), logs in
`~/Library/Logs/Altium Launcher`. To update, choose **Check for Updates…** in Settings or the Altium Launcher menu (or
replace the app by hand); your environment and Altium stay.
To remove everything, quit Altium and choose **Settings › Uninstall…**: the Altium Designer app,
those two folders and, if you like, Altium Launcher itself move to the Trash (so does anything
saved inside Altium's C: drive; files in your Mac's own folders stay).

## Status

Developed and tested on an M5 Pro MacBook Pro with macOS 27.2 and Altium Designer 26.12.2. It also
runs on an M3 MacBook Air with 8 GB of memory, less smoothly:

| Works | Notes |
|---|---|
| Install, sign-in, licensing at start-up | the licence lease is returned on exit (patch 15) |
| Schematic and PCB editing, 3D view, outputs, saving | Direct3D 11 through DXMT; Direct2D fixes (patches 6, 7, 9, 21, 23, 47) |
| Mac window behaviour | one Dock icon, native title bar and full screen, smooth dragging, tiling (16–22) |
| Floating panels resize by their edges | patch 25 |
| Opening projects (File › Open Project) | patch 33 |
| New projects with Altium's default sheet template | patch 34 |
| Multi-board schematic and ActiveBOM (WPF) on the GPU, without black areas | patches 35, 36 |
| Arcs in schematic symbols (inductor coils) | patch 37 |
| Opening Altium's files from the Finder | patch 40 |
| ⌘Q, Quit in the menu and the Dock | patch 41 |
| Switching document tabs without a black flash: the old picture stays until the new one is drawn | patch 43 |
| Start-up without a white or half-drawn window; panels and tab switches without black | patches 44, 45 |
| Side panels that stayed black until the window was resized | patch 48 |
| A side panel showing black or another tab's panel after its width was changed | patch 49 |
| Altium freezing for good, now and then, while a view was being created | patch 50 |
| A side panel showing the panel of the tab before it, until the next resize or click | patch 51 |
| A side panel left black and white after it is pinned | patch 52 |
| Altium at 60 % of a processor core after a panel was rebuilt | patch 53 |
| Altium freezing for good while it opened documents or started a helper program | patch 54 |
| The Properties panel staying black or frozen on one early picture | patches 55, 56 |
| Slow pinning and unpinning of panels (a server round trip for every hooked message) | patches 57, 58 |
| Altium freezing for good when it unloaded a library | patch 60 |
| Slow zooming far into dense schematics (labels out of sight were drawn in full) | patch 59 |
| Command as Ctrl (optional), Command-Shift-Z as Redo | Settings › Use Mac shortcuts; patch 46 |
| Home page and other web content | Altium's bundled Chromium instead of Edge WebView2 (patch 30) |
| 3Dconnexion SpaceMouse | bridge from 3DxWare for macOS (`spacemouse/`) |

### Performance

Measured on 24 December 2026 with release 1.1.2 and Altium Designer 26.12.2 on an M5 Pro MacBook
Pro (18 cores, 48 GB, macOS 27.2, built-in 120 Hz display), with the example designs that come
with Altium. One run each; `env/bench_installed.sh` repeats them.

| What | Result |
|---|---|
| Start-up | main window after about 45 s, ready after 65–75 s |
| Opening a 3 MB board, a 7 MB board, a dense schematic | 8 s, 7 s, 10 s |
| Opening the 50 MB Mini PC board | 22 s |
| Panning in 2D with 60 mouse moves a second | 52–54 frames a second: schematic, 7 MB board and 50 MB board alike |
| Zooming in 2D with 30 wheel steps a second | 28 frames a second, one for each step |
| Rotating in 3D, 7 MB board | about 108 frames a second |
| Rotating in 3D, 50 MB board | about 38 frames a second |
| Idle, one project open | Altium uses 20–25 % of one core |
| Idle, four documents open | Altium uses about 30 % of one core, the Wine server about 15 % |

The 2D figures are limited by the test's input rate, not by drawing. Start-up and loading are
Altium's own Windows code running under Rosetta.

<p align="center">
  <img src="docs/assets/demo-pcb-2d.gif" width="840" alt="Panning and zooming the Mini PC example board in 2D">
</p>
<p align="center">
  <img src="docs/assets/demo-schematic.gif" width="840" alt="Panning and zooming a dense FPGA schematic">
</p>

**Known gaps:** Altium is never fully idle: with documents open it and the Wine server together
use about 45 % of one core, which is under 3 % of an 18-core Mac but costs battery (Altium's
background threads poll every millisecond, and Wine wakes them that often; Windows rounds such
sleeps to its 15.6 ms timer tick). Once during these measurements, a start 17 seconds after
closing Altium stopped at an empty main window; ending Altium and opening it again worked, and the
cause is not known yet. Microsoft Edge WebView2
cannot draw (it needs DirectComposition), so Altium is set to use its bundled CefSharp browser.
The app is not notarised. Every finding is written up in [`docs/NOTES.md`](docs/NOTES.md).

## Building from source

Needs Apple's Command Line Tools and, from Homebrew, `bison`, `mingw-w64` and `pkgconf`.
3DxWare for macOS is needed only for the SpaceMouse helper.

```bash
packaging/make_release.sh --install
```

This builds Wine and its libraries from hash-checked sources with every patch applied (in
`/Users/Shared/altium-launcher-build`, a neutral path so no personal folder names end up in the
binaries; about six minutes on an M5 Pro), downloads the pinned DXMT build, builds the SpaceMouse
pieces and test probes, assembles `Altium Launcher.app`, runs the self-test and installs the app.
`--dmg <file>` writes a disk image; `--rebuild` starts Wine from scratch.

`packaging/selftest.sh` checks a built app in a throwaway environment: Direct3D 11, Direct2D
interop and arcs, the crypto and network fixes, HTTPS, SpaceMouse, panel resizing, the drawing
fixes, file icons, the Altium Designer app, and that Altium's installer starts.

**DXMT:** the app needs a DXMT build with Direct2D interop (DXMT PR 222, merged after v0.80). DXMT's
CI builds expire, so the tested build of commit `0060b56d` is kept as an asset of this project's
[`deps` release](https://github.com/Ali3fx/altium-launcher/releases/tag/deps);
`packaging/fetch_dxmt.sh` downloads and hash-checks it. `--dxmt <dir>` uses another build.

### Releases

Releases are made with `packaging/publish_release.sh` from a clean `main`: it rebuilds everything,
runs the self-test, writes the disk image, attaches the exact third-party sources the Wine was built
from, tags the commit and creates a **draft** GitHub release with notes from
[`CHANGELOG.md`](CHANGELOG.md). The **Release build** workflow does the same on a GitHub macOS
runner (Actions › Release build › Run workflow).

## Repository layout

| Folder | What |
|---|---|
| `build/build_wine.sh` | builds Wine (CrossOver 26.3 source) and its libraries; `RELOCATABLE=1` for the app |
| `patches/` | the Wine fixes, applied in name order |
| `patches-experimental/` | work that is not in the build (cross-process Core Animation layer hosting) |
| `packaging/` | the app: launcher, SwiftUI set-up window (`setup/`), set-up engine (`support/engine.sh`), `make_app.sh`, `make_release.sh`, `selftest.sh`, `publish_release.sh` |
| `spacemouse/` | 3Dconnexion bridge: Mac helper + TDxInput COM stand-in for Altium |
| `probes/` | small Windows test programs used to find and check each fix (`probes/build.sh`) |
| `env/` | development scripts for a Wine environment in `~/altium-wine` (run, trace, benchmark); `bench_installed.sh` measures an installed Altium Launcher |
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
| 34 | GDI drawing into a Direct2D target on DXMT works on a copy of the target (`D2DERR_TARGET_NOT_GDI_COMPATIBLE` on a new project's default sheet) |
| 35 | OpenGL views: attach waiting contexts when a view is shown, show the view the context draws to, repaint after lost frames, no main-thread self-wait (WPF's multi-board schematic and ActiveBOM were black) |
| 36 | wined3d: Apple's OpenGL cleared the whole frame for the first scissored clear after a view change; partial clears now read one pixel back first (black margins in WPF views) |
| 37 | `ID2D1GeometrySink::AddArc` draws arcs (it added a straight line: inductor coils were missing) |
| 38 | `ExtractAssociatedIcon` falls back to the generic file icon, as Windows does (an error from Altium's `CommonImagesManager` at every start) |
| 39 | test aid: right-button drags |
| 40 | documents opened from the Finder go to `wine start /unix` once the program has a main window (`WINE_MAC_OPEN_WITH`) |
| 41 | quitting from the Mac (⌘Q, the menu, the Dock) closes the main windows like their close buttons, instead of ending a Windows session and terminating (`WINE_MAC_QUIT_CLOSES_WINDOWS`) |
| 42 | test aid: key presses carry their characters and Command keys go to the menus first, so ⌘Q can be tested |
| 43 | a Direct3D view that goes away (tab switched, swap chain released) keeps its last frame on screen until the next view presents or GDI draws there; new views wait for their first frame (`WINE_MAC_LINGER_MS`, default 1500, 0 = off) |
| 44 | a window that is maximized while it is being shown is maximized in one step, below the menu bar; an area whose drawing is paused (`WM_SETREDRAW`) keeps its picture (`WINE_MAC_KEEP_PAUSED`, 0 = off) |
| 45 | a large child window that is hidden keeps its picture until what replaces it has been drawn and is still (compared by pixels; `WINE_MAC_HOLD_MS`, default 1500, 0 = off; `WINE_MAC_HOLD_LOG=1` logs each hold); a large main window can start under a plain curtain with a spinner until it is drawn (`WINE_MAC_STARTUP_CURTAIN_MS`, set by the launcher) |
| 46 | Redo in the Mac Edit menu: Command-Shift-Z sends Ctrl-Y |
| 47 | Direct2D: glyph runs and bitmaps larger than a texture can be (crash when zooming far into a schematic) |
| 48 | a window that was paused (`WM_SETREDRAW`) before it first painted is painted when drawing resumes; the black under a Direct3D view stays out of paused windows (side panels that stayed black) |
| 49 | the OpenGL surfaces of a window share one Mac view; the view of a paused window stays on screen, and goes when the paused window is hidden (WPF panels black, or showing another tab, after a resize) |
| 50 | a hide request for a surface that has no view yet no longer crashes the Mac main thread (the program froze for good) |
| 51 | a view shown again keeps its surface size, so the next present does not replace the surface and lose the frame (a WPF panel showing the software-drawn panel of the tab before it) |
| 52 | a view that moves without changing size keeps its OpenGL surface, and a frame lost to a change of size has the window repainted (a WPF panel left black and white after Altium docks it again); `WINE_MAC_GL_LOG=1` logs the Mac side of each OpenGL view |
| 53 | wined3d: a context no longer points at a destroyed swap chain, and stays on the spare window once it had to fall back to it (every draw moved the OpenGL context to the spare window and back after WPF closed a panel's swap chain: Altium at 60 % of a core) |
| 54 | ntdll: a fork and a flush of the write buffers take turns, and so do two flushes (under Rosetta they stop each other for good: Altium froze when it started a program while the .NET collector ran) |
| 55 | winemac: an OpenGL view whose Direct3D device is gone is hidden when GDI draws over it (the Properties panel black or stuck on one early picture) |
| 56 | winemac: the same for a view that got no frame after its window was resized |
| 57 | win32u: a window operation looks only at the client surfaces it can concern |
| 58 | win32u, server: a thread keeps its hook chains instead of asking the server three times for every hooked message |
| 59 | d2d1: a text run that lies wholly outside the target or its clip is left out (every label of a schematic was drawn at full size at any zoom) |
| 60 | ntdll: unloading a library and a flush of the write buffers take turns too (the same Rosetta fault as in patch 54) |

## Support

Altium Launcher is free and open source. If it is useful to you, you can support its development:

<a href="https://buymeacoffee.com/ali3fx"><img alt="Buy me a coffee" src="https://img.shields.io/badge/Buy%20me%20a%20coffee-ali3fx-FFDD00?logo=buymeacoffee&logoColor=black" height="28"></a>

## Contributing

Bug reports and fixes are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) first, especially the
part about logs: they can contain licence data, so check them before posting.

## Licence

Altium Launcher is free software under the [GNU Lesser General Public License 2.1 or later](LICENSE),
the same licence as Wine, which its patches change. The built app also contains DXMT (LGPL 2.1 or
later), MoltenVK (Apache 2.0), GnuTLS (LGPL 2.1 or later), Nettle and GMP (LGPL 3 or later / GPL 2
or later), FreeType (FreeType licence) and wine-mono; their licence texts are inside the app under
`Contents/Resources/licenses`.

Altium and Altium Designer are trademarks of their respective owners; they are used here only to
say what this project works with.

## Thanks

[Recall](https://github.com/AsherJN/recall) for the recipe, [CodeWeavers](https://www.codeweavers.com)
for publishing CrossOver's source, the [Wine](https://www.winehq.org) project, and
[DXMT](https://github.com/3Shain/dxmt) by Feifan He.
