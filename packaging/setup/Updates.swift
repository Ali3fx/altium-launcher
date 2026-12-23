// Update checks against this project's GitHub releases. Only the public releases API is
// read (an ordinary HTTPS request); nothing about this Mac or its user is sent. An update
// is a new app from the release page: replacing the app keeps the Windows environment,
// Altium and its settings, which live in Application Support.

import AppKit
import Foundation

@MainActor
enum Updates {
    nonisolated static let repository = "Ali3fx/altium-launcher"
    nonisolated static let projectPage = URL(string: "https://github.com/\(repository)")!
    /// The author's Buy Me a Coffee page (SupportCard, About, the app menu).
    nonisolated static let supportPage = URL(string: "https://buymeacoffee.com/ali3fx")!
    nonisolated static let releasesPage = URL(string: "https://github.com/\(repository)/releases/latest")!
    private static let lastCheckKey = "lastUpdateCheck"
    private static let skippedKey = "skippedVersion"

    struct Release: Sendable { let version: String; let page: URL }

    /// At most once a day, quietly: says something only when a newer version is out.
    static func checkInBackground(current: String) {
        guard current != "dev" else { return }
        let defaults = UserDefaults.standard
        if let last = defaults.object(forKey: lastCheckKey) as? Date, Date().timeIntervalSince(last) < 86_400 { return }
        Task {
            guard let latest = await latestRelease() else { return }
            defaults.set(Date(), forKey: lastCheckKey)
            if isNewer(latest.version, than: current), defaults.string(forKey: skippedKey) != latest.version {
                offer(latest, current: current, quiet: true)
            }
        }
    }

    /// From the menu: always answers.
    static func checkNow(current: String) {
        Task {
            guard let latest = await latestRelease() else {
                alert("Couldn’t check for updates", "GitHub could not be reached, or no release has been published yet.")
                return
            }
            UserDefaults.standard.set(Date(), forKey: lastCheckKey)
            if isNewer(latest.version, than: current) { offer(latest, current: current, quiet: false) }
            else { alert("Altium Launcher is up to date", "Version \(current) is the newest release.") }
        }
    }

    nonisolated static func latestRelease() async -> Release? {
        var request = URLRequest(url: URL(string: "https://api.github.com/repos/\(repository)/releases/latest")!)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("AltiumLauncher", forHTTPHeaderField: "User-Agent")
        request.timeoutInterval = 15
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode == 200,
              let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let tag = json["tag_name"] as? String else { return nil }
        let page = (json["html_url"] as? String).flatMap { URL(string: $0) } ?? releasesPage
        return Release(version: tag.hasPrefix("v") ? String(tag.dropFirst()) : tag, page: page)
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

    private static func offer(_ release: Release, current: String, quiet: Bool) {
        let alert = NSAlert()
        alert.messageText = "Altium Launcher \(release.version) is available"
        alert.informativeText = "You have \(current). Download the new version and replace the app in Applications; your Windows environment, Altium and its settings stay as they are."
        alert.addButton(withTitle: "Download")
        alert.addButton(withTitle: "Later")
        if quiet { alert.addButton(withTitle: "Skip This Version") }
        switch alert.runModal() {
        case .alertFirstButtonReturn: NSWorkspace.shared.open(release.page)
        case .alertThirdButtonReturn: UserDefaults.standard.set(release.version, forKey: skippedKey)
        default: break
        }
    }

    private static func alert(_ title: String, _ text: String) {
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = text
        alert.runModal()
    }
}
