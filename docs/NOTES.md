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
