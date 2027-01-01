import SwiftUI
import UIKit
import CoreImage

// MARK: - LinuxRunner Modes (Settings › Modes)
// Opt-in ways to use the active distribution. Nothing installs or starts
// until the user taps it; modes.sh (GUISupport) runs the services and
// desktop-profile.sh mode-* installs them from the distribution's packages.

struct LRMode: Identifiable {
    let id: String              // agent | rdp | ssh
    let title: String
    let tagline: String
    let symbol: String
    let colors: [Color]
    let installMode: String     // desktop-profile.sh verb
}

struct ModesView: View {
    @State private var status: [String: String] = [:]
    @State private var installing: String?
    @State private var progress: String?
    @State private var busy: String?
    @State private var failure: [String: String] = [:]
    @State private var copied: String?
    @State private var running = LRRuntimeBridge.isRunning()
    @State private var ticks = 0
    @State private var cpuSample: [String: (Double, Date)] = [:]
    @State private var cpuPercent: [String: Double] = [:]
    @State private var folderEditor: LRMode?
    @State private var folderText = ""
    @State private var confirmUninstall: LRMode?
    @State private var logMode: LRMode?
    private let refreshTimer = Timer.publish(every: 3, on: .main, in: .common).autoconnect()

    static let modes: [LRMode] = [
        LRMode(id: "agent", title: "Agent Mode", tagline: "AI coding agents in your Linux terminal",
               symbol: "sparkles", colors: [Color(red: 0.85, green: 0.45, blue: 0.25), .pink], installMode: "mode-agent"),
        LRMode(id: "rdp", title: "RDP Mode", tagline: "Use this desktop from a PC or Mac",
               symbol: "display.2", colors: [.blue, .indigo], installMode: "mode-rdp"),
        LRMode(id: "ssh", title: "SSH Mode", tagline: "Terminal, VS Code Remote and file transfer",
               symbol: "terminal.fill", colors: [.green, .teal], installMode: "mode-ssh"),
        LRMode(id: "liftoff", title: "Liftoff", tagline: "Build web apps and preview them in Safari",
               symbol: "paperplane.fill", colors: [.purple, .orange], installMode: "mode-liftoff"),
        LRMode(id: "pocket", title: "Pocket Cloud", tagline: "Your iPhone as a Wi-Fi file server",
               symbol: "externaldrive.fill.badge.wifi", colors: [.cyan, .blue], installMode: "mode-pocket"),
        LRMode(id: "tailscale", title: "Tailscale", tagline: "Reach your modes from anywhere, privately",
               symbol: "point.3.connected.trianglepath.dotted", colors: [Color(red: 0.25, green: 0.25, blue: 0.3), Color(red: 0.45, green: 0.45, blue: 0.55)], installMode: "mode-tailscale"),
        LRMode(id: "arcadia", title: "Arcadia", tagline: "A retro game lab with RetroArch",
               symbol: "gamecontroller.fill", colors: [.pink, .purple], installMode: "mode-arcadia"),
    ]

