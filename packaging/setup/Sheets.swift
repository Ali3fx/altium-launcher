// Settings, Activity (the engine's output), Help and About.

import AppKit
import SwiftUI

struct SettingsSheet: View {
    @ObservedObject var model: Model

    var body: some View {
        let s = model.status
        let hasEnvironment = s.prefix != "missing"
        VStack(spacing: 0) {
            SheetHeader(title: "Settings") { model.sheet = nil }
            Form {
                Section {
                    HStack(spacing: 10) {
                        Text("Version \(model.appVersion)")
                        Spacer()
                        if model.checkingForUpdates { ProgressView().controlSize(.small) }
                        Button("Check for Updates…") { Updates.checkNow(model: model) }
                            .disabled(!model.idle || model.checkingForUpdates)
                    }
                } header: { Text("Altium Launcher") }

                Section {
                    LabeledContent("Installed version", value: s.altium == nil ? "Not installed"
                                   : (s.altiumVersion.isEmpty ? "Unknown" : s.altiumVersion))
                    HStack {
                        Text(model.foundInstaller.map { "Found \($0.lastPathComponent)" } ?? "Use a newer installer from altium.com to update.")
                            .font(Style.font(12)).foregroundStyle(.secondary).lineLimit(1).truncationMode(.middle)
                        Spacer()
                        Button(s.altium == nil ? "Install…" : "Update or Reinstall…") {
                            model.sheet = nil
                            if model.foundInstaller != nil && s.altium == nil { model.installFoundInstaller() } else { model.chooseInstaller() }
                        }
                        .disabled(!model.idle || s.prefix != "ready")
                    }
                } header: { Text("Altium Designer") }

                Section {
                    HStack(spacing: 10) {
                        Text("Resolution")
                        Spacer()
                        if case .scale = model.applying { ProgressView().controlSize(.small) }
                        Picker("Resolution", selection: Binding(get: { model.shownScale }, set: { model.setScale($0) })) {
                            Text("Sharp (Retina)").tag(2)
                            Text("Standard").tag(1)
                        }
                        .pickerStyle(.segmented).labelsHidden().fixedSize().tint(Style.accent)
                        .disabled(!model.idle || !hasEnvironment)
                    }
                } header: { Text("Display") } footer: {
                    Text("Sharp draws Altium at the full resolution of a Retina screen. Standard is for screens that are not Retina. Takes effect the next time Altium starts.")
                        .font(Style.font(11.5)).foregroundStyle(.secondary)
                }

                Section {
                    HStack(spacing: 10) {
                        Text("Use Mac shortcuts")
                        Spacer()
                        if case .macShortcuts = model.applying { ProgressView().controlSize(.small) }
                        Toggle("Use Mac shortcuts", isOn: Binding(get: { model.shownMacShortcuts }, set: { model.setMacShortcuts($0) }))
                            .labelsHidden().tint(Style.accent)
                            .disabled(!model.idle || !hasEnvironment)
                    }
                } header: { Text("Keyboard") } footer: {
                    Text("Command works as Ctrl in Altium, so Command-S saves. The left Option key becomes Alt; the right one still types special characters. Takes effect the next time Altium starts.")
                        .font(Style.font(11.5)).foregroundStyle(.secondary)
                }

                Section {
                    HStack(spacing: 10) {
                        Text("Use a 3Dconnexion SpaceMouse")
                        Spacer()
                        if case .spaceMouse = model.applying { ProgressView().controlSize(.small) }
                        Toggle("Use a 3Dconnexion SpaceMouse", isOn: Binding(get: { model.shownSpaceMouse }, set: { model.setSpaceMouse($0) }))
                            .labelsHidden().tint(Style.accent)
                            .disabled(!model.idle || !hasEnvironment || !s.spaceMouseAvailable || !s.spaceMouseDriver)
                    }
                } header: { Text("SpaceMouse") } footer: {
                    Text(s.spaceMouseDriver
                         ? "Passes your SpaceMouse to Altium’s 3D view through 3Dconnexion’s driver for macOS."
                         : "Install 3DxWare for macOS from 3dconnexion.com first.")
                        .font(Style.font(11.5)).foregroundStyle(.secondary)
                }

                Section {
                    HStack {
                        Button("Re-apply Settings") { model.reapplySettings() }.disabled(!model.idle || !hasEnvironment)
                        Button("Show in Finder") { model.reveal(s.data + "/prefix") }.disabled(!hasEnvironment)
                        Spacer()
                        Button("Stop Windows Processes…", role: .destructive) { confirmStop() }
                            .disabled(!model.idle || !hasEnvironment)
                    }
                    HStack {
                        Text("Remove Altium Designer from this Mac")
                        Spacer()
                        Button("Uninstall…", role: .destructive) { confirmUninstall() }.disabled(!model.idle)
                    }
                } header: { Text("Windows environment") } footer: {
                    Text(model.chore != .none ? model.note
                         : "Re-apply Settings restores what this app sets up (Windows version, graphics, Altium’s browser). Stop ends everything running in the environment, Altium included.")
                        .font(Style.font(11.5)).foregroundStyle(.secondary)
                }
            }
            .formStyle(.grouped)
        }
        // On a small screen the sheet is shorter and its contents scroll.
        .frame(width: Style.sheetWidth, height: min(820, (NSScreen.main?.visibleFrame.height ?? 900) - 70))
    }

