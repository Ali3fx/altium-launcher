# Changelog

All notable changes to Altium Launcher. Versions follow [Semantic Versioning](https://semver.org).

## [1.2.5] - 2027-01-01

### Fixed

- Altium could freeze for good when it unloaded a library while .NET was collecting memory
  (found by Kelvin Tetteh Addo).

### Changed

- Zooming far into dense schematics is about three to five times faster.
- Permissions you give Altium in macOS are kept across updates; macOS asks one last time after this one.

### Updating

From 1.2.x: **Altium Launcher › Check for Updates…**. From 1.1.x: quit Altium, download the
DMG and replace the app in Applications once.

## [1.2.4] - 2026-12-30

### Fixed

- The Properties panel staying black or frozen on an old picture (since 1.2.2).

### Changed

- Microsoft Sans Serif stands in for Segoe UI (Arial where a Mac lacks it).
- Pinning and unpinning panels is faster.

### Updating

From 1.2.x: **Altium Launcher › Check for Updates…**. From 1.1.x: quit Altium, download the
DMG and replace the app in Applications once.

## [1.2.3] - 2026-12-28

### Added

- **Check for Updates…** in Settings, with the launcher's version.

### Fixed

- After an update, Altium Launcher asking to create the Windows environment again. It now applies
  its new settings by itself.
- That button setting the resolution back to the screen's default.

### Updating

From 1.2.x: **Altium Launcher › Check for Updates…**. From 1.1.x: quit Altium, download the
DMG and replace the app in Applications once.

## [1.2.2] - 2026-12-28

### Fixed

- Wine crashing on macOS 15 and 26, so that the Windows environment could not be created (#1).
- The Constraint Manager failing to open with "Object reference not set to an instance of an
  object" (#2, by @LeBonSushi).

### Updating

From 1.2.x: **Altium Launcher › Check for Updates…**. From 1.1.x: quit Altium, download the
DMG and replace the app in Applications once.

## [1.2.1] - 2026-12-27

### Fixed

- Altium freezing for good ("Not Responding") while it opened documents (patch 54).

### Updating

From 1.2.0: **Altium Launcher › Check for Updates…**. From 1.1.x: quit Altium, download the
DMG and replace the app in Applications once.

## [1.2.0] - 2026-12-26

### Added

- Altium Launcher updates itself: **Check for Updates…** downloads the new version, checks its
  signature, replaces the app and opens it again.

### Updating

From 1.1.x, one last time by hand: quit Altium, download the DMG and replace the app in
Applications. Later versions install from **Altium Launcher › Check for Updates…**.

## [1.1.4] - 2026-12-26

### Fixed

- Side panels that stayed black until the window was resized (patch 48).
- Properties showing black or the Components list after the panel was resized or a tab was
  switched (patches 49, 51).
- A panel left black and white after unpinning and pinning it (patch 52).
- Altium freezing for good, now and then (patch 50).
- Altium using 60 % of a processor core after a panel was rebuilt (patch 53).

## [1.1.3] - 2026-12-24

### Fixed

- **Altium closed when a schematic was zoomed far in.** Wine's Direct2D draws a line of text from
  one texture covering the whole line at the current zoom; past 16384 pixels DXMT handed the
  request to Metal, which ended the process. Such text is now filled from its outlines, and an
  oversized bitmap is refused with Direct2D's own error (patch 47). The self-test covers it.

### Added

- **Performance figures and three short clips** in the README (3D rotation, 2D panning, a dense
  schematic), measured on release 1.1.2 with `env/bench_installed.sh`.

### Changed

- The README's idle figure is now measured on 1.1.2: Altium uses 20–30 % of one core and the Wine
  server about 15 %, depending on what is open. A start that stopped at an empty main window,
  seen once while measuring, is listed under known gaps.

## [1.1.2] - 2026-12-23

### Added

- **Install steps with screenshots** in the README.
- **Use Mac shortcuts** (Settings › Keyboard): Command acts as Ctrl in Altium, so Command-S
  saves, and the left Option key is Alt; the right Option key still types special characters.
  Off by default. Takes effect the next time Altium starts.
- **Command-Shift-Z redoes** (Redo in the Edit menu sends Ctrl-Y; patch 46), with or without the
  setting above.
- **Uninstall** (Settings › Windows environment): moves the Altium Designer app, the data folder
  with the Windows environment, and the logs to the Trash, and Altium Launcher itself and the
  downloaded installer if you tick them. Nothing is deleted until you empty the Trash. From a
  terminal: `AltiumLauncher --uninstall [--all]`.
- A **Buy me a coffee** link (the ready and running screens, About, and the repository's Sponsor
  button).

### Fixed

- **Altium started from its installer's last page** ("Launch Altium Designer" left ticked) drew
  its web pages wrongly, for example License Management, until it was restarted from the Altium
  Designer app. The launcher switched Altium to its bundled browser only after the installer had
  closed, too late for that first start. The setting is now applied during the installation, and
  such an Altium also gets the launcher's start settings and its clean-up helper.
- **Altium's own update** (the update notification inside Altium) started its installer, which
  then closed by itself: the helper that tidies up after Altium exits also ended the installer.
  It now waits for the installer, applies Altium's settings and refreshes the Altium Designer
  app. Tested with stand-in processes only, not yet with a real update.
- **Start-up:** the main window no longer appears small and white, jumps, and then maximizes. It
  maximizes in one step and stays under a plain curtain with a spinner until Altium has drawn it
  (patches 44, 45).
- **Panels and tab switches:** the Properties panel and other side panels went black for up to
  half a second on every tab switch. A panel that is replaced now keeps its picture until the new
  one is drawn and has stopped changing (patch 45).
- The set-up window cut off its bottom buttons once the Shortcuts row was added.
- Settings: a switch now moves at once and shows a spinner while the change is applied, and a
  change takes under a second instead of several; changing a setting while Altium was running
  could hang the window.
- Settings: button titles were teal on grey, hard to read, while the window was selected.

### Changed

- The file chooser for Altium's installer also mentions `Installer.exe` of Altium's offline
  package (untested).

## [1.1.1] - 2026-12-21

### Fixed

- Switching document tabs (and opening documents) flashed the document area black for about half
  a second. The previous picture now stays until the new tab has drawn, as on Windows; the short
  black blink on every other tab switch is gone too (patch 43).

## [1.1.0] - 2026-12-21

### Added

- **Open Altium's files from the Finder.** The Altium Designer app now declares the file types
  Altium's installer registered (`.PrjPcb`, `.PcbDoc`, `.SchDoc`, `.PcbLib`, `.SchLib`, `.OutJob`
  and more). Double-click one, use Open With, or drop files on the Dock icon; while Altium is still
  starting, files wait until its main window is up (patch 40). Existing Altium Designer apps are
  remade once at the next start.
- **⌘Q quits Altium.** ⌘Q, Quit in the app menu and Quit in the Dock now close Altium's main
  window as its close button does, so Altium asks about unsaved changes and shuts down normally,
  returning its licence lease (patch 41). Before, quitting needed ⌘⌥Q and ended Altium like the
  end of a Windows session, without its own shutdown.
- **A Mac alert when Altium crashes**, with a button that shows the log, instead of Wine's crash
  dialog.
- **Move to Applications:** opened from the disk image or Downloads, Altium Launcher offers to move
  itself to the Applications folder.

### Fixed

- The multi-board schematic (.MbsDoc) and ActiveBOM drew with WPF in software and were slow to pan
  and zoom. WPF now draws on the GPU (Direct3D 9 on OpenGL), and the views no longer stay black
  (patch 35) or turn black around what was redrawn (patch 36).
- Arcs were missing from schematic symbols, such as the coils of inductors (patch 37).
- An error about Altium's `CommonImagesManager` popped up at every start (patch 38).
- Logs no longer start with several hundred lines of MoltenVK information.

### Changed

- Settings that come with an update are applied by the Altium Designer app at its next start,
  without opening Altium Launcher.

## [1.0.1] - 2026-12-14

### Fixed

- Creating a PCB project with Altium's default sheet template failed with
  `D2DERR_TARGET_NOT_GDI_COMPATIBLE` (SharpDX.Direct2D1). Altium's .NET editors draw part of the
  sheet with GDI into a Direct2D target; DXMT's surfaces cannot hand out a GDI device context, so
  Wine's Direct2D now gives GDI a copy of the target and copies the result back (patch 34).

### Known issues

- The multi-board schematic (.MbsDoc) is slow to pan and zoom. It is drawn with WPF, which renders
  in software here because WPF's Direct3D 9 path draws nothing inside Altium's windows under Wine.

## [1.0.0] - 2026-12-09

The first release.

### Highlights

- **Altium Designer 26 on Apple Silicon** through a Wine built from CrossOver 26.3's source,
  under Rosetta 2, with Direct3D 11 on Metal from DXMT.
- **A set-up window** that installs Rosetta, creates the Windows environment and runs Altium's
  installer, picking the installer up from Downloads by itself.
- **Altium Designer as its own Mac app**, with Altium's icon, in Applications. Altium Launcher stays
  the place for settings, updates, activity and help.
- **Update checks** against GitHub releases (once a day, and from the app menu).
- **3Dconnexion SpaceMouse** support through 3DxWare for macOS.

### Wine fixes

33 patches on top of CrossOver 26.3, among them: licensing (RSA without padding, real network
adapters so the licence lease is returned), Direct2D and DirectWrite on DXMT (schematic drawing and
speed), Mac window behaviour (one Dock icon, native title bar, dragging, tiling, edge resizing of
floating panels), Altium's bundled Chromium for web content, a start-up crash after installing, and
the "Control 'View…' has no parent window" error after File > Open Project. See the patch table in
the README.

### Known issues

- Idle CPU use of 30–40 % of one core.
- Microsoft Edge WebView2 cannot draw, so Altium uses its bundled CefSharp browser.
- The app is not notarised: approve it once in System Settings > Privacy & Security.

### Upgrading from development builds

Builds before 1.0 were called Lumen. On first start Altium Launcher moves their data from
`~/Library/Application Support/Lumen` to `~/Library/Application Support/Altium Launcher` (and the
logs likewise) and remakes the Altium Designer app. Move the old Lumen app to the Trash.

[1.2.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.2.1
[1.2.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.2.0
[1.1.4]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.4
[1.1.3]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.3
[1.1.2]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.2
[1.1.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.1
[1.1.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.0
[1.0.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.1
[1.0.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.0
