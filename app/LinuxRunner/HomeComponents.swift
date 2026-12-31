import SwiftUI
import os
import CryptoKit
import dnssd
import Network
import NetworkExtension
import UserNotifications
import AVFoundation

/// Compact desktop status for the Home header. "Ready" is reported only when
/// the session says the desktop passed its readiness checks and painted a
/// frame; a running X server alone is "Starting".
struct HomeStatus: View {
    enum Phase: Equatable { case off, stopped, starting, ready, degraded }
    let phase: Phase
    var open: (() -> Void)?
    var stop: (() -> Void)?
    private var color: Color {
        switch phase { case .ready: return .green; case .degraded: return .yellow; case .starting: return .orange; case .stopped: return .gray; case .off: return .red }
    }
    private var title: String {
        switch phase { case .ready: return "Ready"; case .degraded: return "Limited"; case .starting: return "Starting"; case .stopped: return "Stopped"; case .off: return "Linux off" }
    }
    var body: some View {
        Menu {
            if let open { Button { open() } label: { Label(phase == .stopped ? "Open Desktop" : "Show Desktop", systemImage: "desktopcomputer") } }
            if let stop { Button(role: .destructive) { stop() } label: { Label("Stop Desktop", systemImage: "power") } }
        } label: {
            HStack(spacing: 8) {
                ZStack {
                    RoundedRectangle(cornerRadius: 8, style: .continuous).fill(color.opacity(0.18)).frame(width: 28, height: 28)
                    if phase == .starting { ProgressView().scaleEffect(0.6).tint(color) }
                    else { Image(systemName: phase == .off ? "power" : "desktopcomputer").font(.system(size: 13, weight: .semibold)).foregroundColor(color) }
                }
                Text(title).font(.subheadline.weight(.semibold)).foregroundColor(.primary)
                Circle().fill(color).frame(width: 7, height: 7)
            }
            .padding(.leading, 6).padding(.trailing, 12).padding(.vertical, 6)
            .background(Capsule().fill(Color(.secondarySystemGroupedBackground)))
        }
        .disabled(open == nil && stop == nil)
        .accessibilityLabel("Desktop status: \(title)")
        .animation(.easeInOut(duration: 0.25), value: phase)
    }
}

/// Rounded-square app tile with a label underneath.
struct HomeTile: View {
    let title: String
    let symbol: String
    let colors: [Color]
    var large = false
    var badge = false
    @Environment(\.horizontalSizeClass) private var sizeClass
    var body: some View {
        if !large && sizeClass == .regular {
            // iPad: the four small tiles become wide cards that fill the row
            // instead of small icons separated by large gaps.
            HStack(spacing: 12) {
                icon(size: 44)
                Text(title).font(.subheadline.weight(.semibold)).foregroundColor(.primary).lineLimit(1).minimumScaleFactor(0.8)
                Spacer(minLength: 0)
            }
            .padding(12).frame(maxWidth: .infinity)
            .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
        } else if large {
            HStack(spacing: 12) {
                icon(size: 46)
                // Short titles stay on one line ("App Store"); longer ones use
                // two ("CPU & Memory", "Task Manager") instead of truncating.
                Text(title).font(.headline).foregroundColor(.primary).lineLimit(title.count > 10 ? 2 : 1).minimumScaleFactor(0.85)
                    .multilineTextAlignment(.leading).fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 0)
            }
            .padding(14).frame(maxWidth: .infinity)
            .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
        } else {
            VStack(spacing: 7) {
                icon(size: 60)
                Text(title).font(.caption.weight(.medium)).foregroundColor(.primary).lineLimit(1).minimumScaleFactor(0.8)
            }.frame(maxWidth: .infinity)
        }
    }
    private func icon(size: CGFloat) -> some View {
        RoundedRectangle(cornerRadius: size * 0.27, style: .continuous)
            .fill(LinearGradient(colors: colors, startPoint: .topLeading, endPoint: .bottomTrailing))
            .frame(width: size, height: size)
            .overlay(Image(systemName: symbol).font(.system(size: size * 0.42, weight: .semibold)).foregroundColor(.white))
            .overlay(alignment: .topTrailing) {
                if badge { Circle().fill(Color.green).frame(width: 12, height: 12).overlay(Circle().stroke(Color(.systemBackground), lineWidth: 2)).offset(x: 3, y: -3) }
            }
            .shadow(color: colors.last?.opacity(0.25) ?? .clear, radius: 6, y: 3)
    }
}

struct HomeTileStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .scaleEffect(configuration.isPressed ? 0.94 : 1)
            .opacity(configuration.isPressed ? 0.85 : 1)
            .animation(.spring(response: 0.25, dampingFraction: 0.7), value: configuration.isPressed)
    }
}

/// Running and recent long tasks with their real state and elapsed time.
struct HomeTasks: View {
    @ObservedObject var center: LongTaskCenter
    var body: some View {
        if !center.entries.isEmpty {
            VStack(alignment: .leading, spacing: 10) {
                Text("Tasks").font(.headline)
                ForEach(center.entries.prefix(4)) { entry in
                    TimelineView(.periodic(from: .now, by: 1)) { context in
                        HStack(spacing: 12) {
                            ZStack {
                                RoundedRectangle(cornerRadius: 9, style: .continuous).fill(color(entry).opacity(0.18)).frame(width: 34, height: 34)
                                if entry.ended == nil && entry.state != .pausedByIOS { ProgressView().scaleEffect(0.7).tint(color(entry)) }
                                else { Image(systemName: symbol(entry)).foregroundColor(color(entry)).font(.system(size: 15, weight: .semibold)) }
                            }
                            VStack(alignment: .leading, spacing: 2) {
                                Text(entry.title).font(.subheadline.weight(.semibold)).lineLimit(1)
                                Text(entry.detail).font(.caption).foregroundColor(.secondary).lineLimit(2)
                                if let fraction = entry.fraction, entry.ended == nil { ProgressView(value: fraction).tint(color(entry)) }
                            }
                            Spacer(minLength: 6)
                            VStack(alignment: .trailing, spacing: 2) {
                                Text(entry.state.rawValue).font(.caption2.weight(.semibold)).foregroundColor(color(entry))
                                Text(elapsed(entry, now: context.date)).font(.caption2.monospacedDigit()).foregroundColor(.secondary)
                            }
                        }
                        .padding(12)
                        .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
                    }
                }
            }
        }
    }
    private func color(_ e: LongTaskCenter.Entry) -> Color {
        switch e.state { case .completed: return .green; case .failed: return .red; case .pausedByIOS: return .orange; case .backgroundGranted: return .indigo; case .running: return .blue }
    }
    private func symbol(_ e: LongTaskCenter.Entry) -> String {
        switch e.state { case .completed: return "checkmark"; case .failed: return "xmark"; case .pausedByIOS: return "pause.fill"; default: return "hourglass" }
    }
    private func elapsed(_ e: LongTaskCenter.Entry, now: Date) -> String {
        let seconds = Int((e.ended ?? now).timeIntervalSince(e.started))
        return seconds >= 3600 ? String(format: "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60) : String(format: "%d:%02d", seconds / 60, seconds % 60)
    }
}

/// Live preview of the running desktop on Home. It shows the session's own
/// frames (no second X server, no fake animation), refreshes at most 5 times a
/// second and only while visible, and only when a new frame arrived.
struct DesktopPreviewCard: View {
    let phase: HomeStatus.Phase
    let stateText: String
    var open: () -> Void
    @State private var image: UIImage?
    @State private var generation: UInt64 = 0
    @State private var visible = false
    private let tick = Timer.publish(every: 0.2, on: .main, in: .common).autoconnect()
    var body: some View {
        Button(action: open) {
            ZStack {
                RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color(white: 0.06))
                if let image, phase != .off, phase != .stopped {
                    Image(uiImage: image).resizable().interpolation(.high).aspectRatio(contentMode: .fit)
                        .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
                        .padding(6)
                } else if let last = image ?? DesktopPreviewCard.lastFrame {
                    // The last frame of your desktop, dimmed: what Open Desktop brings back.
                    Image(uiImage: last).resizable().interpolation(.high).aspectRatio(contentMode: .fit)
                        .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous)).padding(6)
                        .saturation(0.6).opacity(0.45)
                    caption
                } else {
                    MiniDesktopArt().clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous)).padding(6)
                    caption
                }
                if phase == .starting {
                    VStack { Spacer(); HStack(spacing: 8) { ProgressView().tint(.white); Text(stateText).font(.caption.weight(.medium)).foregroundColor(.white) }
                        .padding(.horizontal, 12).padding(.vertical, 7).background(Capsule().fill(.black.opacity(0.65))).padding(10) }
                }
            }
            .aspectRatio(16.0 / 9.0, contentMode: .fit)
            .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(Color.white.opacity(0.08), lineWidth: 1))
        }
        .buttonStyle(HomeTileStyle())
        .accessibilityLabel(phase == .ready || phase == .degraded ? "Live desktop preview. Opens the desktop." : "Desktop. \(stateText)")
        .onAppear { visible = true; LRRuntimeBridge.setDesktopPreviewWanted(true); refresh() }
        .onDisappear { visible = false; LRRuntimeBridge.setDesktopPreviewWanted(false) }
        .onReceive(tick) { _ in if visible { refresh() } }
        .onChange(of: phase) { p in if p == .stopped || p == .off { if let image { DesktopPreviewCard.remember(image) }; image = nil; generation = 0 } else { LRRuntimeBridge.setDesktopPreviewWanted(visible) } }
    }
    private func refresh() {
        guard phase != .stopped, phase != .off else { return }
        var g = generation
        if let next = LRRuntimeBridge.desktopPreviewImageIfChanged(since: &g) { image = next; generation = g; DesktopPreviewCard.remember(next) }
    }
    // Last desktop frame, kept across launches (Caches; never synced or shared).
    private static let lastFrameURL = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("LinuxRunnerDesktopLastFrame.jpg")
    static var lastFrame: UIImage? = UIImage(contentsOfFile: lastFrameURL.path)
    private static var lastSaved = Date.distantPast
    static func remember(_ image: UIImage) {
        lastFrame = image
        guard Date().timeIntervalSince(lastSaved) > 10 else { return }
        lastSaved = Date()
        DispatchQueue.global(qos: .utility).async { try? image.jpegData(compressionQuality: 0.7)?.write(to: lastFrameURL, options: .atomic) }
    }
    private var caption: some View {
        VStack { Spacer(); HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text(phase == .off ? "Linux is not running" : phase == .starting ? "Starting desktop…" : "Desktop stopped").font(.subheadline.weight(.semibold)).foregroundColor(.white)
                Text(phase == .off ? "Tap to start Linux" : "Tap to start your desktop").font(.caption).foregroundColor(.white.opacity(0.7))
            }
            Spacer()
        }.padding(.horizontal, 16).padding(.top, 14).padding(.bottom, 30) }
        .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
    }
}

/// A drawn miniature desktop (wallpaper, two windows, a panel) for when no
/// frame of the user's desktop exists yet. Pure shapes: no images, no icons.
struct MiniDesktopArt: View {
    var body: some View {
        GeometryReader { g in
            let w = g.size.width, h = g.size.height
            ZStack(alignment: .topLeading) {
                LinearGradient(colors: [Color(red: 0.07, green: 0.12, blue: 0.30), Color(red: 0.20, green: 0.10, blue: 0.38), Color(red: 0.05, green: 0.05, blue: 0.12)], startPoint: .topLeading, endPoint: .bottomTrailing)
                Circle().fill(Color(red: 0.35, green: 0.45, blue: 1.0).opacity(0.35)).frame(width: w * 0.7).blur(radius: 40).offset(x: w * 0.35, y: -h * 0.2)
                window(width: w * 0.46, height: h * 0.48).offset(x: w * 0.08, y: h * 0.12)
                window(width: w * 0.40, height: h * 0.42).offset(x: w * 0.46, y: h * 0.30)
                VStack { Spacer()
                    HStack(spacing: 6) {
                        Capsule().fill(Color.white.opacity(0.55)).frame(width: 22, height: 6)
                        ForEach(0..<3) { _ in RoundedRectangle(cornerRadius: 2).fill(Color.white.opacity(0.25)).frame(width: 14, height: 6) }
                        Spacer()
                        Capsule().fill(Color.white.opacity(0.35)).frame(width: 26, height: 6)
                    }.padding(.horizontal, 10).frame(height: max(14, h * 0.08)).background(Color.black.opacity(0.45))
                }
            }
        }
    }
    private func window(width: CGFloat, height: CGFloat) -> some View {
        VStack(spacing: 0) {
            HStack(spacing: 4) { ForEach(0..<3) { _ in Circle().fill(Color.white.opacity(0.35)).frame(width: 5, height: 5) }; Spacer() }
                .padding(.horizontal, 7).frame(height: 12).background(Color.white.opacity(0.14))
            Rectangle().fill(Color.white.opacity(0.07))
        }
        .frame(width: width, height: height)
        .clipShape(RoundedRectangle(cornerRadius: 6, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 6, style: .continuous).stroke(Color.white.opacity(0.12), lineWidth: 0.5))
        .shadow(color: .black.opacity(0.35), radius: 8, y: 4)
    }
}

