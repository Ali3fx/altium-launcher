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
    var macShortcuts = false          // Command is Ctrl and left Option is Alt in Altium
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

/// A setting that was just changed in Settings and is being applied. The control shows
/// the new value at once, with a progress spinner beside it, until the engine is done.
enum Applying: Equatable {
    case scale(Int), macShortcuts(Bool), spaceMouse(Bool)
}

@MainActor
final class Model: ObservableObject {
    @Published var status = Status()
    @Published var working: Step? = nil
    @Published var chore: Chore = .none
    @Published var applying: Applying? = nil
    @Published var altiumHasRun = false      // a log of an Altium start exists
    @Published var note = ""                 // what is happening, in a sentence
    @Published var lastLine = ""             // the engine's latest output line
    @Published var started = Date()
    @Published var log: [String] = []
    @Published var problem: String? = nil
    @Published var failedStep: Step? = nil
    @Published var loaded = false
    @Published var foundInstaller: URL? = nil
    @Published var sheet: Sheet? = nil
    @Published var checkingForUpdates = false
    @Published var updating = false          // an update of this app is being installed (Updates.swift)

    enum Sheet: String, Identifiable { case settings, activity, help, about; var id: String { rawValue } }

    let engine: String
    let appPath: String
    let appVersion: String
    private var timer: Timer?
    private var lastArguments: [String] = []
    private var triedApp = false
    private var triedSettings = false
    var fake = false

    init() {
        let bundle = Bundle.main
        engine = ProcessInfo.processInfo.environment["ALTIUM_SETUP_ENGINE"]
            ?? (bundle.resourcePath ?? "") + "/support/engine.sh"
        appPath = bundle.bundlePath
        appVersion = bundle.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "dev"
    }

    var idle: Bool { working == nil && chore == .none && !updating }

    var screen: Screen {
        if !loaded { return .loading }
        if let step = working { return .working(step) }
        if problem != nil, let step = failedStep { return .problem(step) }
        if !status.rosetta { return .setup(.rosetta) }
        // Altium is open on an earlier version's settings: they are applied once it has quit.
        if settingsOutdated && status.running { return .running }
        if status.prefix != "ready" { return .setup(.environment) }
        if status.altium == nil { return .setup(.altium) }
        return status.running ? .running : .ready
    }

