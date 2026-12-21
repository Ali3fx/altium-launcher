# Changelog

All notable changes to Altium Launcher. Versions follow [Semantic Versioning](https://semver.org).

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

[1.1.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.1
[1.1.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.1.0
[1.0.1]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.1
[1.0.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.0