// MARK: - Distributions

/// Distributions LinuxRunner can actually install, in setup order.
struct CatalogDistribution: Identifiable {
    let id: String, name: String, summary: String, detail: String
    let experimental: Bool
    static let all: [CatalogDistribution] = [
        .init(id: "debian", name: "Debian 13", summary: "Recommended", detail: "Stable, widest app support, all desktops", experimental: false),
        .init(id: "arch", name: "Arch Linux ARM", summary: "Rolling release", detail: "pacman, X11 and Wayland desktops, KDE Plasma", experimental: false),
        .init(id: "fedora", name: "Fedora 44", summary: "DNF userspace", detail: "Lightweight desktop and KDE Plasma", experimental: false),
        .init(id: "ubuntu", name: "Ubuntu 24.04", summary: "Ubuntu Base", detail: "APT, i3 and Ubuntu GNOME", experimental: false),
        .init(id: "pop", name: "Pop!_OS 24.04", summary: "By System76", detail: "Ubuntu base with Pop!_OS's repository and look", experimental: false),
        .init(id: "zorin", name: "Zorin OS 18", summary: "Windows-like", detail: "Ubuntu base with Zorin OS's repositories and look", experimental: false),
        .init(id: "void", name: "Void Linux", summary: "Independent", detail: "Independent rolling release with xbps; very light", experimental: false),
        .init(id: "nixos", name: "NixOS 26.05", summary: "Declarative · Experimental", detail: "Genuine NixOS with the Nix package manager; Xfce desktop", experimental: true),
        .init(id: "manjaro", name: "Manjaro ARM", summary: "Arch-based · Experimental", detail: "Manjaro's repositories with Arch's desktops", experimental: true),
        .init(id: "opensuse", name: "openSUSE Tumbleweed", summary: "zypper · Experimental", detail: "openSUSE's rolling release; Xfce desktop", experimental: true),
        .init(id: "gentoo", name: "Gentoo", summary: "emerge · Experimental", detail: "Gentoo with prebuilt binary packages; terminal", experimental: true),
        .init(id: "kali", name: "Kali Linux", summary: "Security tools", detail: "Kali's Xfce desktop and tool sets", experimental: false),
        .init(id: "alpine", name: "Alpine 3.24", summary: "Small and fast", detail: "Mainly for the terminal", experimental: false),
        .init(id: "steamos", name: "SteamOS ARM64", summary: "Valve SteamFrame image", detail: "Downloads Valve's ARM64 recovery image; not official SteamOS support, no Steam games", experimental: true),
    ]
}

/// The distribution's own logo (DistroLogos.bundle, see its SOURCES.md) on a
/// light tile, so cut-out marks (Alpine, Fedora) keep their real colours.
struct DistroBadge: View {
    let distributionID: String?
    var size: CGFloat = 46
    private static var cache: [String: UIImage] = [:]
    private var file: String {
        switch distributionID ?? "alpine" {
        case "debian": return "debian"
        case "arch", "archarm": return "arch"
        case "fedora": return "fedora"
        case "ubuntu": return "ubuntu"
        case "kali": return "kali"
        case "steamos": return "steamos"
        case "pop": return "pop"
        case "zorin": return "zorin"
        case "void": return "void"
        case "nixos": return "nixos"
        case "manjaro": return "manjaro"
        case "opensuse", "opensuse-tumbleweed": return "opensuse"
        case "gentoo": return "gentoo"
        default: return "alpine"
        }
    }
    private var logo: UIImage? {
        if let image = Self.cache[file] { return image }
        guard let bundle = Bundle.main.url(forResource: "DistroLogos", withExtension: "bundle"),
              let image = UIImage(contentsOfFile: bundle.appendingPathComponent(file + ".png").path) else { return nil }
        Self.cache[file] = image
        return image
    }
    var body: some View {
        RoundedRectangle(cornerRadius: size * 0.28, style: .continuous)
            .fill(Color(white: 0.96))
            .frame(width: size, height: size)
            .overlay {
                if let logo { Image(uiImage: logo).resizable().interpolation(.high).scaledToFit().padding(size * 0.14) }
                else { Image(systemName: "shippingbox.fill").foregroundColor(.gray) }
            }
            .accessibilityHidden(true)
    }
}

/// A desktop environment's mark, in the same rounded tile as DistroBadge:
/// the icon theme's logo where one exists (DesktopLogos.bundle/SOURCES.md),
/// otherwise a symbol tile drawn by the app.
struct DesktopBadge: View {
    let desktopID: String
    var size: CGFloat = 46
    private static var cache: [String: UIImage] = [:]
    private var logo: UIImage? {
        guard ["linuxrunner", "gnome", "plasma", "lxqt", "xfce"].contains(desktopID) else { return nil }
        if let image = Self.cache[desktopID] { return image }
        guard let bundle = Bundle.main.url(forResource: "DesktopLogos", withExtension: "bundle"),
              let image = UIImage(contentsOfFile: bundle.appendingPathComponent(desktopID + ".png").path) else { return nil }
        Self.cache[desktopID] = image
        return image
    }
    private var tile: (symbol: String, colors: [Color]) {
        switch desktopID {
        case "i3": return ("square.grid.2x2.fill", [Color(red: 0.20, green: 0.24, blue: 0.30), Color(red: 0.36, green: 0.44, blue: 0.54)])
        case "wayfire": return ("flame.fill", [Color(red: 1.00, green: 0.58, blue: 0.20), Color(red: 0.90, green: 0.25, blue: 0.20)])
        case "hyprland": return ("square.grid.3x2.fill", [Color(red: 0.20, green: 0.80, blue: 0.90), Color(red: 0.25, green: 0.40, blue: 0.95)])
        case "enlightenment": return ("sparkles", [Color(red: 0.62, green: 0.36, blue: 0.95), Color(red: 0.95, green: 0.35, blue: 0.62)])
        case "mate": return ("leaf.fill", [Color(red: 0.45, green: 0.75, blue: 0.30), Color(red: 0.20, green: 0.55, blue: 0.25)])
        case "cinnamon": return ("circle.grid.cross.fill", [Color(red: 0.85, green: 0.55, blue: 0.30), Color(red: 0.60, green: 0.35, blue: 0.20)])
        case "cosmic": return ("sparkle", [Color(red: 0.28, green: 0.75, blue: 0.85), Color(red: 0.55, green: 0.40, blue: 0.95)])
        case "budgie": return ("circle.hexagongrid.fill", [Color(red: 0.30, green: 0.60, blue: 0.95), Color(red: 0.55, green: 0.35, blue: 0.85)])
        default: return ("macwindow.on.rectangle", [Color(red: 0.25, green: 0.50, blue: 1.00), Color(red: 0.36, green: 0.30, blue: 0.90)])
        }
    }
    var body: some View {
        Group {
            if let logo, desktopID == "linuxrunner" {
                // The app's own icon: full-bleed, like on the Home Screen.
                Image(uiImage: logo).resizable().interpolation(.high).scaledToFill()
                    .clipShape(RoundedRectangle(cornerRadius: size * 0.28, style: .continuous))
            } else if let logo {
                RoundedRectangle(cornerRadius: size * 0.28, style: .continuous).fill(Color(white: 0.96))
                    .overlay(Image(uiImage: logo).resizable().interpolation(.high).scaledToFit().padding(size * 0.12))
            } else {
                RoundedRectangle(cornerRadius: size * 0.28, style: .continuous)
                    .fill(LinearGradient(colors: tile.colors, startPoint: .topLeading, endPoint: .bottomTrailing))
                    .overlay(Image(systemName: tile.symbol).font(.system(size: size * 0.42, weight: .semibold)).foregroundColor(.white))
            }
        }
        .frame(width: size, height: size)
        .accessibilityHidden(true)
    }
}

/// One desktop in the picker: mark, name, badges, what it is, and its state
/// (selected, ready to use, install, or installing with live progress).
struct DesktopChoiceCard: View {
    let option: DesktopOption
    let distro: String
    let selected: Bool
    let installed: Bool
    let progress: String?
    let enabled: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(alignment: .top, spacing: 14) {
                DesktopBadge(desktopID: option.id, size: 52)
                VStack(alignment: .leading, spacing: 5) {
                    Text(option.title).font(.headline).foregroundColor(.primary).lineLimit(1).minimumScaleFactor(0.8)
                    if !option.badges(distro).isEmpty {
                        HStack(spacing: 6) {
                            ForEach(option.badges(distro), id: \.self) { badge in
                                StatusChip(text: badge, color: badge == "Recommended" ? .accentColor : badge == "Experimental" ? .orange : .green)
                                    .fixedSize()
                            }
                        }
                    }
                    Text(option.detail).font(.footnote).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
                    if let progress {
                        HStack(spacing: 6) { ProgressView().scaleEffect(0.7); Text(progress).font(.caption).foregroundColor(.secondary).lineLimit(2) }
                    } else if !installed {
                        Label("Install", systemImage: "arrow.down.circle.fill").font(.caption.weight(.semibold)).foregroundColor(.accentColor)
                    }
                }
                Spacer(minLength: 4)
                Image(systemName: selected ? "checkmark.circle.fill" : "circle")
                    .font(.title2).foregroundColor(selected ? .accentColor : Color(.tertiaryLabel))
            }
            .padding(14)
            .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
            .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).strokeBorder(selected ? Color.accentColor : .clear, lineWidth: 2))
            .contentShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .opacity(enabled || selected ? 1 : 0.55)
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(selected ? .isSelected : [])
        .accessibilityHint(installed ? "Selects this desktop" : "Installs this desktop")
    }
}

struct StatusChip: View {
    let text: String; let color: Color
    var body: some View {
        Text(text).font(.caption2.weight(.semibold)).foregroundColor(color)
            .padding(.horizontal, 8).padding(.vertical, 3)
            .background(Capsule().fill(color.opacity(0.15)))
    }
}

struct InstalledDistributionCard: View {
    let name: String, distributionID: String?, version: String, size: String, desktop: String?
    let active: Bool, nextLaunch: Bool
    var body: some View {
        HStack(spacing: 14) {
            DistroBadge(distributionID: distributionID)
            VStack(alignment: .leading, spacing: 4) {
                HStack(spacing: 6) {
                    Text(name).font(.headline).foregroundColor(.primary).lineLimit(1)
                    if active { StatusChip(text: "Active", color: .green) }
                    else if nextLaunch { StatusChip(text: "Next launch", color: .accentColor) }
                }
                Text([version, size].filter { !$0.isEmpty }.joined(separator: " · ")).font(.caption).foregroundColor(.secondary).lineLimit(1)
                if let desktop { Label(desktop, systemImage: "macwindow").font(.caption).foregroundColor(.secondary).lineLimit(1) }
            }
            Spacer(minLength: 0)
            Image(systemName: "chevron.right").font(.footnote.weight(.semibold)).foregroundColor(.secondary.opacity(0.6))
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
        .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(active ? Color.green.opacity(0.55) : Color.clear, lineWidth: 1.5))
        .accessibilityElement(children: .combine)
    }
}