    /// Self-hosted servers (Settings › Modes › Self-Hosting): real upstream
    /// builds, run as the Linux user, each on its own port.
    static let services: [LRMode] = [
        LRMode(id: "jellyfin", title: "Jellyfin", tagline: "Stream your films, shows and music",
               symbol: "play.tv.fill", colors: [Color(red: 0.45, green: 0.3, blue: 0.85), Color(red: 0.0, green: 0.6, blue: 0.9)], installMode: "mode-jellyfin"),
        LRMode(id: "audiobookshelf", title: "Audiobookshelf", tagline: "Audiobooks and podcasts, with progress sync",
               symbol: "books.vertical.fill", colors: [Color(red: 0.95, green: 0.6, blue: 0.2), Color(red: 0.75, green: 0.35, blue: 0.2)], installMode: "mode-audiobookshelf"),
        LRMode(id: "codeserver", title: "Code Server", tagline: "VS Code in Safari, running on this iPhone",
               symbol: "chevron.left.forwardslash.chevron.right", colors: [Color(red: 0.0, green: 0.48, blue: 0.8), Color(red: 0.13, green: 0.6, blue: 0.95)], installMode: "mode-codeserver"),
        LRMode(id: "plex", title: "Plex Media Server", tagline: "Your media library for Plex apps",
               symbol: "play.rectangle.on.rectangle.fill", colors: [Color(red: 0.9, green: 0.63, blue: 0.05), Color(red: 0.75, green: 0.45, blue: 0.0)], installMode: "mode-plex"),
        LRMode(id: "filebrowser", title: "File Browser", tagline: "Manage your Linux files from any browser",
               symbol: "folder.fill.badge.gearshape", colors: [.teal, .cyan], installMode: "mode-filebrowser"),
        LRMode(id: "syncthing", title: "Syncthing", tagline: "Keep folders in sync with your computers",
               symbol: "arrow.triangle.2.circlepath.circle.fill", colors: [Color(red: 0.1, green: 0.55, blue: 0.85), .blue], installMode: "mode-syncthing"),
        LRMode(id: "pihole", title: "Pi-hole", tagline: "Block ads and trackers for your whole Wi-Fi",
               symbol: "shield.lefthalf.filled", colors: [Color(red: 0.6, green: 0.0, blue: 0.1), Color(red: 0.85, green: 0.15, blue: 0.2)], installMode: "mode-pihole"),
    ]
    static let servicePorts = ["jellyfin": "8096", "audiobookshelf": "13378", "filebrowser": "8082", "syncthing": "8384", "codeserver": "8090", "plex": "32400", "pihole": "8053"]
    static let serviceFolders = ["jellyfin": "Media", "audiobookshelf": "Audiobooks", "filebrowser": "", "syncthing": "Sync", "pocket": "Pocket Cloud", "codeserver": "Projects", "plex": "Media"]
    private func isService(_ mode: LRMode) -> Bool { Self.servicePorts[mode.id] != nil }
    private func folder(_ mode: LRMode) -> String {
        UserDefaults.standard.string(forKey: "LinuxRunnerModes.folder.\(mode.id)") ?? Self.serviceFolders[mode.id] ?? ""
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                hero
                if !running {
                    notice("Start Linux on the Home screen to install or use a mode.", symbol: "power", color: .orange)
                }
                ForEach(Self.modes) { mode in card(mode) }
                Text("Self-Hosting").font(.title3.weight(.bold)).padding(.top, 8).padding(.horizontal, 4)
                Text("Media, books and file servers for your home network. They run while LinuxRunner is open, or in the background when Keep Linux Running in Background is on; iOS can still pause them.")
                    .font(.footnote).foregroundColor(.secondary).padding(.horizontal, 4).fixedSize(horizontal: false, vertical: true)
                ServerModeCard()
                ForEach(Self.services) { mode in card(mode) }
                Text("Modes are off until you start them and stop when Linux stops. Installs use \(DesktopCatalog.distributionName(DesktopCatalog.activeDistribution()))'s own packages (network needed once). Network modes are reachable only by devices on the same Wi-Fi while LinuxRunner is open or running in the background.")
                    .font(.footnote).foregroundColor(.secondary).padding(.horizontal, 4)
            }
            .padding(16)
        }
        .background(Color(.systemGroupedBackground).ignoresSafeArea())
        .navigationTitle("Modes")
        .onAppear { refresh(runStatus: true) }
        .onReceive(refreshTimer) { _ in ticks += 1; refresh(runStatus: ticks % 3 == 0 && busy == nil) }
        .sheet(item: $folderEditor) { mode in
            NavigationView {
                Form {
                    Section {
                        HStack(spacing: 4) {
                            Text("~/").foregroundColor(.secondary)
                            TextField(Self.serviceFolders[mode.id].map { $0.isEmpty ? "Whole home" : $0 } ?? "", text: $folderText)
                                .autocapitalization(.none).disableAutocorrection(true)
                        }
                    } footer: {
                        Text("A folder inside your Linux home, for example Media or Music/Films, or an external drive shared in Settings › File Sharing (/mnt/…). Home folders are created if missing; used the next time \(mode.title) starts.")
                    }
                    let drives = LRRuntimeBridge.sharedFolders().compactMap { $0["mountPoint"] }
                    if !drives.isEmpty {
                        Section("External Drives and Shared Folders") {
                            ForEach(drives, id: \.self) { mount in
                                Button { folderText = mount } label: { Label(mount, systemImage: "externaldrive.fill") }
                            }
                        }
                    }
                }
                .navigationTitle("Folder").navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button("Cancel") { folderEditor = nil } }
                    ToolbarItem(placement: .confirmationAction) {
                        Button("Save") {
                            let external = folderText.hasPrefix("/mnt/")
                            let clean = external ? folderText.trimmingCharacters(in: .whitespaces) : folderText.trimmingCharacters(in: CharacterSet(charactersIn: "/ "))
                            let valid = !clean.contains("..") && clean.allSatisfy { $0.isLetter || $0.isNumber || " ._/-".contains($0) } && clean.allSatisfy(\.isASCII)
                            UserDefaults.standard.set(valid ? clean : (Self.serviceFolders[mode.id] ?? ""), forKey: "LinuxRunnerModes.folder.\(mode.id)")
                            folderEditor = nil
                        }
                    }
                }
            }
        }
        .alert("Uninstall \(confirmUninstall?.title ?? "")?", isPresented: Binding(get: { confirmUninstall != nil }, set: { if !$0 { confirmUninstall = nil } })) {
            Button("Cancel", role: .cancel) { }
            Button("Uninstall", role: .destructive) { if let mode = confirmUninstall { command(["uninstall", mode.id], mode) } }
        } message: { Text("Removes the server program. Your media, libraries, settings and the folders in your home stay, so installing again picks up where you left off.") }
        .sheet(item: $logMode) { mode in
            NavigationView {
                ScrollView { Text(LRRuntimeBridge.modesLog(mode.id)).font(.system(.caption, design: .monospaced)).textSelection(.enabled).frame(maxWidth: .infinity, alignment: .leading).padding() }
                    .navigationTitle("\(mode.title) Log").navigationBarTitleDisplayMode(.inline)
                    .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { logMode = nil } } }
            }
        }
    }

    // MARK: Hero
    private var hero: some View {
        HStack(spacing: 14) {
            ZStack {
                ForEach(Array(Self.modes.filter { ["agent", "liftoff", "arcadia"].contains($0.id) }.enumerated()), id: \.offset) { index, mode in
                    LRIconTile(symbol: mode.symbol, colors: mode.colors, size: 38)
                        .rotationEffect(.degrees(Double(index - 1) * 12))
                        .offset(x: CGFloat(index - 1) * 14, y: index == 1 ? -4 : 4)
                        .shadow(color: .black.opacity(0.18), radius: 4, y: 2)
                }
            }
            .frame(width: 84, height: 64)
            VStack(alignment: .leading, spacing: 4) {
                Text("LinuxRunner Modes").font(.title3.weight(.bold))
                Text("Turn \(DesktopCatalog.distributionName(DesktopCatalog.activeDistribution())) into an AI workstation, a remote desktop, a web lab, a file server or a retro console, only when you want.")
                    .font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 0)
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous)
            .fill(LinearGradient(colors: [Color.purple.opacity(0.22), Color.blue.opacity(0.12), Color(.secondarySystemGroupedBackground)],
                                 startPoint: .topLeading, endPoint: .bottomTrailing)))
    }

    // MARK: Cards
    private func installed(_ mode: LRMode) -> Bool {
        switch mode.id {
        case "agent": return !AgentSession.installed(status).isEmpty
        case "rdp": return status["rdp_installed"] == "1"
        case "ssh": return status["ssh_installed"] == "1"
        default: return status["\(mode.id)_installed"] == "1"
        }
    }
    private func active(_ mode: LRMode) -> Bool { status[mode.id] == "running" }
    private func failed(_ mode: LRMode) -> Bool { status[mode.id] == "failed" }

    private func pill(_ mode: LRMode) -> (String, Color) {
        if installing == mode.id { return ("Installing", .orange) }
        if active(mode) { return ("Running", .green) }
        if failed(mode) { return ("Stopped with an error", .orange) }
        if installed(mode) { return ("Ready", .accentColor) }
        return ("Not installed", .secondary)
    }

    @ViewBuilder private func card(_ mode: LRMode) -> some View {
        let state = pill(mode)
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                LRIconTile(symbol: mode.symbol, colors: mode.colors, size: 44)
                VStack(alignment: .leading, spacing: 2) {
                    Text(mode.title).font(.headline)
                    Text(mode.tagline).font(.caption).foregroundColor(.secondary)
                }
                Spacer(minLength: 4)
                HStack(spacing: 5) {
                    if active(mode) { Circle().fill(Color.green).frame(width: 7, height: 7) }
                    LRStatusPill(text: state.0, color: state.1)
                }
            }
            details(mode)
            if installing == mode.id {
                HStack(spacing: 10) {
                    ProgressView()
                    Text(progress ?? "Starting").font(.footnote).foregroundColor(.secondary).lineLimit(2)
                }
            }
            if let message = failure[mode.id] { notice(message, symbol: "exclamationmark.triangle.fill", color: .orange) }
            actions(mode)
            LRMoreInfo(title: "How it works") { Text(help(mode)) }
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous)
            .stroke(LinearGradient(colors: mode.colors.map { $0.opacity(active(mode) ? 0.8 : 0) }, startPoint: .leading, endPoint: .trailing), lineWidth: 1.5))
        .animation(.easeOut(duration: 0.2), value: status)
    }

    @ViewBuilder private func details(_ mode: LRMode) -> some View {
        switch mode.id {
        case "agent":
            HStack(spacing: 8) {
                ForEach(AgentSession.agents, id: \.id) { command, name in
                    let present = AgentSession.installed(status).contains(command)
                    HStack(spacing: 4) {
                        Image(systemName: present ? "checkmark.circle.fill" : "circle.dashed").font(.caption2)
                        Text(name).font(.caption2.weight(.semibold)).lineLimit(1)
                    }
                    .foregroundColor(present ? .primary : .secondary)
                    .padding(.horizontal, 8).padding(.vertical, 5)
                    .background(Capsule().fill(Color(.tertiarySystemGroupedBackground)))
                }
            }
            if AgentSession.installed(status).count > 1 { AgentPicker(installed: AgentSession.installed(status)) }
        case "rdp" where active(mode):
            connectionBox(rows: [("Computer", "\(Self.wifiAddress() ?? "iPhone Wi-Fi address"):\(status["rdp.port"] ?? "3389")"),
                                 ("Password", LRRuntimeBridge.desktopSessionPassword() ?? "Open the desktop first")])
            Text("Connect with any Remote Desktop app, then type this password on the LinuxRunner login screen that appears (leave the app's own user name and password empty). It changes every time the desktop starts.")
                .font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
        case "rdp" where installed(mode) && status["desktop"] != "running":
            notice("Open Desktop first; RDP Mode shares the desktop that is running.", symbol: "macwindow", color: .blue)
        case "ssh" where active(mode):
            let user = LRRuntimeBridge.defaultLinuxUser()
            connectionBox(rows: [("Command", "ssh -p \(status["ssh.port"] ?? "2222") \(user == "root" || user.isEmpty ? "user" : user)@\(Self.wifiAddress() ?? "iPhone-IP")"),
                                 ("Password", "Your Linux user's password")])
        case "liftoff" where active(mode):
            let port = status["liftoff.port"] ?? "8080"
            let lan = "http://\(Self.wifiAddress() ?? "iPhone-IP"):\(port)"
            HStack(alignment: .top, spacing: 12) {
                connectionBox(rows: [("This iPhone", "http://localhost:\(port)"), ("Wi-Fi", lan)])
                if let qr = Self.qrCode(lan) {
                    Image(uiImage: qr).interpolation(.none).resizable().frame(width: 84, height: 84)
                        .padding(6).background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Color.white))
                        .accessibilityLabel("QR code for \(lan)")
                }
            }
        case "pocket" where active(mode):
            let ip = Self.wifiAddress() ?? "iPhone-IP"
            if status["pocket_smb"] == "running" {
                Text("Finder, Windows and Files (SMB)").font(.caption.weight(.semibold)).foregroundColor(.secondary)
                connectionBox(rows: [("Server", "smb://\(ip)"), ("User", status["pocket_smb.user"] ?? "your Linux user"), ("Password", status["pocket.password"] ?? "…")])
            }
            Text("Web browser and WebDAV apps").font(.caption.weight(.semibold)).foregroundColor(.secondary)
            connectionBox(rows: [("Address", "http://\(ip):\(status["pocket.port"] ?? "8081")"),
                                 ("User", status["pocket.user"] ?? "linuxrunner"),
                                 ("Password", status["pocket.password"] ?? "…")])
            HStack(spacing: 8) {
                metric("folder", Self.folderLabel((status["pocket.folder"] ?? folder(mode)).replacingOccurrences(of: "+", with: " ")))
                metric("internaldrive", Self.freeSpace().map { "\($0) free" } ?? "–")
            }
            Button { _ = LRRuntimeBridge.modesCommand(["pocket-password"]); command(["start", mode.id], mode) } label: {
                Label("New Password", systemImage: "key.fill").font(.caption)
            }.buttonStyle(.borderless)
        case "pocket" where installed(mode):
            Button { folderText = folder(mode); folderEditor = mode } label: {
                HStack {
                    Image(systemName: "folder").foregroundColor(.secondary)
                    Text("Shared folder").font(.footnote).foregroundColor(.secondary)
                    Spacer()
                    Text(Self.folderLabel(folder(mode))).font(.footnote.weight(.semibold)).foregroundColor(.primary)
                    Image(systemName: "pencil").font(.caption).foregroundColor(.secondary)
                }
                .padding(.horizontal, 12).padding(.vertical, 9)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
            }.buttonStyle(.plain)
        case "tailscale" where active(mode):
            if status["tailscale_net"] == "connected" {
                connectionBox(rows: [("Tailnet IP", status["tailscale_net.ip"] ?? "…"), ("Name", status["tailscale_net.name"] ?? "…")])
                let ip = status["tailscale_net.ip"] ?? ""
                let running = (Self.modes + Self.services).filter { active($0) && $0.id != "tailscale" }
                if !running.isEmpty {
                    Text("From any device in your tailnet").font(.caption.weight(.semibold)).foregroundColor(.secondary)
                    connectionBox(rows: running.compactMap { m in
                        guard let port = status["\(m.id).port"] ?? Self.servicePorts[m.id] else { return nil }
                        return (m.title, m.id == "ssh" ? "ssh -p \(port) \(ip)" : m.id == "pocket" ? "smb://\(ip)" : "http://\(ip):\(port)")
                    })
                }
            } else if let url = status["tailscale_net.url"].flatMap(URL.init(string:)) {
                Button { UIApplication.shared.open(url) } label: {
                    Label("Sign In to Tailscale", systemImage: "person.badge.key.fill").font(.subheadline.weight(.semibold)).frame(maxWidth: .infinity).padding(.vertical, 10)
                }.buttonStyle(.borderedProminent)
                Text("Sign in with your Tailscale account in Safari and approve this iPhone; it then joins your tailnet.").font(.caption).foregroundColor(.secondary)
            } else {
                HStack { ProgressView(); Text("Connecting to Tailscale…").font(.footnote).foregroundColor(.secondary) }
            }
        case "jellyfin", "audiobookshelf", "filebrowser", "syncthing", "pihole":
            serviceDetails(mode)
        case "arcadia" where installed(mode):
            HStack(spacing: 8) {
                ForEach(["NES", "Game Boy", "GBA"], id: \.self) { system in
                    Text(system).font(.caption2.weight(.semibold)).padding(.horizontal, 8).padding(.vertical, 5)
                        .background(Capsule().fill(Color(.tertiarySystemGroupedBackground)))
                }
            }
        default: EmptyView()
        }
    }

    @ViewBuilder private func serviceDetails(_ mode: LRMode) -> some View {
        let port = status["\(mode.id).port"] ?? Self.servicePorts[mode.id] ?? ""
        if active(mode) {
            connectionBox(rows: serviceRows(mode, port: port))
            HStack(spacing: 8) {
                metric("memorychip", status["\(mode.id).rss_mb"].flatMap { $0 == "0" ? nil : "\($0) MB" } ?? "– MB")  // LinuxRunner's /proc reports no per-process memory yet
                metric("cpu", cpuPercent[mode.id].map { String(format: "%.0f%% CPU", $0) } ?? "– CPU")
                if mode.id == "pihole" {
                    metric("shield", status["pihole_login.blocklist"].flatMap { Int($0) }.map { "\($0) blocked" } ?? (status["pihole_login.blocklist"] == "updating" ? "Lists updating" : "No lists yet"))
                } else {
                    metric("folder", Self.folderLabel((status["\(mode.id).folder"] ?? folder(mode)).replacingOccurrences(of: "+", with: " ")))
                }
            }
            if mode.id == "pihole" {
                if status["pihole_login.dns"] == "refused" {
                    notice("iOS did not let LinuxRunner answer DNS on port 53, so other devices cannot use this Pi-hole as their DNS server. The web interface still works.", symbol: "exclamationmark.triangle", color: .orange)
                } else if status["pihole_login.dns"] == "listening" {
                    Text("To block ads on a device, set its DNS server to this iPhone's Wi-Fi address (Wi-Fi settings › Configure DNS › Manual). Keep Linux Running in Background so it keeps answering.").font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
                }
            }
            if mode.id == "jellyfin" {
                if status["jellyfin_transcoding"] == "software-h264" {
                    Text("Transcoding: software (FFmpeg on the CPU). LinuxRunner gives Linux no video hardware, so prefer clients that play your files directly.").font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
                } else if status["jellyfin_transcoding"] == "unavailable" {
                    notice("FFmpeg could not encode video here: Jellyfin can only play files directly (no transcoding).", symbol: "film", color: .orange)
                }
            }
        } else if installed(mode) && mode.id != "pihole" {
            Button { folderText = folder(mode); folderEditor = mode } label: {
                HStack {
                    Image(systemName: "folder").foregroundColor(.secondary)
                    Text(mode.id == "filebrowser" ? "Shares" : mode.id == "syncthing" ? "Synced folder" : "Library folder").font(.footnote).foregroundColor(.secondary)
                    Spacer()
                    Text(Self.folderLabel(folder(mode))).font(.footnote.weight(.semibold)).foregroundColor(.primary)
                    Image(systemName: "pencil").font(.caption).foregroundColor(.secondary)
                }
                .padding(.horizontal, 12).padding(.vertical, 9)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
            }.buttonStyle(.plain)
        }
    }
    private func serviceRows(_ mode: LRMode, port: String) -> [(String, String)] {
        var rows: [(String, String)] = [("This iPhone", "http://localhost:\(port)"), ("Wi-Fi", "http://\(Self.wifiAddress() ?? "iPhone-IP"):\(port)")]
        if mode.id == "filebrowser" { rows += [("User", "admin"), ("Password", status["filebrowser_login.password"] ?? "…")] }
        if mode.id == "syncthing", let password = status["syncthing_login.password"] { rows += [("User", "linuxrunner"), ("Password", password)] }
        if mode.id == "codeserver", let password = status["codeserver_login.password"] { rows += [("Password", password)] }
        if mode.id == "pihole" {
            rows[0].1 += "/admin"; rows[1].1 += "/admin"
            rows += [("DNS server", Self.wifiAddress() ?? "iPhone-IP"), ("Password", status["pihole_login.password"] ?? "…")]
        }
        if mode.id == "plex" { rows[0].1 += "/web"; rows[1].1 += "/web" }
        return rows
    }
    private func metric(_ symbol: String, _ value: String) -> some View {
        Label(value, systemImage: symbol).font(.caption2.weight(.semibold).monospacedDigit()).lineLimit(1).minimumScaleFactor(0.7)
            .padding(.horizontal, 8).padding(.vertical, 5).frame(maxWidth: .infinity)
            .background(Capsule().fill(Color(.tertiarySystemGroupedBackground)))
    }

    private func connectionBox(rows: [(String, String)]) -> some View {
        VStack(spacing: 0) {
            ForEach(Array(rows.enumerated()), id: \.offset) { index, row in
                HStack {
                    Text(row.0).font(.caption).foregroundColor(.secondary).frame(width: 74, alignment: .leading)
                    Text(row.1).font(.system(.footnote, design: .monospaced).weight(.semibold)).lineLimit(1).minimumScaleFactor(0.7).textSelection(.enabled)
                    Spacer(minLength: 4)
                    Button {
                        UIPasteboard.general.string = row.1
                        withAnimation { copied = row.1 }
                        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { if copied == row.1 { withAnimation { copied = nil } } }
                    } label: {
                        Image(systemName: copied == row.1 ? "checkmark" : "doc.on.doc").font(.caption.weight(.semibold))
                    }.buttonStyle(.borderless)
                }
                .padding(.horizontal, 12).padding(.vertical, 9)
                if index < rows.count - 1 { Divider().padding(.leading, 12) }
            }
        }
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
    }

    @ViewBuilder private func actions(_ mode: LRMode) -> some View {
        let disabled = !running || installing != nil || busy != nil
        HStack(spacing: 10) {
            if !installed(mode) {
                primary("Install", symbol: "arrow.down.circle.fill", colors: mode.colors) { install(mode) }.disabled(disabled)
            } else if mode.id == "arcadia" {
                primary("Play", symbol: "gamecontroller.fill", colors: mode.colors) { launchArcadia() }.disabled(!running)
                secondary("Update", symbol: "arrow.triangle.2.circlepath") { install(mode) }.disabled(disabled)
            } else if mode.id == "liftoff" && active(mode) {
                primary("Open in Safari", symbol: "safari.fill", colors: mode.colors) {
                    if let url = URL(string: "http://localhost:\(status["liftoff.port"] ?? "8080")") { UIApplication.shared.open(url) }
                }
                secondary(busy == mode.id ? "Stopping…" : "Stop", symbol: "stop.fill") { command(["stop", mode.id], mode) }.disabled(disabled)
            } else if isService(mode) && active(mode) {
                primary("Open", symbol: "safari.fill", colors: mode.colors) {
                    if let url = URL(string: "http://localhost:\(status["\(mode.id).port"] ?? Self.servicePorts[mode.id] ?? "")" + (mode.id == "plex" ? "/web" : "")) { UIApplication.shared.open(url) }
                }
                secondary("Restart", symbol: "arrow.clockwise") { command(["start", mode.id], mode) }.disabled(disabled)
                secondary(busy == mode.id ? "…" : "Stop", symbol: "stop.fill") { command(["stop", mode.id], mode) }.disabled(disabled)
            } else if isService(mode) {
                primary(busy == mode.id ? "Starting…" : "Start", symbol: "play.fill", colors: mode.colors) { command(["start", mode.id], mode) }.disabled(disabled)
                Menu {
                    Button { logMode = mode } label: { Label("Show Log", systemImage: "doc.text") }
                    Button { install(mode) } label: { Label("Update", systemImage: "arrow.triangle.2.circlepath") }
                    Button(role: .destructive) { confirmUninstall = mode } label: { Label("Uninstall", systemImage: "trash") }
                } label: {
                    Image(systemName: "ellipsis").font(.subheadline.weight(.semibold)).frame(width: 44, height: 42)
                        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
                }.disabled(disabled)
            } else if mode.id == "agent" {
                AgentLauncher { title, open in primary(title, symbol: "terminal.fill", colors: mode.colors, action: open) }.disabled(!running)
                secondary("Update", symbol: "arrow.triangle.2.circlepath") { install(mode) }.disabled(disabled)
            } else if active(mode) {
                primary(busy == mode.id ? "Stopping…" : "Stop", symbol: "stop.fill", colors: [.red, .orange]) { command(["stop", mode.id], mode) }.disabled(disabled)
            } else {
                primary(busy == mode.id ? "Starting…" : "Start", symbol: "play.fill", colors: mode.colors) { command(["start", mode.id], mode) }
                    .disabled(disabled || (mode.id == "rdp" && status["desktop"] != "running"))
            }
        }
    }

    private func primary(_ title: String, symbol: String, colors: [Color], action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Label(title, systemImage: symbol).font(.subheadline.weight(.semibold)).foregroundColor(.white)
                .frame(maxWidth: .infinity).padding(.vertical, 11)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Self.buttonBackground(colors)))
        }.buttonStyle(.plain)
    }
    private func secondary(_ title: String, symbol: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Label(title, systemImage: symbol).font(.subheadline.weight(.semibold))
                .padding(.vertical, 11).padding(.horizontal, 14)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
        }.buttonStyle(.plain)
    }
    private func notice(_ text: String, symbol: String, color: Color) -> some View {
        Label(text, systemImage: symbol).font(.footnote).foregroundColor(color)
            .padding(12).frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(color.opacity(0.12)))
    }

    private func help(_ mode: LRMode) -> String {
        switch mode.id {
        case "agent":
            return "Installs Node.js, git, ripgrep and Python, then Claude Code, Codex CLI and OpenCode from npm. Open Agent Terminal asks once which one to use, then starts it in ~/Projects as your Linux user. Done hides the terminal and the agent keeps running; Resume Agent returns to it. Each agent asks you to sign in with your own account the first time; LinuxRunner does not see or store your keys. Agents run on LinuxRunner's interpreter, so they start slower than on a computer."
        case "rdp":
            return "Shares the desktop that is open in LinuxRunner with Remote Desktop clients: Windows Remote Desktop Connection, Microsoft's Windows App on Mac, iPad and Android, or Remmina on Linux. On a device on the same Wi-Fi, connect to the Computer address; when the LinuxRunner login screen appears, type the Password there (not in the app's own sign-in box). It changes each time the desktop starts. The iPhone and the computer see and control the same desktop."
        case "liftoff":
            return "Installs Python, Node.js and git. Start serves the ~/Sites folder of your Linux user on port 8080 (a starter page is created the first time). Open in Safari on this iPhone, or scan the QR code from another phone or computer on the same Wi-Fi. Any dev server you start in a terminal on 0.0.0.0 (npm run dev -- --host, Flask, Django) is reachable the same way on its own port."
        case "pocket":
            return "Turns this iPhone into a file server (NAS) for your other devices on the same Wi-Fi. Mac: Finder › Go › Connect to Server › smb://address (or pick LinuxRunner in Finder's sidebar). Windows: \\\\address in File Explorer. iPhone/iPad: Files › … › Connect to Server › smb://address. Any browser: the WebDAV address shows and downloads files. Sign in with the user and password shown; the password stays the same until you tap New Password. Files live in the shared folder of your Linux user, also visible in Files › LinuxRunner. Turn on Keep Linux Running in Background to keep serving while you use other apps."
        case "jellyfin":
            return "Installs the official Jellyfin server, web client and Jellyfin FFmpeg for ARM64 from repo.jellyfin.org (Debian, Ubuntu and their relatives). Start runs it as your Linux user; open it, create your account and add the library folder (~/Media by default; put files there from Files › LinuxRunner). Transcoding runs in software on the CPU, so direct play works best. The first start prepares its database and can take a few minutes."
        case "audiobookshelf":
            return "Installs the official Audiobookshelf server with its prebuilt web interface (from the project's ARM64 release image), plus Node.js and FFmpeg. Start runs it as your Linux user; open it, create the admin account and add libraries for ~/Audiobooks and ~/Podcasts. The Audiobookshelf apps for iPhone and Android can connect to the Wi-Fi address."
        case "codeserver":
            return "Installs Code Server (Coder's official ARM64 build of VS Code for the browser). Start opens your Projects folder (~/Projects by default) as VS Code in Safari on this iPhone, or from a computer on the same Wi-Fi with the password shown. Extensions come from Open VSX. Much lighter than the desktop VS Code, which runs a whole browser engine; terminals inside it are your Linux shell."
        case "plex":
            return "Installs Plex Media Server (Plex's official Linux ARMv8 package; Plex is proprietary and needs a free Plex account). First setup: tap Open on this iPhone, sign in to Plex and claim the server there (Plex only allows setup from the device itself), then add the library folder (~/Media by default). Plex apps on your TV, computer or phone then find it on the Wi-Fi. Transcoding runs on the CPU, so direct play works best."
        case "filebrowser":
            return "Installs File Browser (official ARM64 build). Start shares your Linux home, or the folder you choose, on port 8082: upload, download, rename, edit and share files from any browser. Sign in as admin with the password shown; it is made on this device and stays the same until you uninstall."
        case "syncthing":
            return "Installs Syncthing from your distribution. Start runs it as your Linux user with its web interface on port 8384 (user linuxrunner and the password shown). Add your computer as a device and share ~/Sync or any folder. Syncing happens while LinuxRunner runs."
        case "pihole":
            return "Installs Pi-hole from its official releases (the ARM64 FTL DNS server, web interface and blocklist scripts) with Steven Black's unified hosts list. Start runs it with the web interface on port 8053 (password shown) and DNS on port 53. Point a device's DNS at this iPhone's Wi-Fi address to block ads and trackers on it. The first start downloads the blocklist, which takes a few minutes. DHCP stays off; your router keeps handing out addresses."
        case "tailscale":
            return "Installs Tailscale (official ARM64 build) and joins this iPhone to your tailnet in userspace-networking mode, without a VPN profile. Sign in once with your Tailscale account; then every running mode (Pocket Cloud, Jellyfin, Plex, Code Server, SSH and others) is reachable from your other Tailscale devices anywhere, encrypted end to end, at the tailnet address shown. It works while LinuxRunner runs; turn on Keep Linux Running in Background to stay reachable."
        case "arcadia":
            return "Installs RetroArch with the classic-console cores your distribution offers: NES, Game Boy/Color and Game Boy Advance on Debian; other distributions may offer more (SNES, Mega Drive). Play opens RetroArch in the LinuxRunner desktop; connect a Bluetooth controller or use the keyboard. No games are included: load your own legally obtained game files from the Files app. Older consoles run best; LinuxRunner's interpreter limits speed."
        default:
            return "Starts an OpenSSH server on port 2222. From a computer on the same Wi-Fi run the Command, or connect VS Code (Remote - SSH), scp, rsync or an SFTP app. Sign in as a Linux user with its password (set one in Settings › Linux Users); root login is refused."
        }
    }

    // MARK: Actions
    private func refresh(runStatus: Bool) {
        running = LRRuntimeBridge.isRunning()
        if runStatus && running && installing == nil { _ = LRRuntimeBridge.modesCommand(["status"]) }
        status = LRRuntimeBridge.modesStatus()
        PocketBonjour.shared.update(smb: status["pocket_smb"] == "running", webdavPort: status["pocket"] == "running" ? Int(status["pocket.port"] ?? "") : nil)
        // CPU use from successive CPU-second totals of each service.
        let now = Date()
        for mode in Self.services {
            guard active(mode), let seconds = status["\(mode.id).cpu_s"].flatMap(Double.init) else { cpuSample[mode.id] = nil; cpuPercent[mode.id] = nil; continue }
            if let (previous, at) = cpuSample[mode.id], now.timeIntervalSince(at) >= 5, seconds >= previous {
                cpuPercent[mode.id] = (seconds - previous) / now.timeIntervalSince(at) * 100
                cpuSample[mode.id] = (seconds, now)
            } else if cpuSample[mode.id] == nil { cpuSample[mode.id] = (seconds, now) }
        }
    }

    private func install(_ mode: LRMode) {
        failure[mode.id] = nil; installing = mode.id; progress = "Starting"
        LRRuntimeBridge.installDesktop(mode.installMode, progress: { progress = $0 }) { error in
            installing = nil; progress = nil
            if let error { failure[mode.id] = error.localizedDescription }
            refresh(runStatus: true)
            DispatchQueue.main.asyncAfter(deadline: .now() + 2) { refresh(runStatus: false) }
        }
    }

    private func command(_ arguments: [String], _ mode: LRMode) {
        failure[mode.id] = nil; busy = mode.id
        var arguments = arguments
        if arguments.first == "start" && (["liftoff", "pocket"].contains(mode.id) || isService(mode)) {
            let user = LRRuntimeBridge.defaultLinuxUser()
            arguments.append(user.isEmpty ? "root" : user)
            if isService(mode) || mode.id == "pocket" { arguments.append(folder(mode)) }
        }
        guard LRRuntimeBridge.modesCommand(arguments) != nil else {
            busy = nil; failure[mode.id] = "LinuxRunner could not start the command. Restart Linux and try again."; return
        }
        // Server Mode restarts the services that were running after a relaunch.
        if arguments.first == "start" && (isService(mode) || ["liftoff", "pocket", "ssh", "rdp", "tailscale"].contains(mode.id)) {
            ServerMode.shared.noteStarted(mode.id, arguments: arguments)
        } else if arguments.first == "stop" || arguments.first == "uninstall" { ServerMode.shared.noteStopped(mode.id) }
        // modes.sh rewrites modes-status when it finishes (a few seconds).
        var checks = 0
        Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { timer in
            checks += 1
            status = LRRuntimeBridge.modesStatus()
            let wanted = arguments[0] == "start" ? "running" : arguments[0] == "uninstall" ? "uninstalled" : "stopped"
            let reached = wanted == "uninstalled" ? !installed(mode) : status[mode.id] == wanted
            // Servers prepare databases on first start: allow them longer.
            let limit = isService(mode) && arguments[0] == "start" ? 300 : 15
            if reached || checks >= limit || (arguments[0] == "start" && failed(mode)) {
                timer.invalidate(); busy = nil
                if !reached {
                    failure[mode.id] = arguments[0] == "start"
                        ? "\(mode.title) did not start. Show Log in its menu explains why; the Desktop Report (Settings › Storage & Maintenance) includes it."
                        : "\(mode.title) did not finish yet. Try again."
                }
            }
        }
    }

    /// RetroArch opens inside the LinuxRunner desktop (ManagerView presents it).
    private func launchArcadia() {
        NotificationCenter.default.post(name: Notification.Name("LinuxRunnerLaunchGraphicalApplication"), object: nil,
                                        userInfo: ["executable": "retroarch", "arguments": [String](), "directory": "/root"])
    }

    static func folderLabel(_ folder: String) -> String { folder.hasPrefix("/") ? folder : "~/" + folder }
    /// Free space on this device for the shared folder.
    static func freeSpace() -> String? {
        let home = URL(fileURLWithPath: NSHomeDirectory())
        guard let bytes = try? home.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage else { return nil }
        return ByteCountFormatter.string(fromByteCount: bytes, countStyle: .file)
    }

    static func qrCode(_ text: String) -> UIImage? {
        guard let filter = CIFilter(name: "CIQRCodeGenerator") else { return nil }
        filter.setValue(Data(text.utf8), forKey: "inputMessage"); filter.setValue("M", forKey: "inputCorrectionLevel")
        guard let image = filter.outputImage?.transformed(by: CGAffineTransform(scaleX: 6, y: 6)),
              let cg = CIContext().createCGImage(image, from: image.extent) else { return nil }
        return UIImage(cgImage: cg)
    }

    // Shared with the Home screen.
    static var agentBackground: LinearGradient { buttonBackground(modes.first { $0.id == "agent" }?.colors ?? []) }
    private static func buttonBackground(_ colors: [Color]) -> LinearGradient { LinearGradient(colors: colors, startPoint: .leading, endPoint: .trailing) }

    /// The iPhone's Wi-Fi IPv4 address (en0), for connection instructions.
    static func wifiAddress() -> String? {
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0 else { return nil }
        defer { freeifaddrs(list) }
        var cursor = list
        while let entry = cursor {
            defer { cursor = entry.pointee.ifa_next }
            guard let address = entry.pointee.ifa_addr, address.pointee.sa_family == UInt8(AF_INET),
                  String(cString: entry.pointee.ifa_name) == "en0" else { continue }
            var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
            if getnameinfo(address, socklen_t(address.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 { return String(cString: host) }
        }
        return nil
    }
}


/// The one agent session shared by the Home screen and Settings › Modes. Done
/// only hides its terminal; the agent keeps running until it quits.
final class AgentSession: ObservableObject {
    static let shared = AgentSession()
    static let agents: [(id: String, name: String)] = [("claude", "Claude Code"), ("codex", "Codex CLI"), ("opencode", "OpenCode")]
    private static let choiceKey = "LinuxRunnerModes.agent"
    /// The agent to start; empty asks, and remembers the answer.
    @Published var choice = UserDefaults.standard.string(forKey: AgentSession.choiceKey) ?? "" {
        didSet { UserDefaults.standard.set(choice, forKey: Self.choiceKey) }
    }
    @Published private(set) var running = false {
        // Linux itself stopping does not count as the agent quitting.
        didSet { if !running, LRRuntimeBridge.isRunning() { unfinished = false } }
    }
    private static let unfinishedKey = "LinuxRunnerModes.agentUnfinished"
    /// Claude Code was started and has not quit. Still set at the next launch
    /// when the app was closed or crashed: its last chat can be continued.
    @Published private(set) var unfinished = UserDefaults.standard.bool(forKey: AgentSession.unfinishedKey) {
        didSet { UserDefaults.standard.set(unfinished, forKey: Self.unfinishedKey) }
    }
    private(set) var controller: TerminalViewController?
    private var exitObserver: NSObjectProtocol?

    private init() {
        exitObserver = NotificationCenter.default.addObserver(forName: Notification.Name("ProcessExitedNotification"), object: nil, queue: .main) { [weak self] _ in
            // After the terminal has handled the same notification.
            DispatchQueue.main.async { self?.update() }
        }
    }
    static func installed(_ status: [String: String]) -> [String] {
        let present = (status["agents"] ?? "").split(separator: " ").map(String.init)
        return agents.map(\.id).filter(present.contains)
    }
    static func name(_ id: String) -> String { agents.first { $0.id == id }?.name ?? id }
    /// The agent that starts without asking.
    func preferred(_ installed: [String]) -> String? {
        installed.contains(choice) ? choice : installed.count == 1 ? installed[0] : nil
    }
    func start(_ agent: String, continuing: Bool = false) -> TerminalViewController? {
        unfinished = agent == "claude"   // the only one that modes.sh can continue
        controller?.endSession()
        let user = LRRuntimeBridge.defaultLinuxUser()
        controller = LRRuntimeBridge.modesCommand(["agent", user.isEmpty ? "root" : user, agent] + (continuing ? ["continue"] : []))
        update()
        return controller
    }
    private func update() {
        let now = controller?.sessionRunning == true
        if now != running { running = now }
    }
}

struct AgentTerminal: Identifiable { let id = UUID(); let controller: TerminalViewController }

/// Opens or resumes the agent session from any button.
struct AgentLauncher<Label: View>: View {
    var install: (() -> Void)?
    @ViewBuilder let label: (_ title: String, _ open: @escaping () -> Void) -> Label
    @ObservedObject private var session = AgentSession.shared
    @State private var terminal: AgentTerminal?
    @State private var choices: [String] = []
    @State private var choosing = false
    var body: some View {
        label(session.running ? "Resume Agent" : continues ? "Continue Last Chat" : "Open Agent Terminal", open)
            .contextMenu {
                if session.running {
                    Button(role: .destructive) { open(new: true) } label: { SwiftUI.Label("End and Start New Session", systemImage: "plus") }
                } else if continues {
                    Button { open(new: true) } label: { SwiftUI.Label("Start New Session", systemImage: "plus") }
                } else if startsClaude {
                    Button { start("claude", continuing: true) } label: { SwiftUI.Label("Continue Last Chat", systemImage: "arrow.uturn.backward") }
                }
            }
            .confirmationDialog("Choose a Coding Agent", isPresented: $choosing, titleVisibility: .visible) {
                ForEach(choices, id: \.self) { agent in
                    Button(AgentSession.name(agent)) { session.choice = agent; start(agent) }
                }
            } message: { Text("LinuxRunner starts this one from now on. Change it in Settings › LinuxRunner Modes.") }
            .fullScreenCover(item: $terminal) { item in TerminalScreen(controller: item.controller) }
    }
    private var startsClaude: Bool { session.preferred(AgentSession.installed(LRRuntimeBridge.modesStatus())) == "claude" }
    /// The last session was cut off: the button goes on with its chat.
    private var continues: Bool { session.unfinished && !session.running && startsClaude }
    private func open() { open(new: false) }
    private func open(new: Bool) {
        if !new, session.running, let controller = session.controller { terminal = AgentTerminal(controller: controller); return }
        let installed = AgentSession.installed(LRRuntimeBridge.modesStatus())
        if let agent = session.preferred(installed) { start(agent, continuing: !new && continues) }
        else if installed.isEmpty { install?() }
        else { choices = installed; choosing = true }
    }
    private func start(_ agent: String, continuing: Bool = false) {
        if let controller = session.start(agent, continuing: continuing) { terminal = AgentTerminal(controller: controller) }
    }
}

/// Settings › Modes › Agent Mode: which agent starts.
struct AgentPicker: View {
    let installed: [String]
    @ObservedObject private var session = AgentSession.shared
    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Default Agent").font(.subheadline)
                Spacer()
                Picker("Default Agent", selection: Binding(get: { installed.contains(session.choice) ? session.choice : "" }, set: { session.choice = $0 })) {
                    ForEach(installed, id: \.self) { Text(AgentSession.name($0)).tag($0) }
                    Text("Ask Next Time").tag("")
                }.pickerStyle(.menu).labelsHidden().accessibilityIdentifier("Default Agent")
            }
            if session.running { Text("Used when the next session starts.").font(.caption).foregroundColor(.secondary) }
        }
        .padding(.leading, 12).padding(.vertical, 6)
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(.tertiarySystemGroupedBackground)))
    }
}

