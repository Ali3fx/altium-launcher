// AltiumSetup: the set-up window of Lumen.app, which runs Altium Designer on the Mac.
//
// The app's launcher script turns into this program when something is missing
// (Rosetta, the Windows environment, Altium itself) or when Option is held while
// the app opens. All real work is done by Resources/support/engine.sh; this is the
// window in front of it. Model.swift talks to the engine, MainView.swift and
// Sheets.swift draw the window, Style.swift holds the shared look.
//
// Other ways to run it:
//   AltiumSetup --option-key-down          exit status 0 if Option is held (no window)
//   AltiumSetup --icon out.png             draw Lumen's app icon (1024 px) for the build
//   AltiumSetup --windows-icon X2.exe out.icns   a Windows program's icon as .icns (WindowsIcon.swift)
//   AltiumSetup --snapshot out.png [state] [light|dark]
//       draw the window into a picture and quit (for checking the layout). States:
//       fresh environment noaltium found installing problem ready running live,
//       and the sheets settings activity help about

import AppKit
import SwiftUI

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    var window: NSWindow!
    let model = Model()

    func applicationDidFinishLaunching(_ notification: Notification) {
        let hosting = NSHostingController(rootView: MainView(model: model))
        hosting.sizingOptions = []   // the window keeps the size set below
        window = NSWindow(contentViewController: hosting)
        window.title = "Lumen"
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

        // A small main menu, so Quit, Close, Settings and copying from Activity work.
        let main = NSMenu()
        let appItem = NSMenuItem(); main.addItem(appItem)
        let appMenu = NSMenu()
        appMenu.addItem(withTitle: "About Lumen", action: #selector(showAbout), keyEquivalent: "")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Settings…", action: #selector(showSettings), keyEquivalent: ",")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Quit Lumen", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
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
        help.addItem(withTitle: "Lumen Help", action: #selector(showHelp), keyEquivalent: "?")
        help.addItem(withTitle: "Activity", action: #selector(showActivity), keyEquivalent: "")
        helpItem.submenu = help
        NSApp.mainMenu = main
    }

    @objc func showAbout() { model.sheet = .about }
    @objc func showSettings() { model.sheet = .settings }
    @objc func showHelp() { model.sheet = .help }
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
        model.problem = "Wine could not create the environment (see ~/Library/Logs/Lumen/setup.log)"
        model.failedStep = .environment
    case "running":
        s.running = true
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
    case "activity": sheet = .activity; model.log = sampleLog
    case "help": sheet = .help
    case "about": sheet = .about
    default: break
    }
    model.status = s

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

/// Lumen's icon: one soft, glowing dot on a violet tile (the macOS icon grid: an 824 px
/// tile on a 1024 px canvas).
func lumenIcon(to path: String) {
    let side = 1024
    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: side, pixelsHigh: side, bitsPerSample: 8,
                                     samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                     colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
          let context = NSGraphicsContext(bitmapImageRep: rep) else { exit(1) }
    func rgb(_ hex: UInt32, _ alpha: CGFloat = 1) -> NSColor {
        NSColor(srgbRed: CGFloat((hex >> 16) & 0xff) / 255, green: CGFloat((hex >> 8) & 0xff) / 255,
                blue: CGFloat(hex & 0xff) / 255, alpha: alpha)
    }
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = context
    let tile = NSRect(x: 100, y: 100, width: 824, height: 824)
    let shape = NSBezierPath(roundedRect: tile, xRadius: 186, yRadius: 186)
    // the tile and its drop shadow
    let shadow = NSShadow()
    shadow.shadowColor = NSColor.black.withAlphaComponent(0.30)
    shadow.shadowBlurRadius = 28
    shadow.shadowOffset = NSSize(width: 0, height: -12)
    NSGraphicsContext.saveGraphicsState()
    shadow.set()
    rgb(0x22186B).setFill()
    shape.fill()
    NSGraphicsContext.restoreGraphicsState()
    NSGradient(colors: [rgb(0x6152E3), rgb(0x4234C4), rgb(0x22186B)])!.draw(in: shape, angle: -90)
    // the glow, and a faint top highlight
    NSGraphicsContext.saveGraphicsState()
    shape.addClip()
    let center = NSPoint(x: 512, y: 512)
    NSGradient(colors: [rgb(0xFFFFFF, 0.55), rgb(0xBDB4FF, 0.20), rgb(0xBDB4FF, 0)],
               atLocations: [0, 0.42, 1], colorSpace: .sRGB)!
        .draw(fromCenter: center, radius: 0, toCenter: center, radius: 370, options: [])
    NSGradient(starting: NSColor.white.withAlphaComponent(0.10), ending: NSColor.white.withAlphaComponent(0))!
        .draw(in: NSRect(x: 100, y: 620, width: 824, height: 304), angle: -90)
    NSGraphicsContext.restoreGraphicsState()
    // the dot
    let dot = NSBezierPath(ovalIn: NSRect(x: center.x - 148, y: center.y - 148, width: 296, height: 296))
    NSGraphicsContext.saveGraphicsState()
    dot.addClip()
    NSGradient(colors: [.white, rgb(0xE4DFFF)])!.draw(in: dot.bounds, angle: -90)
    NSGraphicsContext.restoreGraphicsState()
    NSGraphicsContext.restoreGraphicsState()
    guard let png = rep.representation(using: .png, properties: [:]) else { exit(1) }
    try? png.write(to: URL(fileURLWithPath: path))
}

// MARK: - Entry

let arguments = CommandLine.arguments
if let index = arguments.firstIndex(where: { $0 == "--icon" || $0 == "--neutral-icon" }), index + 1 < arguments.count {
    lumenIcon(to: arguments[index + 1])
    exit(0)
}
if let index = arguments.firstIndex(of: "--windows-icon"), index + 2 < arguments.count {
    exit(WindowsIcon.writeICNS(fromExecutable: arguments[index + 1], to: arguments[index + 2]) ? 0 : 1)
}
if arguments.contains("--option-key-down") {
    exit(CGEventSource.flagsState(.combinedSessionState).contains(.maskAlternate) ? 0 : 1)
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