struct CatalogDistributionCard: View {
    let item: CatalogDistribution
    let installed: Bool
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                DistroBadge(distributionID: item.id, size: 38)
                Spacer()
                if item.experimental { StatusChip(text: "Experimental", color: .orange) }
            }
            Text(item.name).font(.subheadline.weight(.semibold)).foregroundColor(.primary)
            Text(item.summary).font(.caption).foregroundColor(.secondary)
            Text(item.detail).font(.caption2).foregroundColor(.secondary).lineLimit(3).fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 0)
            Label(installed ? "Add Another" : "Install", systemImage: installed ? "plus" : "arrow.down.circle")
                .font(.caption.weight(.semibold)).foregroundColor(.accentColor)
        }
        .padding(14).frame(maxWidth: .infinity, minHeight: 168, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 18, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
        .accessibilityElement(children: .combine)
    }
}

/// Settings row label: an iOS-style coloured icon tile and a title.
struct SettingsLabel: View {
    let title: String, symbol: String, color: Color
    init(_ title: String, _ symbol: String, _ color: Color) { self.title = title; self.symbol = symbol; self.color = color }
    var body: some View {
        Label {
            Text(title)
        } icon: {
            RoundedRectangle(cornerRadius: 7, style: .continuous).fill(color)
                .frame(width: 29, height: 29)
                .overlay(Image(systemName: symbol).font(.system(size: 14, weight: .semibold)).foregroundColor(.white))
        }
    }
}

// MARK: - CPU & Memory (Settings › Graphics & Performance)

/// Memory entitlements as they are actually present in this installation's
/// signature (re-signing tools keep or drop them, so the build cannot know).
/// Read from the signed executable's entitlement blob and the provisioning
/// profile; nothing here grants anything.
enum LRMemoryEntitlements {
    static let increasedLimit = "com.apple.developer.kernel.increased-memory-limit"
    static let extendedAddressing = "com.apple.developer.kernel.extended-virtual-addressing"
    struct Status { let increased: Bool; let extended: Bool; let profile: Bool }
    static let current: Status = {
        func tail(_ url: URL?, bytes: Int) -> Data? {
            guard let url, let handle = try? FileHandle(forReadingFrom: url) else { return nil }
            defer { try? handle.close() }
            let size = (try? handle.seekToEnd()) ?? 0
            try? handle.seek(toOffset: size > UInt64(bytes) ? size - UInt64(bytes) : 0)
            return try? handle.readToEnd()
        }
        // The entitlement XML sits in the code signature at the end of the executable.
        let signed = tail(Bundle.main.executableURL, bytes: 4 << 20) ?? Data()
        let profile = Bundle.main.url(forResource: "embedded", withExtension: "mobileprovision").flatMap { try? Data(contentsOf: $0) }
        func has(_ key: String) -> Bool {
            let needle = Data(("<key>" + key + "</key>").utf8), granted = Data("<true/>".utf8)
            for data in [signed, profile ?? Data()] {
                if let range = data.range(of: needle), let next = data.range(of: Data("<".utf8), in: range.upperBound..<data.endIndex),
                   data[next.lowerBound...].starts(with: granted) || data[next.lowerBound...].starts(with: Data("<true />".utf8)) { return true }
            }
            return false
        }
        return Status(increased: has(increasedLimit), extended: has(extendedAddressing), profile: profile != nil)
    }()
}

/// What Linux programs are told about CPU cores and memory. Programs size their
/// worker threads (make -j, Blender, browsers, Java) and heaps from these, and
/// guest threads run on separate CPU cores. Applied at the next launch.
struct SystemResourcesView: View {
    @AppStorage(LRSystemCPUCoresKey) private var cores = 0
    @AppStorage(LRSystemMemoryMBKey) private var memoryMB = 0
    @State private var sliderMB: Double = 0
    @State private var manualText = ""
    @State private var showManual = false
    @FocusState private var manualFocused: Bool
    @State private var allowanceMB: Int? = SystemResourcesView.measureAllowanceMB()
    private let ticker = Timer.publish(every: 3, on: .main, in: .common).autoconnect()

    private let hostCores = max(1, min(16, ProcessInfo.processInfo.activeProcessorCount))
    private let performanceCores: Int = SystemResourcesView.sysctlInt("hw.perflevel0.logicalcpu")
    private let efficiencyCores: Int = SystemResourcesView.sysctlInt("hw.perflevel1.logicalcpu")
    private let physicalMB = Int(ProcessInfo.processInfo.physicalMemory >> 20)
    /// Advertised RAM tier: iOS reports a little less than the marketed amount
    /// (a 12 GB iPhone can report under 11.5 GiB), so classify instead of rounding.
    private let deviceGB: Int = {
        let gib = Double(ProcessInfo.processInfo.physicalMemory) / 1_073_741_824
        switch gib {
        case 14...: return 16
        case 10...: return 12
        case 7...: return 8
        case 5...: return 6
        case 3.5...: return 4
        case 2.5...: return 3
        default: return max(1, Int(gib.rounded()))
        }
    }()
    private let appliedCores = ProcessInfo.processInfo.environment["LINUXRUNNER_CPU_CORES"].flatMap(Int.init) ?? 0
    private let appliedMemoryMB = ProcessInfo.processInfo.environment["LINUXRUNNER_MEMORY_MB"].flatMap(Int.init) ?? 0
    private let entitlements = LRMemoryEntitlements.current

    // The runtime accepts 512 MB – 8 GB (platform_guest_memory_choice).
    private static let runtimeMinMB = 512, runtimeMaxMB = 8192, stepMB = 256
    /// Highest choice offered: physical memory minus 1 GB for iOS, within the runtime range.
    private var maximumMB: Int { max(Self.runtimeMinMB, min(Self.runtimeMaxMB, (physicalMB - 1024) / Self.stepMB * Self.stepMB)) }
    /// Recommended ceiling: about 75% of what iOS lets LinuxRunner use (measured),
    /// leaving room for the app, the display and the GPU. Without a measured
    /// limit (Simulator, Mac) the earlier per-device policy applies.
    private var recommendedMB: Int {
        let fallback: Int = {
            let gb = deviceGB >= 12 ? deviceGB - 4 : deviceGB >= 8 ? deviceGB / 2 : deviceGB >= 6 ? 3 : deviceGB >= 4 ? 2 : 1
            return min(8, max(1, gb)) * 1024 + (deviceGB == 3 ? 256 : 0)
        }()
        guard let allowanceMB else { return min(maximumMB, fallback) }
        return min(maximumMB, max(Self.runtimeMinMB, allowanceMB * 3 / 4 / Self.stepMB * Self.stepMB))
    }
    private enum Risk { case safe, tight, over }
    private func risk(_ mb: Int) -> Risk {
        if let allowanceMB, mb > allowanceMB { return .over }
        return mb > recommendedMB ? .tight : .safe
    }
    private var pendingRestart: Bool { cores != appliedCores || memoryMB != appliedMemoryMB }

    var body: some View {
        ScrollView {
            VStack(spacing: 16) {
                header
                memoryCard
                cpuCard
                entitlementCard
                if pendingRestart {
                    Label("Applies the next time LinuxRunner starts. Close it from the app switcher and open it again.", systemImage: "arrow.clockwise.circle.fill")
                        .font(.footnote.weight(.medium)).foregroundStyle(.blue)
                        .padding(14).frame(maxWidth: .infinity, alignment: .leading)
                        .background(RoundedRectangle(cornerRadius: 16, style: .continuous).fill(Color.blue.opacity(0.12)))
                        .transition(.opacity.combined(with: .move(edge: .bottom)))
                }
            }
            .padding(.horizontal, 20).padding(.vertical, 12).padding(.bottom, 96)
            .animation(.easeOut(duration: 0.2), value: pendingRestart)
        }
        .background(Color(.systemGroupedBackground).ignoresSafeArea())
        .navigationTitle("CPU & Memory")
        .navigationBarTitleDisplayMode(.inline)
        .onAppear { sliderMB = Double(memoryMB == 0 ? recommendedMB : clamp(memoryMB)) }
        .onReceive(ticker) { _ in allowanceMB = Self.measureAllowanceMB() }
        .toolbar { ToolbarItemGroup(placement: .keyboard) { Spacer(); Button("Done") { commitManual() } } }
    }

    // MARK: Header

