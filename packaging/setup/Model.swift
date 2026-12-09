// The set-up window's state, and the bridge to Resources/support/engine.sh, which does
// all the real work (this program only shows it and asks it to act).

import AppKit
import SwiftUI
import UniformTypeIdentifiers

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
    var altiumApp = ""                // where the "Altium Designer" app is (or goes)
    var altiumAppState = "none"       // none | current | stale | foreign
    var data = ""
    var logs = ""

    var ready: Bool { rosetta && prefix == "ready" && altium != nil }
}

/// The three set-up steps, in order.
enum Step: Int, CaseIterable, Identifiable {
    case rosetta, environment, altium
    var id: Int { rawValue }

    var title: String {
        switch self {
        case .rosetta: return "Rosetta"
        case .environment: return "Windows environment"
        case .altium: return "Altium Designer"
        }
    }
}

/// What the main window shows.
enum Screen: Equatable {
    case loading
    case setup(Step)       // waiting for the user to start this step
    case working(Step)     // this step is running
    case problem(Step)
    case ready
    case running
}

/// Something the engine is doing that is not a set-up step (from Settings).
enum Chore: Equatable { case none, settings }

@MainActor
final class Model: ObservableObject {
    @Published var status = Status()
    @Published var working: Step? = nil
    @Published var chore: Chore = .none
    @Published var note = ""                 // what is happening, in a sentence
    @Published var lastLine = ""             // the engine's latest output line
    @Published var started = Date()
    @Published var log: [String] = []
    @Published var problem: String? = nil
    @Published var failedStep: Step? = nil
    @Published var loaded = false
    @Published var foundInstaller: URL? = nil
    @Published var sheet: Sheet? = nil

    enum Sheet: String, Identifiable { case settings, activity, help, about; var id: String { rawValue } }

    let engine: String
    let appPath: String
    let appVersion: String
    private var timer: Timer?
    private var lastArguments: [String] = []
    private var triedApp = false
    var fake = false

    init() {
        let bundle = Bundle.main
        engine = ProcessInfo.processInfo.environment["ALTIUM_SETUP_ENGINE"]
            ?? (bundle.resourcePath ?? "") + "/support/engine.sh"
        appPath = bundle.bundlePath
        appVersion = bundle.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "dev"
    }

    var idle: Bool { working == nil && chore == .none }

    var screen: Screen {
        if !loaded { return .loading }
        if let step = working { return .working(step) }
        if problem != nil, let step = failedStep { return .problem(step) }
        if !status.rosetta { return .setup(.rosetta) }
        if status.prefix != "ready" { return .setup(.environment) }
        if status.altium == nil { return .setup(.altium) }
        return status.running ? .running : .ready
    }

    func isDone(_ step: Step) -> Bool {
        switch step {
        case .rosetta: return status.rosetta
        case .environment: return status.prefix == "ready"
        case .altium: return status.altium != nil
        }
    }

    func start() {
        refresh()
        timer = Timer.scheduledTimer(withTimeInterval: 2.5, repeats: true) { [weak self] _ in
            Task { @MainActor in if self?.idle == true { self?.refresh() } }
        }
    }

