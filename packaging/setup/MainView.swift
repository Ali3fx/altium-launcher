// The main window: one screen per state (set up a step, a step running, a problem,
// ready, Altium running), with Settings, Activity, Help and About along the bottom.

import SwiftUI

struct MainView: View {
    @ObservedObject var model: Model
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        VStack(spacing: 0) {
            VStack(spacing: 20) {
                header
                details
                actions
                notice
            }
            .frame(maxWidth: Style.contentWidth)
            .padding(.top, 46)   // the transparent title bar is above this

            Spacer(minLength: 20)

            VStack(spacing: 12) {
                Text("Altium Launcher \(model.appVersion) · Not made or endorsed by Altium")
                    .font(Style.font(11)).foregroundStyle(.tertiary)
                HStack(spacing: 10) {
                    FooterTile(title: "Settings", symbol: "gearshape") { model.sheet = .settings }
                    FooterTile(title: "Activity", symbol: "list.bullet.rectangle") { model.sheet = .activity }
                    FooterTile(title: "Help", symbol: "questionmark.circle") { model.sheet = .help }
                    FooterTile(title: "About", symbol: "info.circle") { model.sheet = .about }
                }
            }
            .frame(maxWidth: Style.contentWidth)
            .padding(.bottom, 22)
        }
        .padding(.horizontal, 36)
        .frame(width: Style.windowWidth, height: Style.windowHeight)
        .ignoresSafeArea(.container, edges: .top)
        .background { WindowBackground() }
        .font(Style.font(13))
        .animation(reduceMotion ? nil : .easeInOut(duration: 0.2), value: model.screen)
        .sheet(item: $model.sheet) { sheet in
            switch sheet {
            case .settings: SettingsSheet(model: model)
            case .activity: ActivitySheet(model: model)
            case .help: HelpSheet(model: model)
            case .about: AboutSheet(model: model)
            }
        }
    }

    // MARK: Header

    private var header: some View {
        VStack(spacing: 18) {
            switch model.screen {
            case .ready: AppIcon(badge: "checkmark")
            case .running: AppIcon(badge: "play.fill", badgeColor: Style.accent)
            case .problem: AppIcon(badge: "exclamationmark", badgeColor: Style.warning)
            default: AppIcon()
            }
            Heading(title: title, subtitle: subtitle)
        }
    }

    private var title: String {
        switch model.screen {
        case .loading, .setup: return "Altium Launcher"
        case .working(.rosetta): return "Installing Rosetta"
        case .working(.environment): return model.settingsOutdated ? "Updating settings" : "Creating the Windows environment"
        case .working(.altium): return "Installing Altium Designer"
        case .problem(let step): return "\(step.title) didn’t finish"
        case .ready: return "Ready"
        case .running: return "Altium Designer is running"
        }
    }

    private var subtitle: String {
        let s = model.status
        switch model.screen {
        case .loading: return "Checking this Mac…"
        case .setup(.rosetta):
            return "Altium Designer on your Mac. Set up once, then it opens like any Mac app: no virtual machine, no Windows licence."
        case .setup(.environment):
            if model.settingsOutdated { return "This version has newer settings for Altium’s Windows environment. Your files and choices stay as they are." }
            return "Next, a private Windows environment for Altium. Nothing else on this Mac is changed."
        case .setup(.altium):
            return model.foundInstaller != nil
                ? "Altium’s installer is in your \(model.foundInstaller!.deletingLastPathComponent().lastPathComponent) folder. Install it to finish."
                : "Last step: Altium’s own installer. Download it with your Altium account and this window picks it up."
        case .working: return model.note
        case .problem: return model.problem ?? ""
        case .ready:
            let version = s.altiumVersion.isEmpty ? "" : " \(s.altiumVersion)"
            return "Altium Designer\(version) is set up and has its own app in Applications."
        case .running: return "It runs as its own app, with its own Dock icon. Altium Launcher stays here for settings."
        }
    }

    // MARK: Details

    @ViewBuilder private var details: some View {
        switch model.screen {
        case .loading:
            ProgressView().controlSize(.small)
        case .setup, .problem:
            StepsCard(model: model)
        case .working:
            VStack(spacing: 14) {
                StepsCard(model: model)
                ProgressLine(model: model)
            }
        case .ready, .running:
            ReadyCard(model: model)
        }
    }

    // MARK: Actions

    @ViewBuilder private var actions: some View {
        switch model.screen {
        case .setup(.rosetta):
            PrimaryButton(title: "Install Rosetta") { model.installRosetta() }
        case .setup(.environment):
            PrimaryButton(title: model.settingsOutdated ? "Apply Settings" : "Create Windows Environment") { model.createEnvironment() }
        case .setup(.altium):
            VStack(spacing: 12) {
                if let found = model.foundInstaller {
                    PrimaryButton(title: "Install Altium Designer") { model.installFoundInstaller() }
                    HStack(spacing: 6) {
                        Text(found.lastPathComponent).font(Style.font(12)).foregroundStyle(.secondary)
                            .lineLimit(1).truncationMode(.middle)
                        Text("·").foregroundStyle(.tertiary)
                        SecondaryButton(title: "Choose Another…") { model.chooseInstaller() }
                    }
                } else {
                    PrimaryButton(title: "Download the Installer", symbol: "arrow.down.circle") { model.openDownloadPage() }
                    SecondaryButton(title: "I already have it: Choose Installer…") { model.chooseInstaller() }
                }
            }
        case .problem:
            VStack(spacing: 12) {
                PrimaryButton(title: "Try Again", symbol: "arrow.clockwise") { model.retry() }
                HStack(spacing: 16) {
                    SecondaryButton(title: "Show Activity") { model.sheet = .activity }
                    SecondaryButton(title: "Dismiss") { model.dismissProblem() }
                }
            }
        case .ready:
            PrimaryButton(title: "Open Altium Designer") { model.startAltium() }
        case .running:
            PrimaryButton(title: "Show Altium Designer") { model.showAltium() }
        case .loading, .working:
            EmptyView()
        }
    }

    // MARK: Notice

    @ViewBuilder private var notice: some View {
        switch model.screen {
        case .setup(.rosetta):
            Notice(text: "You need an Altium account with a licence, and about 10 GB of free space for Altium and its Windows environment.",
                   symbol: "checklist")
        case .setup(.altium) where model.foundInstaller == nil:
            Notice(text: "altium.com asks you to sign in first. The installer is about 30\u{00A0}MB; it then downloads Altium itself, several GB.",
                   symbol: "person.crop.circle.badge.checkmark")
        case .working(.altium):
            Notice(text: "On the installer’s last page, untick “Launch Altium Designer”. When it closes, choose Open Altium Designer here.",
                   symbol: "lightbulb")
        case .ready where !model.altiumHasRun:   // the hint first; once Altium has run, the ask
            Notice(text: "Open Altium Designer from Applications, Launchpad or the Dock, like any app. Use Altium Launcher for settings and updates.",
                   symbol: "square.grid.2x2")
        case .ready, .running:
            SupportCard()
        default:
            EmptyView()
        }
    }
}