    private var header: some View {
        HStack(spacing: 14) {
            LRIconTile(symbol: "speedometer", colors: [.indigo, .teal], size: 54)
            VStack(alignment: .leading, spacing: 3) {
                Text(UIDevice.current.model).font(.headline)
                Text("\(coreSummary) · \(deviceGB) GB memory").font(.subheadline).foregroundStyle(.secondary)
                if let allowanceMB {
                    Text("iOS allows LinuxRunner about \(Self.format(allowanceMB)) now").font(.caption).foregroundStyle(.secondary)
                }
            }
            Spacer(minLength: 0)
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
    private var coreSummary: String {
        performanceCores > 0 && efficiencyCores > 0
            ? "\(hostCores) cores (\(performanceCores) performance, \(efficiencyCores) efficiency)" : "\(hostCores) CPU cores"
    }

    // MARK: Memory

    private var memoryCard: some View {
        let automatic = memoryMB == 0
        let shown = automatic ? recommendedMB : Int(sliderMB)
        return card(title: "Linux Memory", symbol: "memorychip.fill", colors: [.teal, .blue],
                    value: automatic ? "Automatic" : Self.format(memoryMB)) {
            Toggle(isOn: Binding(get: { automatic }, set: { on in
                withAnimation(.easeOut(duration: 0.2)) {
                    if on { memoryMB = 0 } else { sliderMB = Double(recommendedMB); memoryMB = recommendedMB }
                }
            })) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Automatic").font(.subheadline.weight(.medium))
                    Text("Half of what iOS allows, at most 4 GB").font(.caption).foregroundStyle(.secondary)
                }
            }
            .tint(.teal)
            if !automatic {
                VStack(alignment: .leading, spacing: 10) {
                    HStack(alignment: .firstTextBaseline) {
                        Text(Self.format(shown)).font(.system(size: 34, weight: .semibold, design: .rounded).monospacedDigit())
                        Spacer()
                        riskBadge(risk(shown))
                    }
                    MemoryRangeBar(value: Double(shown), minimum: Double(Self.runtimeMinMB), maximum: Double(maximumMB),
                                   recommended: Double(recommendedMB), allowance: allowanceMB.map(Double.init))
                    Slider(value: $sliderMB, in: Double(Self.runtimeMinMB)...Double(maximumMB), step: Double(Self.stepMB)) { editing in
                        if !editing { memoryMB = Int(sliderMB) }
                    }
                    .tint(color(for: risk(shown)))
                    .onChange(of: sliderMB) { value in
                        if Int(value) != memoryMB { UISelectionFeedbackGenerator().selectionChanged() }
                    }
                    HStack {
                        Text(Self.format(Self.runtimeMinMB)); Spacer()
                        Button { withAnimation { sliderMB = Double(recommendedMB); memoryMB = recommendedMB } } label: {
                            Text("Recommended \(Self.format(recommendedMB))")
                        }.buttonStyle(.borderless)
                        Spacer(); Text(Self.format(maximumMB))
                    }
                    .font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                    if showManual {
                        HStack(spacing: 10) {
                            TextField("MB", text: $manualText).keyboardType(.numberPad).focused($manualFocused)
                                .font(.body.monospacedDigit()).padding(.horizontal, 12).frame(height: 38)
                                .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
                                .onSubmit(commitManual)
                            Text("MB").foregroundStyle(.secondary)
                            Button("Set", action: commitManual).buttonStyle(.borderedProminent).tint(.teal)
                        }
                        .transition(.opacity)
                    } else {
                        Button { manualText = "\(memoryMB)"; withAnimation { showManual = true }; manualFocused = true } label: {
                            Label("Enter an exact amount", systemImage: "keyboard").font(.footnote)
                        }.buttonStyle(.borderless)
                    }
                    riskMessage(risk(shown))
                }
                .transition(.opacity.combined(with: .move(edge: .top)))
            }
            Text("The memory Linux programs see. Java, browsers and games size their heaps from it. What they really use still counts against the limit iOS gives LinuxRunner.")
                .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }
    private func clamp(_ mb: Int) -> Int { min(maximumMB, max(Self.runtimeMinMB, (mb + Self.stepMB / 2) / Self.stepMB * Self.stepMB)) }
    private func commitManual() {
        manualFocused = false
        let digits = manualText.filter(\.isNumber)
        guard let value = Int(digits), value > 0 else { withAnimation { showManual = false }; return }
        // Manual entry keeps exact megabytes inside the runtime range.
        let chosen = min(maximumMB, max(Self.runtimeMinMB, value))
        memoryMB = chosen; sliderMB = Double(chosen); manualText = "\(chosen)"
        withAnimation { showManual = false }
    }
    private func color(for risk: Risk) -> Color { risk == .safe ? .teal : risk == .tight ? .orange : .red }
    private func riskBadge(_ risk: Risk) -> some View {
        let text = risk == .safe ? "Safe" : risk == .tight ? "Tight" : "Over limit"
        return Text(text).font(.caption.weight(.semibold)).padding(.horizontal, 10).padding(.vertical, 4)
            .foregroundStyle(color(for: risk)).background(Capsule().fill(color(for: risk).opacity(0.15)))
    }
    @ViewBuilder private func riskMessage(_ risk: Risk) -> some View {
        switch risk {
        case .safe: EmptyView()
        case .tight:
            Label("Above the recommended amount. Large programs may be closed by iOS when the desktop and GPU also need memory.", systemImage: "exclamationmark.triangle.fill")
                .font(.footnote).foregroundStyle(.orange).fixedSize(horizontal: false, vertical: true)
        case .over:
            Label("More than iOS currently allows LinuxRunner (\(allowanceMB.map(Self.format) ?? "")). Programs that use it can make iOS close LinuxRunner.", systemImage: "xmark.octagon.fill")
                .font(.footnote).foregroundStyle(.red).fixedSize(horizontal: false, vertical: true)
        }
    }

    // MARK: CPU

    private var cpuCard: some View {
        let automatic = cores == 0
        return card(title: "CPU Cores", symbol: "cpu.fill", colors: [.indigo, .purple],
                    value: automatic ? "Automatic · \(min(4, hostCores))" : "\(cores) of \(hostCores)") {
            HStack(spacing: 8) {
                preset("Efficient", symbol: "leaf.fill", value: min(2, hostCores))
                preset("Balanced", symbol: "dial.medium.fill", value: 0)
                preset("Performance", symbol: "bolt.fill", value: performanceCores > 0 ? performanceCores : hostCores)
            }
            Stepper(value: Binding(get: { automatic ? min(4, hostCores) : cores }, set: { cores = min(hostCores, max(1, $0)) }), in: 1...hostCores) {
                Text("Custom: \(automatic ? min(4, hostCores) : cores) cores").font(.subheadline.monospacedDigit())
            }
            Text("Linux programs start this many worker threads, each on its own core. More cores speed up compiling, rendering and browsers but use more battery and heat. Balanced keeps 4.")
                .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }
    private func preset(_ title: String, symbol: String, value: Int) -> some View {
        let selected = cores == value || (value == 0 && cores == 0)
        return Button { withAnimation(.easeOut(duration: 0.2)) { cores = value } } label: {
            VStack(spacing: 4) {
                Image(systemName: symbol).font(.system(size: 15, weight: .semibold))
                Text(title).font(.caption.weight(.semibold))
                Text(value == 0 ? "\(min(4, hostCores)) cores" : "\(value) cores").font(.caption2.monospacedDigit()).opacity(0.8)
            }
            .frame(maxWidth: .infinity, minHeight: 64)
            .foregroundColor(selected ? .white : .primary)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous)
                .fill(selected ? AnyShapeStyle(LinearGradient(colors: [.indigo, .purple], startPoint: .topLeading, endPoint: .bottomTrailing)) : AnyShapeStyle(Color(.tertiarySystemGroupedBackground))))
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }

    // MARK: Entitlements

    private var entitlementCard: some View {
        card(title: "Memory Entitlements", symbol: "checkmark.shield.fill", colors: [.green, .mint], value: "") {
            entitlementRow("Increased Memory Limit", granted: entitlements.increased)
            entitlementRow("Extended Virtual Addressing", granted: entitlements.extended)
            Text(entitlements.increased || entitlements.extended
                 ? "Read from this installation's signature. The limit above is what iOS actually allows with them."
                 : "Not in this installation's signature. They come from the signing method: a paid developer account or a signer that keeps them (TrollStore and some sideloading tools). Adding them to the IPA alone does not grant them.")
                .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }
    private func entitlementRow(_ title: String, granted: Bool) -> some View {
        HStack {
            Text(title).font(.subheadline)
            Spacer()
            Label(granted ? "Granted" : "Not granted", systemImage: granted ? "checkmark.circle.fill" : "minus.circle")
                .font(.subheadline.weight(.medium)).foregroundStyle(granted ? .green : .secondary)
        }
    }

    // MARK: Helpers

    private func card<Content: View>(title: String, symbol: String, colors: [Color], value: String, @ViewBuilder content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                LRIconTile(symbol: symbol, colors: colors)
                Text(title).font(.headline)
                Spacer()
                Text(value).font(.subheadline.weight(.semibold).monospacedDigit()).foregroundStyle(.secondary)
            }
            content()
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
    static func format(_ mb: Int) -> String {
        mb % 1024 == 0 ? "\(mb / 1024) GB" : String(format: "%.2f GB", Double(mb) / 1024).replacingOccurrences(of: "0 GB", with: " GB")
    }
    private static func sysctlInt(_ name: String) -> Int {
        var value: Int32 = 0; var size = MemoryLayout<Int32>.size
        return sysctlbyname(name, &value, &size, nil, 0) == 0 ? Int(value) : 0
    }
    /// What iOS lets LinuxRunner use right now (footprint plus what is still
    /// available); nil where iOS reports no app limit (Simulator, Mac).
    static func measureAllowanceMB() -> Int? {
        let available = os_proc_available_memory()
        guard available > 0 else { return nil }
        var info = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<natural_t>.size)
        let footprint = withUnsafeMutablePointer(to: &info) { pointer in
            pointer.withMemoryRebound(to: integer_t.self, capacity: Int(count)) { task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count) }
        } == KERN_SUCCESS ? Int(info.phys_footprint) : 0
        return (footprint + available) >> 20
    }
}

/// Range bar under the memory value: the recommended zone, the tight zone up to
/// what iOS allows, and the marker for the current choice.
private struct MemoryRangeBar: View {
    let value: Double, minimum: Double, maximum: Double, recommended: Double
    let allowance: Double?
    var body: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let x = { (v: Double) in CGFloat((min(max(v, minimum), maximum) - minimum) / max(1, maximum - minimum)) * w }
            ZStack(alignment: .leading) {
                Capsule().fill(Color.red.opacity(0.25))
                Capsule().fill(Color.orange.opacity(0.35)).frame(width: x(allowance ?? maximum))
                Capsule().fill(Color.teal.opacity(0.55)).frame(width: x(recommended))
                Circle().fill(Color.white).frame(width: 10, height: 10).shadow(radius: 1).offset(x: x(value) - 5)
            }
        }
        .frame(height: 8)
        .animation(.easeOut(duration: 0.15), value: value)
        .accessibilityHidden(true)
    }
}

// MARK: - Shared settings design (GPU, Devices, File Sharing)
// Cards in the style of CPU & Memory: gradient icon tile, headline, short
// value, content, and long explanations folded into "More info".
struct LRIconTile: View {
    let symbol: String; let colors: [Color]; var size: CGFloat = 34
    var body: some View {
        RoundedRectangle(cornerRadius: size * 0.27, style: .continuous)
            .fill(LinearGradient(colors: colors, startPoint: .topLeading, endPoint: .bottomTrailing))
            .frame(width: size, height: size)
            .overlay(Image(systemName: symbol).font(.system(size: size * 0.47, weight: .semibold)).foregroundColor(.white))
    }
}
struct LRCard<Content: View>: View {
    let title: String; let symbol: String; let colors: [Color]; var value: String? = nil
    @ViewBuilder let content: () -> Content
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                LRIconTile(symbol: symbol, colors: colors)
                Text(title).font(.headline)
                Spacer()
                if let value { Text(value).font(.subheadline.weight(.semibold)).foregroundStyle(.secondary).lineLimit(1) }
            }
            content()
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
}
struct LRChoice: Identifiable { let id: String; let title: String; let subtitle: String; let symbol: String }
struct LRChoiceList: View {
    let choices: [LRChoice]; @Binding var selection: String
    var body: some View {
        VStack(spacing: 8) {
            ForEach(choices) { choice in
                let selected = selection == choice.id
                Button { withAnimation(.easeOut(duration: 0.2)) { selection = choice.id } } label: {
                    HStack(spacing: 12) {
                        Image(systemName: choice.symbol).font(.system(size: 16, weight: .semibold))
                            .foregroundColor(selected ? .white : .accentColor)
                            .frame(width: 34, height: 34)
                            .background(Circle().fill(selected ? AnyShapeStyle(Color.accentColor) : AnyShapeStyle(Color.accentColor.opacity(0.14))))
                        VStack(alignment: .leading, spacing: 2) {
                            Text(choice.title).font(.subheadline.weight(.semibold)).foregroundColor(.primary)
                            Text(choice.subtitle).font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
                        }
                        Spacer(minLength: 4)
                        Image(systemName: selected ? "checkmark.circle.fill" : "circle").font(.title3)
                            .foregroundColor(selected ? .accentColor : Color(.tertiaryLabel))
                    }
                    .padding(10)
                    .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
                    .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(selected ? Color.accentColor.opacity(0.6) : .clear, lineWidth: 1.5))
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(selected ? .isSelected : [])
            }
        }
    }
}
struct LRStatusPill: View {
    let text: String; let color: Color
    var body: some View {
        Text(text).font(.caption2.weight(.semibold)).lineLimit(1)
            .padding(.horizontal, 8).padding(.vertical, 4)
            .foregroundColor(color).background(Capsule().fill(color.opacity(0.15)))
    }
}
struct LRMoreInfo<Content: View>: View {
    var title = "More info"
    @ViewBuilder let content: () -> Content
    @State private var open = false
    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Button { withAnimation(.easeOut(duration: 0.2)) { open.toggle() } } label: {
                HStack(spacing: 4) {
                    Text(title).font(.footnote.weight(.semibold))
                    Image(systemName: "chevron.down").font(.caption2.weight(.bold)).rotationEffect(.degrees(open ? 180 : 0))
                }.foregroundColor(.accentColor)
            }.buttonStyle(.plain)
            if open { content().font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true) }
        }
    }
}
struct LRNavRow: View {
    let title: String; let subtitle: String?; let symbol: String; let colors: [Color]
    var body: some View {
        HStack(spacing: 12) {
            LRIconTile(symbol: symbol, colors: colors, size: 32)
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(.subheadline.weight(.semibold)).foregroundColor(.primary)
                if let subtitle { Text(subtitle).font(.caption).foregroundColor(.secondary).lineLimit(1) }
            }
            Spacer(minLength: 4)
            Image(systemName: "chevron.right").font(.caption.weight(.semibold)).foregroundColor(Color(.tertiaryLabel))
        }
        .padding(.vertical, 4).contentShape(Rectangle())
    }
}

// MARK: - Updates (Settings › About › Updates)