/// Announces Pocket Cloud on the local network (Finder's sidebar, Files'
/// Connect to Server suggestions) while it runs.
final class PocketBonjour {
    static let shared = PocketBonjour()
    private var smb: NetService?
    private var webdav: NetService?
    func update(smb running: Bool, webdavPort: Int?) {
        if running, smb == nil {
            let service = NetService(domain: "local.", type: "_smb._tcp.", name: "LinuxRunner on \(UIDevice.current.name)", port: 445)
            service.publish(); smb = service
        } else if !running, let service = smb { service.stop(); smb = nil }
        if let port = webdavPort, webdav == nil {
            let service = NetService(domain: "local.", type: "_webdav._tcp.", name: "LinuxRunner on \(UIDevice.current.name)", port: Int32(port))
            service.setTXTRecord(NetService.data(fromTXTRecord: ["path": Data("/".utf8)]))
            service.publish(); webdav = service
        } else if webdavPort == nil, let service = webdav { service.stop(); webdav = nil }
    }
}

// MARK: - Server Mode (24/7)
// For an iPhone kept on a charger as a home server: the screen stays awake (iOS
// never suspends an app that is on screen), Linux keeps running if the app is
// left anyway, services that were running start again after LinuxRunner
// restarts, and a dark screensaver with moving, dim text protects OLED panels
// from burn-in, at the lowest brightness. Battery and temperature are watched.

