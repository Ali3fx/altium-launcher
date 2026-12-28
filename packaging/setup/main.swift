// AltiumLauncher: the set-up window of Altium Launcher.app, which runs Altium Designer on the Mac.
//
// The app's launcher script turns into this program when something is missing
// (Rosetta, the Windows environment, Altium itself) or when Option is held while
// the app opens. All real work is done by Resources/support/engine.sh; this is the
// window in front of it. Model.swift talks to the engine, MainView.swift and
// Sheets.swift draw the window, Style.swift holds the shared look.
//
// Other ways to run it:
//   AltiumLauncher --option-key-down          exit status 0 if Option is held (no window)
//   AltiumLauncher --icon out.png             draw Altium Launcher's app icon (1024 px) for the build
//   AltiumLauncher --windows-icon X2.exe out.icns   a Windows program's icon as .icns (WindowsIcon.swift)
//   AltiumLauncher --uninstall [--all]        what Settings › Uninstall does, without asking: Altium
//       Designer, the Windows environment and the logs go to the Trash; with --all this app too
//   AltiumLauncher --update [--no-relaunch]   what Check for Updates… › Install Update does, without
//       asking: installs the newest release over this app and opens it again
//   AltiumLauncher --show settings|activity|help|about   open with that sheet up (for checking
//       how it looks in a live, selected window; does not offer to move to Applications)
//   AltiumLauncher --snapshot out.png [state] [light|dark]
//       draw the window into a picture and quit (for checking the layout). States:
//       fresh environment outdated updating noaltium found installing problem ready returning running live,
//       the sheets settings activity help about, and uninstall (the question before uninstalling)