/// Checks GitHub Releases for a newer LinuxRunner, downloads the IPA with
/// progress and hands it to the user's own installer. iOS does not let an app
/// replace itself: installation always happens in SideStore, AltStore,
/// TrollStore or another signer, which keeps the app identity, its data and
/// installed Linux distributions as an ordinary update.
@MainActor final class UpdateChecker: NSObject, ObservableObject, URLSessionDownloadDelegate {
    static let shared = UpdateChecker()
    static let releasesAPI = URL(string: "https://api.github.com/repos/mxhm11cr/LinuxRunner/releases/latest")!
    static let releasesPage = URL(string: "https://github.com/mxhm11cr/LinuxRunner/releases")!
    struct Release: Equatable {
        let version: String, build: Int?, title: String, notes: String, published: Date?, page: URL
        let ipaName: String?, ipaURL: URL?, ipaSize: Int64?, ipaDigest: String?
    }
    enum State: Equatable { case idle, checking, upToDate, available, failed(String) }
    @Published var state: State = .idle
    @Published var release: Release?
    @Published var progress: Double?
    @Published var downloaded: URL?
    @Published var downloadError: String?
    @Published var lastChecked: Date? = UserDefaults.standard.object(forKey: "LinuxRunnerUpdates.lastChecked") as? Date
    var automatic: Bool {
        get { UserDefaults.standard.object(forKey: "LinuxRunnerUpdates.automatic") as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: "LinuxRunnerUpdates.automatic"); objectWillChange.send() }
    }
    private var task: URLSessionDownloadTask?
    private lazy var session = URLSession(configuration: .default, delegate: self, delegateQueue: .main)

    let installedVersion = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0"
    let installedBuild = Int(Bundle.main.infoDictionary?["CFBundleVersion"] as? String ?? "") ?? 0
    var updateAvailable: Bool { state == .available }

    /// Checks at most once a day when automatic checks are on.
    func checkIfDue() {
        guard automatic, state != .checking else { return }
        if let lastChecked, Date().timeIntervalSince(lastChecked) < 86_400, release != nil { return }
        Task { await check() }
    }
    func check() async {
        state = .checking
        var request = URLRequest(url: Self.releasesAPI, timeoutInterval: 20)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("LinuxRunner-Updates", forHTTPHeaderField: "User-Agent")
        do {
            let (data, response) = try await URLSession.shared.data(for: request)
            let code = (response as? HTTPURLResponse)?.statusCode ?? 0
            guard code == 200 else {
                state = .failed(code == 403 ? "GitHub limits how often it can be asked. Try again in an hour." : "GitHub answered with status \(code).")
                return
            }
            guard let json = try JSONSerialization.jsonObject(with: data) as? [String: Any] else { state = .failed("GitHub sent an unexpected answer."); return }
            let parsed = Self.parse(json)
            release = parsed
            lastChecked = Date(); UserDefaults.standard.set(lastChecked, forKey: "LinuxRunnerUpdates.lastChecked")
            state = Self.isNewer(parsed, thanVersion: installedVersion, build: installedBuild) ? .available : .upToDate
        } catch {
            state = .failed((error as? URLError)?.code == .notConnectedToInternet ? "No internet connection." : error.localizedDescription)
        }
    }
    static func parse(_ json: [String: Any]) -> Release {
        let tag = (json["tag_name"] as? String ?? "").trimmingCharacters(in: CharacterSet(charactersIn: "vV "))
        let title = json["name"] as? String ?? tag
        // Release titles read "LinuxRunner 1.1.3 — Build 915".
        let build = title.range(of: #"[Bb]uild\s*(\d+)"#, options: .regularExpression).flatMap { Int(title[$0].filter(\.isNumber)) }
        let assets = json["assets"] as? [[String: Any]] ?? []
        let ipa = assets.first { ($0["name"] as? String ?? "").lowercased().hasSuffix(".ipa") }
        let iso = ISO8601DateFormatter()
        return Release(version: tag, build: build, title: title, notes: json["body"] as? String ?? "",
                       published: (json["published_at"] as? String).flatMap(iso.date(from:)),
                       page: (json["html_url"] as? String).flatMap(URL.init(string:)) ?? releasesPage,
                       ipaName: ipa?["name"] as? String, ipaURL: (ipa?["browser_download_url"] as? String).flatMap(URL.init(string:)),
                       ipaSize: (ipa?["size"] as? NSNumber)?.int64Value,
                       ipaDigest: (ipa?["digest"] as? String)?.replacingOccurrences(of: "sha256:", with: ""))
    }
    /// Version first (1.1.10 > 1.1.9), then build number for the same version.
    static func isNewer(_ release: Release, thanVersion version: String, build: Int) -> Bool {
        let a = release.version.split(separator: ".").map { Int($0) ?? 0 }, b = version.split(separator: ".").map { Int($0) ?? 0 }
        for i in 0..<max(a.count, b.count) {
            let x = i < a.count ? a[i] : 0, y = i < b.count ? b[i] : 0
            if x != y { return x > y }
        }
        return (release.build ?? 0) > build
    }

    // MARK: Download
    static var downloadsFolder: URL {
        let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Downloads", isDirectory: true)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }
    func download() {
        guard let url = release?.ipaURL, task == nil else { return }
        downloadError = nil; downloaded = nil; progress = 0
        task = session.downloadTask(with: url); task?.resume()
    }
    func cancel() { task?.cancel(); task = nil; progress = nil }
    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask, didWriteData bytesWritten: Int64, totalBytesWritten: Int64, totalBytesExpectedToWrite: Int64) {
        Task { @MainActor in
            let total = totalBytesExpectedToWrite > 0 ? totalBytesExpectedToWrite : (release?.ipaSize ?? 0)
            progress = total > 0 ? Double(totalBytesWritten) / Double(total) : nil
        }
    }
    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask, didFinishDownloadingTo location: URL) {
        // The temporary file disappears when this returns: move it synchronously.
        let name = downloadTask.originalRequest?.url?.lastPathComponent ?? "LinuxRunner.ipa"
        let target = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Downloads/" + name)
        try? FileManager.default.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
        try? FileManager.default.removeItem(at: target)
        let moved = (try? FileManager.default.moveItem(at: location, to: target)) != nil
        let digest = moved ? Self.sha256(of: target) : nil
        Task { @MainActor in
            task = nil; progress = nil
            guard moved else { downloadError = "The download could not be saved."; return }
            if let expected = release?.ipaDigest, let digest, expected.lowercased() != digest {
                try? FileManager.default.removeItem(at: target)
                downloadError = "The downloaded file does not match the checksum GitHub published. It was deleted; try again."
                return
            }
            downloaded = target
        }
    }
    nonisolated func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        guard let error, (error as? URLError)?.code != .cancelled else { return }
        Task { @MainActor in self.task = nil; progress = nil; downloadError = error.localizedDescription }
    }
    nonisolated static func sha256(of url: URL) -> String? {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? handle.close() }
        var hasher = SHA256()
        while let chunk = try? handle.read(upToCount: 1 << 20), !chunk.isEmpty { hasher.update(data: chunk) }
        return hasher.finalize().map { String(format: "%02x", $0) }.joined()
    }

    // MARK: Installers (handoff only; each asks the user to confirm)
    struct Installer: Identifiable { let id: String; let name: String; let symbol: String; let url: URL }
    func installers() -> [Installer] {
        guard let remote = release?.ipaURL?.absoluteString.addingPercentEncoding(withAllowedCharacters: .alphanumerics) else { return [] }
        return [("sidestore", "SideStore", "arrow.down.app.fill", "sidestore://install?url="),
                ("altstore", "AltStore", "arrow.down.app", "altstore://install?url="),
                ("apple-magnifier", "TrollStore", "star.circle.fill", "apple-magnifier://install?url=")]
            .compactMap { id, name, symbol, prefix in
                guard let url = URL(string: prefix + remote), UIApplication.shared.canOpenURL(url) else { return nil }
                return Installer(id: id, name: name, symbol: symbol, url: url)
            }
    }
}

struct UpdatesView: View {
    @ObservedObject private var updates = UpdateChecker.shared
    @State private var shareURL: URL?
    var body: some View {
        ScrollView {
            VStack(spacing: 16) {
                statusCard
                if let release = updates.release, updates.state == .available || updates.state == .upToDate {
                    if updates.state == .available { installCard(release) }
                    notesCard(release)
                }
                settingsCard
            }
            .padding(.horizontal, 20).padding(.vertical, 12).padding(.bottom, 96)
            .animation(.easeOut(duration: 0.2), value: updates.state)
        }
        .background(Color(.systemGroupedBackground).ignoresSafeArea())
        .navigationTitle("Updates").navigationBarTitleDisplayMode(.inline)
        .task { if updates.release == nil { await updates.check() } }
        .refreshable { await updates.check() }
        .sheet(item: Binding(get: { shareURL.map { ExportItem(url: $0) } }, set: { if $0 == nil { shareURL = nil } })) { item in
            UpdateShareSheet(url: item.url)
        }
    }
    private var statusCard: some View {
        VStack(spacing: 12) {
            LRIconTile(symbol: statusSymbol, colors: statusColors, size: 60)
            Text(statusTitle).font(.title3.weight(.semibold)).multilineTextAlignment(.center)
            Text(statusDetail).font(.subheadline).foregroundStyle(.secondary).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 24) {
                versionColumn("Installed", "\(updates.installedVersion) (\(updates.installedBuild))")
                versionColumn("Latest", updates.release.map { "\($0.version)" + ($0.build.map { " (\($0))" } ?? "") } ?? "—")
            }.padding(.top, 4)
            Button { Task { await updates.check() } } label: {
                HStack(spacing: 8) {
                    if updates.state == .checking { ProgressView() }
                    Text(updates.state == .checking ? "Checking…" : "Check for Updates").font(.body.weight(.semibold))
                }.frame(maxWidth: .infinity, minHeight: 44)
            }
            .buttonStyle(.borderedProminent).disabled(updates.state == .checking)
            if let checked = updates.lastChecked {
                Text("Last checked \(checked.formatted(.relative(presentation: .named)))").font(.caption).foregroundStyle(.secondary)
            }
        }
        .padding(20).frame(maxWidth: .infinity)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
    private func versionColumn(_ label: String, _ value: String) -> some View {
        VStack(spacing: 2) {
            Text(label).font(.caption).foregroundStyle(.secondary)
            Text(value).font(.subheadline.weight(.semibold).monospacedDigit())
        }
    }
    private var statusSymbol: String {
        switch updates.state {
        case .available: return "arrow.down.circle.fill"
        case .upToDate: return "checkmark.seal.fill"
        case .failed: return "exclamationmark.triangle.fill"
        default: return "arrow.triangle.2.circlepath"
        }
    }
    private var statusColors: [Color] {
        switch updates.state {
        case .available: return [.blue, .indigo]
        case .upToDate: return [.green, .mint]
        case .failed: return [.orange, .red]
        default: return [.gray, .secondary]
        }
    }
    private var statusTitle: String {
        switch updates.state {
        case .available: return "LinuxRunner \(updates.release?.version ?? "") is available"
        case .upToDate: return "LinuxRunner is up to date"
        case .checking: return "Checking GitHub Releases"
        case .failed: return "Could not check for updates"
        case .idle: return "Updates"
        }
    }
    private var statusDetail: String {
        switch updates.state {
        case .failed(let reason): return reason
        case .available: return "Install it with the same tool you used for LinuxRunner. Your settings and Linux distributions stay as they are."
        case .upToDate: return "You have the latest release."
        default: return "Releases come from LinuxRunner's GitHub page."
        }
    }
    private func installCard(_ release: UpdateChecker.Release) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                LRIconTile(symbol: "shippingbox.fill", colors: [.blue, .cyan])
                VStack(alignment: .leading, spacing: 2) {
                    Text("Install the Update").font(.headline)
                    if let size = release.ipaSize { Text(ByteCountFormatter.string(fromByteCount: size, countStyle: .file)).font(.caption).foregroundStyle(.secondary) }
                }
            }
            let installers = updates.installers()
            if !installers.isEmpty {
                ForEach(installers) { installer in
                    Button { UIApplication.shared.open(installer.url) } label: {
                        Label("Install with \(installer.name)", systemImage: installer.symbol).frame(maxWidth: .infinity, minHeight: 40)
                    }.buttonStyle(.bordered)
                }
            }
            if let progress = updates.progress {
                VStack(alignment: .leading, spacing: 6) {
                    ProgressView(value: progress)
                    HStack { Text("Downloading \(Int(progress * 100))%").font(.caption.monospacedDigit()).foregroundStyle(.secondary); Spacer(); Button("Cancel") { updates.cancel() }.font(.caption) }
                }
            } else if let file = updates.downloaded {
                Button { shareURL = file } label: {
                    Label("Open IPA in…", systemImage: "square.and.arrow.up").frame(maxWidth: .infinity, minHeight: 40)
                }.buttonStyle(.borderedProminent)
                Text("Saved in Files › On My iPhone › LinuxRunner › Downloads. Choose your signing app in the share sheet, or open it from Files.")
                    .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            } else if release.ipaURL != nil {
                Button { updates.download() } label: {
                    Label("Download IPA", systemImage: "arrow.down.circle").frame(maxWidth: .infinity, minHeight: 40)
                }.buttonStyle(installers.isEmpty ? AnyPrimitiveButtonStyle(BorderedProminentButtonStyle()) : AnyPrimitiveButtonStyle(BorderedButtonStyle()))
            }
            if let error = updates.downloadError { Label(error, systemImage: "exclamationmark.triangle.fill").font(.footnote).foregroundStyle(.orange) }
            Text("iOS does not let an app replace itself. The installer you choose signs and installs the update; LinuxRunner never asks for your Apple ID. Keep the same bundle identifier so your data stays.")
                .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
    private func notesCard(_ release: UpdateChecker.Release) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text(release.title).font(.headline)
                Spacer()
                if let date = release.published { Text(date.formatted(date: .abbreviated, time: .omitted)).font(.caption).foregroundStyle(.secondary) }
            }
            ForEach(Array(UpdateNotes.blocks(release.notes).enumerated()), id: \.offset) { _, block in
                switch block {
                case .heading(let text): Text(text).font(.subheadline.weight(.semibold)).padding(.top, 6)
                case .bullet(let text): HStack(alignment: .firstTextBaseline, spacing: 8) { Text("•").foregroundStyle(.secondary); Text(UpdateNotes.inline(text)).font(.footnote) }
                case .paragraph(let text): Text(UpdateNotes.inline(text)).font(.footnote).foregroundStyle(.secondary)
                }
            }
            Link(destination: release.page) { Label("View on GitHub", systemImage: "safari").font(.footnote) }
        }
        .padding(16).frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
    private var settingsCard: some View {
        Toggle(isOn: Binding(get: { updates.automatic }, set: { updates.automatic = $0 })) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Check Automatically").font(.subheadline.weight(.medium))
                Text("Once a day when you open Settings").font(.caption).foregroundStyle(.secondary)
            }
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 20, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
}

