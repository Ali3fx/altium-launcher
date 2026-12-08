Lumen
=====

Lumen runs Altium Designer on an Apple Silicon Mac without a Windows virtual machine.
It is an unofficial launcher, not made or supported by Altium, and it does not
contain Altium Designer: you install that with your own Altium account and licence.

Install
1. Drag Lumen onto Applications.
2. Open it. This copy is not notarised by Apple, so the first time macOS refuses:
   open System Settings > Privacy & Security, scroll down and click "Open Anyway".
3. Follow the steps in the window: Rosetta, the Windows environment, then Altium.
   For the last one, Lumen opens altium.com: sign in there and download the installer
   (AltiumDesignerSetup....exe). Lumen finds it in Downloads; Altium's own installer
   then signs you in and downloads the program (several GB).
4. Lumen adds an "Altium Designer" app to Applications, with Altium's own icon. Open
   Altium from there, Launchpad or the Dock, like any app.

Good to know
- Open Lumen for settings, updates, logs and help.
- Everything Lumen creates is in ~/Library/Application Support/Lumen.
  Logs are in ~/Library/Logs/Lumen.
- Needs an Apple Silicon Mac with macOS 15 or later and about 10 GB of free disk
  space. It was developed and tested on macOS 27 only; older versions are untried.

What is inside
Wine (CrossOver 26.3 source with fixes for Altium), DXMT for Direct3D 11 on Metal,
MoltenVK, GnuTLS, FreeType. Licences and the source of the changes are inside the app
under Contents/Resources/licenses and Contents/Resources/source.