@objc(LRServerMode) @MainActor final class ServerMode: NSObject, ObservableObject {
    @objc static let shared = ServerMode()
    static let enabledKey = "LinuxRunner.serverMode"
    static let saverKey = "LinuxRunner.serverMode.screensaverMinutes"
    static let dimKey = "LinuxRunner.serverMode.dimScreensaver"
    static let autostartKey = "LinuxRunner.serverMode.autostart"
    static let restartKey = "LinuxRunner.serverMode.restartServices"

    @Published private(set) var batteryLevel: Float = -1
    @Published private(set) var batteryState: UIDevice.BatteryState = .unknown
    @Published private(set) var thermal: ProcessInfo.ThermalState = .nominal
    @Published private(set) var autostartStatus = ""

    private var timer: Timer?
    private var window: UIWindow?
    private var savedBrightness: CGFloat?
    private var lastActivity = Date()
    private var attached = Set<ObjectIdentifier>()

    var enabled: Bool { UserDefaults.standard.bool(forKey: Self.enabledKey) }
    /// Minutes without a touch before the screensaver: 0 = off. Default 2.
    static var screensaverMinutes: Int {
        get { UserDefaults.standard.object(forKey: saverKey) as? Int ?? 2 }
        set { UserDefaults.standard.set(newValue, forKey: saverKey) }
    }
    static var dimScreensaver: Bool {
        get { UserDefaults.standard.object(forKey: dimKey) as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: dimKey) }
    }
    static var restartServices: Bool {
        get { UserDefaults.standard.object(forKey: restartKey) as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: restartKey) }
    }

    /// Settings writes the flag and then calls apply.
    func apply(_ on: Bool) {
        UserDefaults.standard.set(on, forKey: Self.enabledKey)
        if on {
            LRRuntimeBridge.beginAwake("server-mode")
            if !BackgroundRunner.shared.enabled {
                UserDefaults.standard.set(true, forKey: BackgroundRunner.defaultsKey)
                BackgroundRunner.shared.apply(true)
            }
            UIDevice.current.isBatteryMonitoringEnabled = true
            lastActivity = Date()
            if timer == nil {
                timer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in Task { @MainActor in self?.tick() } }
                timer?.tolerance = 2
                NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in
                    Task { @MainActor in self?.noteActivity() }
                }
            }
            tick()
            LRRuntimeBridge.logCategory("SERVER", event: "server mode on (screen awake, background running, screensaver \(Self.screensaverMinutes) min)")
        } else {
            LRRuntimeBridge.endAwake("server-mode")
            timer?.invalidate(); timer = nil
            dismissSaver()
            LRRuntimeBridge.logCategory("SERVER", event: "server mode off")
        }
    }

    /// At launch: resume, and start the services that were running before.
    @objc func restore() {
        guard enabled else { return }
        apply(true)
        guard Self.restartServices else { return }
        let commands = (UserDefaults.standard.array(forKey: Self.autostartKey) as? [[String]]) ?? []
        guard !commands.isEmpty else { return }
        autostartStatus = "Waiting for Linux to start"
        var waited = 0
        Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] t in
            Task { @MainActor in
                guard let self else { t.invalidate(); return }
                waited += 5
                if LRRuntimeBridge.isRunning() {
                    t.invalidate()
                    for (index, arguments) in commands.enumerated() {
                        // One service at a time: each start is heavy on the interpreter.
                        DispatchQueue.main.asyncAfter(deadline: .now() + .seconds(index * 20)) {
                            _ = LRRuntimeBridge.modesCommand(arguments)
                            LRRuntimeBridge.logCategory("SERVER", event: "restarting \(arguments.dropFirst().first ?? "?") after launch")
                        }
                    }
                    self.autostartStatus = "Started \(commands.count) service\(commands.count == 1 ? "" : "s") after launch"
                } else if waited >= 1800 {
                    t.invalidate(); self.autostartStatus = "Linux did not start; services were not restarted"
                }
            }
        }
    }

    /// Modes calls these: started services are remembered (with their user and
    /// folder) to start again after LinuxRunner restarts; stopped ones are not.
    func noteStarted(_ id: String, arguments: [String]) {
        var commands = ((UserDefaults.standard.array(forKey: Self.autostartKey) as? [[String]]) ?? []).filter { $0.dropFirst().first != id }
        commands.append(arguments)
        UserDefaults.standard.set(commands, forKey: Self.autostartKey)
    }
    func noteStopped(_ id: String) {
        let commands = ((UserDefaults.standard.array(forKey: Self.autostartKey) as? [[String]]) ?? []).filter { $0.dropFirst().first != id }
        UserDefaults.standard.set(commands, forKey: Self.autostartKey)
    }
    var rememberedServices: [String] { ((UserDefaults.standard.array(forKey: Self.autostartKey) as? [[String]]) ?? []).compactMap { $0.dropFirst().first } }

    func noteActivity() {
        lastActivity = Date()
        if window != nil { dismissSaver() }
    }

    private func tick() {
        batteryLevel = UIDevice.current.batteryLevel
        batteryState = UIDevice.current.batteryState
        let state = ProcessInfo.processInfo.thermalState
        if state != thermal {
            thermal = state
            LRRuntimeBridge.logCategory("SERVER", event: "thermal state \(state.rawValue)")
        }
        for scene in UIApplication.shared.connectedScenes {
            guard let scene = scene as? UIWindowScene else { continue }
            for w in scene.windows where w !== window && !attached.contains(ObjectIdentifier(w)) {
                let recognizer = ActivityRecognizer(target: nil, action: nil)
                recognizer.touched = { [weak self] in Task { @MainActor in self?.noteActivity() } }
                w.addGestureRecognizer(recognizer); attached.insert(ObjectIdentifier(w))
            }
        }
        guard window == nil, Self.screensaverMinutes > 0, UIApplication.shared.applicationState == .active,
              Date().timeIntervalSince(lastActivity) >= Double(Self.screensaverMinutes) * 60 else { return }
        presentSaver()
    }

    private func presentSaver() {
        guard let scene = UIApplication.shared.connectedScenes.compactMap({ $0 as? UIWindowScene })
            .first(where: { $0.activationState == .foregroundActive }) else { return }
        let w = UIWindow(windowScene: scene)
        w.windowLevel = .alert + 2
        let host = UIHostingController(rootView: ServerScreensaverView(server: self) { [weak self] in self?.noteActivity() })
        host.view.backgroundColor = .black
        w.rootViewController = host
        w.alpha = 0; w.isHidden = false
        UIView.animate(withDuration: 1) { w.alpha = 1 }
        window = w
        if Self.dimScreensaver { savedBrightness = UIScreen.main.brightness; UIScreen.main.brightness = 0 }
        LRRuntimeBridge.logCategory("SCREENSAVER", event: "server screensaver shown after \(Self.screensaverMinutes) min without interaction")
    }

    private func dismissSaver() {
        guard let w = window else { return }
        window = nil
        if let brightness = savedBrightness { UIScreen.main.brightness = brightness; savedBrightness = nil }
        UIView.animate(withDuration: 0.3, animations: { w.alpha = 0 }) { _ in w.isHidden = true }
    }

    var batteryText: String {
        guard batteryLevel >= 0 else { return "Battery –" }
        let percent = Int((batteryLevel * 100).rounded())
        switch batteryState {
        case .charging: return "\(percent)% charging"
        case .full: return "\(percent)% full"
        default: return "\(percent)% on battery"
        }
    }
    var thermalText: String {
        switch thermal {
        case .nominal: return "Normal"
        case .fair: return "Warm"
        case .serious: return "Hot: iOS slows the iPhone"
        case .critical: return "Too hot"
        @unknown default: return "Unknown"
        }
    }
}