/// Minimal Markdown for release notes: headings, bullets and paragraphs, with
/// inline bold, code and links rendered by AttributedString.
enum UpdateNotes {
    enum Block { case heading(String), bullet(String), paragraph(String) }
    static func blocks(_ markdown: String) -> [Block] {
        var result = [Block](), inCode = false
        for raw in markdown.components(separatedBy: .newlines) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.hasPrefix("```") { inCode.toggle(); continue }
            if line.isEmpty || inCode { if inCode, !line.isEmpty { result.append(.paragraph("`" + line + "`")) }; continue }
            if line.hasPrefix("#") { result.append(.heading(line.drop { $0 == "#" }.trimmingCharacters(in: .whitespaces))) }
            else if line.hasPrefix("- ") || line.hasPrefix("* ") { result.append(.bullet(String(line.dropFirst(2)))) }
            else { result.append(.paragraph(line)) }
        }
        return result
    }
    static func inline(_ text: String) -> AttributedString {
        (try? AttributedString(markdown: text, options: .init(interpretedSyntax: .inlineOnlyPreservingWhitespace))) ?? AttributedString(text)
    }
}

/// Share sheet for the downloaded IPA (kept on disk, unlike exports).
private struct UpdateShareSheet: UIViewControllerRepresentable {
    let url: URL
    func makeUIViewController(context: Context) -> UIActivityViewController { UIActivityViewController(activityItems: [url], applicationActivities: nil) }
    func updateUIViewController(_ controller: UIActivityViewController, context: Context) {}
}

private struct AnyPrimitiveButtonStyle: PrimitiveButtonStyle {
    private let make: (Configuration) -> AnyView
    init<S: PrimitiveButtonStyle>(_ style: S) { make = { AnyView(style.makeBody(configuration: $0)) } }
    func makeBody(configuration: Configuration) -> some View { make(configuration) }
}

// MARK: - Built-in JIT (LinuxRunnerJITHelper.appex + StikJIT)

/// Enables JIT from inside LinuxRunner: the JIT helper extension (its own
/// process) runs StikJIT with this device's pairing file through LocalDevVPN.
/// The extension is started with NSExtension, looked up at runtime because iOS offers no public API to run an app extension on demand.
@objc private protocol LRExtensionClassShim {
    @objc(extensionWithIdentifier:error:) func `extension`(withIdentifier identifier: String) throws -> AnyObject
}
@objc private protocol LRExtensionShim {
    @objc(beginExtensionRequestWithInputItems:completion:) func beginExtensionRequest(withInputItems items: [Any], completion: @escaping (NSUUID?) -> Void)
    @objc(setRequestCompletionBlock:) func setRequestCompletionBlock(_ block: @escaping (NSUUID?, [Any]?) -> Void)
    @objc(setRequestCancellationBlock:) func setRequestCancellationBlock(_ block: @escaping (NSUUID?, NSError?) -> Void)
    @objc(setRequestInterruptionBlock:) func setRequestInterruptionBlock(_ block: @escaping (NSUUID?) -> Void)
}

/// The port of this iPhone's remote pairing service (RemoteXPC), which the
/// built-in JIT reaches at 10.7.0.1 through LocalDevVPN. iOS does not use a
/// fixed port: it advertises the service as _remotepairing._tcp over Bonjour
/// (the copy on the loopback interface is this iPhone's own). StikJIT alone
/// always tries 49152 and times out on devices whose service is elsewhere
/// ("Timed out connecting to 10.7.0.1:49152"). Same lookup as StikDebug's
/// RemotePairingPortResolver; 49152 only when nothing is advertised.
enum RemotePairingPort {
    static let fallback: UInt16 = 49152
    private(set) static var lastEndpoint = "not looked up yet"
    static func discover(timeout: TimeInterval = 5, completion: @escaping (UInt16, String) -> Void) {
        let queue = DispatchQueue(label: "dev.linuxrunner.remote-pairing-port")
        let parameters = NWParameters.tcp
        parameters.includePeerToPeer = true
        let browser = NWBrowser(for: .bonjour(type: "_remotepairing._tcp", domain: "local."), using: parameters)
        var connection: NWConnection?
        var picked = false, pickedLoopback = false, finished = false
        func finish(_ port: UInt16?) {
            guard !finished else { return }
            finished = true
            browser.cancel(); connection?.cancel()
            let result = (port ?? fallback, port == nil ? "not advertised, default" : "Bonjour")
            DispatchQueue.main.async {
                lastEndpoint = "10.7.0.1:\(result.0) (\(result.1))"
                LRRuntimeBridge.logCategory("JIT", event: "remote pairing endpoint \(lastEndpoint)")
                completion(result.0, result.1)
            }
        }
        browser.browseResultsChangedHandler = { results, _ in
            guard !finished else { return }
            let candidates = results.compactMap { result -> (Network.NWEndpoint, Bool)? in
                guard case .service = result.endpoint else { return nil }
                return (result.endpoint, result.interfaces.contains { $0.name.hasPrefix("lo") })
            }
            guard let choice = candidates.first(where: { $0.1 }) ?? candidates.first,
                  !picked || (!pickedLoopback && choice.1) else { return }
            picked = true; pickedLoopback = choice.1
            connection?.cancel()
            let attempt = NWConnection(to: choice.0, using: parameters)
            connection = attempt
            func record() {
                if case .hostPort(_, let port)? = attempt.currentPath?.remoteEndpoint, port.rawValue != 0 { finish(port.rawValue) }
            }
            attempt.pathUpdateHandler = { path in if path.status == .satisfied { record() } }
            attempt.stateUpdateHandler = { state in
                switch state {
                case .ready, .waiting: record()
                case .failed: finish(nil)
                default: break
                }
            }
            attempt.start(queue: queue)
        }
        browser.stateUpdateHandler = { state in if case .failed = state { finish(nil) } }
        browser.start(queue: queue)
        queue.asyncAfter(deadline: .now() + timeout) { finish(nil) }
    }
}

/// The loopback tunnel inside this installation (LinuxRunnerTunnel.appex, builds
/// with LINUXRUNNER_TUNNEL=YES). It does LocalDevVPN's job for the built-in JIT
/// and is connected only while the JIT helper works. iOS asks once to allow the
/// VPN configuration.
@MainActor final class BuiltInTunnel {
    static let shared = BuiltInTunnel()
    /// Why the tunnel could not be used the last time, or nil.
    private(set) var lastFailure: String?
    private var manager: NETunnelProviderManager?
    static let providerIdentifier: String? =
        Bundle.main.builtInPlugInsURL.flatMap { Bundle(url: $0.appendingPathComponent("LinuxRunnerTunnel.appex"))?.bundleIdentifier }
    static var isEmbedded: Bool { providerIdentifier != nil }

    /// Another loopback VPN (LocalDevVPN) is up: its interface has one of the
    /// addresses it uses by default.
    private static var externalLoopbackConnected: Bool {
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0 else { return false }
        defer { freeifaddrs(list) }
        for item in sequence(first: list, next: { $0?.pointee.ifa_next }) {
            guard let entry = item?.pointee, let address = entry.ifa_addr, address.pointee.sa_family == UInt8(AF_INET),
                  String(cString: entry.ifa_name).hasPrefix("utun") else { continue }
            let value = address.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { UInt32(bigEndian: $0.pointee.sin_addr.s_addr) }
            if value == 0x0A07_0101 || value == 0x0A07_0000 { return true }   // 10.7.1.1, 10.7.0.0
        }
        return false
    }

    /// Connects the tunnel. True when it is up and the caller must close() it;
    /// false when there is none or another loopback VPN is used instead.
    func open() async -> Bool {
        lastFailure = nil
        guard let identifier = Self.providerIdentifier else { return false }
        do {
            let known = try await NETunnelProviderManager.loadAllFromPreferences()
                .first { ($0.protocolConfiguration as? NETunnelProviderProtocol)?.providerBundleIdentifier == identifier }
            if known?.connection.status != .connected && Self.externalLoopbackConnected { return false }
            let manager = known ?? NETunnelProviderManager()
            self.manager = manager
            if known == nil || !manager.isEnabled {
                let configuration = NETunnelProviderProtocol()
                configuration.providerBundleIdentifier = identifier
                configuration.serverAddress = "This device"
                manager.protocolConfiguration = configuration
                manager.localizedDescription = "LinuxRunner JIT"
                manager.isEnabled = true
                try await manager.saveToPreferences()
                try await manager.loadFromPreferences()   // a new configuration starts only after a reload
            }
            if manager.connection.status != .connected { try manager.connection.startVPNTunnel() }
            for attempt in 0..<150 {
                switch manager.connection.status {
                case .connected:
                    LRRuntimeBridge.logCategory("JIT", event: "built-in tunnel connected")
                    return true
                case .disconnected where attempt > 30, .invalid: throw NEVPNError(.connectionFailed)
                default: try await Task.sleep(nanoseconds: 100_000_000)
                }
            }
            manager.connection.stopVPNTunnel()
            throw NEVPNError(.connectionFailed)
        } catch {
            lastFailure = error.localizedDescription
            LRRuntimeBridge.logCategory("JIT", event: "built-in tunnel unavailable: \(error)")
            return false
        }
    }
    func close() {
        manager?.connection.stopVPNTunnel()
        LRRuntimeBridge.logCategory("JIT", event: "built-in tunnel closed")
    }
}

@MainActor final class BuiltInJIT: ObservableObject {
    static let shared = BuiltInJIT()
    struct Reply { let ok: Bool; let message: String; let txm: Bool? }
    @Published var busy: String?
    @Published var lastMessage: String?
    @Published var lastOK = false
    @Published private(set) var hasPairingFile = FileManager.default.fileExists(atPath: BuiltInJIT.pairingURL.path)
    var automatic: Bool {
        get { UserDefaults.standard.bool(forKey: "LinuxRunnerJIT.builtInAutomatic") }
        set { UserDefaults.standard.set(newValue, forKey: "LinuxRunnerJIT.builtInAutomatic"); objectWillChange.send() }
    }
    private var live: [AnyObject] = []

    static var pairingURL: URL {
        let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("JIT", isDirectory: true)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        var values = URLResourceValues(); values.isExcludedFromBackup = true
        var mutable = folder; try? mutable.setResourceValues(values)
        return folder.appendingPathComponent("pairing.mobiledevicepairing")
    }
    static var helperIdentifier: String? {
        Bundle.main.builtInPlugInsURL.flatMap { Bundle(url: $0.appendingPathComponent("LinuxRunnerJITHelper.appex"))?.bundleIdentifier }
    }
    /// Why the built-in method cannot run here, or nil.
    static var unavailableReason: String? {
        #if targetEnvironment(simulator)
        return "Built-in JIT works only on an iPhone or iPad."
        #else
        guard #available(iOS 17.4, *) else { return "Built-in JIT needs iOS 17.4 or later. Use StikDebug instead." }
        if getenv("LC_HOME_PATH") != nil { return "Built-in JIT does not work inside LiveContainer. Use StikDebug instead." }
        if helperIdentifier == nil { return "The JIT helper is missing from this installation. Reinstall LinuxRunner and keep its app extensions if your sideloading tool asks." }
        return nil
        #endif
    }

