// Updates from this project's GitHub releases. Only the public releases API is read (an
// ordinary HTTPS request); nothing about this Mac or its user is sent.
//
// When a newer release has a signed disk image, Altium Launcher installs it itself: it
// downloads the image, checks its signature against the update key built into this app
// (updateKey; the private half signs releases, packaging/update_key.sh) and its SHA-256
// against the one GitHub lists, copies the app out, checks that it is this app in the
// offered version with an intact code signature, swaps it in and opens it again
// (UpdateInstaller below). The Windows environment, Altium and its
// settings live in Application Support and stay as they are. Any failure leaves the
// installed app untouched. Where the app cannot replace itself (a read-only folder, a
// release without a signed image) the offer opens the release page instead.
//
// For tests, ALTIUM_LAUNCHER_UPDATE_FEED names another address for the release JSON; the
// image may then come from any host and ALTIUM_LAUNCHER_UPDATE_KEY names the public key
// to check it with. ALTIUM_LAUNCHER_UPDATE_ANSWER=install answers the offer without
// showing it.

import AppKit
import CryptoKit
import Foundation

@MainActor
enum Updates {
    nonisolated static let repository = "Ali3fx/altium-launcher"
    nonisolated static let projectPage = URL(string: "https://github.com/\(repository)")!
    /// The author's Buy Me a Coffee page (SupportCard, About, the app menu).
    nonisolated static let supportPage = URL(string: "https://buymeacoffee.com/ali3fx")!
    nonisolated static let releasesPage = URL(string: "https://github.com/\(repository)/releases/latest")!
    /// The public half of the key that signs releases (Ed25519, Base64).
    nonisolated static let updateKey = "EHTQLpFY7YQOb9tzTwdOd/sL368Egx22aTB4hkyviB8="
    private static let lastCheckKey = "lastUpdateCheck"
    private static let skippedKey = "skippedVersion"

    struct Release: Sendable {
        let version: String
        let page: URL
        var notes: [String] = []     // the release notes' bullets, as plain sentences
        var image: URL? = nil        // the disk image
        var size: Int64 = 0
        var sha256 = ""              // GitHub's SHA-256 of the image, when it lists one
        var signature: URL? = nil    // the image's signature, made with the update key
        /// A release this app can install itself: an image and its signature.
        var installable: Bool { image != nil && signature != nil }
    }

    nonisolated private static var testFeed: URL? {
        ProcessInfo.processInfo.environment["ALTIUM_LAUNCHER_UPDATE_FEED"].flatMap { URL(string: $0) }
    }
    /// The key releases are checked with: the built-in one, except under a test feed.
    nonisolated static var checkingKey: String {
        (testFeed != nil ? ProcessInfo.processInfo.environment["ALTIUM_LAUNCHER_UPDATE_KEY"] : nil) ?? updateKey
    }

    /// At most once a day, quietly: says something only when a newer version is out.
    static func checkInBackground(model: Model) {
        let current = model.appVersion
        guard current != "dev" else { return }
        let defaults = UserDefaults.standard
        if let last = defaults.object(forKey: lastCheckKey) as? Date, Date().timeIntervalSince(last) < 86_400 { return }
        Task {
            guard let latest = await latestRelease() else { return }
            defaults.set(Date(), forKey: lastCheckKey)
            if isNewer(latest.version, than: current), defaults.string(forKey: skippedKey) != latest.version {
                offer(latest, model: model, quiet: true)
            }
        }
    }

    /// From the menu and Settings: always answers.
    static func checkNow(model: Model) {
        guard !model.checkingForUpdates, !model.updating else { return }
        let current = model.appVersion
        model.checkingForUpdates = true
        Task {
            let found = await latestRelease()
            model.checkingForUpdates = false
            guard let latest = found else {
                alert("Couldn’t check for updates", "GitHub could not be reached, or no release has been published yet.")
                return
            }
            UserDefaults.standard.set(Date(), forKey: lastCheckKey)
            if isNewer(latest.version, than: current) { offer(latest, model: model, quiet: false) }
            else { alert("Altium Launcher is up to date", "Version \(current) is the newest release.") }
        }
    }

    nonisolated static func latestRelease() async -> Release? {
        var request = URLRequest(url: testFeed ?? URL(string: "https://api.github.com/repos/\(repository)/releases/latest")!)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("AltiumLauncher", forHTTPHeaderField: "User-Agent")
        request.timeoutInterval = 15
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode ?? 200 == 200 else { return nil }
        return release(from: data, anyHost: testFeed != nil)
    }