    /// The environment exists, but this version of Altium Launcher has newer settings for it.
    var settingsOutdated: Bool { status.prefix == "unconfigured" }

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
            case "shortcuts": s.macShortcuts = value == "mac"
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
        Task { await reload() }
    }

    private func reload() async {
        do {
            foundInstaller = Model.findInstaller()
            let (_, text) = await runEngine(["status"])
            let s = Model.parse(text)
            if s != status { status = s }
            let hasRun = Model.hasAltiumLog(in: s.logs)
            if hasRun != altiumHasRun { altiumHasRun = hasRun }
            loaded = true
            // After an update with newer settings: apply them without asking, as launcher.sh does
            // when Altium starts. Once per session; if it fails, the window offers Try Again.
            if s.rosetta && settingsOutdated && !s.running && idle && !triedSettings {
                triedSettings = true
                createEnvironment()
                return
            }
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
    private func perform(step: Step?, note: String, applying change: Applying? = nil, _ arguments: [String]) {
        guard idle else { return }
        if let step { working = step } else { chore = .settings }
        applying = change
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
            // the new status first: the control must not show the old value in between
            let reloadFirst = change != nil || step == .environment
            if reloadFirst && !fake { await reload() }
            working = nil
            chore = .none
            applying = nil
            self.note = ""
            if !reloadFirst { refresh() }
        }
    }

    /// What Settings shows for each choice: the value being applied, else the one in place.
    var shownScale: Int { if case .scale(let v) = applying { return v }; return status.scale }
    var shownMacShortcuts: Bool { if case .macShortcuts(let v) = applying { return v }; return status.macShortcuts }
    var shownSpaceMouse: Bool { if case .spaceMouse(let v) = applying { return v }; return status.spaceMouseOn }

    // MARK: Actions

    func installRosetta() { perform(step: .rosetta, note: "macOS is installing Apple's Rosetta.", ["rosetta"]) }

    /// Creates the environment, or brings an existing one up to this version's settings.
    /// Only a new one gets this screen's scaling; an existing one keeps the user's choice.
    func createEnvironment() {
        if settingsOutdated {
            perform(step: .environment, note: "Applying this version’s settings. This takes a few seconds.", ["prefix"])
            return
        }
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
        panel.message = "Choose the installer you downloaded from altium.com: AltiumDesignerSetup….exe, or Installer.exe in an unpacked offline package."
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

    func setSpaceMouse(_ on: Bool) {
        guard on != status.spaceMouseOn else { return }
        perform(step: nil, note: "Updating SpaceMouse support…", applying: .spaceMouse(on), ["spacemouse", on ? "on" : "off"])
    }
    func setScale(_ scale: Int) {
        guard scale != status.scale else { return }
        perform(step: nil, note: "Changing display scaling…", applying: .scale(scale), ["display", String(scale)])
    }
    func setMacShortcuts(_ on: Bool) {
        guard on != status.macShortcuts else { return }
        perform(step: nil, note: "Changing shortcuts…", applying: .macShortcuts(on), ["shortcuts", on ? "mac" : "windows"])
    }
    func stopAll() { perform(step: nil, note: "Stopping Windows processes…", ["stop"]) }

    /// Each start of Altium writes altium-….log into the log folder.
    nonisolated static func hasAltiumLog(in folder: String) -> Bool {
        guard !folder.isEmpty, let names = try? FileManager.default.contentsOfDirectory(atPath: folder) else { return false }
        return names.contains { $0.hasPrefix("altium-") && $0.hasSuffix(".log") }
    }

    // MARK: Uninstall

    /// Moves each path to the Trash; returns what could not be moved, with the reason.
    nonisolated static func moveToTrash(_ paths: [String]) -> (moved: [String], failed: [String]) {
        var moved: [String] = [], failed: [String] = []
        for path in paths {
            do {
                var result: NSURL?
                try FileManager.default.trashItem(at: URL(fileURLWithPath: path), resultingItemURL: &result)
                moved.append(result?.path ?? path)
            } catch {
                failed.append("\(path): \(error.localizedDescription)")
            }
        }
        return (moved, failed)
    }

    /// The engine ends Wine, clears the caches and names what holds the user's things
    /// (the Altium Designer app, the data folder, the logs); those go to the Trash here,
    /// with `extra` (the installer, this app) after them. Returns the engine's exit
    /// status, what is now in the Trash and what could not be moved.
    nonisolated func removeEverything(extra: [String], onLine: (@Sendable (String) -> Void)? = nil) async -> (Int32, [String], [String]) {
        let (code, text) = await runEngine(["uninstall"]) { line in
            if !line.hasPrefix("trash=") { onLine?(line) }
        }
        if code != 0 {
            return (code, [], [text.split(separator: "\n").last.map(String.init) ?? "Uninstalling failed."])
        }
        let items = text.split(separator: "\n").filter { $0.hasPrefix("trash=") }.map { String($0.dropFirst(6)) }
        let (moved, failed) = Model.moveToTrash(items + extra)
        return (0, moved, failed)
    }

    /// Settings › Uninstall, after the user confirmed it.
    func uninstall(launcherToo: Bool, installer: URL?) {
        guard idle, !fake else { return }
        chore = .settings
        note = "Removing Altium Designer…"
        problem = nil
        failedStep = nil
        log.append("— uninstall · \(Date().formatted(date: .omitted, time: .shortened)) —")
        var extra: [String] = []
        if let installer { extra.append(installer.path) }
        if launcherToo { extra.append(appPath) }
        Task {
            let (code, moved, failed) = await removeEverything(extra: extra) { line in
                Task { @MainActor in self.log.append(line) }
            }
            log.append(contentsOf: moved.map { "Moved to the Trash: \($0)" })
            if code == 0 { log.append(contentsOf: failed) }   // the engine's own failure is in the log already
            chore = .none
            note = ""
            if !failed.isEmpty {
                problem = failed.count == 1 ? failed[0].replacingOccurrences(of: "error: ", with: "")
                                            : "Some things could not be moved to the Trash. They are listed below."
                sheet = .activity
                refresh()
                return
            }
            sheet = nil
            let alert = NSAlert()
            alert.messageText = launcherToo ? "Altium Launcher is uninstalled" : "Altium Designer is uninstalled"
            alert.informativeText = "Everything is in the Trash. Empty the Trash to free the space on your disk."
                + (launcherToo ? " Altium Launcher closes now." : "")
            alert.addButton(withTitle: "OK")
            alert.runModal()
            if launcherToo {
                if let id = Bundle.main.bundleIdentifier { UserDefaults.standard.removePersistentDomain(forName: id) }
                NSApp.terminate(nil)
            } else {
                refresh()
            }
        }
    }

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
