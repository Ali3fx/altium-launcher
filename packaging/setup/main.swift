// AltiumSetup: the set-up window of "Altium Designer.app".
//
// The app's launcher script turns into this program when something is missing
// (Rosetta, the Windows environment, Altium itself) or when Option is held while
// the app opens. All real work is done by Resources/support/engine.sh; this is the
// window in front of it.
//
// Other ways to run it:
//   AltiumSetup --option-key-down          exit status 0 if Option is held (no window)
//   AltiumSetup --neutral-icon out.png     draw the app icon used when Altium's own is not at hand
//   AltiumSetup --snapshot out.png [fresh|ready|installing|noaltium|problem|live]
//                                          draw the window into a picture and quit (for checking the layout)

import AppKit
import SwiftUI
import UniformTypeIdentifiers

// MARK: - State

struct Status: Equatable {
    var rosetta = false
    var prefix = "missing"            // missing | unconfigured | ready
    var altium: String? = nil         // path of X2.exe
    var altiumVersion = ""
    var running = false
    var spaceMouseDriver = false
    var spaceMouseAvailable = false
    var spaceMouseOn = false
    var scale = 2
    var data = ""
    var logs = ""

    var ready: Bool { rosetta && prefix == "ready" && altium != nil }
}

enum Step { case rosetta, environment, altium }

@MainActor
final class Model: ObservableObject {
    @Published var status = Status()
    @Published var busy: Step? = nil
    @Published var busyNote = ""
    @Published var log: [String] = []
    @Published var problem: String? = nil
    @Published var showDetails = false
    @Published var loaded = false

    let engine: String
    let appPath: String
    private var timer: Timer?
    var fake = false

    init() {
        let bundle = Bundle.main
        engine = ProcessInfo.processInfo.environment["ALTIUM_SETUP_ENGINE"]
            ?? (bundle.resourcePath ?? "") + "/support/engine.sh"
        appPath = bundle.bundlePath
    }

    func start() {
        refresh()
        timer = Timer.scheduledTimer(withTimeInterval: 2.5, repeats: true) { [weak self] _ in
            Task { @MainActor in if self?.busy == nil { self?.refresh() } }
        }
    }

    /// Runs the engine and returns its output; `onLine` sees each line as it arrives.
    nonisolated func runEngine(_ arguments: [String], onLine: (@Sendable (String) -> Void)? = nil) async -> (Int32, String) {
        let engine = self.engine
        return await withCheckedContinuation { continuation in
            DispatchQueue.global().async {
                let process = Process()
                process.executableURL = URL(fileURLWithPath: "/bin/bash")
                process.arguments = [engine] + arguments
                let pipe = Pipe()
                process.standardOutput = pipe
                process.standardError = pipe
                process.standardInput = FileHandle.nullDevice
                do { try process.run() } catch {
                    continuation.resume(returning: (-1, "Could not run the set-up script: \(error.localizedDescription)"))
                    return
                }
                var all = ""
                var pending = ""
                let handle = pipe.fileHandleForReading
                while true {
                    let data = handle.availableData
                    if data.isEmpty { break }
                    let text = String(decoding: data, as: UTF8.self)
                    all += text
                    pending += text
                    while let newline = pending.firstIndex(of: "\n") {
                        let line = String(pending[..<newline])
                        pending = String(pending[pending.index(after: newline)...])
                        onLine?(line)
                    }
                }
                if !pending.isEmpty { onLine?(pending) }
                process.waitUntilExit()
                continuation.resume(returning: (process.terminationStatus, all))
            }
        }
    }