    /// GitHub's release JSON. The image and its signature are taken only from this
    /// project's own release downloads.
    nonisolated static func release(from data: Data, anyHost: Bool = false) -> Release? {
        guard let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let tag = json["tag_name"] as? String else { return nil }
        let version = tag.hasPrefix("v") ? String(tag.dropFirst()) : tag
        let page = (json["html_url"] as? String).flatMap { URL(string: $0) } ?? releasesPage
        var release = Release(version: version, page: page, notes: notes(from: json["body"] as? String ?? ""))
        let downloads = "https://github.com/\(repository)/releases/download/"
        for asset in json["assets"] as? [[String: Any]] ?? [] {
            guard let name = asset["name"] as? String,
                  let link = asset["browser_download_url"] as? String, anyHost || link.hasPrefix(downloads),
                  let url = URL(string: link),
                  let size = (asset["size"] as? NSNumber)?.int64Value, size > 0 else { continue }
            if name == "Altium-Launcher-\(version).dmg" {
                release.image = url; release.size = size
                if let digest = asset["digest"] as? String, digest.hasPrefix("sha256:") {
                    release.sha256 = String(digest.dropFirst(7)).lowercased()
                }
            } else if name == "Altium-Launcher-\(version).dmg.sig", size < 1024 {
                release.signature = url
            }
        }
        return release
    }

    /// The bullets of the release notes above "## Install", without Markdown marks.
    nonisolated static func notes(from body: String) -> [String] {
        var bullets: [String] = []
        for raw in body.components(separatedBy: .newlines) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.hasPrefix("## Install") { break }
            if line.hasPrefix("- ") || line.hasPrefix("* ") { bullets.append(String(line.dropFirst(2))) }
            else if line.isEmpty || line.hasPrefix("#") || !raw.hasPrefix(" ") { continue }
            else if !bullets.isEmpty { bullets[bullets.count - 1] += " " + line }   // a bullet's next line
        }
        return bullets.prefix(8).map { bullet in
            var text = bullet.replacingOccurrences(of: "**", with: "").replacingOccurrences(of: "`", with: "")
            text = text.replacingOccurrences(of: #"\[([^\]]+)\]\([^)]*\)"#, with: "$1", options: .regularExpression)
            return text
        }
    }

    /// Dotted version numbers, compared part by part ("1.0.10" is newer than "1.0.9").
    nonisolated static func isNewer(_ a: String, than b: String) -> Bool {
        let x = a.split(separator: ".").map { Int($0) ?? 0 }, y = b.split(separator: ".").map { Int($0) ?? 0 }
        for i in 0..<max(x.count, y.count) {
            let p = i < x.count ? x[i] : 0, q = i < y.count ? y[i] : 0
            if p != q { return p > q }
        }
        return false
    }

    /// True when this app can put a new copy in its own place: not on a disk image or in the
    /// read-only copy macOS runs a fresh download from, and in a folder it may write to.
    nonisolated static func canReplace(_ app: URL) -> Bool {
        let path = app.path, files = FileManager.default
        return !path.hasPrefix("/Volumes/") && !path.contains("/AppTranslocation/")
            && files.isWritableFile(atPath: app.deletingLastPathComponent().path) && files.isWritableFile(atPath: path)
    }

    nonisolated static func megabytes(_ bytes: Int64) -> String { "\(Int((Double(bytes) / 1_000_000).rounded())) MB" }

    private static func offer(_ release: Release, model: Model, quiet: Bool) {
        let inPlace = release.installable && canReplace(URL(fileURLWithPath: model.appPath))
        let alert = NSAlert()
        alert.messageText = "Altium Launcher \(release.version) is available"
        var text = "You have \(model.appVersion)."
        if !release.notes.isEmpty { text += "\n\n" + release.notes.map { "• " + $0 }.joined(separator: "\n") }
        text += "\n\n" + (inPlace
            ? "Altium Launcher downloads it (\(megabytes(release.size))), replaces itself and opens again."
            : "Download the new version and replace the app in Applications.")
            + " Your Windows environment, Altium and its settings stay as they are."
        alert.informativeText = text
        alert.addButton(withTitle: inPlace ? "Install Update" : "Download")
        alert.addButton(withTitle: "Later")
        if quiet { alert.addButton(withTitle: "Skip This Version") }
        let answered = ProcessInfo.processInfo.environment["ALTIUM_LAUNCHER_UPDATE_ANSWER"] == "install"
        switch answered ? .alertFirstButtonReturn : alert.runModal() {
        case .alertFirstButtonReturn:
            if inPlace { install(release, model: model) } else { NSWorkspace.shared.open(release.page) }
        case .alertThirdButtonReturn: UserDefaults.standard.set(release.version, forKey: skippedKey)
        default: break
        }
    }

