// Offers to move Altium Launcher into Applications when it was opened from anywhere else
// (the disk image, Downloads). macOS runs an app opened from there from a random read-only
// copy (App Translocation), and the Altium Designer app that Altium Launcher makes would point
// at a path that is gone by the next start.

import AppKit
import Darwin

@MainActor
enum Relocation {
    private static let skipKey = "DoNotOfferMoveToApplications"

    /// True when the app is being moved and relaunched; the caller then shows nothing else.
    static func offerIfNeeded() -> Bool {
        let running = Bundle.main.bundleURL
        let source = originalURL(of: running) ?? running
        let home = FileManager.default.homeDirectoryForCurrentUser.path
        let path = source.resolvingSymlinksInPath().path
        if path.hasPrefix("/Applications/") || path.hasPrefix(home + "/Applications/") { return false }
        if UserDefaults.standard.bool(forKey: skipKey) { return false }

        let alert = NSAlert()
        alert.messageText = "Move Altium Launcher to the Applications folder?"
        alert.informativeText = "It is running from “\(source.deletingLastPathComponent().lastPathComponent)”. "
            + "From the Applications folder it keeps working after this disk image is ejected, and the "
            + "Altium Designer app it makes keeps finding it."
        alert.addButton(withTitle: "Move to Applications")
        alert.addButton(withTitle: "Not Now")
        alert.showsSuppressionButton = true
        alert.suppressionButton?.title = "Don’t ask again"
        NSApp.activate(ignoringOtherApps: true)
        let answer = alert.runModal()
        if alert.suppressionButton?.state == .on { UserDefaults.standard.set(true, forKey: skipKey) }
        guard answer == .alertFirstButtonReturn else { return false }

        let folder = FileManager.default.isWritableFile(atPath: "/Applications")
            ? URL(fileURLWithPath: "/Applications")
            : URL(fileURLWithPath: home).appendingPathComponent("Applications")
        let destination = folder.appendingPathComponent(source.lastPathComponent)
        let panel = progressPanel()
        Task.detached {
            let error = copy(source, to: destination, folder: folder)
            await MainActor.run {
                panel.close()
                if let error {
                    let failed = NSAlert()
                    failed.messageText = "Altium Launcher could not be moved"
                    failed.informativeText = "\(error)\n\nDrag it onto the Applications folder in Finder instead."
                    failed.runModal()
                    NSApp.terminate(nil)
                    return
                }
                relaunch(destination, removing: source)
            }
        }
        return true
    }

    /// The copy in Applications. An older copy there goes to the Trash first.
    nonisolated private static func copy(_ source: URL, to destination: URL, folder: URL) -> String? {
        let files = FileManager.default
        do {
            try files.createDirectory(at: folder, withIntermediateDirectories: true)
            if files.fileExists(atPath: destination.path) { try files.trashItem(at: destination, resultingItemURL: nil) }
            try files.copyItem(at: source, to: destination)
        } catch {
            return error.localizedDescription
        }
        // As when the app is dragged there in Finder: the copy runs from where it is, not from a
        // translocated copy. This app has already passed Gatekeeper to get here.
        let xattr = Process()
        xattr.executableURL = URL(fileURLWithPath: "/usr/bin/xattr")
        xattr.arguments = ["-d", "-r", "com.apple.quarantine", destination.path]
        try? xattr.run(); xattr.waitUntilExit()
        return nil
    }

    private static func relaunch(_ app: URL, removing old: URL) {
        let configuration = NSWorkspace.OpenConfiguration()
        configuration.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: app, configuration: configuration) { _, _ in
            DispatchQueue.main.async {
                // Leave the disk image alone (read-only); a copy in Downloads goes to the Trash.
                if FileManager.default.isWritableFile(atPath: old.deletingLastPathComponent().path) {
                    try? FileManager.default.trashItem(at: old, resultingItemURL: nil)
                }
                NSApp.terminate(nil)
            }
        }
    }

    private static func progressPanel() -> NSPanel {
        let panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 340, height: 76), styleMask: [.titled], backing: .buffered, defer: false)
        panel.title = "Altium Launcher"
        let spinner = NSProgressIndicator(frame: NSRect(x: 20, y: 26, width: 24, height: 24))
        spinner.style = .spinning
        spinner.startAnimation(nil)
        let label = NSTextField(labelWithString: "Copying Altium Launcher to Applications…")
        label.frame = NSRect(x: 56, y: 28, width: 270, height: 20)
        panel.contentView?.addSubview(spinner)
        panel.contentView?.addSubview(label)
        panel.center()
        panel.makeKeyAndOrderFront(nil)
        return panel
    }

    /// Where a translocated app really is (Security framework, looked up at run time as
    /// Sparkle and LetsMove do).
    private static func originalURL(of url: URL) -> URL? {
        typealias IsTranslocated = @convention(c) (CFURL, UnsafeMutablePointer<Bool>, UnsafeMutablePointer<Unmanaged<CFError>?>?) -> Bool
        typealias OriginalPath = @convention(c) (CFURL, UnsafeMutablePointer<Unmanaged<CFError>?>?) -> Unmanaged<CFURL>?
        guard let security = dlopen("/System/Library/Frameworks/Security.framework/Security", RTLD_LAZY),
              let isSymbol = dlsym(security, "SecTranslocateIsTranslocatedURL"),
              let originalSymbol = dlsym(security, "SecTranslocateCreateOriginalPathForURL") else { return nil }
        var translocated = false
        guard unsafeBitCast(isSymbol, to: IsTranslocated.self)(url as CFURL, &translocated, nil), translocated,
              let original = unsafeBitCast(originalSymbol, to: OriginalPath.self)(url as CFURL, nil) else { return nil }
        return original.takeRetainedValue() as URL
    }
}