    /// Saves the pairing file (it identifies this iPhone to iOS's developer
    /// services; it never leaves the device).
    func importPairing(from url: URL) throws {
        let access = url.startAccessingSecurityScopedResource(); defer { if access { url.stopAccessingSecurityScopedResource() } }
        let data = try Data(contentsOf: url)
        // Lockdown pairing files (jitterbugpair, iloader) and RPPairing files are property lists.
        guard let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any], !plist.isEmpty else {
            throw NSError(domain: "LinuxRunnerJIT", code: 1, userInfo: [NSLocalizedDescriptionKey: "This is not a pairing file. Create one with jitterbugpair, iloader or SideStore's pairing tool, then import the .mobiledevicepairing or .plist file."])
        }
        try data.write(to: Self.pairingURL, options: [.atomic, .completeFileProtectionUntilFirstUserAuthentication])
        hasPairingFile = true
        lastMessage = "Pairing file imported."; lastOK = true
    }
    /// Pairing made on this device (OnDevicePairing).
    func storePairing(_ data: Data) throws {
        try data.write(to: Self.pairingURL, options: [.atomic, .completeFileProtectionUntilFirstUserAuthentication])
        hasPairingFile = true
        lastMessage = "Paired on this device."; lastOK = true
    }
    func removePairing() {
        try? FileManager.default.removeItem(at: Self.pairingURL); hasPairingFile = false
        lastMessage = nil
    }

    func send(_ operation: String, completion: @escaping (Reply) -> Void) {
        if operation == "reset" || Self.unavailableReason != nil { dispatch(operation, port: nil, completion: completion); return }
        Task { @MainActor in
            guard await BuiltInTunnel.shared.open() else { self.locateAndDispatch(operation, completion: completion); return }
            var open = true
            let close = { if open { open = false; BuiltInTunnel.shared.close() } }
            // The helper always answers; this only bounds a tunnel left by one that hangs.
            DispatchQueue.main.asyncAfter(deadline: .now() + 300) { close() }
            self.locateAndDispatch(operation) { reply in close(); completion(reply) }
        }
    }
    private func locateAndDispatch(_ operation: String, completion: @escaping (Reply) -> Void) {
        RemotePairingPort.discover { [weak self] port, source in
            self?.dispatch(operation, port: port) { reply in
                guard !reply.ok, reply.message.contains("Timed out connecting") || reply.message.contains("Connection refused") else { completion(reply); return }
                let hint = source == "Bonjour"
                    ? " This iPhone's remote pairing service was found at port \(port), but it did not answer through LocalDevVPN: connect LocalDevVPN (on Wi-Fi, not cellular), turn off any other VPN, then Check Setup again."
                    : " This iPhone did not advertise its remote pairing service, so the default port \(port) was tried. Connect LocalDevVPN on Wi-Fi, allow Local Network access for LinuxRunner (Settings › Privacy & Security › Local Network), turn off any other VPN, and pair again if it still fails."
                let tunnel = BuiltInTunnel.shared.lastFailure.map { " LinuxRunner's own tunnel could not start: \($0)" } ?? ""
                completion(Reply(ok: false, message: reply.message + hint + tunnel, txm: reply.txm))
            }
        }
    }
    private func dispatch(_ operation: String, port: UInt16?, completion: @escaping (Reply) -> Void) {
        func fail(_ text: String) { completion(Reply(ok: false, message: text, txm: nil)) }
        if let reason = Self.unavailableReason { fail(reason); return }
        guard let identifier = Self.helperIdentifier else { fail("The JIT helper is missing."); return }
        var info: [String: Any] = ["lr-jit-op": operation]
        if operation != "reset" {
            guard let pairing = try? Data(contentsOf: Self.pairingURL) else { fail("Import this iPhone's pairing file first."); return }
            info["lr-jit-pairing"] = pairing
        }
        if operation == "enable" { info["lr-jit-pid"] = NSNumber(value: getpid()) }
        if let port { info["lr-jit-port"] = NSNumber(value: port) }
        if NSClassFromString("NSExtension") == nil { dlopen("/System/Library/Frameworks/ExtensionFoundation.framework/ExtensionFoundation", RTLD_NOW) }
        guard let type = NSClassFromString("NSExtension") else { fail("iOS did not provide the extension service the JIT helper needs."); return }
        let factory = unsafeBitCast(type as AnyObject, to: LRExtensionClassShim.self)
        guard let found = try? factory.extension(withIdentifier: identifier) else { fail("iOS could not find the JIT helper (\(identifier)). Reinstall LinuxRunner with its app extensions."); return }
        let shim = unsafeBitCast(found, to: LRExtensionShim.self)
        live.append(found)
        var finished = false
        let finish: (Reply) -> Void = { [weak self] reply in
            DispatchQueue.main.async {
                guard !finished else { return }
                finished = true
                self?.live.removeAll { $0 === found }
                completion(reply)
            }
        }
        shim.setRequestCompletionBlock { _, items in
            let reply = (items?.first as? NSExtensionItem)?.userInfo ?? [:]
            finish(Reply(ok: reply["lr-jit-ok"] as? Bool ?? false, message: reply["lr-jit-message"] as? String ?? "The JIT helper finished without an answer.", txm: reply["lr-jit-txm"] as? Bool))
        }
        shim.setRequestCancellationBlock { _, error in finish(Reply(ok: false, message: "The JIT helper stopped: \(error?.localizedDescription ?? "cancelled")", txm: nil)) }
        shim.setRequestInterruptionBlock { _ in finish(Reply(ok: false, message: "The JIT helper stopped unexpectedly. Try again.", txm: nil)) }
        let item = NSExtensionItem(); item.userInfo = info
        shim.beginExtensionRequest(withInputItems: [item]) { uuid in
            if uuid == nil { finish(Reply(ok: false, message: "iOS did not start the JIT helper. Reinstall LinuxRunner with its app extensions.", txm: nil)) }
        }
        LRRuntimeBridge.logCategory("JIT", event: "built-in helper: \(operation) requested")
    }

    /// Checks LocalDevVPN, the pairing and the Developer Disk Image.
    func prepare() {
        busy = "Preparing"; lastMessage = "Connecting to this device's developer services and checking the Developer Disk Image (the first time it downloads it)…"; lastOK = false
        send("prepare") { [weak self] reply in
            self?.busy = nil; self?.lastOK = reply.ok; self?.lastMessage = reply.message
            LRRuntimeBridge.logCategory("JIT", event: "built-in helper: prepare ok=\(reply.ok) \(reply.message)")
        }
    }

    /// Attaches through the helper, then lets the runtime verify and start JIT
    /// (as soon as the debugger is attached on TXM devices, after the clean
    /// detach otherwise). Success is reported only from the runtime's check.
    func enable(onFinish: @escaping (Bool, String) -> Void) {
        busy = "Enabling"; lastMessage = "Attaching the debugger to LinuxRunner…"; lastOK = false
        var activated = false
        func activate() -> (Bool, String) {
            var detail: NSString?
            if LRRuntimeBridge.executionMode() == "interpreter" { LRRuntimeBridge.setExecutionMode("automatic") }
            let ok = LRRuntimeBridge.activateJIT(&detail)
            return (ok, detail as String? ?? "")
        }
        let started = Date()
        let watcher = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { timer in
            // universal.js keeps the debugger attached and answers the region
            // request that activation makes.
            if !activated && LRRuntimeBridge.requiresPreparedJITRegion() && LRRuntimeBridge.debuggerAttached() {
                activated = true; timer.invalidate()
                let (ok, detail) = activate()
                Task { @MainActor in
                    self.lastOK = ok; self.lastMessage = ok ? "JIT is active." : detail
                    onFinish(ok, detail)
                }
            }
            if Date().timeIntervalSince(started) > 120 { timer.invalidate() }
        }
        send("enable") { [weak self] reply in
            watcher.invalidate()
            guard let self else { return }
            self.busy = nil
            LRRuntimeBridge.logCategory("JIT", event: "built-in helper: enable ok=\(reply.ok) \(reply.message)")
            if activated { return }
            if reply.ok {
                activated = true
                let (ok, detail) = activate()
                self.lastOK = ok; self.lastMessage = ok ? "JIT is active." : detail
                onFinish(ok, detail)
            } else {
                self.lastOK = false; self.lastMessage = reply.message
                onFinish(false, reply.message)
            }
        }
    }

    /// Settings › JIT › Enable automatically: once per launch, when set up.
    private var triedAtLaunch = false
    func enableAtLaunchIfConfigured() {
        guard !triedAtLaunch, automatic, hasPairingFile, Self.unavailableReason == nil, LRRuntimeBridge.jitCompiledIn(),
              LRRuntimeBridge.executionMode() != "interpreter",
              (LRRuntimeBridge.executionBackendStatus() as? [String: Any])?["active"] as? String != "jit" else { return }
        triedAtLaunch = true
        enable { _, _ in }
    }
}

// MARK: - On-device pairing (iOS 27+, deps/lr-pairing)

/// Pairs LinuxRunner with this iPhone without a computer: LinuxRunner
/// announces itself as a pairable host; in Settings › Privacy & Security ›
/// Developer Mode the user picks LinuxRunner and types the code shown here.
/// The resulting pairing file is what the built-in JIT uses.
@MainActor final class OnDevicePairing: ObservableObject {
    static let shared = OnDevicePairing()
    static let timeout: TimeInterval = 300
    enum Phase: Equatable { case idle, waiting, pin(String), paired(String), failed(String) }
    @Published private(set) var phase: Phase = .idle
    static var isSupported: Bool { ProcessInfo.processInfo.isOperatingSystemAtLeast(OperatingSystemVersion(majorVersion: 27, minorVersion: 0, patchVersion: 0)) }
    var active: Bool { if case .waiting = phase { return true }; if case .pin = phase { return true }; return false }
    private var session: OpaquePointer?
    private var registration: DNSServiceRef?
    private var grace: UIBackgroundTaskIdentifier = .invalid
    private var deadline: Timer?
    private static var deviceKind: String { UIDevice.current.userInterfaceIdiom == .pad ? "iPad" : "iPhone" }