    /// Downloads and installs `release` behind a small progress window, then opens the new app.
    private static func install(_ release: Release, model: Model) {
        guard model.idle else {
            alert("Altium Launcher is busy", "Wait until the current step has finished, then choose Check for Updates… again.")
            return
        }
        model.updating = true
        let app = URL(fileURLWithPath: model.appPath)
        let panel = UpdatePanel(release: release)
        let task = Task {
            do {
                try await UpdateInstaller.install(release, over: app, engine: model.engine) { stage in
                    Task { @MainActor in panel.show(stage) }
                }
                panel.close()
                UpdateInstaller.relaunch(app)
                NSApp.terminate(nil)
                exit(0)   // AppKit refuses to quit while a sheet (Settings, say) is up
            } catch {
                panel.close()
                model.updating = false
                if Task.isCancelled { return }
                let reason = (error as? UpdateError)?.text ?? error.localizedDescription
                let failed = NSAlert()
                failed.messageText = "Altium Launcher could not be updated"
                failed.informativeText = reason + "\n\nNothing was changed. You can also download the new version from the release page."
                failed.addButton(withTitle: "OK")
                failed.addButton(withTitle: "Open Release Page")
                if failed.runModal() == .alertSecondButtonReturn { NSWorkspace.shared.open(release.page) }
            }
        }
        panel.onCancel = { task.cancel() }
    }

    private static func alert(_ title: String, _ text: String) {
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = text
        alert.runModal()
    }
}

// MARK: - Installing an update

struct UpdateError: Error {
    let text: String
    init(_ text: String) { self.text = text }
}

enum UpdateStage: Sendable {
    case downloading(Double)   // the part done, 0 to 1
    case checking
    case installing
}

enum UpdateInstaller {
    /// Downloads `release`, verifies it and swaps the new app in place of `app`.
    static func install(_ release: Updates.Release, over app: URL, engine: String,
                        report: @escaping @Sendable (UpdateStage) -> Void) async throws {
        let files = FileManager.default, parent = app.deletingLastPathComponent()
        guard let image = release.image, let signature = release.signature else {
            throw UpdateError("This release has no signed disk image to install.")
        }
        guard Updates.canReplace(app) else {
            throw UpdateError("Altium Launcher cannot replace itself in “\(parent.path)”. Move it to the Applications folder first.")
        }
        try await requireAltiumClosed(engine)
        let work = files.temporaryDirectory.appendingPathComponent("altium-launcher-update-\(UUID().uuidString)")
        try files.createDirectory(at: work, withIntermediateDirectories: true)
        defer { try? files.removeItem(at: work) }

        let disk = work.appendingPathComponent("update.dmg")
        report(.downloading(0))
        try await download(image, to: disk, size: release.size) { report(.downloading($0)) }
        report(.checking)
        let sum = try sha256(of: disk)
        guard release.sha256.isEmpty || sum == release.sha256 else {
            throw UpdateError("The download does not match the checksum of the release.")
        }
        guard await signed(sum, by: signature) else {
            throw UpdateError("The download is not signed with Altium Launcher’s update key.")
        }
        try Task.checkCancellation()

        report(.installing)
        // A random mount point under /Volumes, not shown in the Finder.
        let attached = try await tool("/usr/bin/hdiutil", ["attach", "-nobrowse", "-readonly", "-noautoopen", "-noverify",
                                                          "-mountrandom", "/Volumes", "-plist", disk.path])
        guard let plist = (try? PropertyListSerialization.propertyList(from: attached, format: nil)) as? [String: Any],
              let point = (plist["system-entities"] as? [[String: Any]])?.compactMap({ $0["mount-point"] as? String }).first else {
            throw UpdateError("The downloaded disk image could not be opened.")
        }
        let staged = parent.appendingPathComponent(".\(app.deletingPathExtension().lastPathComponent) update.app")
        func detach() async { _ = try? await tool("/usr/bin/hdiutil", ["detach", point, "-force"]) }
        do {
            let found = try files.contentsOfDirectory(at: URL(fileURLWithPath: point), includingPropertiesForKeys: nil)
            guard let source = found.first(where: { $0.pathExtension == "app" }) else {
                throw UpdateError("The downloaded disk image holds no app.")
            }
            try check(source, version: release.version)
            try? files.removeItem(at: staged)
            _ = try await tool("/usr/bin/ditto", [source.path, staged.path])
            await detach()
            _ = try? await tool("/usr/bin/xattr", ["-d", "-r", "com.apple.quarantine", staged.path])
            try check(staged, version: release.version)
            guard (try? await tool("/usr/bin/codesign", ["--verify", "--deep", staged.path])) != nil else {
                throw UpdateError("The new app’s signature is not intact.")
            }
            // Altium may have been opened while the download ran. Then stop what the
            // environment still runs: it is this app's Wine that is about to be replaced.
            try await requireAltiumClosed(engine)
            _ = try? await tool("/bin/bash", [engine, "stop"])
            _ = try files.replaceItemAt(app, withItemAt: staged)
        } catch {
            await detach()
            try? files.removeItem(at: staged)
            throw error
        }
    }