    /// Asks before uninstalling, with what goes and what stays. Everything goes to the
    /// Trash, so nothing is lost until the user empties it.
    private func confirmUninstall() {
        if model.status.running {
            let alert = NSAlert()
            alert.messageText = "Quit Altium Designer first"
            alert.informativeText = "Save your work and quit Altium Designer, then choose Uninstall again."
            alert.addButton(withTitle: "OK")
            alert.runModal()
            return
        }
        let (alert, launcher, installer) = SettingsSheet.uninstallAlert(installer: model.foundInstaller)
        guard alert.runModal() == .alertFirstButtonReturn else { return }
        model.uninstall(launcherToo: launcher.state == .on,
                        installer: installer?.state == .on ? model.foundInstaller : nil)
    }

    /// The question, with a tick box for this app and one for the installer if there is one.
    static func uninstallAlert(installer found: URL?) -> (NSAlert, NSButton, NSButton?) {
        let alert = NSAlert()
        alert.messageText = "Uninstall Altium Designer?"
        alert.informativeText = "Altium Designer, its Windows environment, its settings and the logs move to the Trash. "
            + "So does anything you saved inside Altium’s C: drive, such as Public Documents. "
            + "Files in your Mac’s own folders, like Documents, stay where they are.\n\n"
            + "You can take everything back out of the Trash until you empty it."
        alert.alertStyle = .warning
        let launcher = NSButton(checkboxWithTitle: "Also remove Altium Launcher", target: nil, action: nil)
        launcher.state = .on
        let boxes = NSStackView(views: [launcher])
        boxes.orientation = .vertical
        boxes.alignment = .leading
        boxes.spacing = 6
        var installer: NSButton? = nil
        if let found {
            let box = NSButton(checkboxWithTitle: "Also remove the installer (\(found.lastPathComponent))", target: nil, action: nil)
            box.state = .on
            box.lineBreakMode = .byTruncatingMiddle
            boxes.addArrangedSubview(box)
            installer = box
        }
        boxes.setFrameSize(boxes.fittingSize)
        alert.accessoryView = boxes
        alert.addButton(withTitle: "Uninstall")
        alert.addButton(withTitle: "Cancel")
        alert.buttons.first?.hasDestructiveAction = true
        return (alert, launcher, installer)
    }

    private func confirmStop() {
        let alert = NSAlert()
        alert.messageText = "Stop everything running in the Windows environment?"
        alert.informativeText = "If Altium Designer is running, it quits without saving."
        alert.alertStyle = .warning
        alert.addButton(withTitle: "Stop")
        alert.addButton(withTitle: "Cancel")
        alert.buttons.first?.hasDestructiveAction = true
        if alert.runModal() == .alertFirstButtonReturn { model.stopAll() }
    }
}

