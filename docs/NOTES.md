# Altium Designer on macOS — feasibility notes

Status on 2026-12-07 (end of day): **Altium Designer 26.12.2 installs, licenses, and opens
both schematics and PCBs** on an M5 Pro under a self-built Wine (CrossOver 26.3 source,
x86_64 under Rosetta, macOS 27.2) with six patches plus DXMT for Direct3D 11.
User report: PCB view is smooth; schematic view is smooth after the two DirectWrite patches.
Not yet tested: PCB 3D view, routing/editing, saving, outputs, printing, long sessions.
Each Altium start needs the licence chosen again ("Connect to Workspace").

## Layout

| Where | What |
|---|---|
| `build/build_wine.sh` | Builds Wine and its x86_64 libraries; applies `patches/*.patch` |
| `patches/` | Our fixes to Wine (see below) |
| `env/` | `setup_prefix.sh`, `run.sh`, `watch_windows.sh`, `debug_exceptions.sh` |
| `probes/` | Small Windows test programs (Direct3D 11, HTTPS, window list) |
| `~/altium-wine/` | Build tree, Wine (`dist/`), Windows environments (`prefixes/`), logs |

Altium is installed in the `clean` prefix: `~/altium-wine/prefixes/clean`.
Start it with `./env/run.sh clean x2 'C:\Program Files\Altium\AD26\X2.exe'`.

## What Altium 26 is made of (matters for porting)

- Installer: 32-bit native Delphi, WinINet for HTTPS.
- Sign-in: `Authorizer.exe`, self-contained .NET, opens the **system browser** via
  `cmd /c start <url>` and polls `actionwait.altium.com`. No embedded browser.
- Main program `X2.exe`: 64-bit Delphi hosting its **own .NET 10 runtime** (CoreCLR
  10.0.10) with WPF, WinForms and DevExpress. It does not need .NET Framework 4.8.
- Graphics seen so far: WPF over Direct3D 9; SharpDX is present for the editors.

## Patches

1. `0001-start-long-url.patch` — `start.exe` overflowed a 260-char stack buffer on
   Altium's long OAuth URL, so the sign-in browser never opened.
2. `0002-ntdll-delphi-gs-stack-bounds.patch` — Delphi reads the stack base with
   `movabs rax, gs:[8]`. On macOS `%gs` is not the Windows TEB, so Altium's exception
   hook copied ~98 MB of "stack" and crashed X2.exe at startup. The loader now rewrites
   that 12-byte routine (present in 182 Altium modules) to go through `gs:[0x30]`.

3. `0003-user32-inheritwindowmonitor.patch` — X2.exe (Delphi VCL) delay-loads
   `user32!InheritWindowMonitor`, which Wine lacked. Showing some forms raised exception
   `C06D007F` and the form never opened ("Choose a license"). Also stubs
   `GetPointerFrameInfoHistory`, delay-loaded by the schematic editor.

`probes/delay_imports.py` lists delay-loaded functions Altium needs that Wine lacks; rerun
it after every Altium update. Remaining misses are all in `libcef.dll`.

## Display

Wine draws at 1x by default and macOS upscales it, which is blurry on a Retina screen.
The `clean` prefix has `HKCU\Software\Wine\Mac Driver\RetinaMode=y` and
`HKCU\Control Panel\Desktop\LogPixels=192` (200% scaling).

WPF pages hosted inside Altium's Delphi windows (License Management is one) drew nothing
through wined3d's Direct3D 9. The prefix sets
`HKCU\Software\Microsoft\Avalon.Graphics\DisableHWAcceleration=1` so WPF renders in
software. This does not affect the PCB editor's own Direct3D use.

4. `0004-winemac-delphi-dialog-zorder.patch` — error dialogs flashed and vanished behind
   the main window, which then swallowed all clicks. Cause: Altium's dialogs are owned by
   Delphi's hidden zero-size `TApplication` window; winemac made them Cocoa child windows
   of it; the VCL orders that owner directly below the main form while a modal dialog is
   up, and Cocoa drags child windows along with their parent. The patch leaves windows
   with a zero-size owner unparented, and restores Wine's order when Cocoa raises a
   disabled window on a click. Evidence: `probes/zorder.exe` showed Wine had the dialog
   frontmost while it was hidden on screen; a `+win` trace showed the repeating
   `SetWindowPos(main, after dialog)` / `SetWindowPos(TApplication, after main)` calls.
   Built, not yet confirmed on screen.

5. `0005-bcrypt-rsa-decrypt-pad-none.patch` — the PCB crash. Simbeor (both bundled
   versions) decrypts its licence with `BCryptDecrypt(..., BCRYPT_PAD_NONE)` on an
   `RSAPRIVATEBLOB` key, 64-byte blocks. Wine returned `STATUS_NOT_IMPLEMENTED`, the
   licence record came back empty, `std::stoi("")` threw on a worker thread and the
   process was terminated. The patch implements unpadded RSA decryption in bcrypt's unix
   library (own modular exponentiation; GnuTLS has no such API).
   `probes/bcrypt_rsa_raw_probe.c` checks it against a fixed test key: passes.
   Found with `probes/imports.py` (what Simbeor imports) and `probes/call_sites.py`
   (the flags constant at the call). The virtual-machine theory was wrong.

6. `0006-d2d1-gdi-compatible-target-on-dxmt.patch` — schematic view black with
   `E_INVALIDARG` on DXMT. The schematic editor creates its Direct2D target on a swap
   chain back buffer with `D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE`; DXMT's back buffer
   lacks `D3D11_RESOURCE_MISC_GDI_COMPATIBLE`, and Wine's d2d1 refused the bitmap
   ("Incompatible bitmap options 0xb, surface options 0x3"). The patch drops the GDI
   option when the surface cannot provide it. `probes/d2d_swapchain_probe.c ... 10 gdi`
   reproduces the error before the patch and passes after.

**After every Wine rebuild run `env/dxmt.sh on <dir>` again**: `make install` restores
Wine's own d3d11/dxgi/d3d10core.

10. `0010-winemac-hide-client-view-with-window.patch` — after a PCB had been opened its
    view stayed on screen over the schematic, home page and every other tab. Altium
    hides an inactive document tab by hiding its `TdxTabSheet` (seen with
    `probes/child_tree.exe`); winemac showed a client-surface view on its first present
    and never hid it. `macdrv_client_surface_update()` now hides the view when
    `IsWindowVisible()` is false. `probes/tab_views_probe.c` (two tab pages, each with a
    Direct3D 11 swap chain) with `WINEDEBUG=+macdrv` shows the views being hidden and
    shown in step with the tabs. On-screen result in Altium: to be confirmed.

11. `0011-winemac-clip-client-view-to-visible-region.patch` — Altium's slide-out side
    panels (Components, Properties) opened underneath the PCB view. A client-surface
    view is a Cocoa subview above everything Wine paints into the Mac window, so any
    sibling child window overlapping it is covered. The driver now takes the window's
    visible region (`GetRandomRgn(SYSRGN)` on a `DCX_CLIPSIBLINGS` DC) on every layout
    change and applies it as a `CAShapeLayer` mask on the view.
    `probes/overlap_probe.c` with `WINEDEBUG=+macdrv`: view clipped to
    (0,0)-(880,800) of 1280x800 while a panel covers the right 200 px, fully visible when
    it closes. On screen in Altium: to be confirmed. Untested shapes: panels docked at the
    bottom, floating panels, several overlapping at once.

12. `0012-winemac-swap-chain-recreate-no-flash.patch` — saving a PCB briefly showed an
    old page (the License Management page) in the PCB area. A `+win,+macdrv` trace of a
    save showed the PCB view never hidden or re-clipped, but
    `client_surface_create created <same hwnd>` three more times: Altium re-creates the
    swap chain. DXMT released the old Metal view (removed at once) and the driver made
    the new, empty view current at once; until the first frame the window showed whatever
    Wine last painted under the view, which is never repainted because Direct3D owns that
    area. First attempt (new view takes over on its second present, old Metal view
    released after 300 ms) was wrong: Altium draws on demand and presents once, so the
    new view never took over and the screen stayed on the stale picture until a tab
    switch. Current behaviour: the old Metal view is released 2 s later
    (`macdrv_view_release_metal_view_later`), the replacement becomes current on its
    first present (`macdrv_client_surface_create_deferred`, `replaces_view`), and the
    view it replaces is hidden 150 ms after that (`macdrv_set_view_hidden_later`).
    `probes/recreate_probe.exe 1` (one present per swap chain) shows a different view
    current after each round. On screen in Altium: to be confirmed. Not addressed: the
    stale picture under the view still exists and shows if a view goes away for more
    than 2 s without a replacement.

13. `0013-winemac-clip-mask-orientation.patch` — the clip mask from patch 11 was upside
    down. Seen in Altium as a dark rounded bar at the bottom of the document: a hole
    shaped like the Active Bar (`TDxpSideBar`, 802x56, a child window at the top centre
    of the view) mirrored to the bottom, while the real bar at the top stayed covered.
    `overlap_probe` could not catch it because its panel is full height. The mask
    rectangles are now converted with `-[NSView convertRectToLayer:]`.
    `probes/mask_probe.c` puts a small window over the top-left corner of a red view so
    the orientation can be judged by eye. `screencapture` is not permitted from this
    session, so orientation has not been verified by me.

Regression set after driver changes: `d2d_swapchain_probe 10 gdi`, `tab_views_probe`,
`overlap_probe`, `recreate_probe`, `d2d_bench`.

## Build note for macOS 27

Apple's toolchain is arm64-only, so Recall's `arch -x86_64 configure` recipe fails.
The script runs configure natively with `--build/--host=x86_64-apple-darwin` and calls
the real tools in `/Library/Developer/CommandLineTools/usr/bin`.

## Window management (the main open problem, 2026-12-07)

With a licence active, schematics open (slow to pan) but daily use is blocked by windowing:

- Popups and modal dialogs fall behind the main window; a hidden modal dialog then
  swallows every click.
- "Control 'View4339568064' has no parent window" keeps appearing, and opening a PCB dies
  on it. Call stack (winedbg breakpoint at `x2+0x3a3736`, the raise site): Altium handles
  an internal message, calls `ShowWindow`; Wine activates the window at once
  (`WM_ACTIVATE` -> VCL `SetFocus` -> `WM_SETFOCUS`), and the VCL focus code asks the
  form's active control for its handle before Altium has given that control a parent.
  So the question is why that `ShowWindow` activates here and not on Windows.
- Direct3D is no longer what stops the PCB editor: device creation succeeds at 10_1.

Tools for this: `env/repro_pcb.sh` starts Altium and makes it open a PCB by posting
`WM_DROPFILES` (`probes/open_in_altium.exe`), so the failure reproduces without clicks.
`ALTIUM_DESKTOP=WxH` runs the same test inside a Wine virtual desktop; that comparison
was not completed. `env/altium.sh --desktop` starts Altium that way by hand.

Licence gotcha: the seat is per machine. A cloned prefix starts unlicensed, and after the
clone was run and the main copy restarted several times, the main copy also came up with
"No License" until the licence is chosen again in License Management.

## PCB crash: Simbeor licence check (found 2026-12-07, not fixed)

Opening a PCB loads `System\simbeor\2023.1\simbeor_sdk.dll` (Simberian's field solver,
used for impedance; it embeds FlexNet licensing, "smbrlm"). A Simbeor thread throws
`std::invalid_argument` ("invalid stoi argument"), nothing catches it, the C++ runtime
calls terminate and X2.exe dies with fast-fail `0xC0000409` at `simbeor_sdk+0x61fbef1`.
This is the "crash" on PCB open and the silent exit of `X2.exe <file.PcbDoc>`.

- Throw site: function `simbeor_sdk+0x5cad260`. It reads the licence record field `tot`
  (seat count), accepts the text `uncounted`, otherwise calls `stoi`. An empty field throws.
  Sibling fields: `nam`, `ver`, `sta`, `exp`. Caller `+0x5caca40` has "Can't read the
  license" / "The license string was not specified".
- So under Wine the licence record Simbeor looks up is empty or malformed. Why is unknown.
  One hypothesis: its FlexNet code decides it is in a virtual machine (the library has a
  separate "Run Simbeor on virtual machine" feature and VM detection via CPUID, WMI
  `Win32_NetworkAdapter`, firmware strings). Under Rosetta CPUID reports vendor
  GenuineIntel, hypervisor bit 0, no hypervisor leaf, but brand string
  "VirtualApple @ 2.50GHz". Not verified.
- The "no parent window" error may be a consequence (PCB view set-up aborted half-way),
  also unverified.
- Altium bundles two Simbeor versions (`System\simbeor\2020.3` and `2023.1`) and has an
  advanced setting to choose: `PCB.SimbeorVersion` ("0 - 2020.3, 1 - 2023.1"; Preferences
  > System > General > Advanced). The crash is in 2023.1. Trying 0 is the next step.
- The licence Altium hands Simbeor is an embedded FlexNet licence file
  (`Altium.ImpedanceCalculator.Simbeor.simbeorSDK.lic`, passed to `simbeorsdk_setLicense`);
  the record fields are those of a FEATURE line. `FLEXLM_DIAGNOSTICS=3` produced no output.
- Do not patch Simbeor's licence or VM checks: that is circumventing a licence control.
  Legitimate routes: find what Wine reports wrongly and fix Wine, find an Altium setting
  that turns the Simbeor solver off, or raise it with Altium/Simberian.

Tools: `probes/cpuid_probe.c`, `probes/strings_near.py` (string constants a function
uses), `probes/symbolize.py`, `env/debug_exceptions.sh`. A live licensed session can be
debugged with `winedbg --file <cmds> 0x<wpid>`; when winedbg quits it takes Altium with it.

## DXMT (added 2026-12-07)

The user chose the DXMT project's prebuilt release over building it. `v0.80`
(`dxmt-v0.80-builtin.tar.gz`, github.com/3Shain/dxmt, MIT; sha256 matched GitHub's digest)
is unpacked in `~/altium-wine/downloads/dxmt-v0.80` and installed with
`env/dxmt.sh on <dir>`; `env/dxmt.sh off` restores wined3d (originals kept as `*.wined3d`).
`probes/d3d11_probe.exe` now reports feature level 11.1, adapter "Apple M5 Pro".
DXMT's files are unsigned third-party binaries. Later releases are LGPL.

v0.80 broke the schematic editor (black view, `E_NOINTERFACE`): it draws with Direct2D
into a Direct3D 11 texture and asks the texture for `IDXGISurface`, which v0.80 does not
expose. DXMT merged "D2D Interop" (PR 222) on 2026-10-23, unreleased. With the user's OK
the project's CI build of commit `0060b56d` (2026-12-03, Actions run 47078470999,
sha256 7df5ffca...) is installed instead, from `~/altium-wine/downloads/dxmt-0060b56d`.
`probes/d2d_on_d3d11_probe.c` reproduces the failure on v0.80 and passes on the newer
build (draw, read back, correct pixels). Altium itself on this build: not yet confirmed.

## Schematic lag

`probes/d2d_bench.c` models a schematic repaint (call mix taken from a `+d2d` trace:
many one-off geometries, rectangles, lines, short text layouts, small bitmaps) and prints
ms per frame for each kind of call, drawing time apart from display sync.
Run it with `wine probes/d2d_bench.exe [aliased] [keepface] [frames=N]`.

Baseline on DXMT (M5 Pro, Rosetta): shapes cost 8-9 us per call, but text cost 430 us per
item (86 ms for 200) when each layout is created, drawn and released. Cause: Wine's
DirectWrite destroyed the font face with its last reference and rebuilt it (font file,
FreeType face, shaping tables) for the next label. Keeping one layout alive dropped it to
28 us, which proved it.

7. `0007-dwrite-keep-recent-fontfaces.patch` — the shared DirectWrite factory now holds
   a reference to the last 32 font faces created. Benchmark after: text 5.6 ms per 200
   items (was 86), mixed repaint of 2500 calls 26.7 ms.

8. `0008-d2d1-frame-stats.patch` — diagnostic only. `WINE_D2D_STATS=1` makes d2d1 print
   one line per EndDraw: draws, glyph runs, ms between BeginDraw and EndDraw, ms since the
   previous frame, and calls/ms inside each group of d2d1 calls (stroke, fill, text,
   bitmap, brush, geometry).

Measured in Altium with it while panning a zoomed schematic: 1,945 draws and 199 text
calls per repaint, 120 ms, of which **text 105 ms (529 us per call)**, strokes 6.4 ms,
fills 7.7 ms, nothing outside d2d1. Shapes are cheap (8-9 us each).

The benchmark reproduced it: `d2d_bench.exe font=Arial scale=2.5` gave 651 us per label
against 28 us at scale 1. Cause, in `dlls/dwrite/font.c`: "For now bypass cache for
transformed cases" — with any transform every glyph's box and bitmap came from FreeType
on every draw.

9. `0009-dwrite-cache-transformed-glyphs.patch` — the glyph cache key now includes the
   2x2 transform; cache limit raised from 32 KB to 2 MB per font face. Benchmark after:
   32 us per label at scale 2.5 (was 651).

Confirmed in Altium afterwards (662 repaints while panning): median 16.2 ms drawing per
repaint (was 120-185), text 4.3 ms for 200 calls (21.5 us each, was 529), 25.5 repaints
per second (was 5). The user reports the schematic view as smooth.

Not done: batching d2d1 draws (each primitive is its own Direct3D draw, 8-9 us).
Missing fonts cost about 2x per label (Segoe UI, Calibri are not on a Mac).

## Licence at startup (investigated 2026-12-07, open)

Symptom: at some starts Altium shows "No License" and a "Connect to Workspace" dialog
("Choose a license" / "Continue"); at others it is licensed straight away.

- The licence in use IS remembered: `HKCU\...\DesignExplorer\NetworkLicenseUsage`
  holds the activation code, and a lease file `LIC-LL-<date>-<n>-R10.alf` plus
  `Security.dat` sit in `C:\ProgramData\Altium\Altium Designer {GUID}_Security`
  (opaque, rewritten at each lease).
- `env/licence_test.sh kill|close [wait] [label]` stops Altium by killing it or by a
  normal close (`probes/close_altium.exe` posts `SC_CLOSE`), restarts it and reports the
  title. Results: after a **kill**, licensed within ~20 s (the lease on disk is still
  valid). After a **normal close**, "No License" at 50 s and licensed by itself at about
  70 s, with a new lease file. So a normal exit releases the lease and the next start has
  to fetch one, which is slow here. The dialog appears in that window; choosing the
  licence by hand was never necessary, only faster.
- Not yet known: why the fetch takes ~60 s. Next step: a `+timestamp,+wininet,+winhttp`
  trace of a start after a normal close, looking for a timeout (proxy auto-detection,
  Kerberos/NTLM negotiation, a slow sign-in helper).
- The earlier belief that the cloned prefix "lost" the licence was wrong.

Project files: Altium works on its own clone of the workspace project in
`C:\users\Public\Documents\Altium\Flow_Scroll_v3` inside the prefix, not on the copy in
the user's Documents folder, which is unmodified. A normal close with uncommitted
changes there raises an "Unsaved Changes" dialog that only the user should answer.

## Known gaps

- **Direct3D 11: the PCB editor needs feature level 11_0 (established 2026-12-07).**
  With the Simbeor fix in, opening a PCB gets as far as graphics set-up and shows
  "DX initialization failed. Requested DX version is not supported", then `E_FAIL` in
  `ADVPCB.DLL` repeatedly. Trace (`+d3d11,+dxgi`): the PCB editor's main thread calls
  `D3D11CreateDevice` with exactly one level, `D3D_FEATURE_LEVEL_11_0`. wined3d cannot
  give that on a Mac: its OpenGL backend stops at 10_1 (Apple's GL is 4.1, no compute
  shaders), its Vulkan backend at 9_3 on MoltenVK. `wined3d_device_init` logs "Failed to
  create command stream". Other callers that ask for 12_1..10_0 succeed at 10_1.
  **So DXMT (Direct3D 11 on Metal, level 11_1) is required for the PCB editor.**
  `HKCU\Software\Wine\Direct3D\renderer=gl` is still set in the `clean` prefix.
- **Schematic editor is slow** because it draws with Direct2D (thousands of
  `d2d DrawGeometry` calls per repaint in the trace) on top of wined3d's OpenGL path,
  which logs unsupported-state warnings on every draw. Expect DXMT to change this too.
- `X2.exe <document>` exits within seconds; starting it with no argument works.
- Other `%gs` reads exist in non-Delphi modules (`gs:[0x10]`, `gs:[0x20]` in MSVC
  runtimes, TBB). CrossOver's general fix is Apple's GPTK `libd3dshared.dylib`
  (`register_non_native_code_region`), which we do not ship.
- Wine logs unimplemented pieces Altium touches: `TokenUserClaimAttributes`, Kerberos,
  ODBC (`libodbc.dylib` missing), some WinRT classes.
- The second prefix `net48` (real .NET Framework 4.8) is unused so far.

## Licence at startup — what is really happening (7 Dec, in progress)

The "60–100 s wait" was not a stall: Altium was sitting in a modal box until the user clicked.
The box titled "Connect to Workspace" is EDMSInterface's "You are not currently using an
Altium Designer license … [Choose a license] [Continue]" prompt. (Stacks: main thread in
`NtUserWaitMessage` inside EDMSInterface's modal loop, worker in `ClientAPI_Synchronize`.)

Web-service timeline of a start after a normal exit (SOAP actions on portal365.altium.com,
sizes from `+wininet`):

| when | call | reply |
|---|---|---|
| t+15 s, automatic | `LoginBySession` | 2.3 KB, fine |
| t+15 s, automatic | `LeaseOnDemandLicense` (2130-byte request) | **555 bytes = refused** |
| after the user picks the licence | `GetLIC_ActiveLeasesForLicenseAssignments` | 886 bytes = a lease is still active |
| | `ForceReturnLease` | 348 bytes; active leases then 379 bytes (none) |
| | `LeaseOnDemandLicense` (same request size) | 4.7 KB = licence |
| at exit | `ReturnLease`, `Logout` | 347 / 212 bytes |

So the lease taken in one session is still on Altium's server at the next start even though
`ReturnLease` is sent on exit, and the automatic lease is refused until the user's manual pick
force-returns it. After a *kill* the lease file is still on disk, which is why that case starts
licensed. Still to find: what the 555-byte refusal and the `ReturnLease` reply say.

Tools: `env/stall_probe.sh` (close, restart with tracing, optional stack capture) and
patch 0014 (`WINEDEBUG=+httpbody`: hex dump of wininet request/reply bodies; off by default,
the dump holds session data — delete such logs after reading).
Only `wininet.dll` was rebuilt for patch 14 (`make dlls/wininet/all`, then the DLL moved into
dist), so DXMT stayed installed.

### Cause found, fix built (patch 15) — verification pending

Read with `+httpbody` (patch 14; the reply path needed traces in `HTTPREQ_ReadFile`'s
buffer and cache-file branches too):

- The refused automatic `LeaseOnDemandLicense` says *"License maximum usage reached for this
  group."* — the previous session's lease is still active (4-hour leases).
- Every lease/return request carries `NodeDetails` = `MAC<addr,addr,…>DRV<disk serials>`.
  X2.exe builds it from `GetAdaptersInfo` (iphlpapi) and `\\.\PhysicalDrive` ioctls.
  Under Wine on this Mac it was 284 chars: 35 "adapters" (20 with an address, 15 tunnels
  without) and an empty `DRV<>` (mountmgr has no disk serial on macOS).
- Altium's server stores only the first **250 characters** (`MACAddress` in
  `GetLIC_ActiveLeasesForLicenseAssignments` == sent NodeDetails[:250]). So what the client
  sends later never equals the stored value: `ReturnLease` on exit leaves the lease in place
  and the next automatic lease counts as another machine. `ForceReturnLease` (the manual
  pick) works because it names the lease by GUID.
- macOS 27 hides hardware addresses from ordinary programs: every interface reports
  02:00:00:00:00:00 (checked natively, arm64 and x86_64, outside any sandbox).

Patch 15 (`dlls/iphlpapi/iphlpapi_main.c`, `GetAdaptersInfo` only): list an interface only if
it is not loopback/"other", has a hardware address, and is not a tunnel, peer-to-peer, VM or
bridge device by name (awdl, llw, anpi, ap, nan, vmenet, bridge, utun, …); of interfaces
sharing one address keep one (the first with IPv4, else the first). `probes/adapters_probe.exe`:
before 37 adapters / ~286-char list, after 1 adapter (en0) / ~22 chars. `GetAdaptersAddresses`
and `ipconfig` are unchanged. Built with `make dlls/iphlpapi/all`, DLL moved into dist.

Not done: a real disk serial for `DRV<>` (would make the identity machine-unique again;
today it is the same placeholder on every Mac). After the fix the first start still needs one
manual pick, because the stale lease was stored under the old identity.

### Verified (7 Dec)