    /// The update replaces the Wine that Altium runs on, so Altium has to be closed.
    static func requireAltiumClosed(_ engine: String) async throws {
        let status = (try? await tool("/bin/bash", [engine, "status"])).map { String(decoding: $0, as: UTF8.self) } ?? ""
        if Model.parse(status).running {
            throw UpdateError("Altium Designer is open. Quit it, then choose Check for Updates… again.")
        }
    }

    /// `app` has to be this app in the offered version, for a macOS this Mac has.
    static func check(_ app: URL, version: String) throws {
        let info = NSDictionary(contentsOf: app.appendingPathComponent("Contents/Info.plist"))
        let identifier = Bundle.main.bundleIdentifier ?? "io.github.ali3fx.altium-launcher"
        guard info?["CFBundleIdentifier"] as? String == identifier,
              info?["CFBundleShortVersionString"] as? String == version else {
            throw UpdateError("The download is not Altium Launcher \(version).")
        }
        let system = ProcessInfo.processInfo.operatingSystemVersion
        if let minimum = info?["LSMinimumSystemVersion"] as? String,
           Updates.isNewer(minimum, than: "\(system.majorVersion).\(system.minorVersion).\(system.patchVersion)") {
            throw UpdateError("Altium Launcher \(version) needs macOS \(minimum) or later.")
        }
    }

    /// True when the text at `signature` is the update key's signature of `sum`, the
    /// image's SHA-256 in hex.
    static func signed(_ sum: String, by signature: URL) async -> Bool {
        guard let (data, _) = try? await URLSession(configuration: .ephemeral).data(from: signature), data.count < 1024,
              let made = Data(base64Encoded: String(decoding: data, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)),
              let raw = Data(base64Encoded: Updates.checkingKey),
              let key = try? Curve25519.Signing.PublicKey(rawRepresentation: raw) else { return false }
        return key.isValidSignature(made, for: Data(sum.utf8))
    }

    static func sha256(of file: URL) throws -> String {
        let handle = try FileHandle(forReadingFrom: file)
        defer { try? handle.close() }
        var hash = SHA256()
        while let chunk = try handle.read(upToCount: 4 << 20), !chunk.isEmpty { hash.update(data: chunk) }
        return hash.finalize().map { String(format: "%02x", $0) }.joined()
    }

    /// Runs a system tool off the main thread; its standard output is returned.
    static func tool(_ path: String, _ arguments: [String]) async throws -> Data {
        try await Task.detached(priority: .userInitiated) {
            let process = Process(), output = Pipe()
            process.executableURL = URL(fileURLWithPath: path); process.arguments = arguments
            process.standardOutput = output; process.standardError = FileHandle.nullDevice
            try process.run()
            let data = output.fileHandleForReading.readDataToEndOfFile()
            process.waitUntilExit()
            guard process.terminationStatus == 0 else {
                throw UpdateError("\(URL(fileURLWithPath: path).lastPathComponent) failed while installing the update.")
            }
            return data
        }.value
    }