    nonisolated static func parse(_ text: String) -> Status {
        var s = Status()
        for line in text.split(separator: "\n") {
            guard let eq = line.firstIndex(of: "=") else { continue }
            let key = String(line[..<eq]), value = String(line[line.index(after: eq)...])
            switch key {
            case "rosetta": s.rosetta = value == "yes"
            case "prefix": s.prefix = value
            case "altium": s.altium = value == "none" ? nil : value
            case "altium_version": s.altiumVersion = value
            case "running": s.running = value == "yes"
            case "spacemouse_driver": s.spaceMouseDriver = value == "yes"
            case "spacemouse_available": s.spaceMouseAvailable = value == "yes"
            case "spacemouse": s.spaceMouseOn = value == "on"
            case "scale": s.scale = Int(value) ?? 2
            case "data": s.data = value
            case "logs": s.logs = value
            default: break
            }
        }
        return s
    }

    func refresh() {
        if fake { return }
        Task {
            let (_, text) = await runEngine(["status"])
            let s = Model.parse(text)
            if s != status { status = s }
            loaded = true
        }
    }

    /// One engine step with its output shown under Details.
    func perform(_ step: Step?, note: String, _ arguments: [String]) {
        guard busy == nil else { return }
        busy = step ?? .environment
        busyNote = note
        problem = nil
        log.append("— \(arguments.first ?? "") —")
        Task {
            let (code, text) = await runEngine(arguments) { line in
                Task { @MainActor in self.log.append(line) }
            }
            busy = nil
            busyNote = ""
            if code != 0 {
                let last = text.split(separator: "\n").last.map(String.init) ?? "The step failed."
                problem = last.replacingOccurrences(of: "error: ", with: "")
                showDetails = true
            }
            refresh()
        }
    }

    func installRosetta() { perform(.rosetta, note: "Installing Rosetta…", ["rosetta"]) }

    func createEnvironment() {
        let scale = (NSScreen.main?.backingScaleFactor ?? 2) >= 2 ? "2" : "1"
        perform(.environment, note: "Creating the Windows environment. This takes a minute or two…",
                ["prefix", "--scale", scale])
    }

    func repair() { perform(.environment, note: "Applying settings…", ["prefix"]) }

    func chooseInstaller() {
        let panel = NSOpenPanel()
        panel.title = "Choose Altium's installer"
        panel.message = "Choose the installer you downloaded from altium.com (AltiumDesignerSetup….exe)."
        panel.prompt = "Install"
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        if let exe = UTType(filenameExtension: "exe") { panel.allowedContentTypes = [exe] }
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        guard panel.runModal() == .OK, let url = panel.url else { return }
        runInstaller(url.path)
    }

    func runInstaller(_ path: String) {
        perform(.altium, note: "Altium's installer is open. Sign in and finish it in its own window; "
                + "on its last page, untick “Launch Altium Designer”.", ["install", path])
    }

    func setSpaceMouse(_ on: Bool) { perform(nil, note: "Updating SpaceMouse support…", ["spacemouse", on ? "on" : "off"]) }
    func setScale(_ scale: Int) { perform(nil, note: "Changing display scaling…", ["display", String(scale)]) }
    func stopAll() { perform(nil, note: "Stopping Windows processes…", ["stop"]) }

    func open(_ path: String) { if !path.isEmpty { NSWorkspace.shared.open(URL(fileURLWithPath: path)) } }

    /// Quits this window and opens the app again, which then starts Altium itself.
    func startAltium() {
        // The helper needs its own session: macOS ends what is left of an app's
        // process group when the app exits.
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/perl")
        process.arguments = ["-e", "use POSIX; exit 0 if fork; setsid(); exec @ARGV", "/bin/sh", "-c",
                             "while /bin/kill -0 \"$1\" 2>/dev/null; do /bin/sleep 0.2; done; exec /usr/bin/open \"$2\"",
                             "relaunch", String(ProcessInfo.processInfo.processIdentifier), appPath]
        process.standardOutput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        try? process.run()
        process.waitUntilExit()
        NSApp.terminate(nil)
    }
}

// MARK: - Views