import AppKit
import SwiftUI

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    var window: NSWindow!
    let model = Model()

    func applicationDidFinishLaunching(_ notification: Notification) {
        let arguments = CommandLine.arguments
        let show = arguments.firstIndex(of: "--show").flatMap { $0 + 1 < arguments.count ? Model.Sheet(rawValue: arguments[$0 + 1]) : nil }
        if show == nil && Relocation.offerIfNeeded() { return }   // moving itself to Applications, then relaunching
        let hosting = NSHostingController(rootView: MainView(model: model))
        hosting.sizingOptions = []   // the window keeps the size set below
        window = NSWindow(contentViewController: hosting)
        window.title = "Altium Launcher"
        window.styleMask = [.titled, .closable, .miniaturizable, .fullSizeContentView]
        window.titlebarAppearsTransparent = true
        window.titleVisibility = .hidden
        window.isMovableByWindowBackground = true
        // Exactly the designed size: SwiftUI's fitting size also counts the title bar's inset.
        window.setContentSize(NSSize(width: Style.windowWidth, height: Style.windowHeight))
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        model.start()
        if let show { model.sheet = show }

        // A small main menu, so Quit, Close, Settings and copying from Activity work.
        let main = NSMenu()
        let appItem = NSMenuItem(); main.addItem(appItem)
        let appMenu = NSMenu()
        appMenu.addItem(withTitle: "About Altium Launcher", action: #selector(showAbout), keyEquivalent: "")
        appMenu.addItem(withTitle: "Check for Updates…", action: #selector(checkForUpdates), keyEquivalent: "")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Settings…", action: #selector(showSettings), keyEquivalent: ",")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Quit Altium Launcher", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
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
        let helpItem = NSMenuItem(); main.addItem(helpItem)
        let help = NSMenu(title: "Help")
        help.addItem(withTitle: "Altium Launcher Help", action: #selector(showHelp), keyEquivalent: "?")
        help.addItem(withTitle: "Activity", action: #selector(showActivity), keyEquivalent: "")
        help.addItem(.separator())
        help.addItem(withTitle: "Project on GitHub", action: #selector(openProjectPage), keyEquivalent: "")
        helpItem.submenu = help
        NSApp.mainMenu = main
        Updates.checkInBackground(model: model)
    }

    @objc func showAbout() { model.sheet = .about }
    @objc func checkForUpdates() { Updates.checkNow(model: model) }
    @objc func showSettings() { model.sheet = .settings }
    @objc func showHelp() { model.sheet = .help }
    @objc func openProjectPage() { NSWorkspace.shared.open(Updates.projectPage) }
    @objc func showActivity() { model.sheet = .activity }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

// MARK: - Snapshots

@MainActor
func snapshot(to path: String, state: String, appearance: String) {
    let model = Model()
    model.fake = true
    model.loaded = true
    var s = Status(rosetta: true, prefix: "ready", altium: "/x/X2.exe", altiumVersion: "26.12.2",
                   running: false, spaceMouseDriver: true, spaceMouseAvailable: true, spaceMouseOn: true,
                   scale: 2, altiumApp: "/Applications/Altium Designer.app", altiumAppState: "current",
                   data: "/tmp", logs: "/tmp")
    let sampleLog = ["— install · 21:04 —", "Altium's installer is opening. Sign in and finish it in its own window.",
                     "Altium Designer is installed: C:\\Program Files\\Altium\\AD26\\X2.exe"]
    var sheet: Model.Sheet? = nil
    switch state {
    case "fresh":
        s = Status(); s.spaceMouseDriver = true; s.spaceMouseAvailable = true
    case "environment":
        s.prefix = "missing"; s.altium = nil; s.spaceMouseOn = false
    case "outdated":           // after an update with newer settings, if applying them failed and was dismissed
        s.prefix = "unconfigured"
    case "updating":           // the same, while they are applied
        s.prefix = "unconfigured"
        model.working = .environment
        model.note = "Applying this version’s settings. This takes a few seconds."
        model.lastLine = "Applying the settings Altium needs."
    case "noaltium":
        s.altium = nil; s.spaceMouseOn = false
    case "found":
        s.altium = nil; s.spaceMouseOn = false
        model.foundInstaller = URL(fileURLWithPath: NSHomeDirectory() + "/Downloads/AltiumDesignerSetup_26_12_2.exe")
    case "installing":
        s.altium = nil; s.spaceMouseOn = false
        model.working = .altium
        model.note = "Altium’s installer is open in its own window. Sign in there and follow its steps."
        model.lastLine = "Altium's installer is opening. Sign in and finish it in its own window."
        model.started = Date().addingTimeInterval(-74)
    case "problem":
        s.prefix = "missing"; s.altium = nil
        model.problem = "Wine could not create the environment (see ~/Library/Logs/Altium Launcher/setup.log)"
        model.failedStep = .environment
    case "running":
        s.running = true
    case "returning":   // ready, and Altium has run before
        model.altiumHasRun = true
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
        model.foundInstaller = Model.findInstaller()
    case "settings": sheet = .settings
    case "applying": sheet = .settings; model.chore = .settings; model.applying = .macShortcuts(true)
    case "activity": sheet = .activity; model.log = sampleLog
    case "help": sheet = .help
    case "about": sheet = .about
    default: break
    }
    model.status = s

    if state == "uninstall" {   // an alert, not a view of ours: draw its window's contents
        let (alert, _, _) = SettingsSheet.uninstallAlert(installer: URL(fileURLWithPath: NSHomeDirectory() + "/Downloads/AltiumDesignerSetup_26_12_2.exe"))
        alert.window.appearance = NSAppearance(named: appearance == "light" ? .aqua : .darkAqua)
        alert.layout()
        guard let content = alert.window.contentView, let rep = content.bitmapImageRepForCachingDisplay(in: content.bounds) else { exit(1) }
        content.cacheDisplay(in: content.bounds, to: rep)
        guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
        try? png.write(to: URL(fileURLWithPath: path))
        exit(0)
    }

    let root: AnyView
    switch sheet {
    case .settings: root = AnyView(SettingsSheet(model: model).background(Color(nsColor: .windowBackgroundColor)))
    case .activity: root = AnyView(ActivitySheet(model: model).background(Color(nsColor: .windowBackgroundColor)))
    case .help: root = AnyView(HelpSheet(model: model).background(Color(nsColor: .windowBackgroundColor)))
    case .about: root = AnyView(AboutSheet(model: model).background(Color(nsColor: .windowBackgroundColor)))
    case nil: root = AnyView(MainView(model: model))
    }
    let view = NSHostingView(rootView: root)
    view.appearance = NSAppearance(named: appearance == "light" ? .aqua : .darkAqua)
    let size = sheet == nil ? NSSize(width: Style.windowWidth, height: Style.windowHeight) : view.fittingSize
    view.frame = NSRect(origin: .zero, size: size)
    let window = NSWindow(contentRect: view.frame, styleMask: [.titled, .fullSizeContentView], backing: .buffered, defer: false)
    window.appearance = view.appearance
    window.contentView = view
    view.layoutSubtreeIfNeeded()
    RunLoop.current.run(until: Date().addingTimeInterval(0.2))
    guard let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { exit(1) }
    view.cacheDisplay(in: view.bounds, to: rep)
    guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
    try? png.write(to: URL(fileURLWithPath: path))
}

/// Altium Launcher's icon: three stacked plates on a teal tile, a nod to a board's layer
/// stack. The macOS icon grid: an 824 px tile on a 1024 px canvas.
func launcherIcon(to path: String) {
    let side = 1024
    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: side, pixelsHigh: side, bitsPerSample: 8,
                                     samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                     colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
          let context = NSGraphicsContext(bitmapImageRep: rep) else { exit(1) }
    let c = context.cgContext
    let space = CGColorSpace(name: CGColorSpace.sRGB)!
    func rgb(_ hex: UInt32, _ alpha: CGFloat = 1) -> CGColor {
        CGColor(srgbRed: CGFloat((hex >> 16) & 0xff) / 255, green: CGFloat((hex >> 8) & 0xff) / 255,
                blue: CGFloat(hex & 0xff) / 255, alpha: alpha)
    }
    func gradient(_ colors: [CGColor]) -> CGGradient { CGGradient(colorsSpace: space, colors: colors as CFArray, locations: nil)! }
    // the tile: Apple's grid (824 px, corner radius 186). macOS 26+ shows icons of another
    // shape (a superellipse, for one) shrunk on a grey or black plate.
    let tile = CGPath(roundedRect: CGRect(x: 100, y: 100, width: 824, height: 824), cornerWidth: 186, cornerHeight: 186, transform: nil)
    c.saveGState()
    c.setShadow(offset: CGSize(width: 0, height: -14), blur: 34, color: rgb(0x000000, 0.32))
    c.addPath(tile); c.setFillColor(rgb(0x075E78)); c.fillPath()
    c.restoreGState()
    c.saveGState(); c.addPath(tile); c.clip()
    c.drawLinearGradient(gradient([rgb(0x16C7B4), rgb(0x075E78)]), start: CGPoint(x: 512, y: 924), end: CGPoint(x: 512, y: 100), options: [])
    let glow = CGPoint(x: 512, y: 860)
    c.drawRadialGradient(gradient([rgb(0x9CFFF0, 0.55), rgb(0x9CFFF0, 0)]), startCenter: glow, startRadius: 0,
                         endCenter: glow, endRadius: 520, options: [])
    c.restoreGState()
    // the plates: rounded rhombi, back to front, each more opaque
    func plate(_ cy: CGFloat) -> CGPath {
        let w: CGFloat = 300, h: CGFloat = 170
        let corners = [CGPoint(x: 512, y: cy + h), CGPoint(x: 512 + w, y: cy), CGPoint(x: 512, y: cy - h), CGPoint(x: 512 - w, y: cy)]
        let p = CGMutablePath()
        p.move(to: CGPoint(x: (corners[3].x + corners[0].x) / 2, y: (corners[3].y + corners[0].y) / 2))
        for i in 0..<4 { p.addArc(tangent1End: corners[i], tangent2End: corners[(i + 1) % 4], radius: 46) }
        p.closeSubpath()
        return p
    }
    let plates: [(CGFloat, CGFloat, UInt32, UInt32)] = [(340, 0.45, 0xBFF7EF, 0x8FE3DA), (460, 0.72, 0xE4FFFB, 0xB5F0E8),
                                                        (580, 1, 0xFFFFFF, 0xDDF8F4)]
    for (cy, alpha, top, bottom) in plates {
        c.saveGState()
        c.setShadow(offset: CGSize(width: 0, height: -18), blur: 36, color: rgb(0x02303D, 0.45))
        c.addPath(plate(cy)); c.setFillColor(rgb(top, alpha)); c.fillPath()
        c.restoreGState()
        c.saveGState(); c.addPath(plate(cy)); c.clip(); c.setAlpha(alpha)
        c.drawLinearGradient(gradient([rgb(top), rgb(bottom)]), start: CGPoint(x: 512, y: cy + 170), end: CGPoint(x: 512, y: cy - 170), options: [])
        c.restoreGState()
    }
    guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
    try? png.write(to: URL(fileURLWithPath: path))
}

// MARK: - Entry

let arguments = CommandLine.arguments
if let index = arguments.firstIndex(where: { $0 == "--icon" || $0 == "--neutral-icon" }), index + 1 < arguments.count {
    launcherIcon(to: arguments[index + 1])
    exit(0)
}
if let index = arguments.firstIndex(of: "--windows-icon"), index + 2 < arguments.count {
    exit(WindowsIcon.writeICNS(fromExecutable: arguments[index + 1], to: arguments[index + 2]) ? 0 : 1)
}
if arguments.contains("--option-key-down") {
    exit(CGEventSource.flagsState(.combinedSessionState).contains(.maskAlternate) ? 0 : 1)
}

if arguments.contains("--uninstall") {
    let all = arguments.contains("--all")
    Task { @MainActor in
        let model = Model()
        let extra = all ? [model.appPath] : []
        let (code, moved, failed) = await model.removeEverything(extra: extra) { print($0) }
        moved.forEach { print("Moved to the Trash: \($0)") }
        if code == 0 { failed.forEach { FileHandle.standardError.write(Data(($0 + "\n").utf8)) } }
        exit(code != 0 || !failed.isEmpty ? 1 : 0)
    }
    RunLoop.main.run()
}

if arguments.contains("--update") {
    setvbuf(stdout, nil, _IOLBF, 0)   // each line as it happens, also into a pipe
    Task { @MainActor in
        let model = Model()
        guard let release = await Updates.latestRelease() else { print("Could not check for updates."); exit(1) }
        guard Updates.isNewer(release.version, than: model.appVersion) else {
            print("Altium Launcher \(model.appVersion) is the newest release."); exit(0)
        }
        let bundle = URL(fileURLWithPath: model.appPath)
        do {
            try await UpdateInstaller.install(release, over: bundle, engine: model.engine) { stage in
                switch stage {
                case .downloading(let part): if Int(part * 100) % 10 == 0 { print("Downloading \(release.version): \(Int(part * 100)) %") }
                case .checking: print("Checking the download")
                case .installing: print("Installing")
                }
            }
        } catch {
            let reason = (error as? UpdateError)?.text ?? error.localizedDescription
            FileHandle.standardError.write(Data((reason + "\n").utf8))
            exit(1)
        }
        print("Altium Launcher is now \(release.version).")
        if !arguments.contains("--no-relaunch") { UpdateInstaller.relaunch(bundle) }
        exit(0)
    }
    RunLoop.main.run()
}

let app = NSApplication.shared
if let index = arguments.firstIndex(of: "--snapshot"), index + 1 < arguments.count {
    app.setActivationPolicy(.prohibited)
    let state = index + 2 < arguments.count ? arguments[index + 2] : "ready"
    let appearance = index + 3 < arguments.count ? arguments[index + 3] : "dark"
    MainActor.assumeIsolated { snapshot(to: arguments[index + 1], state: state, appearance: appearance) }
    exit(0)
}
let delegate = MainActor.assumeIsolated { AppDelegate() }
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