| step | result |
|---|---|
| exit under the old identity (274-char adapter list) | `ReturnLease` reply `Success = false` |
| first start with patch 15 | automatic lease still refused (stale lease, stored under the old identity); user picked the licence once; server then stored the identity exactly as sent (22 chars) |
| exit of that run | `ReturnLease` reply `Success = true` |
| next start | `LoginBySession` t+15.0 s, `LeaseOnDemandLicense` t+15.5 s `Success = true`; no "Connect to Workspace" box, no `ForceReturnLease`; title shows "Altium Designer Professional" |

So Altium now licenses itself at startup after a normal exit.

When the prompt can still come back (one manual pick clears it each time):
- Altium was killed or crashed (lease not returned) **and** the lease file on disk is no longer
  usable; normally a kill restarts licensed from the lease file.
- The adapter list changes between taking and returning the lease — unlikely now, since one
  placeholder address is all macOS exposes.
- The seat is really in use elsewhere (Parallels/Windows install signed in with the same seat).

Housekeeping: all logs made with `+wininet`/`+httpbody` were deleted (they held session ids).
An Altium started by `env/stall_probe.sh` keeps tracing until it exits; start it normally with
`env/altium.sh` for untraced use.

## Mac app (7 Dec) — `packaging/`

`packaging/make_app.sh [--install]` builds `Altium Designer.app` (installed in /Applications):
a launcher script, a copy of Wine's loader program, the icon (extracted from X2.exe by
`extract_icon.py` + `ico_to_png.py`) and, if built, the SpaceMouse helper. It does **not** contain
Wine or Altium; it points at `~/altium-wine` (`ALTIUM_WINE_HOME` overrides). Rerun after a full
Wine rebuild (the launcher logs a note if the loader copy is stale).

How one Dock icon was achieved (checked with `lsappinfo`: one app "Altium Designer", bundle
path /Applications/Altium Designer.app, pid = the X2.exe process):
- **Patch 16** (`dlls/ntdll/unix/env.c`): X2.exe prefers base 0x1400000000 and is mapped at
  0x100000000, so `load_main_exe` returns STATUS_IMAGE_NOT_AT_BASE; stock Wine then hands the
  program to `start.exe /exec` and Altium runs in a *second* process (macOS: launcher app that
  never finishes launching + a separate "wine" app). The patch accepts that status, as the
  child-process path already does. Rebuilt with `make dlls/ntdll/all`, `ntdll.so` moved into dist.
- The launcher `exec -a <dist>/lib/wine/x86_64-unix/wine  <app>/Contents/MacOS/wine X2.exe`: the
  process's program file is inside the bundle (so macOS ties it to the app), while argv[0] tells
  the loader where the real Wine is (`bin/wine` is a different binary; `ntdll.so` sits beside
  `lib/wine/x86_64-unix/wine`).
- After Altium exits a watcher runs `wineserver -k`. It must run in its own session
  (`perl … setsid`): launchd kills what is left of an app's process group when the app exits.
- Opening the app while Altium runs starts nothing new. Logs: `~/Library/Logs/Altium on Mac/`
  (newest ten; `WINEDEBUG=fixme-all,err+all`, `ALTIUM_WINEDEBUG` overrides).
Not done: opening documents from Finder, a self-contained/relocatable bundle.

## SpaceMouse (7 Dec, in progress) — `spacemouse/`

Altium's support is `System\SpaceNavigator.dll` (Delphi, source unit `TDxInput_TLB.pas`): it uses
3Dconnexion's legacy **TDxInput** COM classes (Device/Sensor/Keyboard/TDxInfo; GUIDs confirmed
present in the DLL). The user has a SpaceMouse Compact (256f:c635) and 3DxWare for macOS
(DriverKit driver, `3DconnexionClient.framework`, x86_64+arm64). Wine does not expose the HID
device, and the Mac driver owns it anyway, so the bridge goes through the Mac driver:

- `bridge.m` → `spacemouse-bridge` (native helper, in the app bundle, started by the launcher):
  registers with the driver as a *manual* client (`kConnexionClientManual`, take-over mode),
  activates itself while Altium's process is the frontmost app, and writes axes/buttons into
  `C:\ProgramData\WineSpaceMouse\state.bin` (`state.h`, seqlock). Log: `~/Library/Logs/Altium on
  Mac/spacemouse.log`. Uses the installed framework's own headers at build time (not copied).
- `tdxinput.c` → `wine-tdxinput.dll` (registered by `install.sh` as the four TDxInput CLSIDs):
  maps that file, polls it from a 15 ms timer on the creating thread, raises SensorInput /
  KeyDown / KeyUp through connection points. Settings in `HKCU\Software\Wine\SpaceMouse`
  (`TranslationScale`, `RotationScale`, `AxisMap`, `Log`); log `…\WineSpaceMouse\tdxinput.log`.
- `tdx_test.exe` exercises the DLL like an application; with a script writing fake motion into
  the state file it received 81 motion events and the key events. The helper registers with the
  driver and gets activate/deactivate accepted.

What Altium does (from its log and disassembly of SpaceNavigator.dll around 0x885980): on each
document open it creates TDxInfo, reads `RevisionNumber`, splits it at dots into three integers
and requires >= "1.1.0", then calls `Device.LoadPreferences("Altium Designer")`. A non-numeric
revision string made every document open fail with "OLE error 8000FFFF" (exception inside a
safecall); fixed by returning "10.0.0". Vtable order of ISimpleDevice confirmed by that call
(LoadPreferences = slot 13). **Still to verify with the user:** that Altium goes on to create the
Device and reacts to motion; axis directions and speed (tune AxisMap / scales).
To switch it off: `spacemouse/install.sh --remove`.

## Window moving and resizing (7 Dec) — patch 17, awaiting the user's test

User confirmed the SpaceMouse bridge works ("works beautifully"); no axis/speed tuning asked for.

Altium's main window (`TDocumentForm`, style 17cf0000) has WS_CAPTION|WS_THICKFRAME but extends
its client area over the caption and draws its own title bar. winemac's
`get_cocoa_window_features` gives such a window (window rect == visible rect) **no** Mac
features: borderless, not resizable, no shadow. So:
- **Move**: Altium answers HTCAPTION → `SC_MOVE` → winemac's `move_window()` loop: one
  `SetWindowPos` (server round trip + synchronous hop to the Cocoa thread + the app's
  WM_WINDOWPOSCHANGING/CHANGED work) per mouse message. Jerky.
- **Resize**: win32u's generic sizing loop, one full Altium relayout/repaint and swap-chain
  resize per mouse message.

Patch 17 (`0017-winemac-window-server-drags-client-caption.patch`): for a mouse-started
`SC_MOVE` (hit test HTCAPTION) `move_window()` calls `macdrv_start_client_window_drag()`, which
runs `-[NSWindow performWindowDragWithEvent:]` with the remembered left-mouse-down event, so the
window server drags the window. Positions come back through the existing WINDOW_FRAME_CHANGED
events (and WINDOW_DRAG_BEGIN/END where AppKit posts its drag notifications). The window server
swallows the mouse-up, so the controller polls `+[NSEvent pressedMouseButtons]` and posts a
button-release to Wine when the button is let go and Wine is still owed one
(`unmatchedMouseDowns`). Falls back to the old loop for keyboard moves or if the hand-over is
refused. Off switch: environment `WINE_MAC_NO_NATIVE_WINDOW_DRAG=1`.
Built with `make dlls/winemac.drv/all`; `winemac.so` moved into dist. **Not yet exercised** — it
needs a real mouse drag, which only the user can do.