// MARK: - Parts

/// The three steps with their state.
struct StepsCard: View {
    @ObservedObject var model: Model
    var body: some View {
        Card(inset: 6) {
            VStack(spacing: 0) {
                ForEach(Step.allCases) { step in
                    StepRow(step: step, state: state(of: step), detail: detail(of: step))
                    if step != .altium { Divider().padding(.leading, 52) }
                }
            }
        }
    }

    private func state(of step: Step) -> StepRow.State {
        if model.working == step { return .working }
        if model.failedStep == step && model.problem != nil { return .failed }
        if model.isDone(step) { return .done }
        if case .setup(let current) = model.screen, current == step { return .current }
        return .pending
    }

    private func detail(of step: Step) -> String {
        let s = model.status
        switch step {
        case .rosetta:
            return s.rosetta ? "Installed" : "Apple’s translator for Intel apps. Installing it accepts Apple’s licence."
        case .environment:
            switch s.prefix {
            case "ready": return "Ready"
            case "unconfigured": return "Installed; this version’s settings still need to be applied"
            default: return "A private folder that looks like Windows to Altium"
            }
        case .altium:
            if s.altium != nil { return s.altiumVersion.isEmpty ? "Installed" : "Version \(s.altiumVersion)" }
            return "Installed by Altium’s own installer, with your account"
        }
    }
}