/// Black screen, dim grey text that moves every 20 s (no pixel stays lit for
/// long), lowest brightness. Touch returns.
struct ServerScreensaverView: View {
    @ObservedObject var server: ServerMode
    let wake: () -> Void
    @State private var position = CGPoint(x: 0.5, y: 0.4)
    @State private var now = Date()
    @State private var services: [String] = []
    private let move = Timer.publish(every: 20, tolerance: 5, on: .main, in: .common).autoconnect()
    var body: some View {
        GeometryReader { geometry in
            VStack(spacing: 6) {
                Text(now, style: .time).font(.system(size: 44, weight: .thin, design: .rounded).monospacedDigit())
                Text(services.isEmpty ? "No services running" : services.joined(separator: " · ")).font(.caption)
                if let ip = ModesView.wifiAddress() { Text(ip).font(.caption2.monospacedDigit()) }
                Text("\(server.batteryText) · \(server.thermalText)").font(.caption2)
                Text("Touch to return").font(.caption2).opacity(0.5)
            }
            .foregroundColor(Color(white: 0.32))
            .multilineTextAlignment(.center)
            .frame(maxWidth: min(320, geometry.size.width - 40))
            .position(x: position.x * geometry.size.width, y: position.y * geometry.size.height)
            .onAppear { refresh() }
            .onReceive(move) { _ in
                refresh()
                withAnimation(.easeInOut(duration: 4)) { position = CGPoint(x: .random(in: 0.25...0.75), y: .random(in: 0.15...0.85)) }
            }
        }
        .background(Color.black.ignoresSafeArea())
        .contentShape(Rectangle())
        .onTapGesture { wake() }
        .accessibilityElement(children: .combine)
        .accessibilityHint("Double-tap to return to LinuxRunner")
        .statusBarHidden(true)
    }
    private func refresh() {
        now = Date()
        let status = LRRuntimeBridge.modesStatus()
        services = (ModesView.services + ModesView.modes).filter { status[$0.id] == "running" }.map(\.title)
    }
}

