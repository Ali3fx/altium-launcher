# Changelog

All notable changes to Altium Launcher. Versions follow [Semantic Versioning](https://semver.org).

## [Unreleased]

## [1.1.4] - 2026-12-26

### Fixed

- **Side panels that stayed black** (the Properties panel black, sometimes with a second copy of
  the PCB tool bar in it, until the main window was resized). Two causes, both reproduced in a
  test and fixed in patch 48: a panel whose drawing was paused before it first painted never
  painted afterwards and carried the pixels from under the PCB view to its dock; and the black
  that the driver paints under a Direct3D view when it goes away also went into a panel that was
  paused at that moment. The self-test covers both. Not yet confirmed in Altium itself.
- **A side panel that showed black, or the panel of another tab, after its width was changed**
  (Properties showing the Components list at an old width until something was clicked). Wine
  gave a WPF panel a new, empty view each time it was resized and put it in front; what showed
  through was whatever lay underneath. A window's OpenGL surfaces now share one view, and the
  view of a window whose drawing is paused stays on screen until the window is hidden
  (patch 49). Reproduced and fixed in a model of two tabbed WPF panels, and checked in Altium
  26.12 by resizing the Properties panel, squeezing it small and expanding it.
- **Properties showing the Components list after a tab switch**, until the next resize or
  click. Also in 1.1.3. When a hidden panel was shown again the driver gave its view a new
  drawing surface and forgot the surface's size; the next present then replaced the surface a
  second time, after the frame had been drawn, and the frame was lost. Nothing drew again, so
  the pixels underneath stayed: those of the Components panel, which Altium draws in software.
  The size is now kept (patch 51). The model's software-panel variant went from 21 of 24 steps
  to 24 of 24, and in Altium 26.12 ten sequences of resizes, tab switches and a document
  switch on the Properties and Components panels were right, at once and 5 s later.
- **A panel left black and white after it is pinned.** Unpinning the Properties panel and
  pinning it again left the docked panel mostly black and white for two seconds or more,
  until the pointer moved over it. Altium draws the panel and then moves it into place; the
  driver gave a view a new, empty drawing surface whenever it moved, and Altium then only
  redrew the part that changed. A view that only moves now keeps its surface, and a frame
  that is lost to a change of size has the window repainted (patch 52). Reproduced in the
  panel model (two new steps, failing before and passing now) and checked in Altium 26.12
  with five unpin and pin cycles, two of them filmed. `WINE_MAC_GL_LOG=1` logs what the Mac
  side of the driver does with each OpenGL view.
- **Altium using 60 % of a processor core after a panel was rebuilt**, until another document
  tab was opened; the log grew by about a hundred thousand lines of `wglSetPixelFormatWINE
  failed` (13 MB). Wine's Direct3D kept a pointer to a swap chain after Altium's panel had
  destroyed it. Once that memory was reused, every single draw moved the OpenGL context to
  a spare hidden window and back. The pointer is now cleared when the swap chain goes, and
  a context that had to fall back to the spare window stays there instead of trying again
  for every draw (patch 53, in wined3d). A new test (`env/d3d9_lost_window_test.sh`, also in
  the self-test) went from 170 to 196 µs per draw with one fallback per draw to 14 to 25 µs
  with at most one. In Altium 26.12 two sessions of pin cycles, squeezes and tab switches
  logged no fallback at all; the spin itself came and went by chance before, so it was not
  seen both ways in Altium.
- **Altium freezing for good, now and then.** A request to hide a view could arrive for a
  drawing surface that another thread was still creating and that had no view yet. Code added
  in 1.1.0 for the tab switches read a counter from that missing view, the Mac main thread
  crashed, and the whole program stopped responding with its windows left on screen. A test
  program froze at its start about once in ten runs; with patch 50, not once in 54.

### Changed

- The screen tests photograph and record the test window alone (`env/winid.swift`,
  `env/winrec.swift`), so nothing else on the desktop is captured and a window in front of the
  test window no longer spoils a run.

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

[1.1.4]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.4
[1.1.3]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.3
[1.1.2]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.2
[1.1.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.1
[1.1.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.0
[1.0.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.1
[1.0.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.0
