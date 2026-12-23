// The set-up window's visual vocabulary: one centred column, a large app icon on a soft
// glow, a bold title, one clear button for the next step, rounded cards for details.
// The system font (SF Pro) and SF Symbols only; light and dark appearance both work.

import AppKit
import SwiftUI

enum Style {
    /// Altium Launcher's teal (the icon's): white text on it reads at about 5.5:1.
    static let accent = Color(red: 0.043, green: 0.447, blue: 0.522)
    static let accentGlow = Color(red: 0.24, green: 0.80, blue: 0.74)
    static let success = Color(red: 0.20, green: 0.68, blue: 0.40)
    static let warning = Color(red: 0.93, green: 0.58, blue: 0.13)
    static let windowWidth: CGFloat = 560
    static let windowHeight: CGFloat = 780
    static let contentWidth: CGFloat = 440
    static let radius: CGFloat = 18
    static let sheetWidth: CGFloat = 500

    static func font(_ size: CGFloat, _ weight: Font.Weight = .regular) -> Font { .system(size: size, weight: weight) }

    static func ground(_ scheme: ColorScheme) -> Color {
        scheme == .dark ? Color(red: 0.085, green: 0.09, blue: 0.105) : Color(red: 0.962, green: 0.966, blue: 0.975)
    }
    static func surface(_ scheme: ColorScheme) -> Color {
        scheme == .dark ? Color(red: 0.135, green: 0.142, blue: 0.162) : .white
    }
    /// The accent as small text: lighter on dark backgrounds so it stays readable.
    static func accentText(_ scheme: ColorScheme) -> Color {
        scheme == .dark ? Color(red: 0.45, green: 0.88, blue: 0.82) : accent
    }
}

struct WindowBackground: View {
    @Environment(\.colorScheme) private var scheme
    @Environment(\.accessibilityReduceTransparency) private var reduceTransparency
    var body: some View {
        Style.ground(scheme)
            .overlay(alignment: .top) {
                if !reduceTransparency {
                    RadialGradient(colors: [Style.accentGlow.opacity(scheme == .dark ? 0.16 : 0.14), .clear],
                                   center: .center, startRadius: 8, endRadius: 230)
                        .frame(width: 520, height: 400).offset(y: -110)
                }
            }
            .ignoresSafeArea().allowsHitTesting(false).accessibilityHidden(true)
    }
}

/// The app's icon, optionally with a small round badge (a check when ready, a mark on a problem).
struct AppIcon: View {
    var size: CGFloat = 96
    var badge: String? = nil
    var badgeColor: Color = Style.success
    /// From the bundle's icon file: the Dock icon macOS hands out can carry badges.
    static let image: NSImage = Bundle.main.url(forResource: "AppIcon", withExtension: "icns").flatMap { NSImage(contentsOf: $0) }
        ?? NSApp.applicationIconImage
    var body: some View {
        Image(nsImage: AppIcon.image).resizable().interpolation(.high)
            .frame(width: size, height: size)
            .shadow(color: .black.opacity(0.18), radius: 10, y: 4)
            .overlay(alignment: .bottomTrailing) {
                if let badge {
                    Image(systemName: badge).font(.system(size: 17, weight: .bold)).foregroundStyle(.white)
                        .frame(width: 36, height: 36)
                        .background(badgeColor, in: Circle())
                        .overlay(Circle().strokeBorder(.white.opacity(0.9), lineWidth: 2.5))
                        .offset(x: 4, y: 2)
                }
            }
            .accessibilityHidden(true)
    }
}

struct Heading: View {
    let title: String
    let subtitle: String
    var body: some View {
        VStack(spacing: 10) {
            Text(title).font(Style.font(30, .bold)).tracking(-0.6).accessibilityAddTraits(.isHeader)
            if !subtitle.isEmpty {
                Text(subtitle).font(Style.font(15)).lineSpacing(2.5).foregroundStyle(.secondary)
            }
        }
        .multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
    }
}

struct Card<Content: View>: View {
    @Environment(\.colorScheme) private var scheme
    var inset: CGFloat = 18
    @ViewBuilder let content: Content
    var body: some View {
        content.padding(inset).frame(maxWidth: .infinity, alignment: .leading)
            .background(Style.surface(scheme), in: RoundedRectangle(cornerRadius: Style.radius, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: Style.radius, style: .continuous).strokeBorder(.primary.opacity(0.06), lineWidth: 1) }
            .shadow(color: .black.opacity(scheme == .dark ? 0 : 0.04), radius: 6, y: 2)
    }
}

/// The one big button for the next step.
struct PrimaryButton: View {
    let title: String
    var symbol: String? = nil
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(spacing: 8) {
                if let symbol { Image(systemName: symbol).font(Style.font(14, .semibold)) }
                Text(title).font(Style.font(15, .semibold))
            }
        }
        .buttonStyle(CapsuleButtonStyle())
        .keyboardShortcut(.defaultAction)
    }
}