/// Settings › Modes › Server Mode.
struct ServerModeCard: View {
    @ObservedObject private var server = ServerMode.shared
    @State private var on = ServerMode.shared.enabled
    @State private var minutes = ServerMode.screensaverMinutes
    @State private var dim = ServerMode.dimScreensaver
    @State private var restart = ServerMode.restartServices
    @State private var expanded = false
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                LRIconTile(symbol: "server.rack", colors: [Color(red: 0.2, green: 0.25, blue: 0.35), Color(red: 0.35, green: 0.45, blue: 0.6)], size: 44)
                VStack(alignment: .leading, spacing: 2) {
                    Text("Server Mode (24/7)").font(.headline)
                    Text("Keep this iPhone running your services around the clock").font(.caption).foregroundColor(.secondary)
                }
                Spacer()
                Toggle("", isOn: $on).labelsHidden().onChange(of: on) { server.apply($0) }
            }
            if on {
                HStack(spacing: 8) {
                    Label(server.batteryText, systemImage: server.batteryState == .unplugged ? "battery.50" : "battery.100.bolt").font(.caption2.weight(.semibold))
                    Label(server.thermalText, systemImage: "thermometer.medium").font(.caption2.weight(.semibold))
                        .foregroundColor(server.thermal == .serious || server.thermal == .critical ? .orange : .primary)
                }
                if server.batteryState == .unplugged {
                    Text("Connect a charger: a server drains the battery in hours.").font(.caption).foregroundColor(.orange)
                }
                if !server.autostartStatus.isEmpty { Text(server.autostartStatus).font(.caption).foregroundColor(.secondary) }
            }
            DisclosureGroup("Settings", isExpanded: $expanded) {
                VStack(alignment: .leading, spacing: 10) {
                    Picker("Screensaver after", selection: $minutes) {
                        Text("Off").tag(0); Text("1 minute").tag(1); Text("2 minutes").tag(2); Text("5 minutes").tag(5); Text("10 minutes").tag(10)
                    }
                    .onChange(of: minutes) { ServerMode.screensaverMinutes = $0 }
                    Toggle("Lowest brightness while the screensaver shows", isOn: $dim).onChange(of: dim) { ServerMode.dimScreensaver = $0 }
                    Toggle("Restart running services after LinuxRunner restarts", isOn: $restart).onChange(of: restart) { ServerMode.restartServices = $0 }
                    let remembered = server.rememberedServices
                    if !remembered.isEmpty { Text("Restarted after launch: " + remembered.joined(separator: ", ")).font(.caption).foregroundColor(.secondary) }
                    Text("Server Mode keeps the screen awake while LinuxRunner is open (iOS never pauses an app that is on screen) and turns on Keep Linux Running in Background for when you leave it. The screensaver is black with dim text that moves every 20 seconds, so nothing stays lit in one place on OLED screens. For a phone that stays plugged in: turn on iOS Settings › Battery › Charging › 80% Limit (or Optimized Charging) to protect the battery, keep the iPhone somewhere cool and out of a case, and use Wi-Fi. Guided Access (iOS Settings › Accessibility) can keep LinuxRunner on screen.")
                        .font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
                }
                .padding(.top, 6)
            }
            .font(.subheadline)
        }
        .padding(16)
        .background(RoundedRectangle(cornerRadius: 22, style: .continuous).fill(Color(.secondarySystemGroupedBackground)))
    }
}