    private final class ProgressObserver: NSObject, URLSessionTaskDelegate, @unchecked Sendable {
        let report: @Sendable (Double) -> Void
        var observation: NSKeyValueObservation?
        var last = -1
        init(_ report: @escaping @Sendable (Double) -> Void) { self.report = report }
        func urlSession(_ session: URLSession, didCreateTask task: URLSessionTask) {
            observation = task.progress.observe(\.fractionCompleted) { [weak self] progress, _ in
                let percent = Int(progress.fractionCompleted * 100)   // one report per percent
                guard let self, percent != self.last else { return }
                self.last = percent
                self.report(progress.fractionCompleted)
            }
        }
    }

    static func download(_ url: URL, to file: URL, size: Int64, progress: @escaping @Sendable (Double) -> Void) async throws {
        let observer = ProgressObserver(progress)
        let temporary: URL, response: URLResponse
        do {
            (temporary, response) = try await URLSession(configuration: .ephemeral).download(for: URLRequest(url: url), delegate: observer)
        } catch {
            try Task.checkCancellation()
            throw UpdateError("The download failed: \(error.localizedDescription)")
        }
        if let http = response as? HTTPURLResponse, http.statusCode != 200 {
            throw UpdateError("The download failed (the server answered \(http.statusCode)).")
        }
        try? FileManager.default.removeItem(at: file)
        try FileManager.default.moveItem(at: temporary, to: file)
        let got = (try FileManager.default.attributesOfItem(atPath: file.path)[.size] as? NSNumber)?.int64Value
        guard got == size else { throw UpdateError("The download is incomplete.") }
    }

    /// Opens `app` once this process has exited. The helper runs in its own session so
    /// that it outlives this app.
    static func relaunch(_ app: URL) {
        let script = "while /bin/kill -0 \"$1\" 2>/dev/null; do /bin/sleep 0.2; done; /usr/bin/open \"$0\""
        let arguments = ["/bin/sh", "-c", script, app.path, String(getpid())]
        var attributes: posix_spawnattr_t?
        posix_spawnattr_init(&attributes)
        posix_spawnattr_setflags(&attributes, Int16(POSIX_SPAWN_SETSID))
        var argv = arguments.map { strdup($0) } + [nil]
        defer { argv.forEach { free($0) }; posix_spawnattr_destroy(&attributes) }
        var pid = pid_t(0)
        _ = posix_spawn(&pid, "/bin/sh", nil, &attributes, &argv, nil)
    }
}

/// The small window shown while an update downloads and installs.
@MainActor
final class UpdatePanel: NSObject {
    private let panel: NSPanel
    private let label = NSTextField(labelWithString: "")
    private let bar = NSProgressIndicator()
    private let cancel = NSButton(title: "Cancel", target: nil, action: nil)
    private let release: Updates.Release
    var onCancel: (() -> Void)?

    init(release: Updates.Release) {
        self.release = release
        panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 400, height: 112), styleMask: [.titled], backing: .buffered, defer: false)
        super.init()
        panel.title = "Altium Launcher"
        label.frame = NSRect(x: 20, y: 76, width: 360, height: 18)
        bar.frame = NSRect(x: 20, y: 52, width: 360, height: 16)
        bar.style = .bar; bar.minValue = 0; bar.maxValue = 1; bar.isIndeterminate = false
        cancel.frame = NSRect(x: 296, y: 12, width: 90, height: 30)
        cancel.bezelStyle = .rounded
        cancel.target = self; cancel.action = #selector(cancelled)
        [label, bar, cancel].forEach { panel.contentView?.addSubview($0) }
        show(.downloading(0))
        panel.center()
        panel.makeKeyAndOrderFront(nil)
    }

    func show(_ stage: UpdateStage) {
        switch stage {
        case .downloading(let part):
            let done = Updates.megabytes(Int64(Double(release.size) * part)).replacingOccurrences(of: " MB", with: "")
            label.stringValue = "Downloading Altium Launcher \(release.version)… \(done) of \(Updates.megabytes(release.size))"
            bar.doubleValue = part
        case .checking, .installing:
            label.stringValue = "Installing Altium Launcher \(release.version)…"
            if !bar.isIndeterminate { bar.isIndeterminate = true; bar.startAnimation(nil) }
            if case .installing = stage { cancel.isEnabled = false }
        }
    }

    func close() { panel.close() }
    @objc private func cancelled() { cancel.isEnabled = false; onCancel?() }
}