/// A quieter companion to the primary button (text in the accent colour).
struct SecondaryButton: View {
    let title: String
    let action: () -> Void
    @Environment(\.colorScheme) private var scheme
    var body: some View {
        Button(title, action: action).buttonStyle(.plain)
            .font(Style.font(13, .medium)).foregroundStyle(Style.accentText(scheme))
    }
}

struct CapsuleButtonStyle: ButtonStyle {
    var fill = Style.accent
    @Environment(\.isEnabled) private var enabled
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .frame(minWidth: 220, minHeight: 44).padding(.horizontal, 18)
            .foregroundStyle(enabled ? Color.white : Color.secondary)
            .background(enabled ? fill : Color.secondary.opacity(0.14), in: Capsule())
            .contentShape(Capsule())
            .opacity(configuration.isPressed ? 0.85 : 1)
            .scaleEffect(configuration.isPressed && !reduceMotion ? 0.98 : 1)
            .animation(reduceMotion ? nil : .easeOut(duration: 0.15), value: configuration.isPressed)
    }
}

/// A tinted box with an icon: hints, and what to do next.
struct Notice: View {
    let text: String
    var symbol = "info.circle"
    var tint = Style.accent
    var body: some View {
        Label {
            Text(text).lineSpacing(2.5).fixedSize(horizontal: false, vertical: true)
        } icon: {
            Image(systemName: symbol).foregroundStyle(tint)
        }
        .font(Style.font(13)).foregroundStyle(.secondary)
        .padding(14).frame(maxWidth: .infinity, alignment: .leading)
        .background(tint.opacity(0.09), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
    }
}

/// Opens the author's Buy Me a Coffee page in the browser.
struct CoffeeButton: View {
    @Environment(\.colorScheme) private var scheme
    var body: some View {
        Button { NSWorkspace.shared.open(Updates.supportPage) } label: {
            HStack(spacing: 7) {
                Image(systemName: "cup.and.saucer.fill").font(.system(size: 12.5, weight: .semibold))
                    .foregroundStyle(Style.accentText(scheme)).accessibilityHidden(true)
                Text("Buy me a coffee").font(Style.font(13, .semibold))
                Image(systemName: "arrow.up.right").font(.system(size: 9, weight: .semibold)).accessibilityHidden(true)
            }
            .foregroundStyle(.primary).padding(.horizontal, 14).frame(height: 34)
            .background(Style.surface(scheme), in: Capsule(style: .continuous))
            .overlay { Capsule(style: .continuous).strokeBorder(.primary.opacity(0.14), lineWidth: 1) }
            .contentShape(Capsule(style: .continuous))
        }
        .buttonStyle(.plain).fixedSize()
        .help("Opens buymeacoffee.com/ali3fx in your browser")
    }
}

/// The author's ask, as part of the window (the ready and running screens), never a pop-up.
struct SupportCard: View {
    var body: some View {
        HStack(spacing: 14) {
            Text("Altium Launcher is free and open source. If it is useful to you, you can support its development.")
                .font(Style.font(12.5)).foregroundStyle(.secondary).lineSpacing(2.5)
                .fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 0)
            CoffeeButton()
        }
        .padding(14).frame(maxWidth: .infinity, alignment: .leading)
        .background(Style.accent.opacity(0.09), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
    }
}

/// A small icon-above-title button for the bottom row (Settings, Activity, Help, About).
struct FooterTile: View {
    let title: String
    let symbol: String
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            VStack(spacing: 6) {
                Image(systemName: symbol).font(.system(size: 17, weight: .regular)).frame(height: 20)
                Text(title).font(Style.font(11.5, .medium))
            }
            .frame(maxWidth: .infinity, minHeight: 58)
            .contentShape(Rectangle())
        }
        .buttonStyle(TileButtonStyle())
    }
}

struct TileButtonStyle: ButtonStyle {
    @Environment(\.colorScheme) private var scheme
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .foregroundStyle(configuration.isPressed ? Color.primary : Color.secondary)
            .background(Style.surface(scheme).opacity(configuration.isPressed ? 1 : 0.7),
                        in: RoundedRectangle(cornerRadius: 14, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(.primary.opacity(0.06), lineWidth: 1) }
    }
}

/// A sheet's title row with a Done button.
struct SheetHeader: View {
    let title: String
    let done: () -> Void
    var body: some View {
        HStack {
            Text(title).font(Style.font(20, .bold))
            Spacer()
            Button("Done", action: done).keyboardShortcut(.cancelAction).controlSize(.large)
        }
        .padding(.horizontal, 24).padding(.top, 22).padding(.bottom, 12)
    }
}