    // MARK: Engine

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
            case "altium_app": s.altiumApp = value
            case "altium_app_state": s.altiumAppState = value
            case "data": s.data = value
            case "logs": s.logs = value
            default: break
            }
        }
        return s
    }

    func refresh() {
        if fake { return }
        foundInstaller = Model.findInstaller()
        Task {
            let (_, text) = await runEngine(["status"])
            let s = Model.parse(text)
            if s != status { status = s }
            loaded = true
            // Once Altium is installed, make the Altium Designer app (or remake it after
            // Altium Launcher was updated), once per session so a failure does not repeat forever.
            if s.ready && !s.running && (s.altiumAppState == "none" || s.altiumAppState == "stale") && idle && !triedApp {
                triedApp = true
                perform(step: nil, note: "Adding Altium Designer to Applications…", ["app"])
            }
        }
    }

    /// Runs one engine command. A set-up step shows on the main screen; a chore (from
    /// Settings) only in Settings and the activity log.
    private func perform(step: Step?, note: String, _ arguments: [String]) {
        guard idle else { return }
        if let step { working = step } else { chore = .settings }
        self.note = note
        lastLine = ""
        started = Date()
        problem = nil
        failedStep = nil
        lastArguments = arguments
        log.append("— \(arguments.first ?? "") · \(Date().formatted(date: .omitted, time: .shortened)) —")
        Task {
            let (code, text) = await runEngine(arguments) { line in
                Task { @MainActor in
                    self.log.append(line)
                    let trimmed = line.trimmingCharacters(in: .whitespaces)
                    if !trimmed.isEmpty { self.lastLine = trimmed }
                }
            }
            if code != 0 {
                let last = text.split(separator: "\n").last.map(String.init) ?? "The step failed."
                problem = last.replacingOccurrences(of: "error: ", with: "")
                failedStep = step ?? failedStep
                if step == nil { sheet = .activity }
            }
            working = nil
            chore = .none
            self.note = ""
            refresh()
        }
    }

    // MARK: Actions

    func installRosetta() { perform(step: .rosetta, note: "macOS is installing Apple's Rosetta.", ["rosetta"]) }

    func createEnvironment() {
        let scale = (NSScreen.main?.backingScaleFactor ?? 2) >= 2 ? "2" : "1"
        perform(step: .environment, note: "Creating a private Windows environment for Altium. This takes a minute or two.",
                ["prefix", "--scale", scale])
    }

    func reapplySettings() { perform(step: nil, note: "Applying settings…", ["prefix"]) }

    func retry() {
        guard let step = failedStep else { return }
        problem = nil
        failedStep = nil
        switch step {
        case .rosetta: installRosetta()
        case .environment: createEnvironment()
        case .altium: if let path = lastArguments.dropFirst().first { runInstaller(path) } else { chooseInstaller() }
        }
    }

    func dismissProblem() { problem = nil; failedStep = nil }

    /// Altium's installer only downloads after signing in at altium.com, so the user
    /// fetches it; this opens the page, and the window then finds the file in Downloads.
    func openDownloadPage() {
        NSWorkspace.shared.open(URL(string: "https://www.altium.com/products/downloads")!)
    }

    func chooseInstaller() {
        let panel = NSOpenPanel()
        panel.title = "Choose Altium's installer"
        panel.message = "Choose the installer you downloaded from altium.com (AltiumDesignerSetup….exe)."
        panel.prompt = "Install"
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        if let exe = UTType(filenameExtension: "exe") { panel.allowedContentTypes = [exe] }
        panel.directoryURL = foundInstaller?.deletingLastPathComponent()
            ?? FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        guard panel.runModal() == .OK, let url = panel.url else { return }
        runInstaller(url.path)
    }

    func installFoundInstaller() { if let url = foundInstaller { runInstaller(url.path) } }

    func runInstaller(_ path: String) {
        perform(step: .altium, note: "Altium's installer is open in its own window. Sign in there and follow its steps.",
                ["install", path])
    }

    func setSpaceMouse(_ on: Bool) { perform(step: nil, note: "Updating SpaceMouse support…", ["spacemouse", on ? "on" : "off"]) }
    func setScale(_ scale: Int) { perform(step: nil, note: "Changing display scaling…", ["display", String(scale)]) }
    func stopAll() { perform(step: nil, note: "Stopping Windows processes…", ["stop"]) }

    func open(_ path: String) { if !path.isEmpty { NSWorkspace.shared.open(URL(fileURLWithPath: path)) } }
    func reveal(_ path: String) { if !path.isEmpty { NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: path)]) } }

    /// The user's project files live in the environment's Public Documents.
    var documentsPath: String { status.data.isEmpty ? "" : status.data + "/prefix/drive_c/users/Public/Documents" }

    var hasAltiumApp: Bool { status.altiumAppState == "current" || status.altiumAppState == "stale" }

    /// Opens the separate Altium Designer app (making it first if it is missing), so Altium
    /// runs under its own name and icon; Altium Launcher stays open for settings.
    func startAltium() {
        if fake { return }
        Task {
            if !hasAltiumApp {
                let (code, text) = await runEngine(["app"])
                log.append(contentsOf: text.split(separator: "\n").map(String.init))
                if code != 0 { problem = text.split(separator: "\n").last.map(String.init); sheet = .activity; return }
            }
            let url = URL(fileURLWithPath: status.altiumApp.isEmpty ? "/Applications/Altium Designer.app" : status.altiumApp)
            NSWorkspace.shared.openApplication(at: url, configuration: NSWorkspace.OpenConfiguration()) { _, error in
                if let error { Task { @MainActor in self.problem = error.localizedDescription; self.sheet = .activity } }
            }
            refresh()
        }
    }

    /// Brings the running Altium (the Altium Designer app) to the front.
    func showAltium() {
        NSRunningApplication.runningApplications(withBundleIdentifier: "io.github.ali3fx.altium-launcher.altium").first?.activate()
    }

    /// The newest AltiumDesignerSetup….exe in Downloads or on the Desktop (finished
    /// downloads only: browsers give partial ones another extension).
    nonisolated static func findInstaller() -> URL? {
        let fm = FileManager.default
        var best: (URL, Date)? = nil
        for dir in [FileManager.SearchPathDirectory.downloadsDirectory, .desktopDirectory] {
            guard let folder = fm.urls(for: dir, in: .userDomainMask).first,
                  let items = try? fm.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.contentModificationDateKey, .fileSizeKey])
            else { continue }
            for url in items {
                let name = url.lastPathComponent.lowercased()
                guard name.hasPrefix("altiumdesignersetup"), name.hasSuffix(".exe") else { continue }
                let values = try? url.resourceValues(forKeys: [.contentModificationDateKey, .fileSizeKey])
                guard (values?.fileSize ?? 0) > 1_000_000 else { continue }
                let date = values?.contentModificationDate ?? .distantPast
                if best == nil || date > best!.1 { best = (url, date) }
            }
        }
        return best?.0
    }
}