struct StepRow<Trailing: View>: View {
    enum Mark { case done, todo, waiting, working }
    let mark: Mark
    let title: String
    let detail: String
    @ViewBuilder var trailing: () -> Trailing

    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            Group {
                switch mark {
                case .done: Image(systemName: "checkmark.circle.fill").foregroundStyle(.green)
                case .todo: Image(systemName: "circle").foregroundStyle(.orange)
                case .waiting: Image(systemName: "circle").foregroundStyle(.tertiary)
                case .working: ProgressView().controlSize(.small)
                }
            }
            .font(.system(size: 18))
            .frame(width: 22, height: 22)
            VStack(alignment: .leading, spacing: 3) {
                Text(title).font(.headline)
                Text(detail).font(.callout).foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 12)
            trailing()
        }
        .padding(.vertical, 10)
    }
}

struct ContentView: View {
    @ObservedObject var model: Model

    private func mark(_ step: Step, done: Bool, enabled: Bool) -> StepRow<AnyView>.Mark {
        if model.busy == step { return .working }
        if done { return .done }
        return enabled ? .todo : .waiting
    }

    var body: some View {
        let s = model.status
        let idle = model.busy == nil
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 14) {
                Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 56, height: 56)
                VStack(alignment: .leading, spacing: 2) {
                    Text("Altium Designer on Mac").font(.title2.weight(.semibold))
                    Text(s.ready ? "Everything is in place." : "Three steps, then Altium starts like any Mac app.")
                        .foregroundStyle(.secondary)
                }
            }
            .padding(.horizontal, 22).padding(.top, 20).padding(.bottom, 14)
            Divider()

            VStack(alignment: .leading, spacing: 0) {
                StepRow(mark: mark(.rosetta, done: s.rosetta, enabled: true), title: "Rosetta",
                        detail: s.rosetta ? "Installed." : "Apple's translator for Intel programs; Altium is one. "
                            + "Installing it accepts Apple's Rosetta licence.") {
                    AnyView(Group { if !s.rosetta { Button("Install") { model.installRosetta() }.disabled(!idle) } })
                }
                Divider()
                StepRow(mark: mark(.environment, done: s.prefix == "ready", enabled: s.rosetta),
                        title: "Windows environment",
                        detail: s.prefix == "ready" ? "Ready."
                            : s.prefix == "unconfigured" ? "Found, but the settings Altium needs are not applied yet."
                            : "A private folder that looks like Windows to Altium. Nothing else on this Mac is changed.") {
                    AnyView(Group {
                        if s.prefix == "missing" { Button("Create") { model.createEnvironment() }.disabled(!idle || !s.rosetta) }
                        else if s.prefix != "ready" { Button("Apply") { model.repair() }.disabled(!idle || !s.rosetta) }
                    })
                }
                Divider()
                StepRow(mark: mark(.altium, done: s.altium != nil, enabled: s.prefix == "ready"),
                        title: "Altium Designer",
                        detail: s.altium != nil
                            ? "Version \(s.altiumVersion.isEmpty ? "unknown" : s.altiumVersion) is installed."
                            : "Download the installer from altium.com with your Altium account, then choose it here. "
                              + "Altium's own installer does the rest; it downloads several GB.") {
                    AnyView(Group {
                        if s.altium == nil {
                            VStack(alignment: .trailing, spacing: 6) {
                                Button("Choose Installer…") { model.chooseInstaller() }
                                    .disabled(!idle || s.prefix != "ready")
                                Link("Get it from altium.com", destination: URL(string: "https://www.altium.com/products/downloads")!)
                                    .font(.callout)
                            }
                        }
                    })
                }
                if s.spaceMouseDriver && s.spaceMouseAvailable && s.prefix == "ready" {
                    Divider()
                    StepRow(mark: s.spaceMouseOn ? .done : .waiting, title: "SpaceMouse",
                            detail: "Optional. Passes your 3Dconnexion device to Altium's 3D view.") {
                        AnyView(Toggle("", isOn: Binding(get: { s.spaceMouseOn }, set: { model.setSpaceMouse($0) }))
                            .toggleStyle(.switch).labelsHidden().disabled(!idle))
                    }
                }
            }
            .padding(.horizontal, 22)

            if !model.busyNote.isEmpty || model.problem != nil {
                Divider()
                HStack(alignment: .top, spacing: 8) {
                    if let problem = model.problem {
                        Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.yellow)
                        Text(problem).fixedSize(horizontal: false, vertical: true)
                    } else {
                        Image(systemName: "info.circle").foregroundStyle(.secondary)
                        Text(model.busyNote).fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer()
                }
                .font(.callout)
                .padding(.horizontal, 22).padding(.vertical, 10)
            }

            if model.showDetails {
                Divider()
                ScrollViewReader { proxy in
                    ScrollView {
                        Text(model.log.isEmpty ? "Nothing has run yet." : model.log.joined(separator: "\n"))
                            .font(.system(size: 11, design: .monospaced))
                            .foregroundStyle(.secondary)
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .textSelection(.enabled)
                            .padding(10)
                            .id("end")
                    }
                    .frame(height: 130)
                    .background(Color(nsColor: .textBackgroundColor))
                    .onChange(of: model.log.count) { _ in proxy.scrollTo("end", anchor: .bottom) }
                }
            }

            Divider()
            HStack {
                Menu("More") {
                    Button("Update or Reinstall Altium…") { model.chooseInstaller() }.disabled(!idle || s.prefix != "ready")
                    Button("Re-apply Settings") { model.repair() }.disabled(!idle || s.prefix == "missing")
                    Menu("Display") {
                        Button(s.scale == 2 ? "✓ Retina (sharp)" : "Retina (sharp)") { model.setScale(2) }
                        Button(s.scale == 1 ? "✓ Standard (for non-Retina screens)" : "Standard (for non-Retina screens)") { model.setScale(1) }
                    }.disabled(!idle || s.prefix == "missing")
                    Divider()
                    Button("Show Logs") { model.open(s.logs) }
                    Button("Show Data Folder") { model.open(s.data) }
                    Button(model.showDetails ? "Hide Details" : "Show Details") { model.showDetails.toggle() }
                    Divider()
                    Button("Stop All Windows Processes") { model.stopAll() }.disabled(!idle || s.prefix == "missing")
                }
                .menuStyle(.borderlessButton)
                .fixedSize()
                Spacer()
                if s.running {
                    Text("Altium is already running.").foregroundStyle(.secondary)
                }
                Button("Start Altium Designer") { model.startAltium() }
                    .keyboardShortcut(.defaultAction)
                    .disabled(!s.ready || !idle || s.running)
            }
            .padding(.horizontal, 22).padding(.vertical, 14)
        }
        .frame(width: 600)
        .fixedSize(horizontal: false, vertical: true)
    }
}