struct ActivitySheet: View {
    @ObservedObject var model: Model
    var body: some View {
        VStack(spacing: 0) {
            SheetHeader(title: "Activity") { model.sheet = nil }
            if let problem = model.problem {
                Notice(text: problem, symbol: "exclamationmark.triangle", tint: Style.warning)
                    .padding(.horizontal, 24).padding(.bottom, 10)
            }
            ScrollViewReader { proxy in
                ScrollView {
                    Text(model.log.isEmpty ? "Nothing has run yet in this window." : model.log.joined(separator: "\n"))
                        .font(.system(size: 11, design: .monospaced))
                        .foregroundStyle(.secondary)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .textSelection(.enabled)
                        .padding(12)
                    Color.clear.frame(height: 1).id("end")
                }
                .background(Color(nsColor: .textBackgroundColor), in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                .overlay { RoundedRectangle(cornerRadius: 10, style: .continuous).strokeBorder(.primary.opacity(0.08)) }
                .padding(.horizontal, 24)
                .onAppear { proxy.scrollTo("end", anchor: .bottom) }
                .onChange(of: model.log.count) { _ in proxy.scrollTo("end", anchor: .bottom) }
            }
            HStack {
                Text("Altium’s own output is in the log files, one per start.")
                    .font(Style.font(11.5)).foregroundStyle(.secondary)
                Spacer()
                Button("Open Log Folder") { model.open(model.status.logs) }.disabled(model.status.logs.isEmpty)
            }
            .padding(.horizontal, 24).padding(.vertical, 16)
        }
        .frame(width: Style.sheetWidth + 80, height: 520)
    }
}

struct HelpSheet: View {
    @ObservedObject var model: Model
    var body: some View {
        VStack(spacing: 0) {
            SheetHeader(title: "Help") { model.sheet = nil }
            ScrollView {
                VStack(alignment: .leading, spacing: 18) {
                    item("Where do I open Altium Designer?",
                         "From Applications, Launchpad or the Dock: Altium Launcher adds an Altium Designer app there, with Altium’s own icon. Altium Launcher itself is for set-up, settings and updates; if Altium Designer ever needs something, it opens Altium Launcher.") {
                        Button("Show Altium Designer") { model.reveal(model.status.altiumApp) }.disabled(!model.hasAltiumApp)
                    }
                    item("Where are my projects?",
                         "Altium sees a Windows C: drive inside the app’s data folder. Projects saved to Public Documents are in Altium Launcher › prefix › drive_c › users › Public › Documents.") {
                        Button("Show Public Documents") { model.reveal(model.documentsPath) }.disabled(model.documentsPath.isEmpty)
                    }
                    item("How do I update Altium?",
                         "Download a newer installer from altium.com and choose Settings › Update or Reinstall. The update that Altium offers in its own window can work too, but has had little testing here.")
                    item("Altium asks me to sign in or choose a licence.",
                         "That is Altium’s normal licensing, the same as on Windows. Sign in with your Altium account.")
                    item("Something looks wrong or Altium closes.",
                         "Each start writes a log file. Open the log folder from Activity and include the newest altium-….log when you report it.")
                    item("How do I remove everything?",
                         "Quit Altium and choose Settings › Uninstall. Altium Designer, its Windows environment and the logs move to the Trash, with everything saved inside Altium’s C: drive, and Altium Launcher too if you like. These are the folders it removes.") {
                        HStack {
                            Button("Show Data Folder") { model.reveal(model.status.data) }.disabled(model.status.data.isEmpty)
                            Button("Show Log Folder") { model.reveal(model.status.logs) }.disabled(model.status.logs.isEmpty)
                        }
                    }
                }
                .padding(.horizontal, 24).padding(.bottom, 24)
            }
        }
        .frame(width: Style.sheetWidth, height: 560)
    }

    private func item(_ question: String, _ answer: String) -> some View { item(question, answer) { EmptyView() } }

    private func item<Extra: View>(_ question: String, _ answer: String, @ViewBuilder extra: () -> Extra) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(question).font(Style.font(14, .semibold))
            Text(answer).font(Style.font(13)).foregroundStyle(.secondary).lineSpacing(2)
                .fixedSize(horizontal: false, vertical: true)
            extra().controlSize(.small).padding(.top, 2)
        }
    }
}

struct AboutSheet: View {
    @ObservedObject var model: Model
    var body: some View {
        VStack(spacing: 0) {
            SheetHeader(title: "About") { model.sheet = nil }
            VStack(spacing: 16) {
                AppIcon(size: 84)
                VStack(spacing: 4) {
                    Text("Altium Launcher").font(Style.font(20, .bold))
                    Text("Version \(model.appVersion)").font(Style.font(12)).foregroundStyle(.secondary)
                }
                Text("Altium Launcher runs Altium Designer on Apple Silicon through Wine (built from CodeWeavers’ CrossOver 26.3 source) under Rosetta 2, with Direct3D on Metal from DXMT.")
                    .font(Style.font(13)).foregroundStyle(.secondary).multilineTextAlignment(.center)
                    .fixedSize(horizontal: false, vertical: true)
                Notice(text: "This project is not made, endorsed or supported by Altium. It contains no Altium software: Altium Designer is installed with your own account and licence through Altium’s installer.",
                       symbol: "hand.raised")
                Card(inset: 14) {
                    VStack(alignment: .leading, spacing: 8) {
                        Text("Included").font(Style.font(13, .semibold))
                        Text("Altium Launcher is open source (LGPL 2.1 or later). Included: Wine, DXMT, MoltenVK, GnuTLS, Nettle, GMP, FreeType. Their licences and the source of the Wine changes come with the app.")
                            .font(Style.font(12)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                        HStack {
                            Button("Licences") { model.open((Bundle.main.resourcePath ?? "") + "/licenses") }
                            Button("Source") { model.open((Bundle.main.resourcePath ?? "") + "/source") }
                            Button("GitHub") { NSWorkspace.shared.open(Updates.projectPage) }
                        }
                        .controlSize(.small)
                    }
                }
                SupportCard()
            }
            .padding(.horizontal, 28).padding(.bottom, 24)
            Spacer(minLength: 0)
        }
        .frame(width: Style.sheetWidth, height: 650)
    }
}
