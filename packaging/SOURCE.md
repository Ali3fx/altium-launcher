# Source of the Wine inside this app

Altium Launcher's own source, including every patch, is at
https://github.com/Ali3fx/altium-launcher (each release is a tag there). Each release also
offers the exact third-party sources listed below as one archive.

The Wine in `Contents/Resources/wine` is free software (LGPL 2.1 or later). It is built
from the source CodeWeavers publishes for CrossOver 26.3 with the patches in `patches/`
applied in name order, by `build_wine.sh` in this folder:

    RELOCATABLE=1 ALTIUM_WINE_WORK=/Users/Shared/altium-launcher-build ./build_wine.sh all

(`build_wine.sh` expects `patches/` one folder above itself, as in the project layout.)
The script downloads and hash-checks its inputs:

| Input | From |
|---|---|
| Wine (CrossOver 26.3 source) | https://media.codeweavers.com/pub/crossover/source/crossover-sources-26.3.0.tar.gz |
| GnuTLS 3.8.13, Nettle 3.10.2, GMP (from the CrossOver source), FreeType 2.13.3 | see the script |
| MoltenVK 1.2.9 | https://github.com/KhronosGroup/MoltenVK/releases/tag/v1.2.9 |
| wine-mono 10.4.1 | https://github.com/wine-mono/wine-mono/releases |

Direct3D 10/11 comes from DXMT (https://github.com/3Shain/dxmt, LGPL 2.1 or later), the
project's own build of commit 0060b56d03e841f345dd6c261342b43a8cf8ad4a, unmodified:
`d3d11.dll`, `dxgi.dll`, `d3d10core.dll`, `winemetal.dll`, `winemetal.so`.

You may replace any of these libraries with your own builds: they are ordinary files in
`Contents/Resources/wine/lib`.

Licence texts are in `../licenses`. Altium Designer is not part of this app.