    func start() {
        guard Self.isSupported, !active, session == nil else { return }
        var error: UnsafeMutablePointer<CChar>?
        guard let session = lr_pairing_new("LinuxRunner", &error) else { phase = .failed(Self.take(error) ?? "LinuxRunner could not open its pairing port."); return }
        self.session = session
        phase = .waiting
        UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound]) { _, _ in }
        guard publish(session) else { lr_pairing_free(session); self.session = nil; return }
        grace = UIApplication.shared.beginBackgroundTask(withName: "LinuxRunner pairing") {
            MainActor.assumeIsolated { OnDevicePairing.shared.cancel(reason: "iOS paused LinuxRunner before pairing finished. Try again and pair from Settings straight away.") }
        }
        deadline = Timer.scheduledTimer(withTimeInterval: Self.timeout, repeats: false) { _ in
            MainActor.assumeIsolated { OnDevicePairing.shared.cancel(reason: "Pairing timed out. Start again when you are ready.") }
        }
        LRRuntimeBridge.logCategory("JIT", event: "on-device pairing started")
        DispatchQueue.global(qos: .userInitiated).async {
            var bytes: UnsafeMutablePointer<UInt8>?, length = 0
            var device: UnsafeMutablePointer<CChar>?, failure: UnsafeMutablePointer<CChar>?
            let status = lr_pairing_accept(session, { pin, _ in
                guard let pin else { return }
                let code = String(cString: pin)
                DispatchQueue.main.async { OnDevicePairing.shared.showPin(code) }
            }, nil, &bytes, &length, &device, &failure)
            let data = bytes.map { Data(bytes: $0, count: length) }
            lr_pairing_bytes_free(bytes, length)
            let name = Self.take(device), message = Self.take(failure)
            DispatchQueue.main.async { OnDevicePairing.shared.finished(status, data, name, message) }
        }
    }
    func cancel(reason: String? = nil) {
        guard let session else { return }
        lr_pairing_cancel(session)
        stopAdvertising()
        phase = reason.map(Phase.failed) ?? .idle
    }
    private func showPin(_ pin: String) {
        guard active else { return }
        phase = .pin(pin)
        if UIApplication.shared.applicationState != .active {
            let content = UNMutableNotificationContent()
            content.title = "LinuxRunner pairing code: \(pin)"; content.body = "Enter this code on your \(Self.deviceKind) to finish pairing."
            UNUserNotificationCenter.current().add(UNNotificationRequest(identifier: "lr-pairing", content: content, trigger: nil))
        }
    }
    private func finished(_ status: Int32, _ data: Data?, _ device: String?, _ message: String?) {
        if let session { lr_pairing_free(session) }
        session = nil; stopAdvertising(); deadline?.invalidate(); deadline = nil
        switch status {
        case 0:
            if let data, (try? BuiltInJIT.shared.storePairing(data)) != nil {
                phase = .paired(device ?? "this \(Self.deviceKind)")
                LRRuntimeBridge.logCategory("JIT", event: "on-device pairing finished")
            } else { phase = .failed("Pairing finished, but LinuxRunner could not save the pairing file.") }
        case 2: if active { phase = .idle }
        default: phase = .failed(message.map { "Pairing failed: \($0)" } ?? "Pairing failed. Try again.")
        }
        if grace != .invalid { UIApplication.shared.endBackgroundTask(grace); grace = .invalid }
    }
    nonisolated private static func take(_ string: UnsafeMutablePointer<CChar>?) -> String? {
        guard let string else { return nil }
        defer { lr_pairing_string_free(string) }
        return String(cString: string)
    }
    private func publish(_ session: OpaquePointer) -> Bool {
        var txt = TXTRecordRef()
        TXTRecordCreate(&txt, 0, nil)
        defer { TXTRecordDeallocate(&txt) }
        for index in 0..<lr_pairing_txt_count(session) {
            guard let key = lr_pairing_txt_key(session, index), let value = lr_pairing_txt_value(session, index) else { continue }
            TXTRecordSetValue(&txt, key, UInt8(clamping: strlen(value)), value)
        }
        var ref: DNSServiceRef?
        let error = DNSServiceRegister(&ref, 0, 0, lr_pairing_service_name(session), "_remotepairing-pairable-host._tcp", nil, nil,
                                       lr_pairing_port(session).bigEndian, TXTRecordGetLength(&txt), TXTRecordGetBytesPtr(&txt),
                                       { _, _, error, _, _, _, _ in
                                           guard error != DNSServiceErrorType(kDNSServiceErr_NoError) else { return }
                                           DispatchQueue.main.async { OnDevicePairing.shared.advertisingFailed(error) }
                                       }, nil)
        guard error == DNSServiceErrorType(kDNSServiceErr_NoError), let ref else { advertisingFailed(error); return false }
        DNSServiceSetDispatchQueue(ref, .main)
        registration = ref
        return true
    }
    private func advertisingFailed(_ error: DNSServiceErrorType) {
        if let session { lr_pairing_cancel(session) }
        stopAdvertising()
        phase = .failed(error == DNSServiceErrorType(kDNSServiceErr_PolicyDenied)
            ? "LinuxRunner needs Local Network access to pair. Allow it in Settings › Apps › LinuxRunner, then try again."
            : "LinuxRunner could not announce itself on the local network. Check that Wi-Fi is on, then try again.")
    }
    private func stopAdvertising() { if let registration { DNSServiceRefDeallocate(registration) }; registration = nil }
}

// MARK: - iPhone bridge (the `iphone` command in Linux)

/// Carries out requests from Linux's `iphone` command (GUISupport/iphone.sh):
/// notifications, haptics, battery, links, share sheet, clipboard, torch,
/// speech and camera. Requests arrive as files in the support folder's
/// iphone-requests directory (Linux sees it at
/// /home/mobile/Downloads/.linuxrunner/gui/iphone-requests); answers go back
/// next to them. Only these fixed actions exist; nothing is evaluated.
final class IPhoneBridge: NSObject, UIImagePickerControllerDelegate, UINavigationControllerDelegate {
    static let shared = IPhoneBridge()
    private var folder: URL?
    private var source: DispatchSourceFileSystemObject?
    private var timer: Timer?
    private var handling = Set<String>()
    private let speech = AVSpeechSynthesizer()
    private var photoRequest: URL?

    func start() {
        guard folder == nil, let support = try? LRGUIViewController.prepareSupport() else { return }
        let dir = support.appendingPathComponent("iphone-requests", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        // Writable by every Linux user (requests from non-root shells).
        try? FileManager.default.setAttributes([.posixPermissions: 0o777], ofItemAtPath: dir.path)
        folder = dir
        let fd = open(dir.path, O_EVTONLY)
        if fd >= 0 {
            let watch = DispatchSource.makeFileSystemObjectSource(fileDescriptor: fd, eventMask: .write, queue: .main)
            watch.setEventHandler { [weak self] in self?.scan() }
            watch.setCancelHandler { close(fd) }
            watch.resume(); source = watch
        }
        // Writes inside a bind-mounted folder may not always raise events.
        timer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.scan() }
        scan()
    }

    private func scan() {
        guard let folder, let items = try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil) else { return }
        for request in items where request.pathExtension == "req" {
            let id = request.deletingPathExtension().lastPathComponent
            guard !handling.contains(id) else { continue }
            handling.insert(id)
            handle(id: id, base: folder.appendingPathComponent(id))
        }
    }

    private func handle(id: String, base: URL) {
        let req = base.appendingPathExtension("req")
        var fields: [String: String] = [:]
        for line in ((try? String(contentsOf: req, encoding: .utf8)) ?? "").split(separator: "\n") {
            guard let eq = line.firstIndex(of: "=") else { continue }
            fields[String(line[..<eq])] = String(line[line.index(after: eq)...])
        }
        try? FileManager.default.removeItem(at: req)
        let text = (try? String(contentsOf: base.appendingPathExtension("text"), encoding: .utf8)) ?? ""
        let finish: (Bool, String, String) -> Void = { [weak self] ok, output, error in
            var reply = "status=\(ok ? "ok" : "error")\n"
            if !output.isEmpty { reply += "output=" + output.replacingOccurrences(of: "\n", with: " ") + "\n" }
            if !error.isEmpty { reply += "error=" + error.replacingOccurrences(of: "\n", with: " ") + "\n" }
            let res = base.appendingPathExtension("res")
            try? reply.write(to: res.appendingPathExtension("tmp"), atomically: true, encoding: .utf8)
            try? FileManager.default.moveItem(at: res.appendingPathExtension("tmp"), to: res)
            self?.handling.remove(id)
        }
        LRRuntimeBridge.logCategory("IPHONE", event: "request \(fields["command"] ?? "?")")
        switch fields["command"] {
        case "notify":
            UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound]) { granted, _ in
                guard granted else { DispatchQueue.main.async { finish(false, "", "notifications are off for LinuxRunner (Settings › Notifications)") }; return }
                let content = UNMutableNotificationContent()
                content.title = fields["title"] ?? "Linux"; content.body = text; content.sound = .default
                UNUserNotificationCenter.current().add(UNNotificationRequest(identifier: "linux-\(id)", content: content, trigger: nil)) { error in
                    DispatchQueue.main.async { finish(error == nil, "", error?.localizedDescription ?? "") }
                }
            }
        case "haptic":
            switch fields["style"] {
            case "success": UINotificationFeedbackGenerator().notificationOccurred(.success)
            case "warning": UINotificationFeedbackGenerator().notificationOccurred(.warning)
            case "error": UINotificationFeedbackGenerator().notificationOccurred(.error)
            case "light": UIImpactFeedbackGenerator(style: .light).impactOccurred()
            case "heavy": UIImpactFeedbackGenerator(style: .heavy).impactOccurred()
            default: UIImpactFeedbackGenerator(style: .medium).impactOccurred()
            }
            finish(true, "", "")
        case "battery":
            UIDevice.current.isBatteryMonitoringEnabled = true
            let level = UIDevice.current.batteryLevel
            let state: String = { switch UIDevice.current.batteryState { case .charging: return "charging"; case .full: return "full"; case .unplugged: return "on battery"; default: return "unknown" } }()
            finish(level >= 0, level >= 0 ? "\(Int((level * 100).rounded()))% \(state)" : "", level >= 0 ? "" : "battery level unavailable")
        case "open":
            let target = text.trimmingCharacters(in: .whitespacesAndNewlines)
            guard let url = URL(string: target), let scheme = url.scheme?.lowercased(), ["http", "https", "mailto", "tel", "sms", "maps", "facetime"].contains(scheme) else {
                finish(false, "", "only http, https, mailto, tel, sms, maps and facetime links can be opened"); return
            }
            UIApplication.shared.open(url) { opened in finish(opened, "", opened ? "" : "iOS could not open the link") }
        case "share":
            let payload = base.appendingPathExtension("payload")
            let named = base.deletingLastPathComponent().appendingPathComponent(id + "-" + (fields["name"] ?? "file").replacingOccurrences(of: "/", with: "_"))
            try? FileManager.default.moveItem(at: payload, to: named)
            guard FileManager.default.fileExists(atPath: named.path), let top = Self.topController() else { finish(false, "", "nothing to share"); return }
            let sheet = UIActivityViewController(activityItems: [named], applicationActivities: nil)
            sheet.popoverPresentationController?.sourceView = top.view
            sheet.popoverPresentationController?.sourceRect = CGRect(x: top.view.bounds.midX, y: top.view.bounds.midY, width: 1, height: 1)
            sheet.completionWithItemsHandler = { activity, completed, _, error in
                try? FileManager.default.removeItem(at: named)
                finish(completed, completed ? (activity?.rawValue ?? "shared") : "", completed ? "" : (error?.localizedDescription ?? "cancelled"))
            }
            top.present(sheet, animated: true)
        case "copy":
            UIPasteboard.general.string = text; finish(true, "", "")
        case "paste":
            try? (UIPasteboard.general.string ?? "").write(to: base.appendingPathExtension("text"), atomically: true, encoding: .utf8)
            finish(true, "", "")
        case "torch":
            guard let device = AVCaptureDevice.default(for: .video), device.hasTorch else { finish(false, "", "this device has no flashlight"); return }
            do { try device.lockForConfiguration(); device.torchMode = fields["state"] == "on" ? .on : .off; device.unlockForConfiguration(); finish(true, "", "") }
            catch { finish(false, "", error.localizedDescription) }
        case "say":
            speech.speak(AVSpeechUtterance(string: text)); finish(true, "", "")
        case "device":
            UIDevice.current.isBatteryMonitoringEnabled = true
            var info = utsname(); uname(&info)
            let machine = withUnsafeBytes(of: &info.machine) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
            finish(true, "\(machine) · iOS \(UIDevice.current.systemVersion) · \(ProcessInfo.processInfo.physicalMemory >> 30) GB · battery \(Int((UIDevice.current.batteryLevel * 100).rounded()))%", "")
        case "photo":
            guard UIImagePickerController.isSourceTypeAvailable(.camera), let top = Self.topController() else { finish(false, "", "no camera available"); return }
            photoRequest = base
            photoFinish = finish
            let picker = UIImagePickerController(); picker.sourceType = .camera; picker.delegate = self
            top.present(picker, animated: true)
        default:
            finish(false, "", "unknown command")
        }
    }

    private var photoFinish: ((Bool, String, String) -> Void)?
    func imagePickerController(_ picker: UIImagePickerController, didFinishPickingMediaWithInfo info: [UIImagePickerController.InfoKey: Any]) {
        picker.dismiss(animated: true)
        guard let base = photoRequest, let image = info[.originalImage] as? UIImage, let data = image.jpegData(compressionQuality: 0.9) else {
            photoFinish?(false, "", "no photo"); photoFinish = nil; return
        }
        let ok = (try? data.write(to: base.appendingPathExtension("photo"))) != nil
        photoFinish?(ok, "", ok ? "" : "could not save the photo"); photoFinish = nil; photoRequest = nil
    }
    func imagePickerControllerDidCancel(_ picker: UIImagePickerController) {
        picker.dismiss(animated: true); photoFinish?(false, "", "cancelled"); photoFinish = nil; photoRequest = nil
    }

    static func topController() -> UIViewController? {
        let window = UIApplication.shared.connectedScenes.compactMap { ($0 as? UIWindowScene)?.windows.first(where: \.isKeyWindow) }.first
        var top = window?.rootViewController
        while let next = top?.presentedViewController { top = next }
        return top
    }
}
