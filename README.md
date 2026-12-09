<p align="center">
  <img src="assets/branding/linuxrunner-icon.svg" alt="LinuxRunner" width="144">
</p>
<h1 align="center">LinuxRunner</h1>
<h2 align="center">Your iPhone. A Real Linux PC.</h2>
<p align="center">ARM64 Linux applications. Full desktop environments. A workspace on an external display.</p>
<p align="center">
  <img src="assets/branding/version-badge.svg" alt="Version 1.1.3 · Build 915">
  <img src="assets/branding/platform-badge.svg" alt="iOS and iPadOS">
  <a href="LICENSE.md"><img src="assets/branding/license-badge.svg" alt="GPL-3.0-covered application"></a>
</p>
<p align="center">
  <a href="README.zh-TW.md">繁體中文</a> · English
</p>
<p align="center">
  <a href="https://github.com/mxhm11cr/LinuxRunner/releases">Download</a> ·
  <a href="#getting-started">Get started</a> ·
  <a href="docs/releases/v1.1.3.md">What's new in 1.1.3</a> ·
  <a href="#self-hosting-and-modes">Self-hosting</a> ·
  <a href="docs/TROUBLESHOOTING.md">Help</a>
</p>

LinuxRunner brings ARM64 Linux userspace to iPhone and iPad through a custom instruction interpreter, an optional JIT engine and a Linux compatibility layer. Run Linux applications, explore desktop environments and take your workspace to an external display.

**No jailbreak. JIT is optional.** LinuxRunner executes Linux userspace programs; it does not boot a Linux kernel or use a full-system virtual machine.

**10–15× faster than UTM and usable on every newer iPhone.**

[![Hyprland desktop running in LinuxRunner with Metal GPU acceleration](assets/screenshots/desktop/hyprland-metal.jpg)](assets/screenshots/desktop/hyprland-metal.jpg)

**Hyprland · Experimental** — Metal GPU acceleration. Requires at least 8 GB RAM and Arch Linux ARM.

[![Zorin Desktop running in LinuxRunner on the GPU](assets/screenshots/v1.1.2/zorin-desktop.jpg)](assets/screenshots/v1.1.2/zorin-desktop.jpg)

**Zorin OS · Zorin Desktop · New** — Zorin OS's own desktop with the Zorin menu, taskbar and themes, on the GPU.

## See It Running

<table>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/home-iphone.jpg"><img src="assets/screenshots/v1.1.2/home-iphone.jpg" alt="LinuxRunner Home screen on iPhone" width="260"></a><br><sub><b>Home</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/modes-iphone.jpg"><img src="assets/screenshots/v1.1.2/modes-iphone.jpg" alt="LinuxRunner Modes in Settings on iPhone" width="260"></a><br><sub><b>LinuxRunner Modes</b> · New</sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/distributions-iphone.jpg"><img src="assets/screenshots/v1.1.2/distributions-iphone.jpg" alt="Distributions with Pop!_OS, Zorin OS, Void Linux and Kali" width="260"></a><br><sub><b>Distributions</b> · Pop!_OS, Zorin OS, Void</sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/cpu-memory-iphone.jpg"><img src="assets/screenshots/v1.1.2/cpu-memory-iphone.jpg" alt="CPU and Memory settings on iPhone" width="260"></a><br><sub><b>CPU &amp; Memory</b></sub></td>
</tr>
</table>

### Linux Desktops

<table>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/ubuntu-gnome.jpg"><img src="assets/screenshots/v1.1.2/ubuntu-gnome.jpg" alt="Ubuntu GNOME in LinuxRunner" width="100%"></a><br><sub><b>Ubuntu · GNOME</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/pop-xfce.jpg"><img src="assets/screenshots/v1.1.2/pop-xfce.jpg" alt="Pop!_OS with Xfce in LinuxRunner" width="100%"></a><br><sub><b>Pop!_OS · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-mate.jpg"><img src="assets/screenshots/v1.1.2/debian-mate.jpg" alt="MATE desktop on Debian in LinuxRunner" width="100%"></a><br><sub><b>Debian · MATE</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-xfce.jpg"><img src="assets/screenshots/v1.1.2/debian-xfce.jpg" alt="Xfce desktop on Debian in LinuxRunner" width="100%"></a><br><sub><b>Debian · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-budgie.jpg"><img src="assets/screenshots/v1.1.2/debian-budgie.jpg" alt="Budgie desktop on Debian in LinuxRunner" width="100%"></a><br><sub><b>Debian · Budgie</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/void-xfce.jpg"><img src="assets/screenshots/v1.1.2/void-xfce.jpg" alt="Void Linux with Xfce in LinuxRunner" width="100%"></a><br><sub><b>Void Linux · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/fedora-kde-plasma.png"><img src="assets/screenshots/v1.1.1/fedora-kde-plasma.png" alt="Fedora KDE Plasma application launcher in LinuxRunner" width="100%"></a><br><sub><b>Fedora · KDE Plasma</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/linuxrunner-dolphin.png"><img src="assets/screenshots/linuxrunner-dolphin.png" alt="KDE Plasma with Dolphin on Debian" width="100%"></a><br><sub><b>Debian · KDE Plasma</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/kali-xfce-iphone.jpg"><img src="assets/screenshots/v1.1.1/kali-xfce-iphone.jpg" alt="Kali Linux Xfce desktop in LinuxRunner on iPhone" width="100%"></a><br><sub><b>Kali Linux · Xfce</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/steamos-plasma.png"><img src="assets/screenshots/v1.1.1/steamos-plasma.png" alt="Experimental SteamOS ARM64 Plasma desktop with Konsole in LinuxRunner" width="100%"></a><br><sub><b>SteamOS ARM64 · Plasma · Experimental</b><br>Not official SteamOS support.</sub></td>
</tr>
</table>