// MARK: - App

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    var window: NSWindow!
    let model = Model()

    func applicationDidFinishLaunching(_ notification: Notification) {
        let hosting = NSHostingController(rootView: ContentView(model: model))
        window = NSWindow(contentViewController: hosting)
        window.title = "Altium Designer Setup"
        window.styleMask = [.titled, .closable, .miniaturizable]
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        model.start()

        // A small main menu, so Quit, Close and copying from the details work.
        let main = NSMenu()
        let appItem = NSMenuItem(); main.addItem(appItem)
        let appMenu = NSMenu()
        appMenu.addItem(withTitle: "Quit Altium Designer Setup", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = appMenu
        let editItem = NSMenuItem(); main.addItem(editItem)
        let edit = NSMenu(title: "Edit")
        edit.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        edit.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        editItem.submenu = edit
        let windowItem = NSMenuItem(); main.addItem(windowItem)
        let windowMenu = NSMenu(title: "Window")
        windowMenu.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
        windowMenu.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
        windowItem.submenu = windowMenu
        NSApp.mainMenu = main
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@MainActor
func snapshot(to path: String, state: String) {
    let model = Model()
    model.fake = true
    model.loaded = true
    var s = Status(rosetta: true, prefix: "ready", altium: "/x/X2.exe", altiumVersion: "26.12.2",
                   running: false, spaceMouseDriver: true, spaceMouseAvailable: true, spaceMouseOn: true,
                   scale: 2, data: "/tmp", logs: "/tmp")
    switch state {
    case "fresh":
        s = Status(); s.spaceMouseDriver = true; s.spaceMouseAvailable = true
    case "noaltium":
        s.altium = nil; s.spaceMouseOn = false
    case "installing":
        s.altium = nil; s.spaceMouseOn = false
        model.busy = .altium
        model.busyNote = "Altium's installer is open. Sign in and finish it in its own window; "
            + "on its last page, untick “Launch Altium Designer”."
        model.showDetails = true
        model.log = ["— install —", "Altium's installer is opening. Sign in and finish it in its own window."]
    case "live":   // what the engine really reports on this Mac
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/bash")
        process.arguments = [model.engine, "status"]
        let pipe = Pipe()
        process.standardOutput = pipe
        try? process.run()
        let text = String(decoding: pipe.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        process.waitUntilExit()
        s = Model.parse(text)
    case "problem":
        s.prefix = "missing"; s.altium = nil
        model.problem = "Wine could not create the environment (see ~/Library/Logs/Altium on Mac/setup.log)"
    default: break
    }
    model.status = s
    let view = NSHostingView(rootView: ContentView(model: model).background(Color(nsColor: .windowBackgroundColor)))
    let size = view.fittingSize
    view.frame = NSRect(origin: .zero, size: size)
    let window = NSWindow(contentRect: view.frame, styleMask: [.titled], backing: .buffered, defer: false)
    window.contentView = view
    view.layoutSubtreeIfNeeded()
    guard let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { exit(1) }
    view.cacheDisplay(in: view.bounds, to: rep)
    guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
    try? png.write(to: URL(fileURLWithPath: path))
}

/// A plain icon (a circuit-chip symbol on a blue tile) for copies of the app that are
/// built without a local Altium installation to take the real icon from.
func neutralIcon(to path: String) {
    let side = 1024
    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: side, pixelsHigh: side, bitsPerSample: 8,
                                     samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                     colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
          let context = NSGraphicsContext(bitmapImageRep: rep) else { exit(1) }
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = context
    let tile = NSRect(x: 100, y: 100, width: 824, height: 824)
    let shape = NSBezierPath(roundedRect: tile, xRadius: 185, yRadius: 185)
    NSGradient(starting: NSColor(srgbRed: 0.16, green: 0.42, blue: 0.78, alpha: 1),
               ending: NSColor(srgbRed: 0.07, green: 0.20, blue: 0.45, alpha: 1))?.draw(in: shape, angle: -90)
    let config = NSImage.SymbolConfiguration(pointSize: 420, weight: .regular)
        .applying(NSImage.SymbolConfiguration(paletteColors: [.white]))
    if let symbol = NSImage(systemSymbolName: "cpu", accessibilityDescription: nil)?.withSymbolConfiguration(config) {
        let size = symbol.size
        symbol.draw(in: NSRect(x: (CGFloat(side) - size.width) / 2, y: (CGFloat(side) - size.height) / 2,
                               width: size.width, height: size.height))
    }
    NSGraphicsContext.restoreGraphicsState()
    guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
    try? png.write(to: URL(fileURLWithPath: path))
}

let arguments = CommandLine.arguments
if let index = arguments.firstIndex(of: "--neutral-icon"), index + 1 < arguments.count {
    neutralIcon(to: arguments[index + 1])
    exit(0)
}
if arguments.contains("--option-key-down") {
    exit(CGEventSource.flagsState(.combinedSessionState).contains(.maskAlternate) ? 0 : 1)
}

let app = NSApplication.shared
if let index = arguments.firstIndex(of: "--snapshot"), index + 1 < arguments.count {
    app.setActivationPolicy(.prohibited)
    MainActor.assumeIsolated {
        snapshot(to: arguments[index + 1], state: index + 2 < arguments.count ? arguments[index + 2] : "ready")
    }
    exit(0)
}
let delegate = MainActor.assumeIsolated { AppDelegate() }
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