struct StepRow: View {
    enum State { case done, current, working, pending, failed }
    let step: Step
    let state: State
    let detail: String
    @Environment(\.colorScheme) private var scheme

    var body: some View {
        HStack(alignment: .center, spacing: 14) {
            mark.frame(width: 26, height: 26)
            VStack(alignment: .leading, spacing: 2) {
                Text(step.title).font(Style.font(14, .semibold))
                    .foregroundStyle(state == .pending ? .secondary : .primary)
                Text(detail).font(Style.font(12.5)).foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 0)
        }
        .padding(.horizontal, 12).padding(.vertical, 11)
        .accessibilityElement(children: .combine)
    }

    @ViewBuilder private var mark: some View {
        switch state {
        case .done:
            Image(systemName: "checkmark.circle.fill").font(.system(size: 22)).foregroundStyle(Style.success)
        case .working:
            ProgressView().controlSize(.small)
        case .failed:
            Image(systemName: "exclamationmark.circle.fill").font(.system(size: 22)).foregroundStyle(Style.warning)
        case .current:
            Text("\(step.rawValue + 1)").font(Style.font(13, .bold)).foregroundStyle(.white)
                .frame(width: 24, height: 24).background(Style.accent, in: Circle())
        case .pending:
            Text("\(step.rawValue + 1)").font(Style.font(13, .semibold)).foregroundStyle(.tertiary)
                .frame(width: 24, height: 24).overlay(Circle().strokeBorder(.tertiary, lineWidth: 1.5))
        }
    }
}

/// Elapsed time and the engine's latest line while a step runs.
struct ProgressLine: View {
    @ObservedObject var model: Model
    var body: some View {
        TimelineView(.periodic(from: model.started, by: 1)) { context in
            let seconds = max(0, Int(context.date.timeIntervalSince(model.started)))
            VStack(spacing: 6) {
                HStack(spacing: 10) {
                    ProgressView().controlSize(.small)
                    Text(String(format: "%d:%02d elapsed", seconds / 60, seconds % 60))
                        .font(Style.font(13, .medium)).monospacedDigit().foregroundStyle(.secondary)
                }
                if !model.lastLine.isEmpty {
                    Text(model.lastLine).font(Style.font(11.5)).foregroundStyle(.tertiary)
                        .lineLimit(1).truncationMode(.tail).frame(maxWidth: Style.contentWidth)
                }
            }
        }
    }
}

/// What is installed, once everything is in place.
struct ReadyCard: View {
    @ObservedObject var model: Model
    var body: some View {
        let s = model.status
        Card {
            VStack(alignment: .leading, spacing: 10) {
                row("Altium Designer", s.altiumVersion.isEmpty ? "Installed" : s.altiumVersion)
                Divider()
                HStack {
                    Text("App").foregroundStyle(.secondary)
                    Spacer()
                    if model.hasAltiumApp {
                        SecondaryButton(title: "Show in Applications") { model.reveal(s.altiumApp) }
                    } else {
                        Text(s.altiumAppState == "foreign" ? "Name taken by another app" : "Being added…").foregroundStyle(.secondary)
                    }
                }
                Divider()
                row("Display", s.scale == 2 ? "Sharp (Retina)" : "Standard")
                Divider()
                row("Shortcuts", s.macShortcuts ? "Mac (Command)" : "Windows (Ctrl)")
                Divider()
                row("SpaceMouse", !s.spaceMouseDriver ? "Not connected" : s.spaceMouseOn ? "On" : "Off")
                Divider()
                HStack {
                    Text("Your files").foregroundStyle(.secondary)
                    Spacer()
                    SecondaryButton(title: "Show in Finder") { model.reveal(model.documentsPath) }
                        .disabled(model.documentsPath.isEmpty)
                }
            }
            .font(Style.font(13))
        }
    }

    private func row(_ label: String, _ value: String) -> some View {
        HStack {
            Text(label).foregroundStyle(.secondary)
            Spacer()
            Text(value).fontWeight(.medium)
        }
    }
}
