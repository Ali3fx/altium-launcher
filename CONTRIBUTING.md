# Contributing to Altium Launcher

Thanks for helping. Bug reports, test results on other Macs and macOS versions, and fixes are all
welcome.

## Before you post a log

Altium Designer talks to Altium's licence servers, and Wine logs can record parts of that
exchange. **Read a log before you attach it** and remove anything that looks like a licence key,
serial number, e-mail address, session or sign-in data. Never post logs made with the `+wininet` or `+httpbody` debug
channels. The repository ignores `*.log` files for the same reason.

## Ground rules

- **Fix Wine, not Altium.** Changes must make Wine behave like Windows. Patching, bypassing or
  working around Altium's licensing, activation or virtual-machine checks is out of scope and won't
  be merged.
- Use a genuine Altium Designer with your own licence.
- Be kind and assume good intent in issues and reviews.

## Building and testing

See [Building from source](README.md#building-from-source). In short:

```bash
packaging/make_release.sh            # Wine + app, then the self-test
packaging/make_release.sh --install  # and install it in Applications
packaging/selftest.sh                # the self-test alone, on the last built app
```

`probes/` holds small Windows programs that reproduce or check single behaviours; build them with
`probes/build.sh` and run them with the built Wine. `env/` has development scripts (tracing,
profiling, benchmarks) for a Wine environment in `~/altium-wine`.

## Wine patches

- One fix per file in `patches/`, named `NNNN-component-what-it-does.patch`, numbered after the
  last one. They are applied in name order with `patch -N -F0 -p1` (no fuzz), so make each one
  against the CrossOver 26.3 sources **with all earlier patches applied**.
- Explain in the patch header what Windows does and what Wine did instead.
- Add or extend a probe or a `selftest.sh` check when you can, and note what you found in
  `docs/NOTES.md`.
- The **Checks** workflow applies every patch to a fresh CrossOver 26.3 source on each pull request.

## The app

- `packaging/setup/` is the SwiftUI set-up window (built with `swiftc`; it targets macOS 13 and
  avoids `@State`, because Apple's Command Line Tools lack the SwiftUI macro plugins).
- `packaging/support/engine.sh` does the real work; the window only runs it and shows its output.
- `packaging/launcher.sh` starts Altium; the Altium Designer app made by `engine.sh app` runs it.

## Pull requests

Keep them focused, describe how you tested (`selftest.sh`, and what you did in which Altium
version), and make sure no logs, licence data or personal paths are in the diff. By contributing
you agree that your contribution is licensed under the LGPL 2.1 or later, like the rest of the
project.