Resize is untouched so far. Idea if needed: give such windows `NSWindowStyleMaskResizable` (as
CrossOver's Quicken hack does) so AppKit runs a live resize, and/or look at what the swap-chain
recreation (patch 12's deferred views) does during a continuous resize.

### What the traced run showed, and patches 17 (fixed) + 18

From the user's traced run (`~/altium-wine/winedebug` = `+timestamp,+macdrv`; the launcher reads
that one-line file at start — delete it to stop tracing) and two screenshots:

1. **Two looks.** Maximised: window (-5,68)-(4613,2449), client inset by 5, visible
   (0,124)-…: win32u's `get_visible_rect()` subtracts the standard frame, so Altium's own caption
   row (51 px at 192 dpi) lies outside the visible rect and winemac gives the window a Mac
   title bar. Restored: Altium makes client == window, `get_visible_rect()` then returns the
   window rect ("program draws its own frame"), and winemac creates a bare borderless window:
   Altium's Windows-style caption, no native move, no native resize. Dragging the Mac title
   bar of the maximised window "restores" it with the same size (winemac's keep_frame), which is
   why the restored window was screen-sized and hard to resize.
2. **`move_window()` never ran.** `dlls/winemac.drv/window.c` calls `IsWindowVisible(hwnd)`;
   in the Unix library that symbol is undefined and binds to HIToolbox's Carbon function, so the
   check failed, `macdrv_SysCommand` returned -1 and win32u's generic size/move loop did the
   move (positions about every 100 ms in the trace). Patch 17's hand-over sat behind that check.

Fixes:
- Patch 17 now also replaces that call with `NtUserIsWindowVisible()`, so the window-server
  drag is reached for windows that keep a program-drawn caption (Altium's themed dialogs).
- **Patch 18** (`dlls/win32u/window.c`): for a self-framed *application* window (WS_CAPTION |
  THICKFRAME | SYSMENU | MIN/MAXIMIZEBOX, WS_EX_APPWINDOW, no owner, client == window)
  `get_visible_rect()` hides the caption-height row at the top instead of returning the window
  rect. The driver then decorates it in the restored state too: Mac title bar, native drag,
  native live resize, zoom button. Off switch: environment `WINE_KEEP_PROGRAM_TITLE_BAR=1`.
  Consequence: Altium's own caption row (quick-access icons, search box, its min/max/close) is
  hidden in both states now, as it already was when maximised.

Verified by script (`probes/syscmd.exe restore|maximize|pos …`, `probes/style_probe.exe`, and a
CoreGraphics window listing): restored rects { window (400,300)-(3600,2200), client same,
visible (400,351)-(3600,2200) }; macOS reports the window 1600x957 pt for 1600x924.5 pt of
content, i.e. with a title bar; maximising again gives the old rects. Built with
`make dlls/win32u/all dlls/winemac.drv/all`, both `.so` files moved into dist.
**Not verified:** how it looks, real mouse drags and live resizing (need the user).

## Performance investigation (7 Dec, in progress)

User: Mac frame patches work ("not as smooth as hoped, but works"). New complaints: (1) a newly
loaded schematic/PCB is laggy for ~10 s, then smooth; (2) the 3D view lags with the SpaceMouse
but not with the mouse; (3) file loading is slow.

Measured so far, on the user's live session (48 GB RAM, 18 cores, no memory pressure):
- `sample` cannot attribute time for a Rosetta process: every x86 frame is "???" at a
  translated address, and the `com.apple.rosetta.exceptionserver` thread always shows one
  Rosetta frame even when idle (I first misread that as an exception storm — it is not).
- `env/cpu_timeline.sh [secs] [doc]`: opening a bundled example takes ~5-6 s at 100-200 % CPU
  for PCBs of 0.7, 1.4, 3.2 and 6.8 MB alike (so a fixed per-open cost, not size- or
  warm-up-dependent); a 320 KB schematic ~2 s. wineserver stays at 0 %.
- `top -stats faults,sysbsd,csw`: a PCB load takes ~550,000 page faults in 4 s. Idle Altium
  makes ~68,000 BSD system calls and ~31,000 context switches per second and burns 30-40 % of
  a core, half of it kernel time; the sampler shows `cthread_yield`/`NtDelayExecution`, i.e.
  some thread spins with Sleep(0)/yield. Not yet attributed.
- Footprint 8 GB with six documents open, 3.9 GB of it graphics memory. Fine on this machine;
  worth a leak check later (swap-chain views are recreated on every resize step).
- The log shows a new D3D11 device per opened view ("Using feature level …" once per view), so
  render pipelines may be rebuilt for every document — a candidate for the "first 10 s" lag.

Tools added for this:
- Patch 19 (`d3dmetal_objc.m`): `WINE_MAC_FRAME_STATS=1` prints per second and Metal layer the
  frames requested, longest gap and average wait for a drawable.
- `tdxinput.c` logs every 2 s how many sensor events it raised and how long Altium took per event.
- `probes/drive_view.exe zoom|pan|orbit|key` drives the view with SendInput.
- Launcher reads `~/altium-wine/launch.env` (NAME=value lines) for experiments.
- `env/bench_view.sh <label> <doc> [3d] [NAME=value…]`: start, open, zoom/pan, optional 3D
  mouse-orbit vs simulated SpaceMouse, report fps per second, close. Needs Altium closed.
Next: run it for baseline and for candidate settings (.NET tiering/GC knobs, DXMT options).

### Results of the performance work (7 Dec)

Benchmarks (`env/bench_view.sh`, `env/load_time.sh`, `env/profile_load.sh`) on bundled examples:

| what | before | after |
|---|---|---|
| SpaceMouse events reaching Altium in 3D (80/s offered) | ~7/s | ~72/s (small board), ~29/s = one per frame (50 MB board) |
| CPU to open board 1 / board 2 / schematic | 5.6+1.5 / 4.6+1.2 / 1.1+0.4 s | 4.3+1.4 / 3.0+0.8 / 0.7+0.3 s |
| Mac UI thread busy in colour conversion during a load | 55 % of the thread | ~0 |
| start-up until quiet | 64.7 s, 83 CPU-s | 63.8 s (unchanged) |

Causes and fixes:
- **SpaceMouse lag in 3D**: `wine-tdxinput.dll` polled from a 15 ms `WM_TIMER`; a 3D view that
  redraws continuously never lets the queue go empty, so the timer fired ~7 times a second.
  Now a watcher thread (4 ms while the device is active, 40 ms when it rests) posts one
  `WM_APP` message at a time; the timer is only a 250 ms safety net. Altium handles an event in
  under 1 ms. Speed may feel different now: `TranslationScale` / `RotationScale` in
  `HKCU\Software\Wine\SpaceMouse` adjust it.
- **Patch 20, window image colour space** (`cocoa_window.m`, `-[WineContentView updateLayer]`):
  the window-surface CGImage is tagged sRGB; on a display with another profile Core Animation
  converted the whole image on the CPU, on the Cocoa main thread, at every change of the
  layer contents (`CA::Render::copy_image → create_image_by_rendering → vImageConvert_AnyToAny`;
  4608x2319 pixels each time). The image is now re-tagged with the window's own colour space
  (`CGImageCreateCopyWithColorSpace`), so it is only copied. Colours of the ordinary UI are no
  longer colour-managed — as on Windows, and as the Metal (D3D) views already were.
  `WINE_MAC_SRGB_WINDOW_IMAGES=1` restores the conversion. This affects every GDI repaint:
  panels, menus, dialogs, live resize.
- **Launcher bug**: `pgrep -f 'AD26.X2\.exe'` also matched any process that merely mentioned the
  name on its command line (my own shells), so the app sometimes "did nothing" when opened.
  Now anchored: `^C:\\Program Files\\Altium\\AD26\\X2\.exe`. The watcher uses the same pattern.

Tried without effect: `DOTNET_EnableWriteXorExecute=0`, `DOTNET_TieredCompilation=0` (start-up
and load times identical to baseline within noise).

What the profiles say about what is left:
- Start-up (20 s sample): 74 % of busy time is Altium's own Windows/.NET code running under
  Rosetta; Wine-side entry points are small (atom-name lookups via the server ~5 %). Nothing
  cheap to remove; PE code cannot be translated ahead of time by Rosetta.
- The "laggy for the first seconds" phase is the tail of the load: in the benchmark the view
  runs at 2-4 fps for ~2 s after the document appears and is at full rate afterwards.
- Idle 30-40 % of a core: about ten threads (4 in `Altium.PCB.DataModel`, 3 in coreclr, others in
  Simbeor, EDMSInterface, wininet) sit in `Sleep()` loops; Wine honours a 1 ms sleep exactly,
  Windows rounds it up to its timer tick unless the program asked for 1 ms. Not changed:
  lengthening sleeps could slow loads that poll this way.
- 3D on the 50 MB example: ~33 fps with either input; the drawable wait is 0 ms, so it is
  CPU-bound in Altium/DXMT, not waiting for the display.

### Dense schematics: patch 21, Direct2D per-primitive overhead (7 Dec)

User: after the fixes above "the feel is much much better", loads improved; only the bundled
FPGA schematic (SL_FPGA_Auto_2E.SchDoc) was not smooth, boards were fine.

`env/bench_view.sh … WINE_D2D_STATS=1` (now also prints the Direct2D medians):

| sheet | draws/frame | before | after patch 21 |
|---|---|---|---|
| FPGA (624 pins, 715 parameters) | ~4800 (745 glyph runs) | 49.7 ms/frame, 20 fps pan | 15.1 ms, 54 fps pan |
| Power | ~1950 (201 glyph runs) | 18.4 ms, 48 fps pan | not re-run |

Not a scaling problem: the cost was linear in primitives, ~10 us each. Stock d2d1
(`d2d_device_context_draw`) swaps the whole device context state in and out around every
primitive (`SwapDeviceContextState` twice) and its callers create and destroy an index and a
vertex buffer per primitive. Patch 21:
- the Direct2D context that last drew keeps its private state swapped in until its
  `EndDraw()`/`Flush()`/`GetDC()`, until another Direct2D context draws, or until it is
  destroyed (one process-wide owner, guarded by a critical section);
- primitive data is appended to two dynamic buffers (2 MB vertices, 512 KB indices,
  `MAP_WRITE_NO_OVERWRITE`, discard when full; oversized data falls back to its own buffer).
`WINE_D2D_NO_BATCHING=1` restores the stock behaviour.

`probes/d2d_bench.exe`: FillRectangle 8.4 → 2.0 us/call, DrawLine 10.8 → 2.7, mixed repaint of
2500 calls 26.6 → 8.7 ms. `probes/d2d_compare.exe` draws 400 mixed primitives with clipping,
a transform, a bezier path and text over two frames into a texture: output is byte-identical
with and without the patch.

What is left on that sheet is text: 745 glyph runs cost 9 ms per frame while panning and
~19 ms while zooming (new glyph sizes at every zoom step). Each run still builds a new bitmap
and brush every frame; caching rendered runs across frames would be the next step.
Caveat: a program that issues its own Direct3D calls between BeginDraw and EndDraw without
Flush would now see Direct2D's state. Altium's schematic editor does not appear to; if a
Direct2D view ever renders wrongly, try the off switch first.

### Patch 22 (tiling mismatch) and patch 23 (glyph-run cache) — 7 Dec

**Tiling.** User screenshot: after macOS window tiling the Mac window was full height while
Altium's content was laid out for about half of it (black below). So Cocoa's frame was ahead
of Wine's. Not reproduced by script (tiling needs the real pointer); most likely path:
the system resizes the window in steps, Wine answers an earlier step late,
`-setFrameFromWine:` first discards the pending frame-changed event and then asks for the
stale frame, which a tiled window does not take. Patch 22 makes the two sides converge
whatever the exact race:
- Cocoa side (`cocoa_window.m`): remembers the content rect Wine last asked for and the one
  last reported to Wine (cleared when pending events are discarded); 0.4 s after the last
  frame traffic `-reconcileFrameWithWine` compares the real frame with both and, if it is
  neither, reports it again (at most three times in a row; postponed during live resize and
  full-screen transitions).
- Wine side (`macdrv_window_frame_changed`): if, outside a live resize, the program ends up
  with a different visible rect than the one Cocoa reported, the Cocoa window is set to
  what the program settled on.
Scripted restore / resize / maximise still give matching Wine and Mac frames. **The tiling
case itself is unverified** until the user tiles again.

**Text.** Patch 23 (`d2d1/device.c`): `d2d_device_context_draw_glyph_run_bitmap` keeps the
opacity bitmap of a glyph run in a per-context hash table keyed by font face, size, glyph
indices/advances/offsets, the 2x2 transform (with dpi), rendering/measuring/antialias modes
and the origin's sub-pixel position in 1/16 px; an integer shift only moves the bounds. Up to
16384 entries / 96 MB; when over, entries unused for two frames are dropped at EndDraw.
`WINE_D2D_NO_GLYPH_CACHE=1` disables it. `d2d_compare.exe` output is still byte-identical to
the stock code (its second frame is served from the cache).

FPGA example sheet, per frame:

| | stock | patch 21 | patches 21+23 |
|---|---|---|---|
| pan: drawing time | 49.7 ms | 15.1 ms | 7.1 ms (text 1.4 ms) |
| zoom: drawing time | 49.6 ms | 25.9 ms | 17.3 ms (text 10.9 ms) |
| pan fps (60 offered) | 20 | 54 | ~49, no longer limited by drawing (20 ms between frames) |

`d2d_bench.exe`: drawing a kept text layout 19.9 → 12.9 → 5.1 us/call. Zooming still
rasterises every label at each new size; that part is dwrite work, not caching.

### Patch 20 follow-up: white lines on the splash screen (7 Dec)

User screenshot: thin white lines along edges of the (per-pixel-alpha) splash window at
start-up. Cause: patch 20. With the surface image handed to Core Animation unconverted, it is
composited as premultiplied alpha on the GPU; pixels with alpha 0 but a non-zero colour
(invalid premultiplied data, present in Altium's splash bitmap) are then added on top. The
old CPU conversion dropped them. Patch 20 now re-tags only opaque images
(`kCGImageAlphaNoneSkipFirst/Last/None`) of unshaped windows; layered and shaped windows keep
the conversion. They are small and rare, the cost was in the big opaque main window.
The patch file was updated in place (checked: applies to the pre-20 source). Not verified
visually (no screen capture from here); the user has to restart Altium to see it.

### Splash-screen lines: the real cause, patch 24 (7 Dec)

The alpha/shape restriction added to patch 20 did not remove the lines, so that explanation
was wrong (the restriction is kept; it is harmless and conservative). A temporary dump of the
images handed to Core Animation (`CGImageDestination` → PNG, since removed again) showed:
Altium's splash is several per-pixel-alpha strip windows (28x468, 838x468, 1506x192, 1506x94
px), and each image had an entirely opaque white last column and/or row.

Cause: the windows have odd pixel sizes (e.g. 27x467). On a Retina display the Cocoa window
is rounded up to whole points, one pixel larger, and the layer image is cut to that size from
the window surface. The surface is larger than the window (rounded up to 128 px) and winemac
creates it filled with opaque white; `NtUserUpdateLayeredWindow` only clears and blends the
window rect. The extra pixel row/column is therefore opaque white.

Patch 24 (`dlls/win32u/window.c`, `NtUserUpdateLayeredWindowIndirect`): on a full update
(no dirty rect) the surface area right of and below the window rect is cleared to
transparent as well. Verified with the same dump: 0 opaque-white pixels in the last row and
column of all four images (before: all of them). Whether this was visible before today is
unknown; odd-sized *opaque* windows have the same one-pixel margin, showing white there.

## Floating panels could not be resized — patches 25, 26 (7 Dec)

Report: a floating panel (Messages) cannot be resized by its edges.

**Cause (general Wine-on-Mac gap, not Altium-specific).** The panel is a `TClientBarControl`
popup, style `868c0000` (`WS_POPUP|WS_BORDER|WS_THICKFRAME|WS_SYSMENU`, no caption), with a
5 px sizing frame and ordinary hit testing (`HTLEFT`… on the frame; `probes/floater_probe.c`).
- winemac counts a `WS_THICKFRAME` frame as a host decoration (`macdrv_GetWindowStyleMasks`:
  shadow ⇒ mask has `WS_THICKFRAME`), so win32u leaves it out of the visible rect and the Cocoa
  window shows the client area only.
- But `style_mask_for_features()` gives `NSWindowStyleMaskResizable` only to *titled* windows;
  a borderless one is never user-resizable in Cocoa.
- And the server (`is_point_in_window`) and win32u hit-test against the *visible* rect, so a
  point on the hidden frame belongs to no window.
So the frame is hidden and nothing replaces it.

**Fix (patch 25).**
- winemac `macdrv_resize_frame_point()` (`window.c`, used in `mouse.c`): for a window that is
  resizable but has no title bar, a pointer position within 3 pt inside the Cocoa window's edge
  (6 px in Retina mode, at most a quarter of the window) is reported as the nearest hidden frame
  pixel. Only for hover moves and left-button presses, never while the mouse is captured.
  Off switch: `WINE_MAC_NO_EDGE_RESIZE=1`.
- win32u `window_hidden_frame_hittest()` (`window.c`, called from `process_mouse_message`): a
  mouse message the driver addressed to a window, at a point inside its window rect but outside
  its visible rect, is hit-tested against that window (`WM_NCHITTEST`) instead of being dropped
  or handed to the owner.
From there everything is standard: resize cursors from `WM_SETCURSOR`, `WM_NCLBUTTONDOWN` →
`SC_SIZE` → win32u's size loop. Cost: the outer 3 pt of such a window's client area no longer
take clicks.

**Test aid (patch 26).** `WINE_MAC_TEST_MOUSE=<file>`: winemac polls for that file; each line
`<ms to wait> move|down|drag|up <x> <y>` (Mac points from the top left of the primary screen) is
fed to the process as an `NSEvent`, exactly where window-server events enter
(`-[NSApplication sendEvent:]`). The real pointer is not moved and no permission is needed, but
the app is activated, because winemac only accepts moves over its frontmost window.
`WINE_MAC_TEST_MOUSE_LOG=1` prints each step. This is the first way to test pointer handling
without the user; `CGEventPost` is not permitted from this session.

**Verified** with `env/edge_resize_test.sh clean` (`probes/floater_test.c`, same styles as the
panel, owned by a normal window): hover on the left band → hit code 10, press + drag −160 px →
`WM_ENTERSIZEMOVE`, left edge 500 → 344, `WM_EXITSIZEMOVE`; bottom right corner → hit code 17,
+200,+120 → +197,+117; a click in the middle is still a client click.
**Not verified:** on Altium's own panel (needs a restart of Altium and a floating panel).

Side effect of the testing: the spare prefix `prefixes/net48` hung in its prefix update
(`rundll32 … Wow64Install`, idle for 2 min) and its wineserver was killed; treat that prefix as
unusable until it is recreated.

## "Control 'View…' has no parent window" (7 Dec; solved 8 Dec, patch 33 — see the last section)

Reported right after patch 25, in a session started 18:12 (title still "No License", so within
the first minute; `LastWorkspace` shows a second of the user's projects added
at 18:13). Nothing in the Wine log. Main-thread stack while the dialog was up (winedbg `bt all`,
exports named with `probes/symbolize.py`):
message loop → x2 → `NtUserShowWindow` → wndproc (`WM_ACTIVATE`) → `NtUserSetFocus` → wndproc
(`WM_SETFOCUS`) → `SendMessageW` 0xB001 (VCL `CM_DEACTIVATE`, sent by `SetFocusedControl` to the
previously active form) → Altium's deactivate handler → error dialog (`ShowModal`). The advsim
frames on top are only the idle broadcast inside the dialog's loop.
So: a top-level window is shown, activation moves to it, and the form being deactivated touches
a view control that has no parent yet. Not known: which window is shown, whether the activation
is Wine's doing (e.g. winemac making a no-activate window key), whether patch 25 matters.
A floating panel (hidden `TClientBarControl`, 2268x380) exists in the layout.
Next: `~/altium-wine/winedebug` is set to `+timestamp,+win,+macdrv,+event` for the user's next
start (delete the file and the big log afterwards); A/B with `WINE_MAC_NO_EDGE_RESIZE=1` in
`launch.env`.

### Follow-up, 8 Dec: the "Program Error" box, and no repeat

The same 18:12 session then showed Wine's "Program Error: X2.exe has encountered a serious
problem" box. Its log (kept: `altium-20261207-181214.log`, lines 1359–1367): after the Error
dialog a Direct3D 11 device is created, then `page fault on execute access to FFF40DE4` on a
worker thread and `…8080808080808080` on the main thread (.NET reports the same address). 0x80…
is freed-memory fill: Altium went on with the half-built view and called into freed memory. So
the crash is a consequence of the "no parent window" error, not a second problem.
The user's next start (18:25, traced with `+win,+macdrv,+event`, 1 GB) did **not** show the
error ("I relaunched and now nothing happened"). Seen once in about fifteen starts on 7 Dec; no
reproduction, cause still unknown. The trace was deleted; tracing is off again.
If it comes back: note what was on screen, keep the log, and compare with a start under
`WINE_MAC_NO_EDGE_RESIZE=1` (file `launch.env` in the data folder).

## Release app and installer (8 Dec) — `packaging/`

The user asked for a final, optimised application and a Recall-like launcher that makes
installation easy. Result: one self-contained **`Altium Designer.app`** (about 820 MB) that
holds Wine, DXMT, the libraries and a set-up window. `packaging/make_release.sh` builds it from
pristine sources in one go.

**What "optimised" came to.** The development build already used `-O2 -g0`; there was no
compiler setting left that would make Altium faster (the speed came from patches 19–24). The
release build differs in packaging, not in code: built from the pristine CrossOver source plus
`patches/*.patch` (all 26 apply; the resulting tree is byte-identical to the development tree,
checked with `diff -rq`), runtime files only (`make install-lib`: no headers, import libraries
or build tools), relocatable, no personal folder names inside, deployment target macOS 15.

**Build (`build/build_wine.sh`, `RELOCATABLE=1`).**
- `ALTIUM_WINE_WORK=/Users/Shared/altium-on-mac-build` — a neutral folder (no user name, no
  spaces). Configure prefix is the placeholder `/opt/altium-on-mac`; installed with
  `DESTDIR` and moved to `dist/`.
- Wine opens FreeType, GnuTLS and MoltenVK as `@loader_path/../../lib….dylib` (relative to
  `lib/wine/x86_64-unix`), and `bundle_libs` copies them to `dist/lib` with their references to
  each other rewritten to `@loader_path/…`. No `DYLD_*` variables at run time.
- `MACOSX_DEPLOYMENT_TARGET=15.0` (DXMT's own floor). Without it every binary said
  "macOS 27.2 or later". Only macOS 27.2 has been tested.
- A full build takes about six minutes on the M5 Pro (16 jobs).

**App layout (`packaging/make_app.sh`; built in `/Users/Shared/altium-on-mac-build/app`).**

| In the app | What |
|---|---|
| `Contents/MacOS/altium-launcher` | `launcher.sh`: decides between set-up window and Altium |
| `Contents/MacOS/AltiumSetup` | set-up window (`setup/main.swift`, SwiftUI, built with `swiftc` from the Command Line Tools) |
| `Contents/MacOS/wine` | copy of Wine's loader, so the Altium process belongs to the app (patch 16 trick, unchanged) |
| `Contents/MacOS/spacemouse-bridge` | SpaceMouse helper |
| `Contents/Resources/wine` | the release Wine with DXMT's five files put over Wine's own |
| `Contents/Resources/support` | `common.sh`, `engine.sh` (the set-up steps), `wine-tdxinput.dll` |
| `Contents/Resources/licenses`, `source` | licence texts; patches + build script (LGPL source offer) |

Data lives outside the app: `~/Library/Application Support/Altium on Mac/` (`prefix/` = the
Windows environment, may be a link; `winedebug`, `launch.env` = the old troubleshooting hooks,
moved here from `~/altium-wine/`). Logs: `~/Library/Logs/Altium on Mac/` (`altium-*.log`,
`installer-*.log`, `setup.log`).

**Launcher rules.** Altium already running → exit. Option held, `--setup`, Rosetta missing,
environment missing/unconfigured or no `X2.exe` → become the set-up window. Otherwise start
`X2.exe` (found with `find … -iname X2.exe`, newest `Program Files/Altium/*` folder, so a later
"AD27" needs no change). It refuses to run from a folder whose path is longer than 180
characters: Wine could not load `kernel32.dll` (status c0000135) when the app sat in the long
session folder — the builtin DLL path passed 260 characters. That is why the app is assembled
under `/Users/Shared/…` and not inside the project folder.

**`engine.sh`** (also usable from a terminal; `ALTIUM_ON_MAC_HOME` points it at another data
folder): `status`, `rosetta`, `prefix [--scale 1|2]`, `display 1|2`, `install <setup.exe>`,
`run <exe>`, `spacemouse on|off`, `adopt <prefix>`, `stop`. What `prefix` applies (the complete
list of what a plain Wine prefix lacks for Altium): Windows version win10; WPF software
rendering (`Avalon.Graphics\DisableHWAcceleration=1`); `Direct3D\renderer=gl`; `winemetal.dll`
copied into system32/syswow64; display scaling (`RetinaMode` + `LogPixels` 192, or 96 on a 1x
main screen) — the scaling only on first set-up or on request. Marker file
`<prefix>/.altium-on-mac` (`config=1`). `install` runs Altium's own installer and waits until
`AltiumDesignerSetup*/AltiumInstaller/Authorizer` processes are gone.

**Environment refresh.** Wine re-runs its prefix update when `share/wine/wine.inf`'s time
differs from `<prefix>/.update-timestamp`. `make_app.sh` pins that time (`WINE_INF_TIME`,
currently the development build's), so existing environments are not touched by a new app
build. Change it deliberately after a Wine upgrade.

**Set-up window.** Three rows (Rosetta, Windows environment, Altium Designer) plus SpaceMouse
when 3DxWare is installed; "More" menu: update/reinstall Altium, re-apply settings, display
scaling, logs, data folder, details, stop all Windows processes. "Start Altium Designer" quits
the window and re-opens the app through a detached helper (own session, as for the watcher).
`AltiumSetup --snapshot out.png [fresh|noaltium|installing|ready|problem|live]` draws the
window into a picture — how its layout was checked, since this session cannot take screenshots.
Altium's icon is taken from a local installation at build time; `--neutral-icon` draws a plain
one instead (for a copy that is shared).

**Checks (`packaging/selftest.sh [--windows]`).** Throwaway environment under the build
folder, then: environment creation (about 20 s), DXMT level 11.1, Direct2D on Direct3D 11,
swap-chain Direct2D (patch 6), unpadded RSA (patch 5), adapter list (patch 15), HTTPS via the
bundled GnuTLS, SpaceMouse on/off + library load, display switch; with `--windows` also the
scripted panel edge resize (patch 25) and "Altium's installer opens its window".

**DXMT from source?** Not needed. The installed files are the DXMT project's own build of a
public commit; compiling the same commit here would give the same code, no speed difference.
Reasons to build it would be: wanting to change DXMT, or not wanting any third-party binary.
What matters for keeping this reproducible is that the CI download expires — the unpacked
build in `~/altium-wine/downloads/dxmt-0060b56d` is the copy `make_app.sh` uses; keep it.

**Sharing.** The app is signed ad hoc, not notarised: on another Mac the first start needs
System Settings → Privacy & Security → "Open Anyway". `make_app.sh --dmg <file>` writes a disk
image with the app, an Applications link and a read-me.

**Verified on 8 Dec (final app, build 20261208.1117).** `selftest.sh --windows`: all 14 checks
pass. Installed to /Applications (old thin launcher kept as
`~/altium-wine/old-app/Altium-Designer-dev-launcher.zip`); the data folder's `prefix` is a link
to `~/altium-wine/prefixes/clean` (`engine.sh adopt`). Started from the new app: one app
"Altium Designer" in `lsappinfo` (pid = X2.EXE, executable `Contents/MacOS/wine`), wineserver
and SpaceMouse helper from inside the bundle, main window "… - Altium Designer Professional
(26.12.2)" (licensed) with the last project loaded, no error dialog, no crash lines in the log.
The relaunch helper was exercised with a dummy process; the set-up window was started live
(stays up) and drawn in five states. **Not tested:** clicking through the set-up window by
hand, a complete Altium installation through it (needs the user's Altium sign-in), Rosetta
installation, any macOS older than 27.2, opening the disk image on another Mac.
Shareable image: `~/altium-wine/release/Altium-Designer-on-Mac-1.0.0.dmg` (287 MB, neutral icon).
The release build tree stays in `/Users/Shared/altium-on-mac-build` (about 3 GB; safe to delete,
`make_release.sh` recreates it).

## Home page blank: Edge WebView2 — patch 27 (8 Dec), and the cross-process limit

User report (8 Dec, recording made 10:56 with the development build): Home Page tab never
loads. Altium's Home page is Microsoft Edge WebView2 (runtime 158.0.4370.61 installed by Altium
in `Program Files (x86)/Microsoft/EdgeWebView`, loader `AD26/System/WebView2Loader.dll`, data in
`C:\ProgramData\Altium\Altium Designer {GUID}\WebView2Cache`). Its Crashpad folder had four dumps
per start: three `gpu-process` (exception 0x80000003 = CHECK in msedge.dll,
`--gpu-recent-crash-count=1..3`) then the `browser` process. Chromium gives up after three GPU
crashes and the browser exits, so the page stays empty.

`probes/webview2_probe.c` hosts WebView2 by itself (hand-declared COM vtables, no SDK): creates
environment + controller, loads a page, runs a script, logs `ProcessFailed` events, counts
"red" pixels of its own window, lists the browser's child windows.
`webview2_probe.exe <WebView2Loader.dll> <data folder> [url] [seconds] [stay]`.
Reproduced exactly: 5 GPU failures then browser exit within 40 s on www.altium.com.

Cause (`+seh,+dcomp` trace and disassembly of msedge.dll at the trap, RVA 0xC2B26C2): the GPU
process calls `DCompositionCreateDevice(NULL, IID_IDCompositionDevice)` and then
`IDCompositionDevice::CreateTargetForHwnd(output window, TRUE)`. Edge accepts only
`E_ACCESSDENIED` from the first and only `E_INVALIDARG` from the second as "no composition, draw
without it"; Wine's stubs returned `E_NOTIMPL` → CHECK.
**Patch 27** (`dlls/dcomp/device.c`, `Makefile.in` imports uuid + user32): with no DXGI device,
`DCompositionCreateDevice` returns a timing-only device (Commit/WaitForCommitCompletion succeed,
`GetFrameStatistics` from QueryPerformanceCounter at the display refresh rate, CheckDeviceState
TRUE), `CreateTargetForHwnd` refuses with `E_INVALIDARG`, everything else `E_NOTIMPL`. With a
DXGI device, and `DCompositionCreateDevice2/3`, unchanged (E_NOTIMPL, which Chromium handles).
Result: 0 process failures and no dumps in 40 s on the same page. In `selftest.sh --windows`.

Overrides do not work for experiments: this runtime ignores both
`WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS` and the `Policies\Microsoft\Edge\WebView2\
AdditionalBrowserArguments` key with Altium's loader (traced: never read; `--in-process-gpu`
did not take effect).

**Still not visible — the remaining blocker.** WebView2 draws in its own processes: the browser
creates `Chrome_WidgetWin_1` / `Chrome_RenderWidgetHostHWND` and the GPU process an
`Intermediate D3D Window`, all as child windows of the host's window but owned by other
processes. winemac only shows what the process owning the Mac window paints (window surface and
client surfaces both come from `get_win_data`, which is per process; `CGWindowListCopyWindowInfo`
shows the Edge processes own no visible Mac windows). So the page loads and runs (script result,
navigation success) but nothing reaches the screen. Fixing that means cross-process child
window rendering in winemac (e.g. shared IOSurfaces for client surfaces plus a shared window
surface for GDI) — a feature of its own, not started.

## Messages panel: stripes fixed (patch 28), slow slide explained (8 Dec)

**What the panel is.** In the user's layout Messages is *unpinned*: a `TPopupPanelButton
"Messages"` tab on the bottom bar and a `TPopupPanel` child of the main client panel that pops
up over the document area (3818x1010 physical px). Popping up is instant. Hiding when another
document or view takes focus is normal Altium behaviour (pinning the panel stops it).

**The slide** (logged with `probes/window_watch.c`): Altium hides the real panel, shows a
`TPopupBitmapPanel` copy and moves/shrinks `TPopupPanel` by 30 physical pixels about every
28 ms — 34 steps, 0.76 s on this Retina screen (the step is in pixels, so 2x scaling doubles
the duration; on a 1x screen it is half). Longer while Altium is busy (loading a document).
That part is Altium's own; nothing to fix in Wine.

**The stripes** — your first screenshot, reproduced exactly: PCB open, Messages popped up over
it, slid away, then another document tab chosen. Each slide step moves the panel's pixels
down and leaves the 30-pixel strip it vacated as it was (the top of the panel = its blue title
bar) in Wine's window surface. Over a normal window the parent repaints that strip. Over the
PCB view nothing does: that area is drawn with Direct3D, so Altium paints nothing there with
GDI, and the Metal view covers whatever the surface holds. When the PCB view is then hidden
(tab switch, document closed), the surface underneath — a stack of title-bar strips — shows
until Altium repaints, which takes a while when the next document is loading. The next tab is
often itself a Direct3D view that has not presented yet, so it does not cover them either.
`probes/slide_probe.c` (`slide_probe.exe <step> <ms> <mode>`) imitates it: mode 2 slides a
panel over a Direct3D child whose parent erases nothing (like a Delphi control), hides the
child and reads the window back before any repaint. 1.0.1 driver: 360 rows of title-bar blue;
plain-window modes 0/1: none.

**Patch 28** (`dlls/winemac.drv/window.c`, `macdrv.h`): `macdrv_client_surface` remembers
whether its view was on screen (`shown`, set on the first present and on every update). When
a shown view goes away — its window or an ancestor hidden (update path) or the view detached
while current — `clear_under_client_view()` paints the view's area black in the nearest
visible window (DC with `DCX_CLIPSIBLINGS` only: siblings of it and of its ancestors, like the
panel, are left alone; child windows are painted over on purpose, see above) and
`RedrawWindow(RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN)` so everything there repaints.
Probe mode 2: 0 rows. Altium, same steps: black for a moment, then the schematic; no stripes.
Releasing a swap chain alone does not detach the view (it lives until the window is destroyed
and keeps its last frame), so that case never showed stripes. In `selftest.sh`.

**Test aid (patch 26) extended for this:** the scripted file is only taken by a process with a
window on screen (all Wine processes started with the variable polled it, and background ones
won the race); the target window is the frontmost of *this* process's windows at the point,
on any Space (another app's window covering it no longer matters); new lines
`snap <file.png> -` (writes each window's layers, as Wine/Core Animation have them, to
`<file>-<window number>.png` and logs every Metal layer and clip mask — no screen-recording
permission needed; Metal content itself is not captured), `rdown/rup x y` (right button) and
`key <Mac key code> <mods>` (1 ctrl, 2 shift, 4 option, 8 command; e.g. `key 118 1` = Ctrl+F4,
which closed a document in Altium); and `WINE_MAC_TEST_MOUSE_LOG` also logs every clip-mask
request with when it was asked and applied. Posted Windows clicks (`probes/click_window.c`) do
not reach Altium's panel tab; the Mac-level events do. Helper scripts used: a launcher that
writes `launch.env` in the data folder and `altium_do.sh`-style feeding of the script file;
remove `launch.env` afterwards.

`selftest.sh --windows`: the edge-resize check could fail if another app's window covered the
test window; with the test-aid change it no longer matters.

## Home page works: bundled Chromium + patch 30 (8 Dec)

**Result:** Altium's Home page renders and responds to clicks (checked with in-process snapshots:
welcome panel, Design Secrets progress, News & Updates; "Learning Center" opens its video list).

**Why WebView2 cannot be made to work cheaply (what was learned):**
- A machine-wide policy *does* pass browser arguments to WebView2 158:
  `HKLM\Software\Policies\Microsoft\Edge\WebView2\AdditionalBrowserArguments`, value name `*`
  (or the exe name). The per-user key and the `WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS` variable are
  ignored with Altium's loader. Useful for experiments (`--enable-logging --log-file=C:\x.log`).
- Edge 158 composes the page only through DirectComposition, even with
  `--disable-direct-composition`: the GPU process asks for `CreateTargetForHwnd` on the browser's
  window and, refused, produces no output at all (no swap chain, no GDI). Accepting the target
  (patch 27's `WINE_DCOMP_RECORD=1` recording mode logs every call) shows the next step: a
  composition swap chain from DXMT, which answers "Not implemented" and the GPU process exits.
  Making WebView2 draw would need DirectComposition in Wine **and** DXMT built from source with
  `CreateSwapChainForComposition` **and** cross-process display. Not pursued.
- `probes/webview2_probe.c` gained `PROBE_SCRIPT` (evaluate any expression, printed) and
  `PROBE_SCRIPT_DELAY`; WebGL inside WebView2 reports ANGLE on Direct3D 11 (Apple M5 Pro), so the
  GPU itself works.

**The way that works:** Altium has an internal option `System.UseWebView2` ("Use WebView2 for web
browser"). Stored in the registry: `HKCU\Software\Altium\Altium Designer {GUID}\DesignExplorer\
Preferences\InternalOptions\System.UseWebView2` with `TypeName`="bool", `Value`=dword:0. Off,
Altium uses its bundled CefSharp (Chromium 126, `System\Cef\126.2.180.0`). Its browser window is
created in Altium's own process; CEF's GPU process runs `--use-gl=disabled` (software
compositing) and paints each frame straight into that window with GDI — a window of another
process. Wine dropped such painting (the DC's top window belongs to another process → no surface).
The app's set-up engine sets the option (`altium_settings` in `engine.sh`: after Altium's
installer and on every "Re-apply Settings", for each `ProgramData\Altium\Altium Designer {GUID}`).

**Patch 30** (`dlls/win32u/dce.c`): when a DC's top window belongs to another process (client
DCs only), `update_visible_region` gives it a shared-memory surface for that window — CrossOver's
`create_shm_surface` (CX HACK 23950, made for a process's own child windows of other processes'
windows), with the window itself as the flush target. One surface per window is cached
(`remote_paint[]`, recreated on size change) and registered for the periodic flush; `ReleaseDC`
and `release_dce` flush it at once. The owner receives `WM_WINE_FLUSHSHMSURFACE` and blits the
bits into its own window. `probes/cross_paint_probe.c`: a second process fills the host's window
red — 100 % red with the patch, 0 % without. In `selftest.sh`.

**Shelved:** `patches-experimental/0029-winemac-show-client-views-of-other-processes.patch` —
lets a process's Direct3D (Metal) view of a window inside another process's window be shown by
the owner through Core Animation layer hosting (`CAContext` + `CALayerHost`, private, as Chromium
on macOS does). A standalone test proved cross-process `CALayerHost` works on this Mac (the user
saw the red square; an unpermitted self-capture of the window hides another process's layers, so
only the user can verify it). Not needed by CefSharp in software mode, untested with a real
producer, so not in the build.

Other Altium modules that use the browser (HTML reports such as Design Rule Check / Board
Information, A365 panels) go through the same `WebAppHost` and now use CefSharp too — not
individually checked.

## Start-up crash after installing: patch 31 (8 Dec)

First fresh install through the app (1.0.3, user test): at the end, Altium's installer started
Altium, which failed with "Access violation at address 000000010039BB19 in module 'X2.EXE'.
Read of address 00000000000000C8". winedbg `bt all` on the live process: the main thread was in
Altium's form-deactivate path (x2+0x15dae6 window procedure → … → x2+0x52c7b4 → 0x1c95c91 →
error dialog at 0x9a172d/0x3546aa) — the same path as the one-off "Control 'View…' has no parent
window" of 7 Dec — entered through a callback from inside **`NtUserGetAsyncKeyState`**
(win32u+0x13384 in the stack). Wine's `GetAsyncKeyState` called `check_for_events(QS_ALLINPUT)`,
and the Mac driver then handled *every* pending event, including WINDOW_GOT_FOCUS /
APP_ACTIVATED, which send WM_ACTIVATE, WM_KILLFOCUS etc. So window procedures ran inside a key
query, which never happens on Windows. Altium polls keys during start-up; when the installer's
window closed, macOS handed Altium the front and its forms were (de)activated mid-initialisation.

**Patch 31** (`dlls/win32u/input.c`): `GetAsyncKeyState` processes only `QS_INPUT` (keyboard and
mouse events, which update the key state through the server and run no window procedures), like
`get_input_state` and `GetCursor`-related code already do.
`probes/gaks_probe.c` polls `GetAsyncKeyState` without handling messages while the tester moves
focus to the Finder and back (the test aid re-activates the app): 1.0.3 → 36 messages inside the
call (0x1f, 0x86, 0x6, 0x1c, 0x8, …); with the patch → 0. In `selftest.sh --windows`.

Also seen in that test: the user ran the app straight from the mounted disk image (works, but
the app must be in Applications to keep working after the image is ejected), and Altium's
installer started Altium itself because "Launch Altium Designer" was left ticked on its last
page (then Altium runs outside the launcher: no SpaceMouse helper, no per-start log).
Packaging: the 1.0.4 app first came out without the SpaceMouse pieces because it was assembled
from the fresh repository before `spacemouse/build.sh` had run; `make_app.sh` now warns, and
`make_release.sh` builds them.

## "Control 'View…' has no parent window" when opening a PCB (8 Dec; first attempt, patch 32)

Fresh install (1.0.4), project opened, double-click on the PcbDoc in the Projects panel → Altium's
error dialog "Control 'View4339568064' has no parent window at 00000001003A377C". winedbg stack:
message loop → posted message 0x411 → x2+0x1b1f894 … (code that references "WorkspaceManager",
"DesktopLayout", "TPanelFrameSection": Altium applying the PCB editor's panel layout) →
x2+0xac1d22 `ShowWindow(h, SW_HIDE)` (the same routine shows that window with `SW_SHOWNA`) →
the hidden window was the **active** window, so win32u `activate_other_window` → WM_ACTIVATE to
the main form → VCL `SetFocus` → WM_SETFOCUS → `SendMessage(CM_DEACTIVATE=0xB001)` to the
previous active form → Altium's deactivate handler touches the new PCB view, which has no
parent yet → exception → error dialog (x2+0x9a172d/0x3546aa). Same chain as the one-off of 7 Dec.
At that moment the session had a hidden floating panel container (`TClientBarControl`, popup,
owned by the main form, 1655x900 px at 687,740) — the likely window that was active.

Not reproduced: in a traced session (`+win`) the same double-click, also after validating the
project and with License Management open, opened the PCB cleanly and no floating container ever
existed. Ruled out with `probes/showna_probe.c` (+ the test aid's clicks): Wine does not activate
a `SW_SHOWNA` window, respects `MA_NOACTIVATE`, and re-activates the main window when it is
clicked while an owned popup is active — all as on Windows.

**Patch 32** (`dlls/win32u`): `WINE_LOG_ACTIVATION=1` writes one line per activation change
(`activate` / `activate-mouse`, new and previous window with class names), per show/hide of a
top-level window, and `hide-active` when the active window is hidden — to stderr, i.e. the
per-start Altium log. The launcher sets it by default (a few lines per minute). When the error
comes back: `grep '^activation:' ~/Library/Logs/Altium\ on\ Mac/altium-*.log` around the time
shows which window was active, how it became active and what hid it.
Also noted: the fresh install registered Altium under a new {GUID} (C563C165-…); the set-up
engine's `altium_settings` follows ProgramData, so it handled it.

## "Control 'View…' has no parent window": solved — patch 33 (8 Dec)

**Trigger** (reproducible every time): open a project through **File → Open Project** (Altium's
WPF dialog). Opening a PCB has nothing to do with it, and neither does being started by the
installer (an early guess: the first two cases happened to be installer-started sessions).

**What Altium does after the dialog closes** (the same on Windows and Wine):
1. Shows its floating panel container (`TClientBarControl`, `WS_POPUP`, ex style `0x100`) with
   `SW_SHOWNA`, then Delphi's `BringToFront` = `SetWindowPos(HWND_TOP, SWP_NOMOVE|SWP_NOSIZE)`
   (x2+0x39bcb0 → `TWinControl.SetZOrder` x2+0x3a9ab0), called from a loop over the layout's
   panels (x2+0x1c15d08). That activates the container — on Windows too (`probes/bringtofront_probe.c`,
   run in a Windows 11 VM: identical output).
2. Moves the Messages panel (`TMessageListForm`) into the container inside a `TViewComponent`;
   the Messages panel gets the focus.
3. About a second later the layout change (posted message 0x411): hides the view, destroys the
   Messages panel (focus moves to the hidden view — same on both), **destroys the view**, then
   hides the container. The container is still active, so the main form is activated (also on
   Windows: `probes/winevent_watch.c` in the VM shows hide → foreground in that order).

**The difference** (`probes/destroy_focus_probe.c`, Windows 11 vs Wine): when the view — hidden,
holding the focus — is destroyed, Windows moves the focus to its parent (WM_KILLFOCUS /
WM_SETFOCUS); Wine dropped it silently. Wine's `user_destroy_window` only moved focus through the
`ShowWindow(SW_HIDE)` it does for a *visible* child, and only when that child itself had focus;
Windows also does it for a hidden window and when the focus is on a descendant (one level at a
time, up to the parent). So under Wine the VCL still had the destroyed view as the form's focused
control; activating the main form sent `CM_DEACTIVATE` to that form, whose handler asked the view
for a handle → `TWinControl.CreateWnd` with no parent → the error, and Altium later crashed on the
half-built state.

**Patch 33** (`dlls/win32u/window.c`, `user_destroy_window`): for a child window being destroyed,
while the focus is the window or one of its descendants, move it one level up (NtUserSetFocus to
the parent) until it reaches the window's parent; stop if refused or if the program moves it
elsewhere. `destroy_focus_probe` now prints the same messages as Windows in all four cases
(self-test check). Confirmed by the user: File → Open Project no longer shows the error.

**How it was found** (tools kept for next time):
- `WINE_LOG_ACTIVATION=2` (patch 32, extended): focus changes, `SetParent` calls, the Mac driver's
  focus hand-overs (`mac-give-focus`, `mac-got-focus`, `cocoa-key`, `cocoa-retry-key`), and for
  activations and lost focus the system call plus return addresses into X2.exe found on the stack
  (`activation-stack:`; syscall numbers are in `dlls/win32u/win32syscalls.h`, 0x15a7 =
  NtUserSetWindowPos). `WINE_LOG_WINDOWS=TViewComponent,TMessageListForm,…` adds show/hide,
  re-parenting and destruction of those classes with stacks. Set through `launch.env` in the data
  folder; delete it afterwards.
- `probes/activation_watch.c` (polls active/focus/foreground and container visibility) and
  `probes/winevent_watch.c` (WinEvent hook: the exact order of focus, show/hide, re-parenting,
  create/destroy) run unchanged on Windows and Wine; comparing their logs found the step. Note:
  Wine does not report every window destruction as `EVENT_OBJECT_DESTROY`, which first looked
  like a skipped step.
- winedbg breakpoints with a command file (`break *0x1003a9b3c`, then `info reg`/`bt`/`cont`
  repeated) give real stacks; detaching winedbg ends Altium.
- A Windows 11 VM (Parallels) with `prlctl exec <vm> --current-user <exe>`; files reach it through
  the shared `\\Mac\Home\Downloads`.

**Ruled out on the way:** WS_EX_NOACTIVATE (the container doesn't have it); macOS making the
container key by itself; clicks not re-activating the main window (`probes/raise_click_probe.c`);
focus moved by `SetParent` (`probes/focus_showna_probe.c`).

**Side finding, not fixed:** CrossOver hack #18896 keeps `WINDOW_GOT_FOCUS` events caused by
Wine's own `makeFocused`; when one is handled late it re-activates the window Wine had activated
before (seen as a brief TDocumentForm/TClientBarControl flip inside one `SetWindowPos`). Harmless
here, but a candidate if activation ever flips unexpectedly.

## Set-up window redesign (8 Dec, app 1.0.7) — `packaging/setup/`

The user asked for a launcher that looks as professional as Recall's. Recall's SwiftUI launcher
(Apache 2.0, github.com/AsherJN/recall `app/Sources/LauncherStyle.swift`, `SetupView.swift`) was
studied for structure only; nothing of its branding or assets is used. Same pattern, own look:
one centred 440 pt column in a fixed 560 × 740 window with a transparent title bar, the app icon
on a soft blue glow, a bold title and one-line subtitle per state, a card (the three steps with
done/current/running/failed marks, or a summary once ready), one capsule button for the next
step, a tinted notice, and Settings / Activity / Help / About tiles along the bottom.

- Files: `Model.swift` (engine bridge, states), `Style.swift` (colours, cards, buttons),
  `MainView.swift` (screens), `Sheets.swift`, `main.swift` (window, menu, snapshots).
  `make_app.sh` compiles `setup/*.swift`.
- States: set-up step, step running (elapsed time and the engine's latest line), problem (Try
  Again / Show Activity), ready, Altium running (Show Altium Designer activates the other
  process of the same bundle).
- Installer: altium.com's Download button goes to `auth.altium.com`, so the app cannot fetch
  the installer. The window opens the downloads page and watches Downloads and the Desktop
  for a finished `AltiumDesignerSetup….exe` (> 1 MB, newest), then offers Install directly.
- Gotchas: the Command Line Tools have no SwiftUI macro plugins, and this SDK implements
  `@State` as a macro, so the window uses no `@State` (an NSAlert for confirmation, a button
  style for the tiles). `NSApp.applicationIconImage` can carry a "not allowed" badge for an
  unsigned bundle; the icon is read from `AppIcon.icns`. `NSHostingController` resizes the
  window to SwiftUI's fitting size, which counts the title-bar inset: `sizingOptions = []` plus
  `setContentSize` keeps 560 × 740.
- `AltiumSetup --snapshot out.png <state> [light|dark]` renders every state and sheet
  (states listed in `main.swift`); `live` uses the real engine status.

## Name and icon: Lumen (8 Dec, app 1.0.8)

The user asked for a proper name and logo "like Recall" — minimal, not tied to PCBs — and chose
**Lumen** with its icon (one soft glowing white dot on a violet tile) from four minimal concepts
(Ferry, Haven, Port, Lumen; PCB-themed ones — Copper, Via, Trace, Etch — were declined).

- The app is `Lumen.app` (bundle id `local.lumen`, executable still `altium-launcher`); window,
  menus, About and the disk image (`Lumen-<version>.dmg`, volume "Lumen") say Lumen. While
  Altium runs, the menu bar still says "Altium Designer" (`WINEPRELOADERAPPNAME`).
- Data `~/Library/Application Support/Lumen`, logs `~/Library/Logs/Lumen` (was "Altium on Mac";
  no migration: the only install had just been removed for a fresh test).
- The icon is drawn by `AltiumSetup --icon <png>` (CoreGraphics, 824 px tile on 1024) for every
  build; Altium's icon is no longer taken from a local installation, so `extract_icon.py` and
  `ico_to_png.py` are gone and `--neutral-icon` is accepted but does nothing.
- The window's accent is the icon's violet (`Style.accent` 0.33/0.27/0.84).
- Name collisions with other products called Lumen were not checked; fine for a private
  project, worth a look before anything public.

## Two apps: Lumen and Altium Designer (8 Dec, app 1.0.9)

Report: with Altium running inside Lumen.app, macOS showed it as "Lumen". The user asked for
Recall's arrangement: a launcher for settings and updates, and Altium as its own app.

- **Lumen.app**: `CFBundleExecutable` is now the window (`AltiumSetup`); opening Lumen always
  shows it. The launcher script moved to `Contents/Resources/support/launcher.sh` (a script in
  `Contents/MacOS` that is not the main executable makes `codesign` of the bundle fail).
- **Altium Designer.app**, made by `engine.sh app` in /Applications (or ~/Applications;
  `LUMEN_APPS_DIR` overrides) after an install, and by Lumen's window whenever it finds the app
  missing or stale. Contents: `MacOS/altium` (a script that finds Lumen — recorded path,
  /Applications, ~/Applications, Spotlight by bundle id — and runs its launcher with
  `LUMEN_ALTIUM_APP` set), `MacOS/wine` (a signed copy of Lumen's loader),
  `Resources/AppIcon.icns` (Altium's icon read from the user's own X2.exe by
  `AltiumSetup --windows-icon`, `WindowsIcon.swift`; Lumen's icon if that fails),
  `Resources/lumen-app` and `lumen-loader` (Lumen's path and its loader's checksum: signing
  changes the copy, so a byte comparison always failed). Bundle id `local.lumen.altium`,
  version = Altium's ProductVersion. It refuses to replace a foreign app of the same name.
- The launcher ends with `exec -a <Lumen's loader> <Altium Designer.app>/Contents/MacOS/wine`.
  Checked with `lsappinfo`: opened through LaunchServices (`open`), the running X2.exe is
  "Altium Designer", bundle id `local.lumen.altium`, bundle path = the app, type Foreground;
  the other Wine processes are BackgroundOnly (no extra Dock icons). Started directly from a
  shell the process has no bundle (the loader's embedded Info.plist,
  `com.codeweavers.CrossOver.wineloader`, wins) — LaunchServices' launch is what ties it.
- When something is missing, or Option is held, the Altium Designer app opens Lumen instead.
  If Lumen's Wine changed (update), the launcher remakes the app before starting.
- Self-test: "separate Altium Designer app" (throwaway apps folder). `LUMEN_LOGS` overrides
  the log folder (the self-test uses its own).


## Altium Launcher 1.0.0: name, icon, open-source set-up (9 Dec)

- **Name:** the app is now **Altium Launcher** (Lumen was dropped). Bundle ids
  `io.github.ali3fx.altium-launcher` and `…altium-launcher.altium` for the Altium Designer app;
  data in `~/Library/Application Support/Altium Launcher`, logs in `~/Library/Logs/Altium Launcher`.
  The set-up window's main program is `AltiumLauncher`. Environment overrides:
  `ALTIUM_LAUNCHER_HOME`, `ALTIUM_LAUNCHER_LOGS`, `ALTIUM_LAUNCHER_APPS_DIR`; the Altium Designer
  app passes itself as `ALTIUM_APP_BUNDLE`.
- **Upgrade from Lumen builds:** `common.sh` moves `…/Application Support/Lumen` and
  `~/Library/Logs/Lumen` to the new names once, only while no `wineserver` runs. An Altium
  Designer app with the old id `local.lumen.altium` counts as `stale`, so it is remade.
  `make_app.sh --install` moves an old `Lumen.app` (id `local.lumen`) to the Trash.
- **Icon:** three stacked plates on teal (a nod to a board's layer stack), drawn by
  `AltiumLauncher --icon`. The old icon looked flat once macOS 26+ added its glass edge. The tile
  must have Apple's grid shape (824 px rounded rectangle, radius 186): with a superellipse tile
  macOS showed the icon shrunk on a black plate. The window's accent follows the icon (teal `#0B7285`, white text ≈ 5.5:1).
- **Build folder** is now `/Users/Shared/altium-launcher-build` (Wine's neutral prefix
  `/opt/altium-launcher`); `make_release.sh --rebuild` now also removes `src`, so patches always
  apply to pristine sources.
- **Releases:** `packaging/publish_release.sh` (version from `APP_VERSION`, notes from
  `CHANGELOG.md`, draft release with the disk image, the third-party sources tarball for the LGPL,
  and SHA-256 sums). The **Release build** workflow does the same on a macOS runner, by hand only.
  **Checks** runs `bash -n` and ShellCheck (errors) and applies all patches to a fresh CrossOver
  source on every push and pull request.
- **DXMT** is kept as an asset of the `deps` release (`packaging/fetch_dxmt.sh`, hash-checked),
  because DXMT's CI artifacts expire.
- **Update checks:** `Updates.swift` reads `releases/latest` from the GitHub API once a day and
  from the app menu; it answers nothing while the repository is private (404).
- **Licence:** LGPL 2.1 or later for the whole project, like Wine.

## 1.0.1: GDI interop on DXMT targets; multi-board schematic (14 Dec)

- **`D2DERR_TARGET_NOT_GDI_COMPATIBLE` on a new PCB project.** Altium's .NET editors (SharpDX)
  create their Direct2D target with `D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE` and, for Altium's
  default sheet template (title block), call `ID2D1GdiInteropRenderTarget::GetDC`. A blank sheet
  never does. Patch 6 creates the target without GDI support because DXMT's back buffer is never
  `D3D11_RESOURCE_MISC_GDI_COMPATIBLE`, so `GetDC` failed. **Patch 34**: such targets get
  `gdi_emulation`; `GetDC` hands out a memory DC on a 32-bit top-down DIB, filled from the target
  through a staging texture in `D2D1_DC_INITIALIZE_MODE_COPY`; `ReleaseDC` makes alpha opaque
  (when alpha is ignored) and uploads the DIB, or the update rectangle, with `UpdateSubresource`.
  DIB and staging texture are kept while the target keeps its size. Cost measured with
  `probes/d2d_gdi_interop_probe.c` (GetDC/ReleaseDC once per frame): +0.2 ms per frame at
  320×240 and at 3200×2000. Self-test check "GDI drawing into Direct2D (patch 34)".
- **Multi-board schematic (.MbsDoc) is slow.** It is `Altium.Designer.SystemDesign.dll`
  (namespace `Altium.Designer.SdDrawing`), drawn with WPF (`DrawingContext`, `StreamGeometry`,
  its own `Rendering.Grid`), not Direct2D: `WINE_D2D_STATS` counted no frames from it, while the
  ordinary schematic ran at ~60 fps with ~1 ms per frame inside d2d1 (400 grid lines: 0.5 ms).
  WPF renders in software because of the prefix's `DisableHWAcceleration=1`. Without it, WPF's
  Direct3D 9 path (wined3d, OpenGL) leaves the view **black**, with
  `GL_INVALID_FRAMEBUFFER_OPERATION` from `glClear`/`glBlitFramebuffer` and presents at < 2 fps.
  wined3d's Direct3D 9 itself is fast (`probes/d3d9_probe.c`: a 2,000-line grid in 2.8–3.9 ms per
  frame on GL, 3.4 ms on Vulkan), so the problem is presenting into a child window, not drawing.
  Open: make WPF's hardware path present into Altium's child windows, or make its software path
  cheaper.

## 1.1.0: WPF on the GPU, arcs, Finder documents, polish (15–21 Dec)

**Multi-board schematic and ActiveBOM (WPF).** With `DisableHWAcceleration=0` WPF draws with
Direct3D 9 → wined3d → OpenGL into a child window. Three problems, in order:
- *Black view* (patch 35, winemac): contexts added while a view was hidden waited in
  `pendingGlContexts` until `-viewWillDraw`, which a view shown later need not get: attached when
  the view is unhidden. A window can have several OpenGL surfaces (one per DC with a pixel format)
  and only the newest view is shown, while wined3d keeps drawing through its first context: at swap
  time the view the context draws to is brought forward (`client_surface_present`) and the window
  repainted. Frames presented while a context had no drawable are lost; WPF redraws only what
  changed, so a lost frame left the rest black: `OPENGL_FRAMES_LOST` asks for a full repaint.
  `OnMainThread` from the main thread itself waited for itself (Altium hung): it now runs inline.
- *Black around what changed* (patch 36, wined3d): Apple's OpenGL (on Metal) clears the **whole**
  framebuffer for a scissored `glClear` — seen for the first clear after the context's drawable
  changed — unless a read from the framebuffer came first and the scissor box does not start at the
  origin. Not reproducible in standalone CGL/NSOpenGLContext programs (blits, setView,
  clearDrawable, backing size, layers, opacity, hidden views: all fine). Partial clears now read
  one pixel back and clear one pixel inside the box first; full clears are unchanged. Cost: ~57 fps
  instead of ~58 full-screen in `probes/wpf/wpftest.exe fps big`.
- *Opaque surface*: Altium needs `HKCU\Software\Wine\AppDefaults\X2.EXE\Mac Driver`
  `OpenGLSurfaceMode=transparent` (set by `engine.sh`); with the default opaque mode the
  ElementHost test (`wpftest.exe auto 4 eh`) is 100 % black, with transparent it is correct.
- The Vulkan renderer avoids the black but WPF then never presents and falls back to software
  (~17 fps). Not used.

**Arcs** (patch 37): `d2d_geometry_sink_AddArc` was a stub adding a line; now SVG endpoint
parameterisation to at most four cubic Béziers (`probes/d2d_arc_probe.c`, self-test).
**Icon** (patch 38): `ExtractAssociatedIconW` returned NULL for a file without a program icon;
.NET's `Icon.ExtractAssociatedIcon` threw and Altium's VaultExplorer `CommonImagesManager` showed an
error at every start (`probes/assoc_icon_probe.c`, self-test).

**Finder documents** (patch 40). The Altium Designer app's executable is a shell script that
`exec`s Wine's loader, so the running Altium *is* that app and receives the Finder's open-document
events. `-[WineApplicationController application:openURLs:]` (only when `WINE_MAC_OPEN_WITH` names
`bin/wine`, set by `launcher.sh`) runs `wine start /unix <file>` per document; the environment's
association (`X2.exe "%1"`, registered by Altium's installer in HKLM — this Wine's ShellExecute
ignored an HKCU-only association in a test) passes it on. Documents wait until a visible WineWindow
with a title bar (or covering 60 % of the screen) exists, plus 3 s, at most 2 minutes, because a
second X2.exe started while the first is still loading could not hand the file over. Tested with a
probe app and notepad (launch with a document: opened ~6 s after start; running: ~0.5 s). The app
declares the types as imported UTIs `com.altium.<ext>`, read from the environment's
`Software\Classes\.<ext>` = `Altium…` entries, without generic extensions (`.lib`, `.net`, `.dot`,
`.bas`, `.tcl`, `.sch`, `.cam`, `.sdf`, `.drr`). `ALTIUM_APP_FORMAT=2` in `common.sh` remakes older apps.
**Not yet tested with Altium itself.**

**Crash alert.** `ShowCrashDialog=0`; `support/watcher.sh` (was inline in `launcher.sh`) stops the
environment after Altium exits and, if the start's log has an `Unhandled exception:` block whose
module list contains `x2`, shows a Mac alert with "Show Log". Checked against a crashing `X2.exe`.

**Measured, nothing to gain:** `launcher.sh` up to the `exec` < 0.1 s; a cold Wine start
(`cmd /c exit`) 1.1 s vs 0.8 s warm, so keeping `wineserver` alive between starts (Wineskin's
`-p`) would save under a second. Start-up is Altium's own code (see 7 Dec).

**From other projects** (Whisky, Wineskin, XIV on Mac, Heroic, NotProton): adopted — MoltenVK log
level (`MVK_CONFIG_LOG_LEVEL=1`: 300 lines less per start), open-document handling (Wineskin does it
in an Objective-C launcher), move-to-Applications (Whisky/LetsMove; strips quarantine on the copy,
as dragging in the Finder would), Wine crash dialog replaced. Already in place — Retina mode and
`LogPixels`, App Nap off (winemac holds an activity), one `regedit` import per settings change.
Not adopted — prefix templates (set-up is a one-off), `ngen` (Altium runs on its own .NET), Sparkle
(needs Developer ID signing to be worth it). Open: **msync** (`WINEMSYNC=1`, CrossOver's Mach
semaphore sync, compiled in): works with the probes, same CPU in a vsync-bound WPF test; needs an
A/B start-up and idle-CPU run with Altium before it is turned on.

**Quitting** (patch 41). winemac's Quit item was ⌘⌥Q and quitting (menu, Dock, ⌘⌥Q) sent
`WM_QUERYENDSESSION`/`WM_ENDSESSION` to every window and then `TerminateProcess`: Delphi's
CloseQuery may ask about unsaved changes, but Altium's own shutdown (licence lease return,
patch 15's reason) never runs. With `WINE_MAC_QUIT_CLOSES_WINDOWS=1` (set by `launcher.sh`) the
item is ⌘Q, and a quit that is not a log-out or shut-down posts `WM_CLOSE` to the process's
visible unowned non-tool windows and tells Cocoa not to terminate; the program ends itself. If one
of them is disabled (modal dialog open) it beeps and does nothing. No main window: the usual end of
session. `probes/quit_probe.c` checks it (main window gets `WM_CLOSE`, its owned panel does not);
the self-test sends ⌘Q through the test aid as `100 key 12 8 q`. That needed patch 42: the aid's
key events had no characters (menus match on them) and skipped the menus, which AppKit only offers
a Command key to from a real key press; a fifth field now gives the characters and a Command key
goes to `-[NSMenu performKeyEquivalent:]` first. Checked: ⌘Q with the setting → `QUIT BY WM_CLOSE`,
panel untouched; without it ⌘Q does nothing and ⌘⌥Q still ends the session as before.

## Tab switches without black (patch 43, 21 Dec)

**What the user saw** (screen recording, 57 s, start-up and tab switches): every switch to a
schematic or PCB tab turned the document area solid black for 0.6–0.75 s before the drawing
appeared, also when switching back to a tab shown before. Other observations, not changed here:
at start-up the main window appears at its normal size, moves, then maximizes over about 4 s
(Altium's own sequence, slow under Wine; the driver already keeps new windows transparent until
their first paint), and once a frame drawn for a smaller view was shown stretched for one frame.

**Cause.** Two pieces of the driver, both meant to avoid worse things:
- patch 28 hides a view the moment its window or tab page is hidden and paints its area black
  (stale panel strips showed otherwise);
- a new Direct3D-on-Metal view became the window's current view when its swap chain was created
  (only a view *replacing* one in the same window waited for its first present, patch 12), and
  its Metal layer had a black background: a black rectangle until the first frame. Altium needs
  about half a second for a tab's first frame (its own drawing; DXMT's shader cache for X2.EXE is
  kept between runs in `$(getconf DARWIN_USER_CACHE_DIR)dxmt/X2.EXE`, 2 MB).
Windows shows the old picture until the new one is presented.

**Fix.** A view that goes away while shown (hidden, or its swap chain released while shown)
*lingers*: it stays on screen with its last frame and its last clipping, and patch 28's black is
painted underneath. It is hidden when another shown view in the same Mac window presents over its
area (100 ms later, so that frame is up), when a surface flush puts anything but black there
(sampled every 4th pixel of every 4th row: a GDI page took over), when its window is shown again
(then it just stays), or after `WINE_MAC_LINGER_MS` (default 1500; 0 = old behaviour). The delayed
hides carry a generation number on the view, so a view shown again in the meantime is not hidden.
A new Direct3D-on-Metal view always waits for its first present, and the Metal layer has no
background colour. Mouse clicks are routed by Wine from screen positions, not through these
views, so a lingering picture never takes a click.

**Measured** with `probes/tab_flash_probe.c` (pages: red and blue Direct3D views that paint
nothing with GDI and draw 400 ms after being shown, green GDI page) and `env/tab_flash_test.sh`
(records only the probe window's interior at 60 fps and prints what the page area showed):

| switch | 1.1.0 | patch 43 |
|---|---|---|
| Direct3D → new Direct3D view | 433 ms black | red stays until blue's frame |
| Direct3D → GDI page | 33 ms black/garbage | clean |
| GDI → Direct3D shown before | 16 ms of the old page | clean |
| Direct3D ↔ Direct3D shown before | 16–33 ms black | clean |
| same with swap chains released on hide and re-created on show | — | clean |

Self-test (all 19 non-window checks, including patch 28's strips) passes. Not yet seen in
Altium itself. Known limit: if the tab that takes over is drawn with GDI in pure black, the old
picture stays until its timeout.

## 1.1.2: start-up, panels, Mac shortcuts, uninstall (patches 44–46, 21–23 Dec)

**What the user saw** (three more recordings): at start-up a small white window that moves and
then maximizes; on every tab switch the Properties panel (and other side panels) black for
0.4–0.5 s. Patch 43 had only covered Direct3D views.

**What Altium does** (traced run): each tab switch hides exactly two large children, the document
page and the Properties container, about 26 ms apart. The panel's black does not come at the
hide: about 160 ms later the new container is shown and its contents are erased black, and they
are painted later still. A flush happens in between with the old picture intact. A settled panel
has essentially no pure-black pixels.

**Patch 44.** A window maximized while it is being shown is maximized in one step, with its
title bar below the menu bar. Areas whose drawing is paused with `WM_SETREDRAW` keep a snapshot
layer (`WINE_MAC_KEEP_PAUSED=0` turns it off). This alone did not fix what the user saw.

**Patch 45.** When a child window of at least 64 px each way and 90000 px² is hidden, the driver
keeps a snapshot of its area on top (`WINE_MAC_HOLD_MS`, default 1500, 0 = off), with transparent
holes where client (Direct3D) views show. The first release rule, "a flush touched the area and
it is not black", let go before Altium's late black. The rule now compares pixels: every 30 ms
the window is sampled on a grid (up to 96×96); the snapshot goes when the pixels have differed
from the kept picture, less than 10 % are pure black, and two checks in a row are equal ("drawn
and still"), or after 0.3 s of being drawn without becoming still, or when client views cover all
of it, or at the time limit. `WINE_MAC_HOLD_LOG=1` logs every hold and why it ended. Patch 43's
lingering views are now released by GDI only when at least 30 % of their area is non-black.
The start-up curtain (`WINE_MAC_STARTUP_CURTAIN_MS`, the launcher sets 12000): a titled,
resizable top-level window covering at least half the screen starts under a plain window-colour
view with a spinner after 0.5 s, lifted with a short fade when under 4 % of it is pure black and
(in the first 6 s) under half is pure white, on two checks 100 ms apart.

**Lesson.** The first version of patch 45 passed my own probe, which painted black at the hide,
and failed in Altium, which paints it later. `probes/ui_churn_probe.c` now has the late-black
case (`panel`), which reproduced 350 ms of black before the fix and none after;
`env/glitch_test.sh` records only the probe window and prints colour timelines. The user
confirmed the panels in Altium itself.

**Keyboard** (measured with `probes/key_log_probe.c`). CrossOver's Edit menu already turns
Command-Z/X/C/V/A into Ctrl; otherwise Command is Alt and Option is not. The registry values
`LeftCommandIsCtrl`, `RightCommandIsCtrl` and `LeftOptionIsAlt` under
`HKCU\Software\Wine\Mac Driver` make Command act as Ctrl and the left Option as Alt; Command-Q
still quits. `engine.sh shortcuts mac|windows` sets them, and the set-up window has the switch.
Patch 46 adds Redo to the Edit menu (Command-Shift-Z sends Ctrl-Y, with Shift released around
it). Not tested: Command-click, Command-scroll, the right Option key.

**Set-up window.** A setting's choice is also written to `choices` in the data folder, because
the registry is only on disk once Wine's server exits; `display` and `shortcuts` no longer wait
for that. The Display setting does something: Standard gives Altium a 2304×1222 work area on the
test screen, Sharp 4608×2444. The accent tint belongs on switches and the picker only: on the
whole form it colours button titles, which `--snapshot` (an unselected window) does not show;
`AltiumLauncher --show <sheet>` opens a live window for such checks.

**Uninstall.** `engine.sh uninstall` refuses while Altium runs, ends Wine, removes the caches of
the project's bundle ids (not when `ALTIUM_LAUNCHER_HOME` points elsewhere), and prints
`trash=<path>` for the Altium Designer app (only if this project made it), the data folder and
the logs; the set-up window moves those to the Trash, with the installer and itself if asked. An
environment that was adopted by a link stays; only the link goes. Tested on throwaway folders
(`HOME`, `ALTIUM_LAUNCHER_APPS_DIR`, `ALTIUM_LAUNCHER_USER_CACHE`): never run such a test without
`ALTIUM_LAUNCHER_APPS_DIR`, or it names the real Altium Designer app.

**Offline installer.** Altium's offline package is a ZIP with `Installer.exe`; the engine runs
any installer from its own folder, so it should work when chosen by hand. Untested.

## Installer-started Altium and Altium's own update (23 Dec, after 1.1.2)

**Seen by the user** after a fresh install of 26.5.1 with "Launch Altium Designer" left ticked:
the License Management page had tall, narrow text and the account strip lay over the first row.
Started from the Altium Designer app, the same installation looked right.

**Cause.** `engine.sh install` applied `System.UseWebView2 = 0` only after the installer had
closed, and the Altium that the installer starts reads its settings before that. Its log shows
Edge WebView2 at work (`RoGetActivationFactory` for `PlatformTelemetryClient`,
`RegionPolicyEvaluator`; no ANGLE lines), the app-started one shows the bundled Chromium
(ANGLE `SwapChain11` lines). WebView2 cannot draw under Wine (patch 27 notes), so pages with web
parts come out wrong. Not confirmed by a second run with the fix.

**Fix.** `wait_for_installer` applies Altium's settings as soon as
`ProgramData/Altium/Altium Designer {GUID}` exists. The installer's session carries the
`WINE_MAC_` settings of `launcher.sh`, and when the installer has closed with an Altium running,
`watcher.sh` is started for it. Left as it is: that Altium is called "Altium Installer" in the
menu bar and has the launcher's Dock icon until it is restarted from the app.

**Altium's own update** started `AltiumInstaller.exe` and quit; three seconds later
`watcher.sh` ran `wineserver -k`, because no Altium was running, and took the installer with it
(the log ends right after `TInstallerForm` is shown). The watcher now asks
`engine.sh installing`; if an installer is running it runs `engine.sh installed` (waits for it,
applies Altium's settings, remakes the Altium Designer app) and then watches the Altium the
installer started, if any. Tested with stand-in processes (`ALTIUM_LAUNCHER_INSTALLER_PATTERN`
and a stand-in wineserver): plain exit cleans up after 6 s as before; with an installer the
clean-up waits for it; with a new Altium it waits for that one. Not yet tried with a real update.

## Idle processor use: why (23 Dec)

Wine's `NtDelayExecution` sleeps for exactly the time asked and `NtSetTimerResolution` is a stub
that always answers 1 ms; `timeBeginPeriod` does nothing. Windows ends sleeps and wait timeouts
on its timer tick, 15.625 ms apart, unless the process asked for a finer resolution. So a
`Sleep(1)` polling loop runs 64 times a second on Windows and about 800-1000 times here, and
Altium has about ten such threads when idle (7 Dec notes). Alertable sleeps and timed waits also
go through the Wine server, which is why the server shows up in the idle figure.

An attempt to round sleeps and wait timeouts up to such a tick cut a test program's wake-ups from
about 800 to 64 a second, but Altium then stopped at its start-up window, twice. It was taken out
again and is not in this repository.

## Measurements on release 1.1.2, and one stuck start (24 Dec)

**Why.** The user wanted the README's idle figure checked and performance figures and clips for
the public page. Another project doing the same thing turned up the same day:
lazy-jubei/altium-wine (public since 4 Oct, macOS and Linux, Altium 17 and 26, DXVK by default).
My search on 23 Dec had missed it.

**How.** `env/bench_installed.sh` (the older `env/` scripts expect the `~/altium-wine` layout):
four probes copied into the installed environment, `WINE_MAC_FRAME_STATS=1` in `launch.env`, both
removed afterwards. M5 Pro MacBook Pro, 18 cores, 48 GB, macOS 27.2.1, built-in display at 120 Hz,
Altium 26.12.2.9, the installed 1.1.2 release files. One run each.

| What | Result |
|---|---|
| Start-up | main window after 43.5 s; quiet after about 70 s and 82 CPU-s (7 Dec: 64 s, 83 CPU-s) |
| Open SL1 Spartan board, 3.2 MB | 7.6 s wall, 7.0 + 1.8 CPU-s |
| Open PC4-SODIMM board, 6.8 MB | 6.6 s wall, 7.4 + 2.2 CPU-s |
| Open SL_FPGA_Auto_2E schematic, 0.3 MB (first schematic of the session) | 10.1 s wall, 6.6 + 2.1 CPU-s |
| Open MiniPC board, 50 MB | 22.2 s wall, 23.0 + 6.0 CPU-s |
| 2D pan, 60 moves/s offered | 53 fps schematic, 54 fps 6.8 MB board, 52 fps 50 MB board |
| 2D zoom, 30 wheel steps/s offered | 28 fps on all three (one frame per step) |
| 3D orbit, 6.8 MB board | 108 fps (3D zoom 150-200) |
| 3D orbit, 50 MB board | 38 fps (7 Dec: 33) |
| Idle, sample project only, after start-up | Altium 20-25 % of a core (Wine server not read) |
| Idle, four documents open | Altium 30 % (27-42), Wine server 15 %, 31,000 context switches/s |

The load times are higher than on 7 Dec (4.3 + 1.4, 3.0 + 0.8 and 0.7 + 0.3 CPU-s for the first
three). Not explained: a different Altium build (26.12.2), a project already open, and first use
of each editor in the session all differ. The drawable wait is 0 ms everywhere, so nothing waits
for the display. The idle figure of 7 Dec (30-40 %) therefore still holds, and is about 45 % with
the Wine server counted; the user had expected it to be lower.

In `env/cpu_timeline.sh` and my first idle reading, `pgrep -f 'bin/wineserver'` matched
`watcher.sh` (the server's path is one of its arguments) and reported 0 %; the new script anchors
the pattern at the end.

**One stuck start.** Sequence: start 1 fine; close through `close_altium.exe`; 17 s later start 2,
with `windows_all.exe` polling every 2 s as in start 1. The main window was shown after 43.5 s
(`activation: ... show [TDocumentForm]`), then nothing: 0 % CPU, CPU time fixed at 59 s (a good
start uses about 82 s), the window did not answer `WM_GETTEXT` within 300 ms, eight CefSharp
processes alive. `sample`: the process's first Wine thread sits in `NtWaitForSingleObject` >
`server_wait`; no thread is in `wait_message_reply`; nine threads wait for messages. After four
minutes it was ended with `engine.sh stop`; start 3, without probes or `launch.env`, was normal.
These are the release files. The stop during the 23 Dec timer experiment looked different (main
thread in `NtUserSetWindowPos` > `send_message`), but a start can evidently stop at this point
without any change to Wine. Suspects, none tested: the short gap after the previous session (the
watcher ends the Wine server 10 s after Altium exits), the polling probe sending `WM_GETTEXT`
during start-up, a network wait on the UI thread.

**Clips.** `docs/assets/demo-pcb-3d.gif`, `demo-pcb-2d.gif`, `demo-schematic.gif`: the Altium
window recorded with ffmpeg (avfoundation, cropped to the window), 960 px wide, 10-12 frames a
second, the account name at the top right covered. Raw recordings deleted.

## Against Parallels on the same Mac (24 Dec)

**Why.** A reader asked how this compares with Altium in a Parallels virtual machine. The user's
Mac has one: Parallels Desktop 27.1, Windows 11 on ARM, 10 cores and 24 GB assigned, the same
Altium Designer 26.12.2.9. Windows on ARM runs Altium's x86 code through its own translator, as
Rosetta does here.

**Method, the same on both sides.** M5 Pro, lid closed, an external 4608x2592 display at 60 Hz, so
60 frames a second is the ceiling. Altium's window sized so that the document view is 2800x1900
pixels on both (`bench_drive.exe size`). Input from `probes/bench_drive.exe`, the same program
on both: 120 mouse moves a second on a fixed 740x440 pixel path, or Ctrl+wheel steps, scheduled
against the performance counter after `timeBeginPeriod(1)` (Windows rounds `Sleep`, Wine does
not). Frames: `ffmpeg` captures the screen at 60 a second, cropped to the inside of the view,
without the pointer, and hashes every frame (`-f framemd5`); a changed hash is a new picture.
Nothing is saved but hashes. A check of which window is on top at the region runs before and
after each test. Loading: from the start of work to quiet (the rule of `bench_installed.sh`),
from inside Windows with `probes/bench_quiet.exe`, on the Mac from outside. One or two runs each.

| | Launcher (Wine) | Parallels |
|---|---|---|
| Start-up: main window, ready | 43 s, 63 s | 53 s, 70 s (without a licence, see below) |
| Open the 7 MB board | 6.6 s | 9.4 s |
| Open the dense schematic | 10.1 s | 18.1 s |
| Open the 50 MB board | 22.2 s | 33.2 s |
| Open an 18 MB board (Bluetooth Sentinel) | 6.1 s | 8.4 s |
| Open a 1.5 MB board (WiFi) | 5.6 s | 3.8 s (+1.3 s hand-over) |
| Pan, 1.5 MB board | 58-60 | 60 |
| Pan, 7 MB board | 53-58 | 60 |
| Pan, 50 MB board, 2D | 60 | 30 as opened, 17 after zooming |
| Zoom at 60 steps/s, 50 MB board, 2D | 60 | 44-46 |
| Zoom at 30 steps/s, 7 MB board | 18 | 30 |
| Pan, dense schematic | 58-60 | 60 |
| Zoom at 30 steps/s, dense schematic | 29 | 30 |
| Rotate in 3D, 50 MB board | 30-31 | 13 |
| Pan in 3D, 50 MB board | 31-32 | 13 |
| Zoom in 3D, 50 MB board | 34 | 32 |
| Rotate in 3D, 7 MB board | 56-59 | 52 (3D mode not confirmed by a picture) |
| Idle, several documents open: what the Mac spends | about 45 % of a core (Altium 30, Wine server 15) | about 43 % of a core (the VM process) |
| Idle: Altium's own process | 30 % of a core | 3 % of a core |
| Memory | 6-7 GB | 27 GB for the VM |

The launcher's first three load times are this morning's (first open); repeated today they took
5.1, 1.5 and 8.1 s because Altium had them from the earlier session, so only first opens are
compared. In Windows the files were opened through their file association (`start`), since
Altium there ignores a posted `WM_DROPFILES`; the 1.3-1.8 s that hand-over takes is not counted.

**What it says.** Loading is faster here by a quarter to a half, except for the smallest board.
The heavy board is where the two differ most: 2D panning holds the display rate here and falls
to 17-30 in the VM; 3D rotation is 30 against 13. Light documents reach the display rate on
both. Zooming the 7 MB board is slower here (18 against 30). Idle costs the Mac the same on
both: the VM's Altium is quiet, but the VM itself is not.

**Limits of this run.**
- The VM's Altium had been suspended since 9 Dec. Some minutes after resuming, its title changed
  to "No License", and after that the keys for 2D/3D and fit no longer worked there. The loads
  and the first view tests came before that; the 3D figures after it, with the view state
  checked by a picture. Its start-up was timed without a licence (16 CPU-s against 83 here), so
  that row is not like for like. The user has to take the licence again inside the VM.
- Runs in the VM in which nothing moved (a stray pop-up menu after a right-button drag, or a
  window over the VM) were discarded.
- A 60 Hz display hides everything above 60. On the built-in 120 Hz display this morning the
  7 MB board rotated at 108 a second here.

**A crash found on the way, and its fix (patch 47).** Ctrl+wheel at 60 steps a second on the
dense schematic (forty steps in) ended Altium here: `MTLTextureDescriptor has width (50897)
greater than the maximum allowed size of 32768`, a Metal validation abort, then `Exception frame
is not in stack limits`. At 30 steps a second (twenty in) it survived.

*Cause.* Wine's Direct2D draws a glyph run from one alpha texture that covers the whole run in
device pixels, visible or not (`d2d_device_context_draw_glyph_run_bitmap`). Altium's schematic
editor zooms with the transform and keeps the font small, so the texture grows with the zoom
without a bound. Wine's DirectWrite never recommends outlines (`if (0 && ppem >= ...)` in
`dwritefontface_GetRecommendedRenderingMode`), so every run takes this path. wined3d refuses a
texture above 16384 and the text is merely missing; DXMT passes the size on to Metal, whose
descriptor validation ends the process. `d2d_bench.exe textsize=12 scale=1500` reproduces it
without Altium, with the same message.

*Fix.* A run whose texture would exceed 16384 pixels either way, or 32 MB, is filled from its
outlines (`d2d_device_context_draw_glyph_run_outline`, there all along but never reached). And
`d2d_bitmap_create` refuses a larger size with `D2DERR_MAX_TEXTURE_SIZE_EXCEEDED`, for bitmaps
the program itself asks for. That this is the code Windows returns is from its description, not
checked on Windows.

*Checked* with `probes/d2d_bigtext_probe.exe` in the test application, old against new
`d2d1.dll`: the picture of a 30-character line at zoom 100 is the same from the bitmap (old) and
from outlines (new); zoom 150 to 2000 ended the process before and draws now; the 40000-pixel
bitmap is refused with 0x8899000f.

Then in Altium, with the two files installed in the user's application: the dense schematic,
Ctrl+wheel at 60 steps a second (the test that ended it) twice, then 120 and 200 steps a second
(80 and 133 steps in): Altium stays up, no Metal message in the log, 28-32 pictures a second at
60 steps a second, 30 at 30, panning still at the display's 60. One zoom test right after
opening the document showed no change for six seconds and was normal on two repeats; not
explained. How the outline text looks at the deepest zoom was not looked at in Altium, only in
the probe.

*Cost.* Outlines are slow in Wine's Direct2D: 24 ms for a 30-character run, 80 ms for 60
characters (the triangulation is worse than linear), every frame, where a cached bitmap run takes
about 3 ms. It only applies to text larger than the limits, of which little fits on screen.
Splitting long runs or keeping their geometry would be the next step if it shows.

New probes: `bench_drive.c` (input, window size, view rectangle), `bench_quiet.c` (timing inside
Windows), `d2d_bigtext_probe.c` (text under a large zoom).

## Panels that stay black (25 Dec, after 1.1.3; patch 48)

**What the user saw.** The Properties panel black for good: in one picture only the strip above
its tabs, in two the whole panel, black with a second copy of the PCB tool bar at the top (its
left end, running off the panel's right edge) and a white strip along the bottom. Resizing the
main window cured it, and so did widening a panel that had been squeezed small. Often.

**Reading the picture.** The tool bar in the black area sat 558 px right of where a tool bar
centred in the document area would be, in a window where the panel's left edge was 558 px right
of the document area's. So these were the document area's pixels (what Wine holds under the
Direct3D view: black, old tool bar and tab-strip pixels that nothing keeps current), moved with
a window that went from the left edge of the container to its right-aligned dock. Not a kept
picture of patches 43 to 45: those are released after 1.5 s or 6 s at most, and they show a
place's own old pixels, not another place's.

**Two ways to get it**, both reproduced with `probes/panel_stale_probe.c` (a container with a
document page, a Direct3D view, a tool bar and a strip, and a panel whose child paints it
green; `env/panel_stale_test.sh` adds what is on screen):

1. *A paint cancelled by a pause.* `WM_SETREDRAW FALSE` validates the window and every window
   inside it (`RDW_ALLCHILDREN | RDW_VALIDATE` in `default_window_proc`). A panel that is shown
   on top of the document, paused, filled and resumed before its first `WM_PAINT`, and then
   moved to its dock, has nothing left to paint; the move copies its pixels, which were never
   its own (case `dock-after-pause`: 92 % black, 3 % tool bar, 4 % strip, for good). The same
   loss leaves a single child unpainted (`pending-child`), which fits the picture with only
   the header strip black.
2. *The driver's own black.* `clear_under_client_view` (patch 28) paints black where a Direct3D
   view went away, through a DC of the nearest visible window. A paused window is not
   `WS_VISIBLE`, so it is not clipped out, and the repaint request that follows does not reach
   it either (`paused-view-hidden`: 95 % black, for good, once the kept picture of patch 44 is
   released).

**Patch 48.** In win32u, pausing remembers (`WIN_PAINT_DROPPED`) that the window or a window
inside it still had something to paint, and resuming then invalidates the window with its
children. In winemac, the driver keeps a list of all paused child windows (up to 64; a style
change under a hidden parent is ShowWindow's doing and does not count) and takes them out of
the area it paints black.

Whether Windows also cancels the children's paints on a pause is not checked (Wine has no test
for it; a run of the probe on Windows would tell). If it does, the first fix is more forgiving
than Windows, at the cost of one repaint after a resume in the rare case that something was
due; a program that redraws after resuming, as most do, sees no difference.

**Checked.** All 15 probe cases green on screen and in the window's pixels with the patch;
with 1.1.3's modules the three cases above fail as described. Self-test 23 of 23 with its new
check ("panels keep no stale picture after a pause"). `glitch_test.sh panel` and `doc`
and `tab_flash_test.sh` show no black between pages, as before. **Not checked:** Altium itself.
What Altium does when a panel goes bad was not traced, so these may not be the only ways.

**A trap in the probe.** `CreateWindow` puts a new child window at the bottom of its siblings.
The first version's panel therefore sat under the document page, was validated without ever
painting, and every case passed. Delphi's VCL raises a new control; the probe now does too.

## A resized panel shows black, or another panel (25 Dec, after 1.1.3; patch 49)

**What the user saw**, with patch 48 installed: after the Properties panel was made wider or
narrower it showed the Components panel (the other tab of the same dock), cut off at an older,
narrower width, the rest blank. In the recording each resize gives Components, one correct
frame of Properties, then Components again, for good; a click on the canvas brings Properties
back, except for the header strip, where the Components filter bar stays.

**Where the panels are.** Read-only listing of the windows in the user's Altium
(`probes/panel_tree.c`): a `TXPExtPanel` holds one `TViewComponent` per tab, each with a
WinForms host and a WPF `HwndWrapper` inside. The page in front is visible, the other hidden,
below it in z-order and still at the width it had when it was last in front. Both are WPF, drawn
with Direct3D 9, so wined3d and OpenGL: a Mac view on top of the window.

**The cause.** wined3d takes a new device context for every swap chain; win32u makes an OpenGL
drawable for every device context that gets a pixel format; winemac made a Mac view for every
drawable and put it in front at once, empty. WPF makes a new swap chain each time its window
is resized. So after a resize the panel's window had a new, empty view in front (four views
for one window after two resizes), and what showed through it was whatever Wine last painted
into the window underneath: black from `clear_under_client_view`, or, since patch 48 keeps a
paused window out of that black, the picture a software-drawn page left there. WPF then draws
only what changed, some of it to the old swap chain, and the driver moved the views about on
each swap; whatever the outcome, the driver believed a view was shown while the screen showed
the window's own pixels. A click that changes the panel's content redraws that part only,
which is why the header stayed wrong.

**The model.** `probes/wpf/wpfpanels.cs` (run by `env/wpf_panels_test.sh`): two WPF panels in
ElementHosts as the two pages of a dock, green in front and red behind, 15 steps of switching,
resizing and pausing. It needs hardware drawing on in the test environment
(`HKCU\Software\Microsoft\Avalon.Graphics\DisableHWAcceleration=0` and
`OpenGLSurfaceMode=transparent` for the test program, as Altium's environment has); with it
off, as it was in `probe2` until this work, every step passes and proves nothing. Results
with 1.1.3 and with 1.1.3 + patch 48 alike:

- `resize-twice` (two resizes, no drawing in between): 86 % black, the rest grey; with the
  page behind drawn in software (`b-software`) 82 % red, the page behind at its old width,
  which is the user's picture.
- `resize-then-update` (resize, then change one element): 93 % black, or 93 % red.

**Patch 49**, in winemac, and in win32u for the third part:

1. *One view per window.* The OpenGL surfaces of a window share one Mac view
   (`macdrv_client_surface_create_shared`, a small table of window, view and user count). A
   new swap chain draws to the view that is already on screen, so nothing is put in front
   empty. Vulkan and Direct3D-on-Metal surfaces keep their own views.
2. *A paused window's view stays.* With one view, three steps that pause the dock around the
   resize began to fail: `WM_SETREDRAW FALSE` clears `WS_VISIBLE`, the driver hid the view,
   WPF drew its frames into the hidden view (lost), and the view came back empty on the
   resume, with nothing left for WPF to draw. Windows leaves a paused window's picture on
   screen. Now the view stays shown, with the clipping it had, while its window or a window
   above it is paused (`window_shown_or_paused`), for at most 6 s.
3. *A paused window that is hidden loses its view* (added after the first test in Altium,
   below). This part is in win32u as well.

A repaint request on every un-hide of an OpenGL view was tried first for the second problem
and is not in the patch: it passed only now and then, and is not needed with the view kept.

**Checked** (test build): all 15 steps of the model in three variants (default, page behind
created first, page behind in software), the paused steps three more times; the 15 cases of
`panel_stale_test.sh` on screen and in the window's pixels; `glitch_test.sh panel`,
`panel-early` and `doc`, `tab_flash_test.sh` (also `300 recreate`, and with
`panel_pause_probe`): no black between pages; `wpftest.exe auto 4` with `eh`, `hidden` and
`panels`: same picture and frame rate as before; self-test 23 of 23. How Altium's Components
page comes to be in the window's own pixels was not traced (the model gets there with
software drawing; Altium may get there another way), and a pause longer than 6 s followed by
a resume can still lose frames as before.

**First test in Altium: the resize was fixed, a tab switch was broken.** With parts 1 and 2
installed, Altium 26.12 was driven by messages posted to its dock splitter and tab strip
(`probes/drag_splitter.c`, `probes/click_at.c`; its window photographed by window number).
Resizing the Properties panel, the user's case, was right every time and stayed right. But
with Components in front, the dock widened, and then a click on the Properties tab, the
panel had the Properties title and window tree and still showed the Components picture, for
good; the next resize cured it. This was taken for a page that is paused
(`WM_SETREDRAW FALSE`) and then hidden, which the model has as `switch-paused-hide`. That
was a real fault of parts 1 and 2 and part 3 mends it, but it was not what Altium did: see
patch 51 below. Hiding a window without `WS_VISIBLE`
does nothing (`ShowWindow` returns early, `SetWindowPos` drops `SWP_HIDEWINDOW`), so the
driver heard of the pause and never of the hide, and part 2 kept the view of the page that
was gone on top of the page shown in its place. On Windows that costs nothing: a paused
window's picture is only pixels, and the next page paints over them. The released driver
and patch 48 pass this step, so it was patch 49's own regression.

Part 3: win32u remembers that `WS_VISIBLE` is clear because of a pause (`WIN_REDRAW_OFF`),
and when such a window is asked to hide it tells the driver (`pSetWindowStyle` with the
private offset `WINE_GWL_HIDE_PAUSED`, which no program can pass) and updates the window's
client surfaces; the driver drops the pause and the view goes the way any hidden window's
does. Nothing the program can see changes. The driver also no longer brings a paused
window's view in front of the window's other views on every update: what is shown over a
paused window covers it.

**Checked again**, model: all 24 steps (the 15 above and 9 tab-switch steps) in the default
variant and with the page behind created first; panels, flicker tests and self-test as
above. In Altium, with both modules installed: the failing sequence; Properties narrowed,
tab to Components and back; the panel squeezed to 350 px and expanded; Components squeezed
and expanded, then the tab switched; three quick drags; a switch to the Home page and back.
All right at once and unchanged 5 s later; nothing in Altium's log. (These passes were
luck. With the next build of the same code, Components in front, the dock narrowed and a
click on Properties failed three times of three.)

**Still failing, as in 1.1.3:** with the page behind drawn in software (`b-software`),
`switch-resized`, `switch-resized-hide-first` and `switch-style-hide` end with the software
page's picture where the hardware page should be. The released modules and patch 48 fail
the same three steps the same way. This was first put down as outside Altium's case, which
was wrong: Altium's Components panel is drawn in software. Patch 51, below.

**The tests no longer look at the screen.** While this was tested another program's window
was in front of the test windows, and region screenshots showed that instead.
`env/winid.swift` finds a Wine test window's window number for `screencapture -l`, and
`env/winrec.swift` records one window at 60 frames a second with ScreenCaptureKit;
`wpf_panels_test.sh`, `panel_stale_test.sh`, `glitch_test.sh` (not its `startup` mode) and
`tab_flash_test.sh` use them and fall back to the screen without a Swift compiler. Nothing
else on the desktop gets into a picture. The recorder does see a single black frame: with
`WINE_MAC_LINGER_MS=0 WINE_MAC_KEEP_PAUSED=0`, `tab_flash_test.sh` reports `BLACK:16ms`.

## A freeze at start-up, one run in ten (25 Dec; patch 50)

Test programs sometimes never got past their start: about five of sixty runs while patch 49
was written, with the released modules as well as with new ones, more often in runs right
after a module file had changed and with `NSZombieEnabled=YES` (one in five). The process
stayed, its windows stayed, nothing answered.

`sample` showed the main (Cocoa) thread in Wine's `segv_handler` below `PerformRequest`, and
two Wine threads waiting for the main thread. `lldb` on a stuck process
(`settings set target.preload-symbols false`, or the attach takes ten minutes) gave the
rest: the fault was in the block of `macdrv_set_view_hidden`, at `view->hideGeneration++`
with `view` nil; then `segv_handler` ran on a thread that is no Windows thread, called
`NtCurrentTeb()`, got NULL and faulted itself, for ever.

Where the nil comes from: win32u puts a client surface on its list the moment it is
allocated, and updates every surface of a top-level window whenever something in the window
moves. winemac gives the surface its view afterwards, and making a view waits for the main
thread. A window position change on another thread in between ran
`macdrv_client_surface_update` on a surface without a view; in a window without a client
view yet, NULL equals NULL, the surface passed for the window's current one, and its view
was told to hide. Upstream sends `setHidden:` to nil there, which does nothing. The hide
counter that patch 44 added for the lingering views is read straight from the object.

Patch 50: `macdrv_client_surface_update` leaves a surface without a view alone (the thread
creating it updates it as soon as the view exists), and the hide requests and the counter
on the Mac side take nil. 54 starts under the conditions that froze one in five, none
stuck. This is in every release since 1.1.0 and can freeze Altium the same way; whether the
"UI freezes" people reported are this was not established.

A view kept alive by its surface until the surface goes was tried first, on the guess that
an OpenGL context was being attached to a freed view, and taken out again: the freeze
remained with it, and `NSZombieEnabled` never reported a message to a freed object.

## Properties shows the Components list after a tab switch (26 Dec; patch 51)

With patches 49 and 50 installed, one sequence in Altium was still wrong three times of
three: Components in front, the dock made 300 px narrower, a click on the Properties tab.
The panel had the Properties title and still showed the Components list, for good; the next
resize cured it.

**What Altium does**, from a `+macdrv` trace of that switch. The Properties page
(`TViewComponent`) ends in a WPF `HwndWrapper` drawn on the GPU: an OpenGL view, three
client surfaces sharing it. The Components page (`TLazyLoadViewComponent`) ends in a
`HwndWrapper` with no client surface at all: it is drawn in software, into the window's own
pixels. At the switch Altium shows the new page at its old size
(`SetWindowPos(SWP_SHOWWINDOW)`), resizes it, and hides the old page with a plain
`SWP_HIDEWINDOW`. No `WM_SETREDRAW`. The driver reports the Properties view shown and fully
visible from then on, and the screen shows the window's own pixels. That is the model's
`b-software` variant, step `switch-resized`, which fails in 1.1.3 too.

**Not the cause** (each still fails): `WINE_MAC_HOLD_MS=0`, `WINE_MAC_LINGER_MS=0`,
`WINE_MAC_KEEP_PAUSED=0`. The Direct3D side is not it either: with `+d3d9,+d3d` the last
four presents are the same blit of the same texture to the drawable.

**The cause**, with a temporary log on the Mac side of the driver:

1. A view that was hidden gets a new surface when it is shown again (patch 35:
   `needsReattach`, then `clearDrawableLeavingSurfaceOnScreen` and the view set again).
   `-clearDrawable` ends with `wine_updateBackingSize:NULL`, which zeroes the context's
   surface size and switches `kCGLCESurfaceBackingSize` off, and
   `resetSurfaceIfBackingSizeChanged` then writes 0 × 0 to the view.
2. win32u flags every client surface of a top-level window as updated when anything in the
   window moves; here, when the old page is hidden. The next present passes
   `GL_FLUSH_UPDATED` to `macdrv_surface_flush`, which makes the context current again with
   the window's client size. `wine_updateBackingSize:` finds the size switched off, sets
   it, finds it different from the view's 0 × 0, and replaces the surface.
3. That flush runs inside `wglSwapBuffers`, after wined3d has drawn the frame to the back
   buffer. The swap then shows the new surface's empty buffer: see-through, so the window's
   own pixels show (the software page: red in the model, the Components list in Altium), or
   old memory (`switch-resized-hide-first`: neither colour).
4. The frame that was lost was WPF answering the driver's own "frames were lost" repaint
   (patch 35) by presenting its kept back buffer again. WPF has nothing more to draw, so
   the picture stays wrong until a resize or input makes it draw.

Leaving out the re-attach, or the repaint request, makes the three steps pass; both are
there for good reasons (a view that was hidden does not show its old surface), and without
the repaint the flag only waits for the next present. With two hardware pages on one
Direct3D device the context moves from view to view on every present and never takes the
re-attach path, which is why the all-hardware model passed and this looked like a case
Altium could not be in.

**Patch 51:** the re-attach puts the surface size back before it attaches the view
(`-reattachView`), so the next flush finds nothing changed and the frame stays. A real
change of size arriving inside a swap still replaces the surface after the frame was drawn,
as upstream does; the program then draws again at the new size.

**Checked.** Model: 24 of 24 steps in all three variants (`b-software` was 21 of 24, in
1.1.3 as well); `panel_stale_test.sh` all green; `glitch_test.sh` (`panel`, `panel-early`,
`doc`) and `tab_flash_test.sh` (default, `300 recreate`, `panel_pause_probe`) without black
between pages; self-test passes; 30 starts of the model, half with `NSZombieEnabled=YES`,
none stuck. In Altium 26.12 with the module installed, each result photographed at once
and 5 s later and the same both times: the failing sequence (Components in front, dock
300 px narrower, Properties) three times, once with an extra widen and narrow in between;
the same with the dock widened; Properties narrowed 400 px, tab to Components and back;
Components in front, dock widened 700 px, Properties; a switch to another PCB document and
back; three drags without a pause; Components squeezed by 900 px and expanded, then
Properties; Properties squeezed to about 420 px and expanded. All right. Altium's log has
only its usual lines.

Not covered: the panel while a drag is in progress (no recording of Altium's window was
made), panels other than Properties and Components, floating panels, and a second monitor.

## A panel left black and white after it is pinned (26 Dec; patch 52)

Reported with patches 48 to 51 installed, with a recording: unpinning the Properties panel
(the pin button in its header makes it an auto-hide panel that slides out from the window's
edge) flashed black for about 0.1 s, and pinning it again left the docked panel about 40 %
black, with a white strip, the slid-out panel's blue caption and a few fragments of the
panel, for 2.2 to 2.5 s, until the pointer moved over it. Reproduced in Altium 26.12 by
hovering the edge tab and clicking the pin with injected input (`probes/hover_click.c`; a
posted click does not open the slid-out panel): there the picture stayed wrong for more
than 10 s with the pointer still.

**What was on screen.** The window tree was right, and the `+macdrv` trace reported the
panel's view shown, unclipped and at the dock's place. `lldb` on the live process agreed
(view not hidden, right frame, right window). The black was the area the driver had cleared
under the slid-out panel's view (`clear_under_client_view`), the blue caption the slid-out
panel's header in the window's own pixels, the white the window's own pixels where the dock
had just been put: the OpenGL view over all of it was empty and see-through. One
`RedrawWindow(RDW_INVALIDATE | RDW_ALLCHILDREN)` on the WPF window put it right at once. So
again a frame had been lost and WPF had no reason to draw another.

**The cause.** When Altium pins the panel it builds the page again, WPF draws it, and
then the dock is moved from where the auto-hide strip had left it (off the window's right
edge) to its docked place: same size, new position. `macdrv_set_view_frame` reset the
view's surface size (`wine_setBackingSize:{0, 0}`) on every change of frame, moves
included. From there it is the path of patch 51: the next flush with `GL_FLUSH_UPDATED`
finds the context's size different from the view's 0 × 0 and replaces the surface. WPF had
drawn the whole panel before the move and afterwards presented only what changed, so the
new, empty surface got one fragment (the statistics block at the bottom of the panel).

**Patch 52**, three parts:

1. `macdrv_set_view_frame` resets the surface size only when the size changes. A view that
   only moves keeps its surface.
2. A net for the case patch 51 left open: a real change of size that reaches the driver in
   a flush after the frame was drawn. `resetSurfaceIfBackingSizeChanged` now notes that it
   replaced the surface; `macdrv_surface_flush` remembers when that happened in a
   `GL_FLUSH_UPDATED` that was not followed by `GL_FLUSH_PRESENT` (the pair that comes with
   making the context current, before anything is drawn), and `macdrv_surface_swap` then
   reports the frame lost, which has the window repainted as patch 35 does for a frame
   presented without a view. Not seen to fire in the Altium runs below.
3. `WINE_MAC_GL_LOG=1` writes a line to the log for each step in the life of an OpenGL view
   and its context on the Mac side: view shown, hidden, moved; context given a view, made
   to wait, given a new surface (with the sizes); frame presented, frame lost. The `+macdrv`
   channel only reports what the Wine side asked for, and twice now that was right while
   the screen was not.

**Checked.** Model: two new steps, `moved` (the dock pushed 300 px to the right and put
back, same size) and `moved-then-update` (the same, then a small change in the page). Old
driver: both fail, black 74 to 79 % with a hardware second panel, the second panel's red
71 to 72 % with a software one. New driver: both pass in both variants. The 24 older steps
pass in all three variants; `panel_stale_test.sh` all green; `glitch_test.sh` (`panel`,
`panel-early`, `doc`) and `tab_flash_test.sh` (default, `300 recreate`,
`panel_pause_probe`) without black between pages; self-test passes; 30 starts of the
model, half with `NSZombieEnabled=YES`, none stuck. In Altium 26.12: five unpin, slide-out
and pin cycles, the docked panel right every time; filmed at 60 frames a second, the pin
showed one white frame in one film and none in the other, and the unpin no black (the old
panel's right part stays for about a quarter of a second while the board view grows, then
the slid-out panel appears). With `WINE_MAC_GL_LOG` the pin reads: view moved from
x = 2275 to x = 1655.5, same size, and no new surface. Also right, photographed at once
and 5 s later: the dock 300 px narrower, the Components tab and back, the dock widened
again, squeezed by 900 px and expanded.

**Found on the way: Altium at 60 % of a core after a panel is squeezed.** After a pin
cycle, squeezing the dock by 900 px (the Properties panel about 520 px wide) took Altium
from about 15 % of a core to about 60 %, and it stayed there after the dock was widened
again. The driver of patches 48 to 51 did exactly the same. Cause and fix in the next
section (patch 53).

Not covered: panels other than Properties, floating panels, a second monitor, a panel
pinned while a drag is in progress.

## Altium at 60 % of a core after a panel is rebuilt (26 Dec; patch 53)

Seen in three sessions (two traced, one not; drivers with and without patch 52): after a
pin cycle of the Properties panel and a squeeze of the dock, Altium went from about 15 %
of a core to 60 to 70 % and stayed there. The log got about a hundred thousand lines
`wglSetPixelFormatWINE failed to set pixel format 33 on device context 0000000000000000`
(13 MB in an untraced run; other runs printed `FFFF888888000000` or `00006FFFA99EB790` as
the device context), then went quiet while the load stayed. Switching to another document
tab ended it.

**What it was doing.** With `+wgl` the wined3d command thread repeated, several thousand
times a second and without ever presenting: `wglGetPixelFormat` on a hidden 228 × 61
top-level window (answer 0), `wglSetPixelFormatWINE(33)` on it, a `SetWindowPos` on it,
`wglMakeContextCurrentARB` on it. That window is wined3d's "WineD3D fake window", the
spare window a device falls back to when it cannot use a swap chain's own window. The
thread was not stuck in a loop: it was WPF's ordinary drawing, with every single draw
moving the OpenGL context to the spare window again.

**The cause** is in `dlls/wined3d`, in two steps.

1. A wined3d OpenGL context keeps a pointer to the swap chain it last drew to
   (`context->swapchain`; the source has a FIXME to get rid of it), and
   `wined3d_context_gl_update_window` reads that swap chain's window and DC on every
   activation. Nothing clears the pointer when an additional swap chain is destroyed, so
   from then on the context reads freed memory. WPF has one device for all its windows
   and a swap chain per window, and destroys a swap chain whenever a panel is rebuilt or
   resized. While the freed block still holds the old values nothing happens; once the
   heap reuses it, the context sees "another window and DC" (the three device-context
   values above are whatever was in that memory), switches to it, fails, and falls back
   to the spare window. This is why it came and went from one session to the next.
2. The fallback does not last. On the spare window the context's DC is by definition
   not the swap chain's, so the next activation "updates" it back to the swap chain's
   DC, fails again and falls back again: a `GetPixelFormat`, a `SetPixelFormat`, a window
   position change and a `wglMakeCurrent` for every draw. It ends only when something
   draws to a live swap chain, which re-points the context (the tab switch). The same
   happens without any freed memory when the window of a device's own swap chain is
   destroyed while the device lives on.

Which state Altium is in depends on the start. In some starts WPF creates its Direct3D
devices at the Home page, on a window that lives as long as Altium. In others it creates
none until the first pin cycle, three minutes in, and then on the panel's new nested WPF
window (`CreateDeviceEx` with that window as focus window); until then all WPF panels are
drawn in software (no `wglSwapBuffers` for them at all). Why WPF sometimes starts without
a device was not found.

**Reproduced outside Altium** with `probes/d3d9_lost_window_probe.c`
(`env/d3d9_lost_window_test.sh`): a Direct3D 9Ex device, a frame on an additional swap
chain, then 2000 clears of a texture. Case `extra` releases that swap chain, destroys its
window and makes and drops another swap chain without drawing to it; case `devwin`
destroys the device's own window and draws once to the device's back buffer. Before the
fix both moved the context to the spare window once per draw (2397 and 2396 times) and
took 170 to 196 µs per draw against 13.5 µs with nothing destroyed.

**Patch 53**, two parts, both in wined3d:

1. `wined3d_swapchain_gl_cleanup` first runs a step on the command thread that clears
   `context->swapchain` in every context of the device that points at the swap chain
   being destroyed. The context then stays where it is until it next draws to a swap
   chain (`wined3d_context_gl_update_window` already returns early without one).
2. A context remembers the swap chain DC it could not use (`lost_dc`).
   `wined3d_context_gl_update_window` leaves a context on the spare window alone while
   the swap chain's window and DC are still the ones that failed; a new window or DC for
   the swap chain, or a draw to another swap chain, is tried as before.

`probes/dbgch.c` came out of this as well: it switches a Wine debug channel on and off in
a running program (name the channel in `WINEDEBUG`, for example `warn+d3d9`, so that it
has an entry in the table after the PEB; set it to `86` before the program first uses it
and then to `8f` and back as wanted). A full `+d3d9,+d3d` trace of an Altium start is too
slow to be useful; this gives one of a few seconds in the middle of a session.

**Checked.** `env/d3d9_lost_window_test.sh`: old wined3d fails cases `extra` and
`devwin` (2397 and 2396 moves to the spare window, 187 and 193 µs per draw); new wined3d
passes all three (0, 0 and 1 moves; 14 µs per draw for `none` and `extra`, 20 to 25 µs for
`devwin`, which stays on the spare window), right pixel in every case. The self-test runs
it and passes. With the new wined3d the panel model passes its 24 older steps in all three
variants and the two `moved` steps in the default and the software-panel variant;
`panel_stale_test.sh` all green; `glitch_test.sh` (`panel`,
`panel-early`, `doc`) and `tab_flash_test.sh` (default, `300 recreate`,
`panel_pause_probe`) exit 0; 30 starts of the model, half with `NSZombieEnabled=YES`,
none stuck. In Altium 26.12 from the test copy, two sessions with `warn+d3d,+wgl` (one
that created no Direct3D device until the first pin cycle, one that created them when the
board opened): three pin cycles, the dock squeezed by 900 px and expanded twice, narrowed
by 300 px, the Components tab and back, widened: no fallback to the spare window, no
`wglSetPixelFormatWINE failed`, no OpenGL calls at all while idle, the panel right in the
photograph. For comparison the old wined3d logged 8 fallbacks in one session of this kind
and 1 in another, without spinning.

The same test and four steps of the panel model (`switch`, `resize`, `moved`,
`moved-then-update`) also pass with the Wine of the installed app after the two
`wined3d.dll` files (64- and 32-bit) were put into it.

**Not shown.** The spin itself did not come back in any of the four old-wined3d sessions
in which it was tried again (it needs the freed block to be reused at the wrong moment), so
"gone in Altium" rests on the mechanism, the trace of the three sessions that spun and
the test, not on a before-and-after in Altium.

**Open, found on the way.** (1) After a pin cycle and a squeeze of the dock Altium's
idle load goes from about 16 % of a core to 25 to 30 % and stays there, also on the Home
page. Old and new wined3d alike; nothing is drawn through Direct3D or OpenGL meanwhile
(no `+d3d9`, `+d3d` or `+wgl` line in 3 s), and about half of it is one thread, most
likely Altium's UI thread. Not looked into. (2) Why WPF sometimes creates no Direct3D
device at the start (its panels are then drawn in software until something makes one).
The start's `+d3d9` trace of such a session only has the adapter questions
(`GetAdapterCount`, `GetAdapterMonitor`, `GetAdapterLUID`, `GetAdapterDisplayModeEx`,
`GetAdapterIdentifier`, `CheckDeviceType`, `GetDeviceCaps` for both displays) and no
`CreateDeviceEx`. (3) One start in this series hung before the main window appeared,
with threads waiting on the loader lock (`RtlpWaitForCriticalSection ... loader_section
... blocked by 06e0`); old wined3d, traced. Not seen again in five more starts.

A trap for whoever drives Altium with `probes/drag_splitter.c`: when the panel is
unpinned the dock's splitter is hidden but still takes the drag, and widens the strip
that holds the edge tabs (56 px) into an empty band. Check that the splitter is visible
first; dragging it back by the same amount puts the strip right.

## Altium Launcher updates itself (26 Dec; after 1.1.4)

Until 1.1.4 an update meant downloading the disk image and replacing the app by hand (and
"Open Anyway" in Privacy & Security again, because a browser download is quarantined).
`packaging/setup/Updates.swift` now does it: **Check for Updates…** (and the quiet check
once a day when the window opens) offers **Install Update** with the release notes'
bullets.

What it does, in order: asks the engine whether Altium is open and stops if it is (the
update replaces the Wine Altium runs on); downloads `Altium-Launcher-<version>.dmg` from
the release; checks its signature (below) and compares its SHA-256 with the `digest`
GitHub's API lists for that file;
mounts the image at a random point under `/Volumes`; checks that the app in it has this
app's bundle identifier, the offered version and a macOS requirement this Mac meets;
copies it next to the installed app (`.Altium Launcher update.app`); checks the copy's
code signature; asks the engine once more, runs `engine.sh stop`, swaps the copy in with
`replaceItemAt` and opens it once the old process has gone. A failure anywhere leaves the
installed app as it was. The image is only taken from
`https://github.com/Ali3fx/altium-launcher/releases/download/`.

Where the app cannot replace itself (opened from the disk image or from the read-only
copy macOS runs a fresh download from, or in a folder it cannot write to), or the release
has no image with a digest, the offer opens the release page as before.

`AltiumLauncher --update [--no-relaunch]` does the same without asking.

**The update key.** The app is signed ad hoc, so there is no developer identity to
compare, as Recall (AsherJN/recall, the model for this) does with its Developer ID team
and notarisation. GitHub's checksum comes from the same release as the image: it catches
a damaged download, not a release put up by someone who got into the GitHub account. So
releases are signed with a key of our own, as Sparkle does: Ed25519, the public half in
`Updates.swift` (`updateKey`), the private half in the login Keychain of the Mac that
makes the releases (item "Altium Launcher update key"; `packaging/update_key.sh create |
public | sign | verify`, arithmetic in `update_key.swift`). The signature is over the
image's SHA-256 written as 64 hex digits and is published as
`Altium-Launcher-<version>.dmg.sig`; `publish_release.sh` checks before the build that
the Keychain's key is the one in the app, signs the image and verifies the signature.
The app installs a release itself only with a valid signature; GitHub's checksum is
checked too when the API lists one. A release without a signature gets the old offer
(open the release page). If the key is ever lost, a new one goes into the app and people
download that one release by hand.

**Checked.** `env/update_test.sh` (in the self-test): a throwaway copy of the set-up
program updates itself from a stand-in release served on this Mac. Wrong checksum
refused, a release without a signature not installed, one signed with another key
refused, another app in the image refused, no update while Altium is open, a good update
swaps the app and opens it (the stand-in writes a marker), nothing left behind. The test
signs with a key made for the run, which the copy is told to use
(`ALTIUM_LAUNCHER_UPDATE_KEY`, honoured only under a test feed); the same seven cases
also pass with releases signed from the Keychain and the app checking with its built-in
key. By hand:
a full-size update in a test folder (the replaced app identical to the image's, its Wine
runs the Direct3D 9 test), the windowed path with the offer and the progress window
photographed, and a throwaway 1.0.0 copy that updated itself from the real 1.1.4 release
on GitHub in 20 s and ended identical to the installed 1.1.4.

**Found on the way.** With a sheet up (Settings, About) AppKit ignores
`NSApp.terminate`, so the app swapped itself and then stayed open with the helper waiting
for it to go; it now exits outright after the swap. And `CFFIXED_USER_HOME` does not move
an app's preferences: a test copy with the real bundle identifier wrote `lastUpdateCheck`
into the installed app's preferences. Test copies have their own identifier since.

**Not done.** People who only open the Altium Designer app never see the launcher's
window, so they are not told about updates. The 1.1.x apps have no updater: getting to
the first version with it is one more manual download.

## Altium "Not Responding" while it opens many documents (27 Dec; patch 54)

Seen on 1.2.0: the user opened the Kame_MB sample (35 sheets) and four boards one after
the other; at the 28th sheet Altium stopped for good. 0 % CPU, 305 threads, 6 GB, 33
Direct3D 11 devices and 27 swap chains made, no error in the log, 48 GB Mac with 85 %
memory free. Not a limit: a deadlock.

`sample <pid>` (read-only; it does resolve `ntdll.so` and `winemac.so` under Rosetta)
showed two threads that were not simply waiting:

- Altium's main thread in `NtCreateUserProcess` › `spawn_process`, inside `fork()`. No
  child process existed.
- a .NET collector thread in `NtFlushProcessWriteBuffers` ›
  `thread_get_register_pointer_values` › `thread_get_state`. Wine's Mac version of this
  call (taken from CoreCLR) asks the kernel for the registers of every thread to force
  each through a memory barrier.

Both ended in "Rosetta Runtime Routines". The Cocoa main thread was idle. Stock code on
both sides; none of our patches.

**Reproduced** with `probes/fork_flush_probe.c`: some threads call
`FlushProcessWriteBuffers` in a loop, some start a process and wait for it, 40 only sleep.
On the unpatched build it froze inside the first second, three runs out of three, and the
whole process with it: the probe's own watchdog thread never printed a line.

What the probe showed on the way, each a build and a round of runs:

1. One mutex around the fork and around the walk fixes the plain race, but needs
   `PTHREAD_MUTEX_POLICY_FAIRSHARE_NP`: with the default policy a thread that flushes in a
   loop takes the lock again and again and process starts drop from 824 to 26 in 30 s.
2. Wine suspends a thread wherever it is, Unix side included (`usr1_handler` ›
   `wait_suspend`). A collector suspends threads and then flushes. A thread suspended in
   the middle of a fork kept the mutex and the flush waited for good.
3. With signals blocked while the mutex is held it still froze: one thread suspended
   inside `malloc()` holds the zone lock, a second one's `fork()` waits for that lock in
   `libSystem_atfork_prepare` with the mutex held, and the collector that would resume
   the first waits for the mutex. So no lock may be held across `fork()`.
4. Letting the flush skip only the thread that is forking does not help. The clash is
   between a walk and any fork.
5. Two walks at once from two threads freeze by themselves, with no fork at all (seen
   once the forks only waited for the walks: both flushing threads sat in
   `thread_get_state`).

**Patch 54** (`dlls/ntdll/unix/process.c`, `virtual.c`):

- Walks take turns under `flush_mutex` (fair-share), with signals blocked for the walk.
- A fork and a walk take turns through two counters, Dekker's way. `fork_process()` raises
  `fork_count`, waits until `flush_count` is zero, forks, lowers it. The flush raises
  `flush_count` and looks at `fork_count`; if a fork is on it steps back and tries again
  for at most 20 ms, then returns without walking. The fork goes first and nothing is
  held across it, so the cycle of point 3 cannot form.
- Returning without the walk is sound: the call exists to make writes from before it
  visible to all threads, and 20 ms have done that. Until Wine 10 the call did nothing
  at all on a Mac.
- Signals stay unblocked across the fork on purpose: a thread that waits in `fork()` for
  a lock must still be able to answer a suspend request.

Checked (`env/fork_flush_test.sh`, in the self-test): with a collector thread, without
one, and with 4 flushing, 6 starting and 300 idle threads: all three run to the end.
Four minutes of the default case: 5,317 processes started against 505,036 flushes.
Process starts alone cost the same as before (824 against 824 in 30 s).

Not fixed, and in stock Wine too: a thread suspended inside `fork()` (the signal arrives
as the call returns) holds the malloc locks until it is resumed, and a flush in that
time costs its 20 ms. Two collector-like threads that keep all starting threads suspended
most of the time starve them (69 starts in 30 s); nothing real does that.
`dlls/localspl/cups.c` and `dlls/netapi32/unixlib.c` still call `fork()` directly
(printing through a pipe command, changing an SMB password).

Not confirmed in Altium itself: the freeze needed a process start to land inside a
collection, and cannot be made to order there.

### The panel test's seven "failures" on 27 Dec

`env/wpf_panels_test.sh` run without arguments failed seven `switch-*` steps with
"green=73% white=3% magenta=23%", the same with and without patch 54. Not a fault in the
driver: those steps need 1.8 s for their own sequence (Components in front, dock made
narrower, Properties back), the probe judges after its `settle` time, 1.5 s by default,
and so wrote down the state before the last move while the picture was taken after it.
The picture was right (Properties, green, 380 wide); the width it was measured against
was not. The script now passes `settle 5000` unless it is given one, and all 26 steps
pass in both modes with two external displays connected.

## Constraint Manager: NullReferenceException without Segoe UI (28 Dec)

Seen with Altium 26.11.1 on macOS 26.7.3: opening the Constraint Manager shows "Exception has
been thrown by the target of an invocation", with a `NullReferenceException` inside.

*Found with* the .NET runtime's own event recording, switched on in `launch.env`:

    DOTNET_EnableEventPipe=1
    DOTNET_EventPipeOutputStreaming=1
    DOTNET_EventPipeConfig=Microsoft-Windows-DotNETRuntime:0x8038:5
    DOTNET_EventPipeOutputPath=C:\trace_{pid}.nettrace

It writes every managed exception with its stack. Without the streaming line the file stayed
empty here when Altium was closed. The exception came from a control created from XAML, 12 ms
after `WriteableBitmapEx.Wpf.dll` was loaded.

*Cause.* That control is `FastWpfGrid.FastGridControl`. Its constructor sets the font size and
measures its default font, "Segoe UI". The font is not on a Mac, so WPF has no `GlyphTypeface`
for it, and `GlyphFont.TextHeight` uses the null.

*Fix.* `apply_settings` sets `HKCU\Software\Wine\Fonts\Replacements`, "Segoe UI" = "Arial";
`CONFIG_VERSION` is 3, so existing environments get it at the next start. DirectWrite ignores a
replacement for a family that is installed (checked with Tahoma = Arial: Tahoma stayed Tahoma),
so a real Segoe UI is still used.

*Checked* with Altium's own `FastWpfGrid.dll` in a small WPF program on Altium's .NET 8.0.15: the
constructor throws at `GlyphFont.get_TextHeight` without the replacement, and completes and
measures text with it. `probes/ui_font_probe.c` (in the self-test) checks the font lookup alone.
In Altium 26.11.1 the Constraint Manager opens with the setting in place.

*Checked again* (28 Dec) in Altium 26.12.2 (.NET 10.0.10) with a copy of the Bluetooth Sentinel
example: Design > Migrate Project to Constraint Manager Flow ends in the exception without the
setting; with it the Clearances, Physical, Electrical and All Rules views open and draw.
A Segoe UI that is installed wins over Arial in DirectWrite only if it is listed in
`HKLM\Software\Microsoft\Windows NT\CurrentVersion\Fonts`; a file merely copied to
`C:\windows\Fonts` is seen by GDI alone.

## Wine crashed at address 0 on macOS 15 and 26 (28 Dec, issue 1)

Releases up to 1.2.1 were built with the macOS 27 SDK for macOS 15. That SDK declares `pipe2()`,
so configure set `HAVE_PIPE2`; older systems do not have the function, the weak import is null
there, and `server_pipe` in ntdll called it at every start. `build_wine.sh` now sets
`ac_cv_func_pipe2=no`; Wine then uses `pipe()` and `fcntl()`. It was the only such import in
the app; the self-test looks for new ones. (`__ulock_wait2` is weak on purpose, in msync.c.)

The failed attempt left a `system.reg`, so the next one skipped creating the environment.
`prefix_state` now also wants `kernel32.dll` in `system32`.


## Every hooked message cost six requests to the server (29 Dec night; patch 58)

**In short.** Calling a window hook took three round trips to the Wine server, and a
program that keeps `WH_CALLWNDPROC`, `WH_CALLWNDPROCRET` and `WH_GETMESSAGE` hooks (Delphi
and .NET toolkits do; Altium does) paid them for every message. A `SendMessage` inside
one thread: 0.1 us without hooks, 57 us with one hook of each kind. Patch 58 has the
thread keep its hook chains: 0.6 us. Found with `sample` during a pin and unpin in Altium
(section below): over half of the busy time of an unpin was in these requests.

**In Altium** (the user's, their go-ahead; the 35 rebuilt files installed, start with
`WINE_WINPOS_LOG=1`, same clicks and `tree_watch` as for patch 57):

| window tree changing for | 29 Dec afternoon | patch 57 | patches 57 + 58 |
|---|---|---|---|
| unpin, warm | about 340 ms | 279, 289 ms | 212, 218 ms |
| pin, warm | about 470 ms | 368, 372 ms | 279, 292 ms |
| first unpin of a session | | about 950 ms | about 800 ms |
| first pin | | 769 ms | 592 ms |

(The afternoon column is another session and panel width.) A `sample` around an unpin and
a pin shows no hook requests any more; what is left of the main thread's busy time is
Windows code (Altium, .NET, Wine's PE side: about two thirds) and GDI drawing (about
15 % of an unpin). The log had no protocol or hook errors.

**How it was.** win32u `call_message_hooks`: `start_hook_chain` (first hook, and the
server counts the chain as in use so that a hook removed meanwhile is only marked),
the hook procedure's `CallNextHookEx` > `get_hook_info` with `get_next` (usual answer:
none), then `finish_hook_chain`. Only `is_hooked()` was answered from shared memory
(`hooks_count` of the queue).

**Patch 58** (`0058-win32u-server-keep-hook-chains-in-the-thread-that-calls-them.patch`).
- Server: `queue_shm_t` gets `hooks_serial[NB_HOOKS]`, raised in `add_queue_hook_count`,
  through which every hook that starts or stops running in a thread passes (its own, one
  set for it by another thread, global ones, a change of desktop). The shared data grew,
  so `make_requests` raised the protocol version (1809 to 1810): an old server and a new
  client refuse each other instead of misreading it.
- win32u/hook.c: per thread (`user_thread_info.hook_data`, freed in `thread_detach`) one
  `struct hook_chain` per hook kind: the hooks in calling order, read with the same three
  requests, and the serial at that time. `call_message_hooks` uses it while the serial is
  unchanged. `call_chain_hook` notes chain and place for the duration of the call (and
  holds a reference); `NtUserCallNextHookEx` takes the next entry if the hook being called
  (`thread_info->hook`) is the one noted. If the serial changed since the chain was read
  it first asks the server about each following entry (`get_hook_info`, same procedure
  still set), so a hook that removes itself or a later one behaves as before.
- Not kept: `WH_KEYBOARD_LL`, `WH_MOUSE_LL` (run in their owner's thread) and
  `WH_WINEVENT` (own path). `WINE_NO_HOOK_CACHE=1`: everything as before.
- What changes in behaviour: the server no longer knows a chain is being called, so a
  hook removed during a call is freed at once instead of at the end of the call. The
  thread does not go back to the server's object, so nothing reads it.

**Tests.** `probes/hook_test.c`: 31 cases (order, a hook that stops the chain, removes
itself, removes the next, sets a new one, sends a message from inside, passes the call on
twice, CallNextHookEx outside a hook, result hook, two WH_GETMESSAGE hooks rewriting a
posted message, WH_CBT seeing and refusing a window, a one-shot WH_CBT hook, ANSI and
Unicode hooks, a hook set and removed for us by another thread, 200 threads with hooks
that come and go): identical output with `WINE_NO_HOOK_CACHE=1`, "HOOKS OK". Both it and
`probes/hook_bench.c` are in `selftest.sh` now. All panel and picture tests and
`selftest.sh --windows` pass on the build. Not covered: a global hook set by another
process (needs a hook DLL), keyboard and mouse hooks with real input.

## Window operations cost more with every Direct3D view in the window (29 Dec night; patch 57)

**In short.** After every window operation (move, size, show, hide, restack, reparent)
win32u had the driver look again at every OpenGL/Direct3D surface of the top-level window
(`update_client_surfaces`), a dozen server calls a surface. Altium rebuilds a dock with
hundreds of operations on plain windows, in a window with about nine such views. Patch 57
looks only at the surfaces the operation can concern. In Altium this is worth about 40 to
50 ms of a pin or unpin (below): a gain, not the answer.

**Measured** with `probes/winpos_bench.c` (60 plain children, N views six windows deep
with a swap chain each on one Direct3D 9Ex device; microseconds per operation on a plain
child):

| views | move | size | show/hide | reparent |
|---|---|---|---|---|
| 0 | 180 | 975 | 265 | 450 |
| 8, before | 422 | 1226 | 501 | 1129 |
| 8, patch 57 | 220 | 1018 | 308 | 563 |
| 24, before | 930 | 1737 | 993 | 2620 |
| 24, patch 57 | 350 | 1160 | 445 | 950 |

**Patch 57** (`0057-win32u-update-only-the-client-surfaces-a-window-change-concerns.patch`,
win32u/window.c). `apply_window_pos` passes what changed (`struct window_change`: the
window, its old and new rectangle on screen; both empty if it was and stays hidden) and
`window_change_concerns` keeps a surface when its window is the changed one or inside it,
or when its rectangle meets the old or the new one. Everything else is as before: a change
of the top-level window itself, a parent with `WS_EX_LAYOUTRTL` and `hide_paused_window`
look at all surfaces. What is left per surface is the test itself (about 7 us).
`WINE_UPDATE_ALL_CLIENT_SURFACES=1` brings the old behaviour back, for comparing.
`WINE_WINPOS_LOG=1` prints one line per burst of window operations (ended by 300 ms
without one): count, first to last, time inside them, time on client surfaces, surfaces
looked at and left out. No names or text in it.

**Tests.** `env/view_clip_test.sh` (new, `probes/view_clip_probe.c`): a view drawn once
with a sibling panel shown, hidden, slid, grown, restacked and moved while hidden over it,
an ancestor hidden, moved and reparented: 17 of 17 pictures right, the same as with
`WINE_UPDATE_ALL_CLIENT_SURFACES=1`. `dead_view_test.sh` 9 of 9, `panel_stale_test.sh`,
`wpf_panels_test.sh`, `d3d9_lost_window_test.sh`, `glitch_test.sh`, `tab_flash_test.sh`
(eight runs; one more showed BLACK for the last second, which is the recorder outliving
the probe's window: it starts exactly when the probe exits), `selftest.sh --windows` all
passed.

**In Altium** (the user's, their go-ahead; patch 57 installed, start with
`WINE_WINPOS_LOG=1`, sample board then sample schematic, clicks posted, `tree_watch`):
- A warm unpin is one burst of 350 to 440 window operations; the window tree changes for
  280 to 290 ms (about 340 ms earlier the same day, other panel width). A pin: 370 ms
  (about 470 before). The first unpin of a session takes about 950 ms.
- The operations themselves take 46 to 72 ms of a burst, 14 to 17 ms of that on client
  surfaces: 440 to 640 looked at, 750 to 1830 left out, about 27 us each, so the patch
  saves 20 to 50 ms a burst. Window operations are not where the time goes.
- `sample <pid> 4 1` (read-only; about 120 samples a second with Altium's 116 threads;
  only frames in Wine's Unix libraries have names, callers above them repeat) around a
  click, main Windows thread, against 4 s idle:
  - unpin and the slide that follows: of about 175 busy samples more than idle, 100 are
    round trips to the Wine server for window hooks (`NtUserCallNextHookEx`, and
    `call_message_hooks` under `call_window_proc`), 48 Windows code, 25 file lookups
    (`NtQueryAttributesFile`, `NtOpenFile`).
  - pin (344 samples, all busy): 163 Windows code, 47 hook round trips, 31 in
    `macdrv_window_hold_area` waiting for the Mac main thread (our patch 48), 24 GDI,
    22 `NtUserSetWindowPos`, 8 `NtUserGetDCEx`.
  - idle, for the record: per 4 s, 31 samples in `macdrv_get_cursor_position` (waits for
    the Mac main thread) and 26 in `WindowFromPoint`: Altium polls the pointer.
- Next leads, not done: (1) hooks. Altium (or its toolkits) has `WH_CALLWNDPROC` style
  hooks, and Wine asks the server three times per hook call (`start_hook_chain`,
  `get_hook_info` in CallNextHookEx, `finish_hook_chain`), for every message sent.
  (2) `macdrv_window_hold_area` runs on the Mac main thread synchronously.
- The ancestry test first used `is_child()`, which stops at a window without WS_CHILD;
  replaced by a plain walk up the parents before any fault was seen from it.

## The same panel with a board opened first, and pinning (29 Dec evening; a stale OpenGL view, patch 56)

**In short.** Patch 55 only caught the Properties page when WPF's Direct3D device was
destroyed. With a board opened before the schematic the device lives on for the board's
panel, no context is destroyed, and the schematic's panel stayed on its one early frame,
now stretched to the panel's size. Patch 56 also treats as dead a view whose window was
resized and that got no frame at the new size within a second. Found while looking at the
pin and unpin glitches, which are otherwise mostly Altium's own steps (below).

**How it was found.** A start with `WINE_MAC_GL_LOG=1` and `WINE_MAC_HOLD_LOG=1`, the
sample board opened first, then the sample schematic; pin, unpin and the hover slide of the
unpinned panel driven with `click_at.exe` and `hover_click.exe`, pictures of the window at
about 7 a second, and `probes/tree_watch.c` (new, read-only: prints the changes of the
main window's child tree with times).
- The schematic panel's view got one frame at 696x1740 from the board panel's context,
  was shown, moved to 1308x2067, and the context went back to the board's view for good.
  No context was destroyed, so the view never counted as dead.
- On screen the panel was that frame stretched (docked) or squeezed (574 wide in the
  flyout), with the look of the moment it was drawn. Altium's own copy of the panel, the
  bitmap it slides out of the window edge, showed the right picture: the window's pixels
  were right all along, behind the view.
- `probes/d3d9_dead_view_probe.c` case `shared` is this: a device kept by another window,
  the panel's frame while it is on screen at 300x100, the panel made 400x400, its swap
  chain alone released, GDI paints. Old driver: red (the stretched frame). The first
  version of the case made the panel while hidden, as `resized` does, and passed with the
  old driver: a frame for a hidden window never gets its view shown.

**Patch 56** (`0056-winemac-hide-an-opengl-view-not-redrawn-after-a-resize.patch`,
window.c, cocoa_window.m, macdrv_cocoa.h). The shared view table also holds the size of
the window when the view was last presented to (`drawn_size`) and when the window got
another size (`resized`). `STALE_VIEW_MS` (1000) later, on the Mac main thread
(`macdrv_view_check_stale_later`), a view still waiting for a frame while on screen is
`stale` (`macdrv_view_is_stale`): from then on `macdrv_lingering_flush` looks at it as at
a dead view, and the timer itself looks once at the window's pixels under the view (a page
that does not change is not painted again) and hides the view when under 70 % of them are
black. A frame at any time clears all of it and brings the view back, as for a dead view.
The wait starts over when a hidden view is shown. Why a second and no test of "the
context draws another window": that test only becomes true when the other window is drawn
again, which for a hidden board panel can be never.
The cost if the guess is wrong: a program that is only busy for over a second after a
resize gets the window's own pixels instead of the stretched old frame until its next
frame. Both are wrong pictures; the frame puts it right.

**Tests (new driver in `$B/app`).** `env/dead_view_test.sh`: 9 of 9 (`shared` green; new
cases `late`, a frame after the view was hidden as stale, blue; `redrawn`, a window drawn
again at its new size keeps its frame, blue; `alive` still red). `panel_stale_test.sh` 15
of 15, `wpf_panels_test.sh` 26 of 26, `d3d9_lost_window_test.sh` OK, `glitch_test.sh` and
`tab_flash_test.sh` no black or foreign frame, `selftest.sh --windows` all checks passed.
Not checked in Altium yet.

**Pin and unpin, what the pictures and the tree showed** (sample board and schematic).
- Unpin takes Altium about 340 to 600 ms of window work: the WPF host leaves the dock and
  comes back in a new `TViewComponent` inside a `TPopupPanel` (the flyout), the dock
  control shrinks to the 56 px strip of side tabs, the document view is resized three
  times, and the document's tab bar is paused (`WM_SETREDRAW`) and resumed three times.
  On screen: the old dock's title and bottom strips stay for 0.25 to 0.4 s, the flyout's
  content shows before its title bar.
- Pin takes about 450 ms: the flyout is hidden at once, the dock is built 56 px wide at
  the window edge and widened about 290 ms later. On screen: no panel for about 0.3 s.
- The kept pictures (patches 45, 48) live longer than the layout they were taken of: the
  dock control's (paused at the start) ended 413 to 1069 ms after it began, "drawn, never
  still", although the dock had shrunk to 56 px by then; the tab bar's ended 240 to 390 ms
  after its start. They show the same pixels as the window surface under them until the
  new owners paint, so letting them go earlier gains little by itself. Not changed.
- The slide of an unpinned panel is Altium's bitmap (`TPopupBitmapPanel`) moved in about
  20 steps of 30 px. Sliding in, the bitmap has the title bar and an empty body: Altium
  copies the panel from its window before the content is drawn. For a panel WPF draws
  with Direct3D the copy cannot have the content at all (GDI cannot read an OpenGL view).
- A posted click on a side tab does nothing; `hover_click.exe` (injected input) opens the
  flyout only if the pointer comes from outside the tab, and a real click opens it always.
- Ideas not tried: one kept picture of the whole window for the length of a dock rebuild;
  letting a paused window's picture go when the window is resized to under half of it.

## The Properties panel freezes or stays black since 1.2.2 (29 Dec, after 1.2.3; a dead OpenGL view, patch 55)

**In short.** WPF gives the Properties page one Direct3D frame, releases its device and
draws the page in software from then on. Our Mac driver kept the OpenGL view with that one
frame in front of the page. Patch 55 hides such a view once GDI draws over it. The fault is
the driver's and older than 1.2.2; the Segoe UI stand-in of 1.2.2 only makes WPF produce
that hardware frame for this panel. With the patched `winemac.so` in the user's 1.2.3 app
and "Segoe UI" = "Microsoft Sans Serif" the panel follows the selection (the user, 29 Dec
about 18:10, one session). What follows is the way there, in the order it was found; the
font reading at the start is superseded.

**Reported** with 1.2.3 (environment at config 3, Altium 26.12.2, two 4608 × 2592 displays): the
Properties panel shows an old picture in its top-left part, black to the right and below, and
does not follow the selection; pinned or unpinned alike. Also once, at exit: "Access violation
... in module 'WorkspaceManager.DLL'. Read of address 0" (not looked into; one occurrence).

**What was on screen**, read-only in the running Altium (`probes/panel_tree.c`, the new
`probes/dpi_probe.c`, a picture of the window by number): the WPF window of the Properties
page was 1000 × 2049 and visible; the picture in it was 696 × 1741, drawn at the normal 2×
scale, the rest black. An earlier screenshot of the same fault had 620 × 1741 in an 885 × 2049
panel. So the page is stuck on a frame from early in the session (an earlier size), and no
later frame reaches the screen. Display scaling is not involved: system, monitor (effective,
angular, raw) and window values are all 192. The drawing modules of 1.2.3 are those of 1.2.1
(same patches); a 3 s `sample` showed Altium's two wined3d command threads idle, not hung.

**First reading (superseded, see "In short"): the stand-in, by one A/B.** The only setting 1.2.2 added is
`HKCU\Software\Wine\Fonts\Replacements`, "Segoe UI" = "Arial" (pull request 2, for the
Constraint Manager, section above). With the value deleted and Altium started again the
panel followed the selection (the user's report). Not repeated, and not tried again with
Arial put back.

**Why is not known.** Tried outside Altium, all without the fault:
- .NET Framework 4.8 Windows Forms with an `ElementHost` whose font is Segoe UI (the host
  hands its font family to WPF): with Arial the WPF text uses Arial.ttf and Arial Bold.ttf,
  layout and resize go on, no exception.
- .NET 10 WPF (`probes/wpf/fontnet.cs`: Segoe UI, Semibold, Light and Symbol text that changes
  every 0.7 s, one resize): without a stand-in WPF has no glyph typeface for Segoe UI and
  falls back; with Arial or Microsoft Sans Serif it has one; layout and frames go on in all
  three. This ran with software drawing only (tier 0); the GPU run did not come about (the
  test window was not found for the picture, and the stand-in was not picked up while an
  earlier instance was still alive).
- Font measurements do not explain it either: plain GDI already gave Arial for Segoe UI
  without the stand-in; GDI+ gave Microsoft Sans Serif and now gives Arial (9 pt at 192 dpi:
  14 × 29 against 14 × 27).

**Microsoft Sans Serif: one good session, one black one.** With "Segoe UI" =
"Microsoft Sans Serif" in the user's environment and Altium started again, the Properties
panel followed the selection and the Constraint Manager opened (the user's report, one
session, 16:28). In the working tree `apply_settings` writes that and `CONFIG_VERSION` is
4; **not committed, and not to be released on this evidence**:

A wider check at 16:43, same value, Altium started by `open -a "Altium Designer.app"` with
a sample schematic (it also reopened the last workspace), two displays: the Properties
panel of a schematic was **black over its whole WPF area** (1000x2047; the 25 px WinForms
strip under it read "Nothing selected") from the start. It stayed black after a switch to
the board and back and after `redraw_window.exe` on the WPF window. On the board the
panel, another WPF window (1000x2073), was drawn completely. The Mac side had the view for
the schematic's panel in place: not hidden, the right frame (500x1023.5 points), an OpenGL
layer. So the pictures do not reach a view that is there, with this font too. Whether this
is the frozen early picture again (frozen before anything was drawn) or the older black
panel is not known.

Tally: Arial frozen in 2 sessions of 2; no stand-in fine in 1 of 1; Microsoft Sans Serif
fine in 1, black in 1. That does not show the font to be the cause; it may only move the
timing. `GL_INVALID_FRAMEBUFFER_OPERATION from glClear` (context_gl.c, the clear of a new
drawable) is in 8 of the 10 session logs since 28 Dec, the good 16:03 session among them
(3 times), so it does not tell good from bad either.

*Checked for the source change itself:* a throwaway environment made by the 1.2.3 engine
(config 3, Arial) reads "unconfigured" to the changed engine; `prefix` leaves it at config
4 with the new value and the scaling as it was; `ui_font_probe.exe` finds Segoe UI; the
self-test with `--windows` on an app rebuilt from the tree passes (33 checks). `$B/app` is
that rebuilt app now, not the released 1.2.3 (engine.sh and common.sh differ).

**Logged start (16:54, `WINE_MAC_GL_LOG=1` through `launch.env` in the data folder,
removed again after the start; same stand-in; one display, 1728 points wide).** Black
again on the sample schematic, so three starts by `open -a` with a file are black in three.
All the driver has to say about the panel's view and its context, in order:

    context C: from view 0x0 to view V
    view V: context C waits, the view is not on screen
    err:d3d: GL_INVALID_FRAMEBUFFER_OPERATION from glClear      (no drawable yet; harmless)
    context C: view V can be drawn to now
    context C: new surface for view V, size 696x1740, was 0x0
    context C: frame for view V
    view V shown
    view V moved from {{1222.5, 49.5}, {348, 870}} to {{1222.5, 49.5}, {500, 863.5}}

and then nothing for C, ever. 696x1740 is the size of the picture the user's frozen panel
showed, so black and "frozen early picture" are one fault: **the panel gets exactly one
Direct3D frame, at its first size, and none after its first resize.** The first frame is
black when it comes before the page has content.

In the same session, read from the log only (the screen had locked, no pictures): the
Components tab gives `view V hidden` and no view or context for the Components page at
all; back to Properties gives `view V shown`; the dock 200 px wider and back gives four
`moved` lines; a selection on the sheet gives nothing. Not one `frame`, `new surface` or
`from view` line. `macdrv_flush_opengl_context` logs every flush and
`macdrv_make_context_current` every change of view, so wined3d does not call
`wglSwapBuffers` for this panel again and does not take the context to another window.
The driver's view is in place and simply receives nothing.

What that left, not yet told apart (the next start settled it: 1):
1. WPF dropped hardware drawing for the window at the resize and draws it (and the
   Components page, first shown later) in software, into the window under the OpenGL view,
   which keeps the one frame it got. The context was made directly on the panel's view
   (`from view 0x0`), so the device was created with the panel's window as its window, the
   late-device start described under patch 53.
2. The wined3d context is on the spare DC and stays there (patch 53, `lost_dc`):
   `swapchain_gl_present` then presents with `swapchain_blit_gdi`, no `wglSwapBuffers`.
   A cached DC handle that the new swap chain gets back with the same value as the one
   that failed would keep it there. Against it: the Components page then should have
   taken the context to its window (`from view`), and did not.
Ruled out: a device marked lost when Altium is not in front (`device_parent_activate`):
`wined3d_device_acquire_focus_window` is only called for fullscreen devices.

The font fits either way as timing: with a Segoe UI stand-in the page's first hardware
frame comes before the dock gives the panel its final size.

**Start with the Direct3D 9 calls logged (17:23; `+d3d9,warn+d3d,fixme+d3d` in the data
folder's `winedebug` file plus the driver log; both files removed after the start).** The
panel looked drawn at first sight (no black), but the picture is its one frame, 1006x252
pixels, stretched over the 1000x1727 view: letters seven times as tall as wide. So this
start was bad too, and the cause is settled:

1. WPF (thread 0140) calls `CreateDeviceEx` with the Properties page's own window as focus
   window (flags 0x456), makes two additional swap chains, draws one frame and presents it
   (`d3d9_swapchain_Present`, 1006x252, window override = the page). Then `BeginScene`, an
   event query issued, and at once everything is released: both swap chains, the textures,
   the shaders, and the device itself (refcount 0). No Direct3D 9 call follows for the
   rest of the session, also not after a selection: WPF draws in software from then on,
   with GDI, into the window. Candidate 1 above; candidate 2 (patch 53) is out.
2. The window keeps its OpenGL view. The view's surfaces belong to the device contexts
   that were given a pixel format, and a released cache DC keeps its surface, so nothing
   tells the driver that the view is dead; `clearDrawableLeavingSurfaceOnScreen` leaves the
   last frame in it on purpose. The view covers the window: the user sees that one frame
   (black if it came before the page had content, otherwise an old picture; at its old
   size with black around, or stretched), and nothing WPF draws afterwards.

This is a driver fault of ours and older than 1.2.2: any window that Direct3D drew to once
and GDI draws to afterwards is covered by its dead view. A Segoe UI stand-in only makes
WPF produce that one hardware frame for this panel (three starts of three with the driver
log, both fonts); without one, WPF apparently does not get that far before it drops the
device, and no view is made. The three starts today were all with a stand-in; a logged
start without one has not been done.

Why WPF drops the device after one frame is not known. One oddity before the frame:
`d3d9_surface_GetDC` on the first swap chain's back buffer is followed by wined3d's
"Operation requires 0x2 access, but texture only has 0xd" (a failed load to system
memory). It costs speed (software WPF), not correctness, and is left for later.

**Patch 55** (`dlls/winemac.drv/window.c`, `opengl.c`, `macdrv.h`; section "Dead OpenGL
views" in window.c). The table of shared views (one view per window for all its OpenGL
surfaces, patch 49) also holds, per view: the context that presented to it last
(`macdrv_surface_swap` → `macdrv_client_surface_presented_by`), whether that context has
been destroyed since (`macdrv_context_destroy` → `macdrv_opengl_context_destroyed`: the
view is *dead*), and where the view is. `macdrv_lingering_flush`, which sees every flush
of a window surface, hides a dead view once 30 % of its area is not black (the test the
lingering views use) and marks it *covered*. `macdrv_client_surface_update` keeps a
covered view hidden, and neither paints black under it nor lets it linger when its window
goes. The next present to the view by any context clears both marks and shows it. A
context that goes on to another window leaves the first view alone: wined3d has one
context for all the windows of a device, and only its destruction makes them dead.

`probes/d3d9_dead_view_probe.c` with `env/dead_view_test.sh` (pictures of the probe's
window; cases `gdi`, `dead`, `resized` as WPF does it, `moved`, `alive`, `again`; `shared`,
`late` and `redrawn` came with patch 56).

A context that is made current on a covered view shows it first
(`make_context_current` → `macdrv_client_surface_revive`): a context cannot draw to a
hidden view, so the first frame of a new device would be lost, and a program that draws
only what changed (WPF) would never send another. Found by the test's case `again`, which
stayed on the old frame with the first version of the patch.

*Checked (29 Dec, 17:40 to 17:55, display kept awake), new `winemac.so` in `$B/app`:*
- `env/dead_view_test.sh`: old driver `dead`, `moved` red (the dead frame), `gdi` and
  `resized` green; new driver all six right (`gdi`, `dead`, `resized`, `moved` green,
  `alive` red, `again` blue), each 100 % of the panel's area.
- `env/panel_stale_test.sh`: 15 cases, surface and screen 100 % green.
- `env/wpf_panels_test.sh`: 26 of 26 ok. `env/d3d9_lost_window_test.sh`: LOST WINDOW OK.
- `env/glitch_test.sh`, `env/tab_flash_test.sh`: no black or foreign frame in the sequence.
- `packaging/selftest.sh --windows`: all checks passed, 33 ok.
- The patch file applied to the sources of before (`$B/pre57`) gives the built sources.

*In Altium:* the new driver went into the user's app at 18:00 (the released one is in
`$B/user-backup-winemac-1.2.3-20261229`); after a restart the user reports that the panel
works. One session, with Microsoft Sans Serif as the stand-in; not tried with Arial, the
value 1.2.3 writes. *Not checked:* a start without
any stand-in for Segoe UI; `edge_resize_test.sh`, `fork_flush_test.sh` (not run). The old
`winemac.so` is in `$B/pre57/app-backup`.

**The stand-in after the fix: Microsoft Sans Serif, else Arial (config 4).** With the
driver fixed the stand-in's font does not matter for the panel. The user chose Microsoft
Sans Serif, the one the fix was tried with in Altium ("felt the smoothest", an impression,
not measured). `apply_settings` writes the value as a list (`REG_MULTI_SZ`, in the REGEDIT4
file as `hex(7):` with plain bytes, not UTF-16): Wine takes the first font of the list it
has (`load_gdi_font_replacements`), so a Mac without Microsoft Sans Serif gets Arial as
before. Apple lists the font for macOS 15; seen on disk only on macOS 27. In a throwaway
environment with `ui_font_probe.exe` (height 1.132 em is Microsoft Sans Serif, 1.117 Arial):
as 1.2.3 left it (config 3, Arial) 1.117; after `prefix` with the changed engine config 4,
the list, 1.132; with the list ("No Such Font", "Arial") 1.117; with no value "not found".
The user's environment has the plain string "Microsoft Sans Serif" (set by hand, marker
still config 3) until a launcher with config 4 runs there.

**Check in Altium before the release (29 Dec 19:52, my start with `WINE_MAC_GL_LOG=1` for
that start, the sample schematic, two displays; patched driver, "Segoe UI" = "Microsoft
Sans Serif").** Posted clicks, pictures of Altium's window by number, the panel's WPF area
measured (share of pure black, a digest of its pixels):
- Schematic, Properties panel 1121 x 2047: 0 % black from the start (Document Options).
  A click on U1 gives the component's properties, on empty sheet Document Options again
  (same digest as at the start), on L1 a third picture.
- Components tab and back: both drawn, Properties with the digest of the start.
- Dock 200 px wider, then 200 px narrower than at the start, then back: 0 % black at each
  width, the selection changes the panel at each, and back at the first width the digests
  are those of the start.
- Sample board: its panel (another WPF window, drawn with Direct3D throughout: 49 frames)
  shows the board's properties, a click on a pad that pad's, empty space the board's again.
  A click on a dimension selected nothing (the status line said so); not followed up.
- Document tabs: schematic, Home page (the dock shows Components there), board, schematic:
  0 % black each time, selection followed afterwards.
- The log: the schematic panel's view gets its one frame (696x1740), `shown`, `moved`,
  then `hidden` and nothing more: the dead view is put away, the page is GDI's from there.
  The board panel's view is hidden and shown with its tab, as before.
Not done in this check: the Constraint Manager, a second display arrangement, pinning and
unpinning the panel, a long session.

**For a release:** `make_app.sh` takes Wine from `$B/dist`, not from the build tree: the
patched `winemac.so` is in `$B/dist/lib/wine/x86_64-unix` now (same file as in the user's
app; references and minimum macOS 15.0 as the released one). `$B/app` rebuilt from the
tree with it; self-test with `--windows`: all checks passed.

*How the check ended, and a trap.* To read the Mac view tree I attached `lldb` to X2.EXE
(`expr` of `_subtreeDescription` over all windows). Under Rosetta that held Altium for
about 90 s. In the same two minutes the self-test's windows took the focus and the
external display went away (a burst of `display_mode_changed` errors; the main window
came back 1728 points wide). Altium then showed an error dialog and was closed and
started again from the launcher, not by me. Which of the three did it is not known. Do
not attach a debugger to the user's Altium; ask for a logged start instead.

A trap met on the way: `AppDomain.FirstChanceException` with a handler that reads
`Exception.StackTrace` ends a .NET Framework 4.8 program under Wine with "internal error in
the .NET Runtime ... 80131506". Log the type and message only.

## Larger compound-file reads and .NET without PGO, timed in Altium (30 Dec)

**Outcome:** the read patch was dropped (no gain); the .NET setting was
dropped too (31 Dec): the main window comes 1-2 s sooner, but two hangs with it are unexplained,
though none came in 60 more starts (below). `DOTNET_TieredPGO=0` in launch.env still sets it. Both ideas come from lazy-jubei/altium-wine v1.6.1: "patch 59" (their 0062) and
`DOTNET_TieredPGO=0` (set in `packaging/launcher.sh` for these tests). Altium opens boards with
`StgOpenStorage` mode 0x20 (read, deny write), the mode in which the patch helps.

**Method.** M5 Pro on battery, Altium 26.12.2, stock 1.2.4 Wine with and without the new
`ole32.dll`, PGO on and off: four combinations, three sessions each, order rotated. Every
session ran in a new copy-on-write clone of the environment, without the saved workspace.
End = last quarter second above 0.7 of a core before 8 s of rest. A 3 s rest is too short:
one open was cut off at 1.5 s. Altium's mesh cache from earlier use was in the clone.

| Mean wall time | neither | patch 59 | PGO off | both |
|---|---|---|---|---|
| Start-up until quiet | 48.2 s | 50.4 s | 45.0 s | 45.1 s |
| SODIMM, 6.9 MB, first board | 4.9 s | 5.0 s | 4.8 s | 4.8 s |
| MiniPC, 50 MB, second | 19.1 s | 18.4 s | 18.0 s | 18.2 s |
| Kame_MB, 24 MB, third (median) | 9.9 s | 9.6 s | 10.1 s | 10.1 s |

- PGO off: start-up 44.6-45.9 s against 47.6-53.5 s, no overlap. MiniPC 0.7 s (standard
  error 0.3) and 1.7 CPU-s less. Kame_MB about 0.4 s *slower* by the medians. Kame_MB had
  one outlier, 15.7 s, with neither change.
- Patch 59: no difference outside the noise on any board (MiniPC -0.3 s, standard error
  0.35). Reading the whole 50 MB file takes only 0.15 s here to begin with.
- Not measured: files on a slow disk.
- Their `diagnostics/compound-file-check.c` (20,000 random operations on four kinds of file) passes
  with the old and the new DLL, 64- and 32-bit.

**Frame rates with PGO off** (MiniPC board, 1875x1745 view, 60 input steps a second; medians of
8 s each, early and again after 90 s of panning and rotating; three sessions with PGO on, two
with it off plus a trial with a 10 s workout). Pan early 51.8-53.5 fps on, 52.3-53.0 off; pan
late 49.2-53.0 on, 50.8-53.3 off; 3D early 35.4-36.4 on, 35.5-36.5 off; 3D late 39.0-41.0 on,
39.5-40.1 off. No difference to see. CPU per frame in 3D late: 29.8-32.8 ms on, 31.3-33.4 off.
The full self-test with `--windows` passes on the app with the setting (38 checks).

**Two starts hung, both with PGO off.** The first had its main window up and used about two
cores; the second hung earlier, before any main window. Both logs have, from Rosetta:

    assertion failed [lr_abi_info.kind == AbiKind::TranslatedCode]: expected saved LR to be in
    translated code ... (ThreadContextRegisterState.cpp:443 guest_gpr_state_from_host_state)

In the first, the thread in that assertion is `Chrome_IOThread` (Altium's built-in browser,
native code); in the second it is a `wine_threadpool_worker`, with a thread waiting for a
critical section the main thread holds. Starts have hung before without this setting (24 and
28 Dec, both noted above; their logs were not checked for this message). Count over all of the day's sessions: 2 of 11 with PGO off, 0 of 12 with it on;
by chance alone about 1 in 5 (Fisher, one-sided 0.22), so neither cleared nor convicted. The
message is in none of the ten kept logs of the user's own starts (PGO on). Untested idea: the
function reads another thread's registers, which `NtFlushProcessWriteBuffers` does to every
thread for the .NET collector (see patch 54).
Kept in the build folder's `logs/`: `stuck-*`, `fps-pgo-20261230.txt`, `ab-p59-pgo-20261230.txt`.

**60 more starts, none hung** (30 each way, order alternating, mains power, a new clone each
time, no board opened; 25 s of waiting after the main window, then a normal close). The Rosetta
message appeared in no log.

| Mean (standard deviation) | PGO off | PGO on |
|---|---|---|
| Main window up (checked every 2 s) | 26.8 s (0.5) | 28.7 s (1.3) |
| CPU time, start to 25 s after the window | 51.2 s (1.0) | 56.2 s (2.0) |

- PGO off is 1.8 s sooner (95% interval 1.3-2.4) and uses 5.0 CPU-s less (4.3-5.6), less in all
  30 pairs.
- None in 30 still allows a hang rate of up to about 10% (95% bound). With the earlier sessions:
  2 of 41 off, 0 of 42 on, Fisher one-sided 0.24.
- The earlier sessions, both hangs included, were on *battery*; these were on mains. Hence:

**The same 60 starts on battery (31 Dec, 90% down to 69%), none hung**, no Rosetta message. Window
26.2 s off, 27.2 s on (1.0 s sooner, 0.8-1.2); CPU 49.5 s off, 54.1 s on (4.6 less, 4.4-4.7).

- All sessions: 2 of 71 off, 0 of 72 on; Fisher one-sided 0.24. For the 60 new starts with PGO
  off alone, the 95% bound on the hang rate is about 5%.
- 2 of 11 and then 0 of 60 with PGO off is itself unlikely by chance (0.02), so the first sessions
  probably differed in something. Both hangs were in the frame-rate sessions, 2 of 5 with PGO off,
  which had `WINE_MAC_FRAME_STATS=1`. That counter only runs in `nextDrawable` and neither hung
  log has a line from it, so it is an unlikely cause, but starts with it were not repeated.
  The battery was also lower then (16% soon after the second hang). Cause still unknown.
- None of the 120 starts opened a board.

Scripts and results: `logs/starts/` and `logs/starts-battery/` in the build folder.

## Zooming into a dense schematic: 5-8 frames a second (1 Jan; patch 59)

Boards zoom well (30 fps at 30 wheel steps a second, 100-120 at 120). Schematics do not once zoomed
in: Altium draws every label of the sheet at any zoom (862 on Arria10_Ground) and leaves it to
Direct2D to drop what is out of sight. We made a full-size picture of each one first: 170-330 MB a
frame at the deepest zoom, over the 96 MB of the glyph run cache, so nothing was ever reused.
Patch 59 leaves a run out when a generous box around it misses the target and its clip.

Ctrl+wheel bursts, view 3027x2069, same session order, middle seconds; before measured twice:

| Sheet, steps | fps before | fps after | text, ms a frame |
|---|---|---|---|
| Ground, 120/s | 18-51 | 77-104 | 6-8 -> 0.4 |
| Ground, 120/s tiny (trackpad) | 6-8 | 18-25 | 126-129 -> 0.2 |
| SL_FPGA_Auto_2E, 120/s | 25-43 | 80-121 | 8.6 -> 0.3 |
| SL_FPGA_Auto_2E, 120/s tiny | 4-6 | 18-25 | 213 -> 0.2 |

- Pixels: `d2d_text_edge_probe` (18,000 labels in, at and beyond the edges, turned, mirrored, with
  offsets, right to left, clipped, at two DPIs) and `d2d_compare` give the same checksum with and
  without the patch. A version made wrong on purpose (edges 90 pixels too far in) changes it.
- Command lists return before the check. Sideways runs and runs without advances are always drawn.
- The user tried it in Altium on 1 Jan: "very smooth".
- Still there: a 250-500 ms hitch at the first step, and 20 ms a frame when all 860 labels are in
  sight at a new size (`d2d_zoomtext_probe`; 12.5 of it DirectWrite, which loads the same outline
  again for every size).

## Permissions that survive updates (1 Jan; certificate made, not released)

macOS keeps a permission for a program's "designated requirement". Ad hoc signed, that is the hash of
the exact build. Signed with any certificate, also a self-made one, it is the identifier and the
certificate. The program macOS asks for is the loader inside Altium Designer.app (`MacOS/wine`, seen
in tccd's log), not the bundle and not Altium Launcher. So:

- `packaging/signing_identity.sh create` makes the certificate in the login Keychain and writes its
  public fingerprint to `signing_certificate.txt`; `publish_release.sh` then insists on it.
- `make_app.sh` signs with it, ad hoc without it. `engine.sh` copies the signed loader as it is.
- Tried with a throwaway certificate: version 9.0.2 satisfies the requirement of 9.0.1, an ad hoc one
  does not; Altium starts from it; `codesign --verify --deep`, which the updater uses, passes.
- People are asked once more at the first signed version. Gatekeeper still wants "Open Anyway".
- `.github/workflows/release.yml` has no certificate: a release built there would be ad hoc.
- The certificate "Altium Launcher Signing" was made on 1 Jan (valid to December 2051). It exists only in
  the login Keychain of the Mac that makes the releases until a copy is exported.
- Not tried: a real prompt granted in one version and remembered in the next.

## katetteh/altium-launcher, a fork of 1.2.4 (1 Jan; looked at, nothing taken)

- Their patch 59 (unloading a library while .NET stops all threads freezes the process): real here.
  `unload_flush_probe.exe` freezes 1.2.4 within a second, 3 of 3; with their patch it ran 3 of 3.
  It is a Rosetta fault, `dlclose` against reading the threads' registers. Patch 54 covers only
  `fork`. Not shown in Altium itself; one start that hung around 27 Dec looks like it. It does not
  explain the two hangs of 30 Dec. Library loading by DXMT or macOS is not covered by their patch.
- Patch 60 (no display mode -> crash in winemac's display.c): the check is missing here too; never seen.
  Worth another look: a start here lost its display and ended in an error dialog (next section, last runs).
- Patch 61 and the exit-window test are test aids. Their watcher samples Altium when it waits for the
  loader lock: useful for reports, not a fix.

## Freeze when a library is unloaded while .NET collects (1 Jan; patch 60)

Which library operation meets `thread_get_register_pointer_values` badly, tried with a plain x86_64
Mac program under Rosetta, 40 libraries each:

- Unloading: the whole process stops, 4 of 4. Without the register reads it is fine.
- Loading: never, neither first loads nor repeated ones. (A first load takes 0.2 s or more, as macOS
  checks and translates the file; a short time limit makes that look like a freeze.)
- Opening and closing a library that stays loaded, and unmapping ordinary code: fine.

Patch 60 puts ntdll's `dlclose` calls under the counters of patch 54 (`unload_library` in process.c).
Unlike the fork's patch it leaves `dlopen` alone, so the collector does not wait for slow loads.

- `unload_flush_probe`: 1.2.4 with patch 59 froze 3 of 3; with patch 60 it passed 5 of 5, the
  longest 40 s with 4 loading and 3 flushing threads. `env/unload_flush_test.sh` is in the self-test.
- Not covered: a library unloaded by DXMT or by macOS itself.
- In Altium (1 Jan, environment clone; start, two schematics and a board, zoom, close): 4 of 4 fine, no
  lock waits in the logs. One run logged every library unloaded: 10, all `kerberos.so`, all through
  `unload_library`, none by macOS or DXMT.
- Five more starts later that day: 4 fine, 1 stopped at Altium's own error dialog (`TShowException`) before
  the main window. Not the freeze: the sample shows the process alive in its event loops, with no unload or
  flush in it. Its log has 162 lines of `find_monitor_from_path`/`display_mode_changed` errors for the
  external display `GSM5BC2`, in no other run; it ends 16:59:33 and macOS rewrote its display layout at
  16:59:37. So most likely the external display went away while Altium started. Inferred, not reproduced, and
  not tried on 1.2.4. Starts after the display was gone were fine. The text of the dialog was not seen.
- Self-test with windows on the build with 59 and 60: all checks passed.
