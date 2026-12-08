Altium Designer on Mac
======================

Runs Altium Designer on an Apple Silicon Mac without a Windows virtual machine.
This is an unofficial launcher; it is not made or supported by Altium. It does not
contain Altium Designer: you install that with your own Altium account and licence.

Install
1. Drag "Altium Designer" onto "Applications".
2. Open it. This copy is not notarised by Apple, so the first time macOS refuses:
   open System Settings > Privacy & Security, scroll down and click "Open Anyway".
3. Follow the three steps in the window: Rosetta, Windows environment, Altium.
   For the last one, download AltiumDesignerSetup....exe from altium.com and choose
   it; Altium's own installer then signs you in and downloads the program (several GB).
4. Click "Start Altium Designer". From then on the app starts Altium directly.

Good to know
- Hold Option while opening the app to get the set-up window back (update Altium,
  display scaling, SpaceMouse, logs).
- Everything the app creates is in ~/Library/Application Support/Altium on Mac.
  Logs are in ~/Library/Logs/Altium on Mac.
- Needs an Apple Silicon Mac with macOS 15 or later and about 12 GB of free disk
  space. It was developed and tested on macOS 27 only; older versions are untried.

What is inside
Wine (CrossOver 26.3 source with 31 fixes for Altium), DXMT for Direct3D 11 on Metal,
MoltenVK, GnuTLS, FreeType. Licences and the source of the changes are inside the app
under Contents/Resources/licenses and Contents/Resources/source.
