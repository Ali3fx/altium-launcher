# Changelog

All notable changes to Altium Launcher. Versions follow [Semantic Versioning](https://semver.org).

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

[1.0.0]: https://github.com/Ali3fx/altium-launcher/releases/tag/v1.0.0