## LinuxRunner Modes

Optional ways to use the Linux on your iPhone, in **Settings → General → LinuxRunner Modes**, plus self-hosted servers and **Server Mode (24/7)**. Each mode is off until you install and start it. [Full guide: Self-Hosting and Modes](#self-hosting-and-modes)

| Mode | What it does |
| --- | --- |
| **Agent Mode** | Claude Code, Codex CLI and OpenCode in your Linux terminal, with Node.js, git and Python. Each agent signs in with your own account. |
| **RDP Mode** | Use the desktop running on your iPhone from a PC or Mac with any Remote Desktop app. |
| **SSH Mode** | An SSH server on port 2222 for terminals, VS Code Remote-SSH and file transfer. |
| **Liftoff** | Build web apps and preview them in Safari, or share them on Wi-Fi with a QR code. |
| **Pocket Cloud** | Your iPhone as a Wi-Fi file server, reachable from Finder, Files, Windows and any browser. |
| **Tailscale** | Reach your modes and servers from anywhere, privately, without a VPN profile. |
| **Arcadia** | A retro game lab with RetroArch. No games are included. |
| **Self-hosting** | Jellyfin, Plex, Audiobookshelf, Code Server, File Browser, Syncthing and new **Pi-hole**, with **Server Mode (24/7)**. |

## Your iPhone. Your Desktop.

[![LinuxRunner on an external display with ONLYOFFICE, controlled from the iPhone touchpad](assets/screenshots/desktop/dex-external-display.jpg)](assets/screenshots/desktop/dex-external-display.jpg)

**DeX Mode** brings the Linux desktop to a compatible external display. Use a keyboard and mouse, or turn the iPhone into a touchpad. This is LinuxRunner's own desktop integration and ARM64 runtime; Android and Samsung DeX are not involved.

1. Connect a compatible display using an adapter/cable supported by your device. For AirPlay, connect to a compatible receiver through **iOS Control Center → Screen Mirroring**.
2. Enable **Settings → Devices → External Desktop Output**.
3. Choose **Home → Open Desktop** (or **Resume Desktop**).
4. In the viewer, open **Desktop → Use iPhone as Trackpad**. Controls become available when a separate external scene and desktop frame are ready.
5. Slide to move, tap to click, hold and slide to drag. Use two fingers to scroll or tap for right click. The keyboard button opens typing controls; compatible hardware input is forwarded through iOS.

Use **Desktop → Desktop Settings… → Display** for scaling and **Resolution & Viewer Preferences**. Guest resolution changes apply at the next desktop start; viewer scaling changes immediately. The default desktop size is 960 × 540.

AirPlay receiver behavior varies. Plain screen mirroring shows the same image and cannot provide an independent phone control surface. This is one Linux desktop output, not multiple extended guest monitors. Miracast-only receivers are unsupported. [Display and input guide](docs/NETWORKING_AND_DISPLAYS.md)

## Inside 1.1.3

| Capability | What it brings |
| --- | --- |
| **Blender on the GPU** | Blender's viewport draws on Apple's GPU through LinuxRunner's Mesa/Metal bridge: about **20 FPS** measured on an iPhone 16 Pro ([details](#blender-on-the-gpu)). |
| **Vulkan and OpenGL 4.6 · Experimental** | Linux apps get Vulkan 1.4 (Mesa's Venus driver on KosmicKrisp, Mesa's Vulkan-on-Metal driver) and OpenGL 4.6 through Zink, on Arch, Manjaro, Fedora, openSUSE and NixOS. |
| **Self-hosting** | Jellyfin, Plex, Audiobookshelf, Code Server, File Browser, Syncthing and new **Pi-hole**, each one tap to install and start. |
| **Server Mode (24/7)** | Keeps the iPhone serving around the clock: screen awake, Linux in the background, services restarted after a relaunch, burn-in-safe screensaver. |
| **Modes** | Agent Mode (Claude Code, Codex, OpenCode), RDP, SSH, Liftoff, Pocket Cloud (SMB/WebDAV NAS), Tailscale and Arcadia. |
| **Linux desktops** | LinuxRunner Desktop, Xfce, LXQt, MATE, Cinnamon, Budgie, GNOME, COSMIC, i3, Enlightenment, Wayfire, Hyprland and KDE Plasma (availability depends on the distribution). |
| **Optional ARM64 JIT** | Native translation when iOS permits it. New: **Built-in JIT** enables it inside the app (on-device pairing on iOS 27), plus self-modifying-code fixes; the interpreter remains available. |
| **New distributions · Experimental** | **NixOS 26.05, Manjaro ARM, openSUSE Tumbleweed and Gentoo** join Debian, Arch Linux ARM, Fedora, Ubuntu, Pop!_OS, Zorin OS, Void, Kali, Alpine and SteamOS ARM64. |

## Supported Devices and Requirements

LinuxRunner supports ARM64 iPhone and iPad layouts, touch input, hardware keyboards and compatible pointers. **iPad support has been physically tested by the maintainer.** Its larger window gives terminals and Linux applications more room; viewer sizing, rotation and keyboard shortcuts are supported.

| | Minimum guidance | Recommended |
| --- | --- | --- |
| Device | iPhone 6s or newer, or an equivalent compatible iPad/device | iPhone 12 Pro or newer, or a compatible device with more memory |
| RAM | At least 2 GB | At least 6 GB |
| OS | iOS/iPadOS 15.0 deployment target; see caveat below | iOS/iPadOS 26 or newer, preferably a recently tested version |
| Free storage | Approximately 3–4 GB for basic use | At least 10 GB for desktops and larger applications |

**iOS 15 is an intended compatibility target, not broadly verified support.** Development and device testing have primarily used much newer releases. Older versions can have limitations or startup problems; an earlier iPhone 11/iOS 17 black-screen report remains unresolved. These are workload guidelines, not certification of every model. Large installations can need substantially more than 10 GB.

**Hyprland requires at least 8 GB RAM.** It remains experimental and is still being optimized; Metal is recommended. [Compatibility details](docs/COMPATIBILITY.md)

## Supported Linux Distributions

| Distribution | Packages | Desktop experience | Status |
| --- | --- | --- | --- |
| **Debian GNU/Linux 13 ARM64** | `apt`, `dpkg` | LinuxRunner Desktop, Xfce, MATE, Cinnamon, Budgie, LXQt; experimental KDE Plasma and Wayfire | Recommended, widest application support |
| **Ubuntu 24.04 ARM64** | `apt`, `dpkg` | Ubuntu GNOME, Xfce, MATE, Cinnamon, Budgie, i3 | Ubuntu Base |
| **Zorin OS 18** | `apt`, `dpkg` | Zorin Desktop (default), Xfce | Ubuntu base with Zorin OS's repositories, themes and wallpaper |
| **Pop!_OS 24.04** | `apt`, `dpkg` | Xfce (default); experimental COSMIC | Ubuntu base with System76's repository and look |
| **Void Linux** | `xbps` | Xfce | Independent, very light rolling release |
| **Arch Linux ARM** | `pacman` | LinuxRunner Desktop, LXQt, Enlightenment, KDE Plasma, Wayfire; experimental Hyprland | Recommended for newer packages; Vulkan/Zink supported |
| **Fedora Linux 44 ARM64** | `dnf`, `rpm` | Lightweight GTK/X11 desktop, KDE Plasma | Official userspace image; Vulkan/Zink supported. Sound is not yet qualified |
| **Kali Linux 2026.3 ARM64** | `apt`, `dpkg` | Xfce, optional standard tool sets | Official root filesystem; large tool sets are slow to install |
| **Alpine Linux 3.24 ARM64** | `apk` | Limited | Small terminal environment |
| **NixOS 26.05 · New · Experimental** | `nix` | Xfce | Genuine NixOS with the Nix package manager; Vulkan/Zink supported |
| **Manjaro ARM · New · Experimental** | `pacman` | Arch's desktops | Manjaro's repositories; Vulkan/Zink supported |
| **openSUSE Tumbleweed · New · Experimental** | `zypper` | Xfce | openSUSE's rolling release; Vulkan/Zink supported |
| **Gentoo · New · Experimental** | `emerge` | Terminal | Prebuilt binary packages |
| **SteamOS ARM64 · Experimental** | `pacman` (inspection only) | Plasma X11 | Installed from Valve's recovery image. See below |

**Fedora KDE Plasma** runs on the maintainer's iPhone. The managed Plasma session can use the virtual GPU for compositing; applications choose their own rendering path, and Plasma menus remain slow when hovering.

**Kali Linux** is offered for legitimate development, diagnostics and authorized security research. It runs without a Linux kernel or systemd, so monitor-mode Wi-Fi, USB wireless adapters, raw packet capture and kernel modules are not available.

**SteamOS ARM64** is an experimental environment, not official SteamOS support. **Distributions → SteamOS ARM64 → Install** downloads Valve's SteamFrame recovery image (4.07 GB), verifies it and installs its ARM64 system; it needs about 19.4 GB free while installing and 8.9 GB afterwards. The Steam client, gamescope, Vulkan and Windows games are not supported. [SteamOS details](docs/STEAMOS.md)

## Installation

1. Download the LinuxRunner IPA from [GitHub Releases](https://github.com/mxhm11cr/LinuxRunner/releases).
2. Install it using a compatible IPA sideloading tool of your choice, such as Sideloadly or AltStore Classic.
3. Open LinuxRunner on your iPhone or iPad.
4. Open **Distributions** and choose a distribution to install Linux inside the app.

The IPA needs signing/provisioning appropriate to your installation method. Tool compatibility, account requirements and signing renewal vary. **JIT is not required to install or use LinuxRunner.** Back up important files before updating and preserve the existing app identity and storage configuration. [Signing and download verification](docs/INSTALLATION.md)

## Getting Started

Installing the IPA installs the app. **Installing a Linux distribution is a separate step inside LinuxRunner.**

1. Open **Distributions** and find **Add a Distribution**.
2. Tap **Install** on the one you want. Debian or Arch suit desktop use; Alpine is a small terminal environment.
3. Review the storage and download information, then select the distribution's install button.
4. Keep the app open while setup prepares the root filesystem. Follow **Restart LinuxRunner** if requested; setup resumes after reopening.
5. On **Your Account**, create or select a regular Linux user. Enable **Administrator (can use sudo)** if you want to install packages.
6. Install **Desktop Components** when offered, or use **Later** for terminal-only use. A desktop is optional.
7. On Home, choose **Terminal** or **Open Desktop**. **Resume Desktop** reconnects to an existing session.
8. Optionally choose another desktop in Settings, enable Metal, or configure external output. Configure JIT only if you want to experiment with it.

Try `cat /etc/os-release` and `uname -m` in the terminal. Install Linux applications through **App Manager** or your distribution's package manager. Package availability does not guarantee compatibility.

[Full setup walkthrough, account options and package commands](docs/GETTING_STARTED.md)

## CPU & Memory

Open **Home → CPU & Memory** (also in **Settings → Graphics & Performance**) to choose how much of your iPhone or iPad Linux may use.

| Setting | Options | What it does |
| --- | --- | --- |
| **CPU Cores** | Automatic (4), or 1 up to your device's core count | Linux programs start this many worker threads, each on its own core. More cores speed up compiling, rendering and browsers; Automatic suits most apps. |
| **Linux Memory** | Automatic, or 1 GB up to your device's limit | The memory Linux programs see. Java, browsers and games size their heaps from it. |

The memory limit leaves room for iOS and LinuxRunner itself:

| Device memory | Linux memory up to |
| --- | --- |
| 4 GB | 2 GB |
| 6 GB | 3 GB |
| 8 GB | 4 GB |
| 12 GB or more | 8 GB |

Changes apply the next time LinuxRunner starts: close it from the app switcher and open it again. If apps run out of memory, raise **Linux Memory**; if iOS closes LinuxRunner in the background, lower it. **Home → Task Manager** shows which Linux processes use the CPU and memory.

## Choose Your Desktop

Open **Settings → Desktop Environment**. Select the relevant **Install…** button, wait for completion, then choose the installed environment in the **Desktop** picker under **Open Desktop Starts**. Save your work and stop any running desktop before switching. Return to Home and select **Open Desktop**.

| Desktop | Availability and status |
| --- | --- |
| **LinuxRunner Desktop** | Lightweight Openbox-based default and fallback; panel and file manager. |
| **Xfce** | Debian, Ubuntu, Pop!_OS, Zorin OS, Void and Kali (Kali's own desktop). |
| **Zorin Desktop** | Zorin OS's own GNOME-based desktop with the Zorin menu, taskbar and themes. Needs substantial memory. |
| **MATE, Cinnamon, Budgie** | Debian and Ubuntu, from the distribution's own packages. |
| **COSMIC** | **Experimental, Pop!_OS only.** The desktop and apps run on the GPU; the panel and dock are not shown yet. |
| **LXQt** | X11 desktop with LXQt panel, PCManFM-Qt, QTerminal and Openbox; prefer Debian or Arch. |
| **Enlightenment** | Available on Arch. Disabled on Debian because startup currently stops at the splash screen. |
| **Wayfire** | Experimental Wayland compositor on Debian/Arch; GPU integration is available on Arch. |
| **Hyprland** | **Experimental, Arch only, at least 8 GB RAM. Metal recommended.** |
| **KDE Plasma** | Experimental on Debian, Arch and Fedora, with Dolphin and Konsole. |

Hyprland is still undergoing optimization. Its first launch can occasionally report an error; select **Retry** if offered. This known startup issue is planned for improvement. Use LinuxRunner Desktop or LXQt if it persists. [Desktop controls and recovery](docs/DESKTOP_CONTROLS.md)

## Real GPU Acceleration. Powered by Metal.

Compatible Linux graphics workloads can use this path:

**Linux graphics APIs → guest Mesa/virgl → virglrenderer → ANGLE → Apple Metal**

This lets supported Linux applications and compositors use the Apple GPU. It is separate from simply presenting the viewer with Metal, and does not accelerate every application or graphics API.

**Check the renderer:** open **Settings → Graphics → Linux GPU** and look at the active renderer. **Settings → Graphics → Applications** chooses how OpenGL applications draw: **GPU (Metal)** (recommended), **Vulkan (Zink)** where available, or **Software (Mesa)** for troubleshooting. **Automatic** starts the virtual GPU with Linux; if it cannot start, LinuxRunner uses software rendering and shows why. After changing the setting, fully close and reopen LinuxRunner. **Software Rendering** remains available for compatibility and can be considerably slower for demanding graphics.

<p align="center"><a href="assets/screenshots/applications/freecad-metal-iphone.jpg"><img src="assets/screenshots/applications/freecad-metal-iphone.jpg" alt="FreeCAD running with Metal GPU selected in LinuxRunner on iPhone" width="280"></a></p>

**FreeCAD** — captured with Metal GPU selected.

**Physical-iPhone result:** the maintainer reports about **10 FPS with software rendering** and **55–60 FPS with Metal** on an **iPhone 16 Pro running iOS 27.2** during **Hyprland** testing. This is a reported observation, not a controlled benchmark; the counter/method and duration were not supplied. The Hyprland and FreeCAD captures also use GPU acceleration. The maintainer reports higher rates on other desktops; results vary by workload and presentation path. [Performance details](docs/PERFORMANCE.md)

## Blender on the GPU

Blender 4 and 5 run with their viewport drawn on the Apple GPU. LinuxRunner's Mesa/Metal bridge sends Blender's OpenGL draws to Metal and keeps textures and render targets on the GPU between draws; this release adds geometry-shader lines, integer outline textures, large uniform blocks, instancing, program point sizes, exact GPU texture copies and shared contexts, so every draw of the test scene now runs on Metal.

**Measured on an iPhone 16 Pro (iOS 27.2): about 20 FPS in Blender** with GPU (Metal). Frame rate depends on the scene, the viewport size and the device.

Use **Settings → Graphics → Applications → GPU (Metal)** (the default) and Debian or Arch.

**And we are not done.** Blender performance is an active area of work: upcoming releases keep moving more of Blender's work onto the GPU and speeding up the JIT, aiming for smoother viewports and higher frame rates.

## Vulkan and OpenGL 4.6 · Experimental

LinuxRunner can give Linux applications **Vulkan 1.4**: the distribution's own Mesa **Venus** driver sends Vulkan commands through LinuxRunner's virtual GPU to **KosmicKrisp**, Mesa's Vulkan driver for Metal, built into the app. On top of it, Mesa's **Zink** driver runs OpenGL applications on Vulkan at **OpenGL 4.6**.

**Linux Vulkan → Mesa Venus → virtio-gpu → virglrenderer (Venus) → KosmicKrisp → Apple Metal**

1. Open a supported distribution: **Arch Linux ARM, Manjaro, Fedora, openSUSE or NixOS**.
2. **Settings → Graphics → Vulkan**: turn it on and restart LinuxRunner. The card shows **Active** when Vulkan started.
3. Optional: **Settings → Graphics → Applications → Vulkan (Zink)** runs OpenGL apps on Vulkan. LinuxRunner installs the distribution's Vulkan driver the first time.

Requirements: **Metal 4** (an A14 or newer chip and iOS 26). If Vulkan cannot start, OpenGL keeps working through the Metal bridge and the card says why. Other distributions (including Debian 13, whose Mesa does not run Zink yet) keep the Metal path; the card explains this instead of offering the switch. Tested on the development Mac; iPhone results are being collected.

## Self-Hosting and Modes

**Settings → Modes** turns LinuxRunner into a pocket server and a set of ready-made workflows. Every mode is opt-in: nothing installs or starts until you tap it.

### How it works

- **Real upstream software.** Each mode installs the project's own build (official ARM64 releases or your distribution's packages) into the active Linux environment. No mock-ups, no cloud relay.
- **Runs as your Linux user.** Services start as the Linux account you use (Pi-hole runs as root for its DNS port) with their data in your home folder, for example `~/.local/share/audiobookshelf`. Your media and files live in normal folders (`~/Media`, `~/Audiobooks`, `~/Sync`, `~/Projects`) that you can fill from **Files → LinuxRunner**, or point a mode at an external drive shared at `/mnt/…`.
- **Reachable on your Wi-Fi.** Each card shows two addresses: `http://localhost:PORT` on this iPhone and `http://<iPhone Wi-Fi address>:PORT` for other devices on the same network, plus a QR code. Generated passwords are shown on the card and kept until you uninstall.
- **From anywhere, privately.** Install **Tailscale** and every running mode is reachable from your other Tailscale devices, encrypted end to end, without a VPN profile on the iPhone.
- **Live status.** Running/stopped/error, CPU use and logs (in the Desktop Report). **Stop**, **Restart** and **Uninstall** keep your data; uninstall removes only the server program.
- **Background.** iOS pauses apps that are not on screen. Turn on **Settings → General → Keep Linux Running in Background** (a coarse, discarded location session; iOS shows its indicator) or use **Server Mode** below.

### Self-hosted services

| Service | Port | What it does |
| --- | --- | --- |
| **Jellyfin** | 8096 | Stream films, shows and music from `~/Media` to Jellyfin apps and browsers. Software transcoding on the CPU, so direct play works best. Debian/Ubuntu family. |
| **Plex Media Server** | 32400 | Plex's official ARMv8 server (free Plex account needed); claim it once from this iPhone, then Plex apps find it on the Wi-Fi. |
| **Audiobookshelf** | 13378 | Audiobooks and podcasts with progress sync; the Audiobookshelf iPhone/Android apps connect to it. Now starts in about 30 seconds instead of several minutes (its FFmpeg is fetched once at install). |
| **Code Server** | 8090 | VS Code in Safari on this iPhone or a computer, opening `~/Projects`, password protected. Extensions from Open VSX. |
| **File Browser** | 8082 | Upload, download, edit and share your Linux files from any browser; admin password shown on the card. |
| **Syncthing** | 8384 | Keep `~/Sync` (or any folder) in sync with your computers; web interface protected with a generated password. |
| **Pi-hole** · new | 8053 (web), 53 (DNS) | Network-wide ad and tracker blocking from Pi-hole's official releases, with Steven Black's hosts list (about 80,000 domains). Point a device's DNS at the iPhone's Wi-Fi address. DHCP stays off; your router keeps handing out addresses. The card shows whether iOS let LinuxRunner listen on port 53 for other devices; the web interface works either way. |

### Modes

| Mode | What it does |
| --- | --- |
| **Agent Mode** | Installs Node.js, git, ripgrep and Python, then **Claude Code, Codex CLI and OpenCode**. Open Agent Terminal starts them in `~/Projects`; each signs in with your own account (LinuxRunner never sees your keys). |
| **RDP Mode** | Shares the open desktop with Remote Desktop clients (Windows, Windows App on Mac/iPad/Android, Remmina) on port 3389, with a per-session password. |
| **SSH Mode** | OpenSSH on port 2222 for terminals, VS Code Remote-SSH, scp, rsync and SFTP; sign in with a Linux user's password (root login refused). |
| **Liftoff** | Python, Node.js and git; serves `~/Sites` on port 8080 with a QR code. Any dev server on `0.0.0.0` is reachable the same way. |
| **Pocket Cloud** | Your iPhone as a Wi-Fi NAS: SMB (Finder, Windows Explorer, Files app) and WebDAV on port 8081, with a fixed user and password. |
| **Tailscale** | Joins the iPhone to your tailnet in userspace mode, so every running mode is reachable from anywhere. |
| **Arcadia** | RetroArch with classic-console cores; play in the desktop with a Bluetooth controller or keyboard (bring your own legally obtained games). |

### Server Mode (24/7)

At the top of the self-hosting list, **Server Mode** prepares an iPhone that stays on a charger as a home server:

- **Stays on:** keeps the screen awake while LinuxRunner is open (iOS never pauses an app on screen) and turns on Keep Linux Running in Background for when you leave it.
- **Comes back:** services that were running start again automatically after LinuxRunner restarts, one after another once Linux is up.
- **Burn-in protection:** after 1, 2, 5 or 10 minutes without a touch, a black screensaver shows a dim clock, the running services, the Wi-Fi address, battery and temperature, moving every 20 seconds so no pixel stays lit, at the lowest brightness. Touch to return.
- **Watches the device:** battery level and charging state, thermal state, and a warning when the charger is unplugged.

Tips for a phone that stays plugged in: turn on **iOS Settings → Battery → Charging → 80% Limit** (or Optimized Charging), keep it cool and out of a case, prefer Wi-Fi, and use **Guided Access** to keep LinuxRunner on screen.

## JIT When You Want It. Interpreter When You Don’t.

**JIT is not required to use LinuxRunner.** The ARM64 interpreter is the default execution path and works without enabling JIT. The optional JIT translates guest code to native ARM64 when iOS allows it and falls back to the interpreter for anything it does not handle, so programs behave the same either way.

### New in 1.1.3: Built-in JIT

LinuxRunner can now enable JIT **by itself, without opening another app**. A small helper inside the app does what StikDebug used to do: it talks to iOS's developer services through LocalDevVPN, mounts Apple's Developer Disk Image and attaches to LinuxRunner, and LinuxRunner then checks that JIT really works before it reports it as active.

Open **Settings → JIT** (under Graphics & Performance) and follow the **Built-in JIT** card:

1. **Pair with this iPhone (once).**
   - **iOS 27 and later: no computer needed.** Tap **Pair on This Device**, then open **iOS Settings → Privacy & Security → Developer Mode**, tap **Pair Device**, choose **LinuxRunner** and type the code LinuxRunner shows. The pairing is saved automatically.
   - **Earlier iOS versions:** make a pairing file once on a computer (jitterbugpair or iloader, or export it from SideStore) and tap **Import Pairing File**.
   - The pairing stays on your device.
2. **Install LocalDevVPN** from the App Store and connect it on Wi-Fi. iOS's developer services are reached through it; nothing leaves the iPhone.
3. **Turn on Developer Mode** in **iOS Settings → Privacy & Security** if iOS shows it.
4. **Tap Check Setup**, then **Enable JIT**. The first check downloads Apple's Developer Disk Image (about 20 MB). When it is done, the card says **JIT is active**.
5. Optionally turn on **Enable at Launch**: whenever LocalDevVPN is connected, JIT is enabled each time LinuxRunner opens.

Requirements: iOS 17.4 or later on an iPhone or iPad, and the app's extensions kept when you sign the IPA (the JIT helper is one of them). Built-in JIT does not work inside LiveContainer; use StikDebug there.

### Or use StikDebug

StikDebug still works as before: install StikDebug, import your pairing file in it, connect LocalDevVPN, then tap **Activate with StikDebug** (or **Use StikDebug Instead**) in **Settings → JIT**. On newer devices with iOS 26 and later, StikDebug uses its universal.js script; allow it when asked.

### After activation

JIT needs Wi-Fi and LocalDevVPN only while it is being enabled; once active it lasts until LinuxRunner is closed. The **Settings → JIT** page shows **JIT Status**, the running backend and translated-block counts, and lets you choose **Interpreter**, **Automatic** or **JIT**. If iOS does not allow JIT, LinuxRunner keeps running on the interpreter. JIT helps longer compute workloads most; translation overhead can make short programs slower. [Execution details](docs/engine/IOS_JIT.md)

## A Better ARM64 Runtime

Version 1.1.3 fixes the JIT's handling of self-modifying code (JavaScript engines, Java, LuaJIT), translates more instructions natively (exclusive loads/stores, memset's DC ZVA, floating-point conversions) and answers Linux network and capability queries the way Linux does. Earlier releases improved NEON comparisons/pairwise operations, exclusive-store handling and dirty-page filtering, added JIT translations for ARMv8 AES and SHA instructions, advertised validated PMULL/SHA1/SHA2/CRC32 capabilities and fixed vector RBIT and JIT memory-offset correctness. These changes reduce covered instruction failures and improve execution for compatible software.

[Recorded interpreter and JIT comparisons](docs/PERFORMANCE.md) include workload details, ranges and cases where JIT translation overhead is slower.

## More Linux Apps. More Possibilities.

<table>
<tr>
<td align="center"><a href="assets/screenshots/applications/vscode.jpg"><img src="assets/screenshots/applications/vscode.jpg" alt="Visual Studio Code editing a C file in LinuxRunner" width="420"></a><br><b>Visual Studio Code</b></td>
<td align="center"><a href="assets/screenshots/applications/vesktop-redacted.png"><img src="assets/screenshots/applications/vesktop-redacted.png" alt="Vesktop showing Discord sign-in; login QR code redacted" width="420"></a><br><b>Vesktop / Discord</b></td>
</tr>
<tr>
<td align="center"><a href="assets/screenshots/applications/firefox-github.jpg"><img src="assets/screenshots/applications/firefox-github.jpg" alt="Firefox in LinuxRunner" width="420"></a><br><b>Firefox</b></td>
<td align="center"><a href="assets/screenshots/linuxrunner-blender-viewport.jpg"><img src="assets/screenshots/linuxrunner-blender-viewport.jpg" alt="Blender viewport in LinuxRunner" width="420"></a><br><b>Blender</b></td>
</tr>
</table>

Firefox, VS Code, FreeCAD, ONLYOFFICE, Blender and Dolphin are among the apps running in LinuxRunner. Vesktop works too, and Telegram on Arch supports login, messaging and calls.

[Application compatibility and test scope](docs/COMPATIBILITY.md)

## Networking and Files

Linux sockets use the device's available network connection. Build 900 improves address, interface and routing reporting through Linux-compatible queries:

```sh
ip addr
ip link
ip route
```

These describe the network information LinuxRunner can obtain through iOS APIs and its compatibility layer. They do not give Linux programs unrestricted access to radios, raw packets or host routing controls. **Bluetooth networking is not supported.**

Use **Settings → File Sharing** to import/export files or access the active environment's shared folder at `/mnt/LinuxRunnerShared`. A `~/Shared` link is created when that name is available. [Files](docs/FILE_SHARING.md) · [Networking](docs/NETWORKING_AND_DISPLAYS.md)

<details>
<summary><b>More from LinuxRunner: Arch and setup</b></summary>

<table>
<tr>
<td align="center"><img src="assets/screenshots/linuxrunner-install-progress.png" alt="Linux setup progress" width="210"><br><b>Installing Linux</b></td>
<td align="center"><img src="assets/screenshots/arch-telegram-iphone.jpg" alt="Telegram Desktop on Arch Linux ARM" width="210"><br><b>Telegram Desktop on Arch</b></td>
</tr>
</table>

Older captures illustrate the workflow and may show an earlier interface. See all images in [screenshots](assets/screenshots/README.md).

</details>

## How LinuxRunner Works

1. The loader maps ARM64 Linux ELF executables and shared libraries.
2. The interpreter executes supported ARM64 instructions; the optional JIT translates blocks when permitted.
3. The compatibility layer implements Linux system calls, process/thread behavior, signals, memory mappings and filesystem metadata.
4. Each environment supplies its own guest filesystem and Linux packages; sockets use host networking APIs.
5. X11 sessions use Xvfb/x11vnc. Supported Wayland compositors run against LinuxRunner's virtual display/GPU devices, with display and input forwarded into the app's viewer and external scene.

This combines **instruction interpretation/translation and userspace compatibility**. It is not hardware virtualization or full-system kernel emulation. [Architecture](docs/ARCHITECTURE.md)

## Compatibility and Limitations

- ARM64 userspace only; no x86 applications, Linux kernel boot, kernel modules or general systemd-as-init/container support.
- Syscall, graphics and application coverage remains incomplete. Large desktops can exceed device memory or thermal limits.
- Hyprland, Wayfire, KDE Plasma and the Metal backend have experimental paths; desktop/distribution combinations differ.
- JIT depends on platform permissions; software rendering and interpreter execution remain available.
- iOS/iPadOS can suspend or terminate LinuxRunner. **Done** leaves a session running in the app; app termination ends running Linux processes. Saved files persist.
- Guest accounts and permissions are compatibility features, not a security boundary for untrusted software.

[Compatibility](docs/COMPATIBILITY.md) · [Known limitations](docs/KNOWN_LIMITATIONS.md) · [Security](SECURITY.md)

## Troubleshooting and Contributing

Use [Troubleshooting](docs/TROUBLESHOOTING.md) before reinstalling an environment. **App Manager → Repair Center** offers diagnostics and package repair. **Settings → Advanced → Export Open Desktop Report** collects session information; inspect logs for personal data before sharing.

[Report an issue](https://github.com/mxhm11cr/LinuxRunner/issues/new/choose) with your device, OS, version/build, distribution, desktop, graphics/backend status and reproducible steps. Contributions and scoped compatibility reports are welcome: [Contributing](CONTRIBUTING.md).

## Build from Source

Most users install the IPA. Developers should follow [Building](docs/BUILDING.md), including the additional pinned graphics dependencies for the Metal-enabled variant. This release is **1.1.3 (915)** with bundle identifier `dev.linuxrunner.app`; `scripts/gpu/build-ios-venus.sh` builds the experimental Vulkan pieces.

## License and Acknowledgments

Maintained by **Leminos ([mxhm11cr](https://github.com/mxhm11cr))**. LinuxRunner derives from [iSH](https://github.com/ish-app/ish), by Theodore Dubois and contributors, through [ios-linuxkit](https://github.com/rcarmo/ios-linuxkit), by Rui Carmo and contributors.

The combined application is GPL-3.0-covered. Preserve upstream contribution-specific terms, attribution and the App Store terms in [LICENSE.md](LICENSE.md) and [LICENSE.IOS](LICENSE.IOS). Graphics, terminals, fonts, Linux distributions, desktops and applications retain their own licenses and authorship. In particular, Metal integration uses Mesa/virgl, virglrenderer, libepoxy and ANGLE, and the experimental Vulkan path uses Mesa's KosmicKrisp and Venus. [Third-party notices](THIRD_PARTY_NOTICES.md)
