[English](README.md) · 繁體中文

<p align="center">
  <img src="assets/branding/linuxrunner-icon.svg" alt="LinuxRunner" width="144">
</p>
<h1 align="center">LinuxRunner</h1>
<h2 align="center">你的 iPhone，就是一台真正的 Linux 電腦。</h2>
<p align="center">在 iPhone 上執行 ARM64 Linux 應用程式、完整桌面環境，並將工作空間延伸到外接螢幕。</p>
<p align="center">
  <img src="assets/branding/version-badge.svg" alt="Version 1.1.3 · Build 915">
  <img src="assets/branding/platform-badge.svg" alt="iOS and iPadOS">
  <a href="LICENSE.md"><img src="assets/branding/license-badge.svg" alt="GPL-3.0-covered application"></a>
</p>
<p align="center">
  <a href="https://github.com/mxhm11cr/LinuxRunner/releases">下載</a> ·
  <a href="#開始使用">開始使用</a> ·
  <a href="docs/releases/v1.1.3.md">1.1.3 版更新內容</a> ·
  <a href="#自架服務與模式">自架服務</a> ·
  <a href="docs/TROUBLESHOOTING.md">疑難排解</a>
</p>

LinuxRunner 透過自訂指令直譯器、可選的 JIT 引擎與 Linux 相容層，將 ARM64 Linux 使用者空間帶到 iPhone 和 iPad。你可以執行 Linux 應用程式、探索桌面環境，並將工作空間顯示於外接螢幕。

**支援繁體中文介面。** 可在 iOS 設定中將 LinuxRunner 的語言設為「繁體中文」，或讓 App 跟隨系統語言。

**不需要越獄，JIT 也是選用功能。** LinuxRunner 執行的是 Linux 使用者空間程式，不會啟動 Linux 核心，也不是完整系統虛擬機器。

**比 UTM 快 10–15 倍，並可在較新的 iPhone 上使用。**

[![LinuxRunner 中執行 Hyprland 桌面與 Metal GPU 加速](assets/screenshots/desktop/hyprland-metal.jpg)](assets/screenshots/desktop/hyprland-metal.jpg)

**Hyprland · 實驗性功能** — 使用 Metal GPU 加速。至少需要 8 GB RAM 與 Arch Linux ARM。

[![LinuxRunner 中執行 Zorin Desktop 的 Zorin OS](assets/screenshots/v1.1.2/zorin-desktop.jpg)](assets/screenshots/v1.1.2/zorin-desktop.jpg)

**Zorin OS · Zorin Desktop · 新功能** — 在 GPU 上執行 Zorin OS 原生桌面，包含 Zorin 選單、工作列與佈景主題。

## 執行畫面

<table>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/home-iphone.jpg"><img src="assets/screenshots/v1.1.2/home-iphone.jpg" alt="iPhone 上的 LinuxRunner 首頁" width="260"></a><br><sub><b>首頁</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/modes-iphone.jpg"><img src="assets/screenshots/v1.1.2/modes-iphone.jpg" alt="iPhone 上設定中的 LinuxRunner 模式" width="260"></a><br><sub><b>LinuxRunner 模式</b> · 新功能</sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/distributions-iphone.jpg"><img src="assets/screenshots/v1.1.2/distributions-iphone.jpg" alt="Pop!_OS、Zorin OS、Void Linux 與 Kali 發行版" width="260"></a><br><sub><b>Linux 發行版</b> · Pop!_OS、Zorin OS、Void</sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/cpu-memory-iphone.jpg"><img src="assets/screenshots/v1.1.2/cpu-memory-iphone.jpg" alt="iPhone 上的 CPU 與記憶體設定" width="260"></a><br><sub><b>CPU 與記憶體</b></sub></td>
</tr>
</table>

### Linux 桌面

<table>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/ubuntu-gnome.jpg"><img src="assets/screenshots/v1.1.2/ubuntu-gnome.jpg" alt="LinuxRunner 中的 Ubuntu GNOME" width="100%"></a><br><sub><b>Ubuntu · GNOME</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/pop-xfce.jpg"><img src="assets/screenshots/v1.1.2/pop-xfce.jpg" alt="LinuxRunner 中的 Pop!_OS 與 Xfce" width="100%"></a><br><sub><b>Pop!_OS · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-mate.jpg"><img src="assets/screenshots/v1.1.2/debian-mate.jpg" alt="Debian 上的 MATE 桌面" width="100%"></a><br><sub><b>Debian · MATE</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-xfce.jpg"><img src="assets/screenshots/v1.1.2/debian-xfce.jpg" alt="Debian 上的 Xfce 桌面" width="100%"></a><br><sub><b>Debian · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/debian-budgie.jpg"><img src="assets/screenshots/v1.1.2/debian-budgie.jpg" alt="Debian 上的 Budgie 桌面" width="100%"></a><br><sub><b>Debian · Budgie</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.2/void-xfce.jpg"><img src="assets/screenshots/v1.1.2/void-xfce.jpg" alt="Void Linux 與 Xfce" width="100%"></a><br><sub><b>Void Linux · Xfce</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/fedora-kde-plasma.png"><img src="assets/screenshots/v1.1.1/fedora-kde-plasma.png" alt="LinuxRunner 中 Fedora KDE Plasma 應用程式啟動器" width="100%"></a><br><sub><b>Fedora · KDE Plasma</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/linuxrunner-dolphin.png"><img src="assets/screenshots/linuxrunner-dolphin.png" alt="Debian 上的 KDE Plasma 與 Dolphin" width="100%"></a><br><sub><b>Debian · KDE Plasma</b></sub></td>
</tr>
<tr>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/kali-xfce-iphone.jpg"><img src="assets/screenshots/v1.1.1/kali-xfce-iphone.jpg" alt="iPhone 上 LinuxRunner 執行 Kali Linux Xfce" width="100%"></a><br><sub><b>Kali Linux · Xfce</b></sub></td>
<td align="center" width="50%"><a href="assets/screenshots/v1.1.1/steamos-plasma.png"><img src="assets/screenshots/v1.1.1/steamos-plasma.png" alt="LinuxRunner 中實驗性的 SteamOS ARM64 Plasma 桌面與 Konsole" width="100%"></a><br><sub><b>SteamOS ARM64 · Plasma · 實驗性</b><br>非 Valve 官方 SteamOS 支援。</sub></td>
</tr>
</table>

## LinuxRunner 模式

在 **設定 → 一般 → LinuxRunner 模式**中，可啟用 Linux 的各種使用方式，也能自架伺服器或使用 **伺服器模式（24/7）**。每種模式都需自行安裝並啟動，預設不會開啟。[完整指南：自架服務與模式](#自架服務與模式)

| 模式 | 功能 |
| --- | --- |
| **Agent Mode** | 在 Linux 終端機使用 Claude Code、Codex CLI 與 OpenCode，並提供 Node.js、git 和 Python。各代理程式都以你自己的帳號登入。 |
| **RDP Mode** | 從 PC 或 Mac 使用遠端桌面用戶端連線至 iPhone 上的桌面。 |
| **SSH Mode** | 在連接埠 2222 提供 SSH 伺服器，可供終端機、VS Code Remote-SSH 與檔案傳輸使用。 |
| **Liftoff** | 建立網頁應用程式並在 Safari 預覽，或透過 QR Code 在 Wi-Fi 網路分享。 |
| **Pocket Cloud** | 把 iPhone 當作 Wi-Fi 檔案伺服器，可從 Finder、「檔案」、Windows 或瀏覽器連線。 |
| **Tailscale** | 無需 VPN 設定檔，即可從任何地方私密連線至你的模式與伺服器。 |
| **Arcadia** | 搭配 RetroArch 的復古遊戲空間；不包含任何遊戲。 |
| **自架服務** | Jellyfin、Plex、Audiobookshelf、Code Server、File Browser、Syncthing 與全新 Pi-hole，並支援 **伺服器模式（24/7）**。 |

## 你的 iPhone，就是你的桌面

[![LinuxRunner 透過 ONLYOFFICE 在外接螢幕顯示桌面，並以 iPhone 觸控板控制](assets/screenshots/desktop/dex-external-display.jpg)](assets/screenshots/desktop/dex-external-display.jpg)

**DeX 模式**可將 Linux 桌面顯示在相容的外接螢幕上。你可以使用鍵盤和滑鼠，也可以把 iPhone 當成觸控板。這是 LinuxRunner 自己的桌面整合與 ARM64 執行環境，與 Android 或 Samsung DeX 無關。

1. 使用裝置支援的轉接器或連接線，將相容顯示器接上裝置。若使用 AirPlay，請在 **iOS 控制中心 → 螢幕鏡像輸出**中選取相容的接收裝置。
2. 開啟 **設定 → 裝置 → 外接桌面輸出**。
3. 選擇 **首頁 → 開啟桌面**（或 **繼續桌面**）。
4. 在檢視器中開啟 **桌面 → 將 iPhone 作為觸控板**。分離的外接畫面與桌面影格準備就緒後，控制功能才會啟用。
5. 滑動可移動游標，點一下可按一下，按住並滑動可拖曳。雙指可捲動，或點兩下執行右鍵。鍵盤按鈕會開啟輸入控制；iOS 也會轉送相容硬體鍵盤的輸入。

使用 **桌面 → 桌面設定… → 顯示器**調整縮放，或開啟 **解析度與檢視器偏好設定**。來賓系統的解析度會在下次啟動桌面時套用；檢視器縮放則會立即生效。預設桌面尺寸為 960 × 540。

AirPlay 接收器的行為各有不同。一般螢幕鏡像會讓兩邊顯示相同畫面，無法讓手機成為獨立的控制畫面。LinuxRunner 只會輸出一個 Linux 桌面，不會建立多個延伸桌面。不支援僅相容 Miracast 的接收器。[顯示與輸入指南](docs/NETWORKING_AND_DISPLAYS.md)

## 1.1.3 版功能

| 功能 | 說明 |
| --- | --- |
| **Blender GPU 加速** | Blender 檢視區透過 LinuxRunner 的 Mesa/Metal 橋接使用 Apple GPU；在 iPhone 16 Pro 實測約 **20 FPS**（[詳情](#blender-gpu-加速)）。 |
| **Vulkan 與 OpenGL 4.6 · 實驗性** | Linux 應用程式可透過 KosmicKrisp 上的 Mesa Venus 驅動程式，或 Mesa Vulkan-on-Metal 驅動程式使用 Vulkan 1.4；也可透過 Zink 使用 OpenGL 4.6，支援 Arch、Manjaro、Fedora、openSUSE 與 NixOS。 |
| **自架服務** | Jellyfin、Plex、Audiobookshelf、Code Server、File Browser、Syncthing 與全新 Pi-hole，皆可一鍵安裝並啟動。 |
| **伺服器模式（24/7）** | 讓 iPhone 持續提供服務：保持螢幕喚醒、Linux 在背景執行、重新開啟後重啟服務，並提供防烙印螢幕保護程式。 |
| **模式** | Agent Mode（Claude Code、Codex、OpenCode）、RDP、SSH、Liftoff、Pocket Cloud（SMB/WebDAV NAS）、Tailscale 與 Arcadia。 |
| **Linux 桌面** | LinuxRunner Desktop、Xfce、LXQt、MATE、Cinnamon、Budgie、GNOME、COSMIC、i3、Enlightenment、Wayfire、Hyprland 與 KDE Plasma（實際可用項目依發行版而異）。 |
| **選用 ARM64 JIT** | iOS 允許時可進行原生轉譯。新增 **內建 JIT**，可在 App 內啟用（iOS 27 支援裝置配對），並修正自我修改程式碼；直譯器仍可使用。 |
| **新 Linux 發行版 · 實驗性** | **NixOS 26.05、Manjaro ARM、openSUSE Tumbleweed 與 Gentoo**加入 Debian、Arch Linux ARM、Fedora、Ubuntu、Pop!_OS、Zorin OS、Void、Kali、Alpine 與 SteamOS ARM64。 |

## 支援的裝置與需求

LinuxRunner 支援 ARM64 iPhone 與 iPad 的版面、觸控輸入、硬體鍵盤及相容指標裝置。**維護者已在實體 iPad 上測試。** 較大的視窗可為終端機與 Linux 應用程式提供更多空間，並支援檢視器尺寸、旋轉與鍵盤快速鍵。

| | 最低建議 | 建議規格 |
| --- | --- | --- |
| 裝置 | iPhone 6s 或更新機型，或相容的 iPad/裝置 | iPhone 12 Pro 或更新機型，或記憶體較大的相容裝置 |
| RAM | 至少 2 GB | 至少 6 GB |
| 作業系統 | iOS/iPadOS 15.0 部署目標；請參閱下方說明 | iOS/iPadOS 26 或更新版本，建議使用近期實測版本 |
| 可用儲存空間 | 基本使用約 3–4 GB | 桌面與大型應用程式至少 10 GB |

**iOS 15 是預期相容目標，並非已全面驗證的支援版本。** 開發和裝置測試主要使用更新許多的系統。較舊版本可能有限制或無法啟動；先前回報的 iPhone 11/iOS 17 黑畫面問題仍未解決。這些是工作負載建議，並非每一款機型都通過認證。大型安裝可能需要遠超過 10 GB 的空間。

**Hyprland 至少需要 8 GB RAM。** 目前仍屬實驗性功能，持續進行最佳化；建議使用 Metal。[相容性詳情](docs/COMPATIBILITY.md)

## 支援的 Linux 發行版

| 發行版 | 套件管理工具 | 桌面環境 | 狀態 |
| --- | --- | --- | --- |
| **Debian GNU/Linux 13 ARM64** | <code>apt</code>、<code>dpkg</code> | LinuxRunner Desktop、Xfce、MATE、Cinnamon、Budgie、LXQt；KDE Plasma 與 Wayfire 為實驗性 | 建議使用，應用程式支援最廣 |
| **Ubuntu 24.04 ARM64** | <code>apt</code>、<code>dpkg</code> | Ubuntu GNOME、Xfce、MATE、Cinnamon、Budgie、i3 | Ubuntu 基底 |
| **Zorin OS 18** | <code>apt</code>、<code>dpkg</code> | Zorin Desktop（預設）、Xfce | Ubuntu 基底，使用 Zorin OS 軟體庫、佈景主題與桌布 |
| **Pop!_OS 24.04** | <code>apt</code>、<code>dpkg</code> | Xfce（預設）；COSMIC 為實驗性 | Ubuntu 基底，包含 System76 的軟體庫與外觀 |
| **Void Linux** | <code>xbps</code> | Xfce | 獨立且輕量的 rolling release |
| **Arch Linux ARM** | <code>pacman</code> | LinuxRunner Desktop、LXQt、Enlightenment、KDE Plasma、Wayfire；Hyprland 為實驗性 | 建議用於較新套件；支援 Vulkan/Zink |
| **Fedora Linux 44 ARM64** | <code>dnf</code>、<code>rpm</code> | 輕量 GTK/X11 桌面、KDE Plasma | 官方使用者空間映像；支援 Vulkan/Zink。音訊尚未完成驗證 |
| **Kali Linux 2026.3 ARM64** | <code>apt</code>、<code>dpkg</code> | Xfce，可選安裝標準工具集 | 官方根檔案系統；大型工具集安裝較久 |
| **Alpine Linux 3.24 ARM64** | <code>apk</code> | 有限 | 精簡的終端機環境 |
| **NixOS 26.05 · 新功能 · 實驗性** | <code>nix</code> | Xfce | 真正的 NixOS 與 Nix 套件管理工具；支援 Vulkan/Zink |
| **Manjaro ARM · 新功能 · 實驗性** | <code>pacman</code> | Arch 桌面環境 | Manjaro 軟體庫；支援 Vulkan/Zink |
| **openSUSE Tumbleweed · 新功能 · 實驗性** | <code>zypper</code> | Xfce | openSUSE rolling release；支援 Vulkan/Zink |
| **Gentoo · 新功能 · 實驗性** | <code>emerge</code> | 終端機 | 預先建置的二進位套件 |
| **SteamOS ARM64 · 實驗性** | <code>pacman</code>（僅供檢視） | Plasma X11 | 由 Valve 復原映像安裝，詳情見下文 |

**Fedora KDE Plasma** 已在維護者的 iPhone 上執行。受管理的 Plasma 工作階段可使用虛擬 GPU 合成；應用程式會自行選擇繪圖路徑，滑鼠停在 Plasma 選單上時仍可能很慢。

**Kali Linux** 適用於一般開發、診斷與經授權的安全研究。由於沒有 Linux 核心或 systemd，因此不支援 Wi-Fi 監聽模式、USB 無線網路介面卡、原始封包擷取與核心模組。

**SteamOS ARM64** 是實驗性環境，不代表官方支援 SteamOS。前往 **發行版 → SteamOS ARM64 → 安裝**會下載 Valve 的 SteamFrame 復原映像檔（4.07 GB）、驗證並安裝 ARM64 系統。安裝期間需要約 19.4 GB 可用空間，完成後約佔 8.9 GB。不支援 Steam 用戶端、gamescope、Vulkan 或 Windows 遊戲。[SteamOS 詳情](docs/STEAMOS.md)

## 安裝

1. 從 [GitHub Releases](https://github.com/mxhm11cr/LinuxRunner/releases) 下載 LinuxRunner IPA。
2. 使用你選擇且相容的 IPA 側載工具安裝，例如 Sideloadly 或 AltStore Classic。
3. 在 iPhone 或 iPad 上開啟 LinuxRunner。
4. 開啟 **發行版**，選擇要在 App 內安裝的 Linux 發行版。

IPA 必須依所使用的安裝方式進行簽署或佈建。工具相容性、帳號要求與簽署更新期限各不相同。**安裝或使用 LinuxRunner 不需要 JIT。** 更新前請備份重要檔案，並保留原有 App 身分與儲存空間設定。[簽署與下載驗證](docs/INSTALLATION.md)

<a id="開始使用"></a>
## 開始使用

安裝 IPA 只會安裝 App。**在 LinuxRunner 裡安裝 Linux 發行版是另一個步驟。**

1. 開啟 **發行版**，找到 **新增發行版**。
2. 點選所需發行版旁的 **安裝**。桌面用途可選 Debian 或 Arch；Alpine 則是精簡的終端機環境。
3. 檢視儲存空間與下載資訊，再點選發行版的安裝按鈕。
4. 設定根檔案系統時，請讓 App 保持開啟。若出現 **重新啟動 LinuxRunner** 提示，請依指示操作；重新開啟後設定會繼續。
5. 在 **你的帳號**中建立或選擇一般 Linux 使用者。若要安裝套件，請啟用 **管理員（可使用 sudo）**。
6. 畫面提供 **桌面元件**時可一併安裝，或選擇 **稍後**只使用終端機。桌面是選用功能。
7. 在首頁選擇 **終端機**或 **開啟桌面**。**繼續桌面**可重新連線至現有工作階段。
8. 你也可以在設定中選擇其他桌面、啟用 Metal，或設定外接螢幕。只有想嘗試 JIT 時才需設定 JIT。

在終端機執行 <code>cat /etc/os-release</code> 和 <code>uname -m</code>。可透過 **應用程式管理員**或發行版的套件管理工具安裝 Linux 應用程式。套件可用不代表一定相容。

[完整安裝流程、帳號選項與套件指令](docs/GETTING_STARTED.md)

## CPU 與記憶體

開啟 **首頁 → CPU 與記憶體**（也可從 **設定 → 圖形與效能**進入），設定 Linux 可使用多少 iPhone 或 iPad 資源。

| 設定 | 選項 | 說明 |
| --- | --- | --- |
| **CPU 核心數** | 自動（4 核心）或 1 至裝置可用核心數 | Linux 程式會啟動相同數量的工作執行緒，每個執行緒各使用一個核心。增加核心數可加快編譯、算圖與瀏覽器工作；大多數情況使用「自動」即可。 |
| **Linux 記憶體** | 自動，或 1 GB 至裝置上限 | Linux 程式可見的記憶體。Java、瀏覽器和遊戲會依此設定記憶體堆積區。 |

記憶體上限會保留空間給 iOS 與 LinuxRunner 本身：

| 裝置記憶體 | Linux 記憶體上限 |
| --- | --- |
| 4 GB | 2 GB |
| 6 GB | 3 GB |
| 8 GB | 4 GB |
| 12 GB 以上 | 8 GB |

變更會在下次啟動 LinuxRunner 時套用：請從多工畫面完全關閉 App，再重新開啟。若 Linux 應用程式記憶體不足，請調高 **Linux 記憶體**；若 iOS 在背景關閉 LinuxRunner，請調低設定。**首頁 → 工作管理員**可檢視 Linux 行程的 CPU 與記憶體用量。

## 選擇桌面環境

開啟 **設定 → 桌面環境**。點選所需桌面的 **安裝…**，等待安裝完成，再從 **開啟桌面時使用**下方的 **桌面**選單選取。切換桌面前，請先儲存工作並停止執行中的桌面。回到首頁後選擇 **開啟桌面**。

| 桌面 | 可用發行版與狀態 |
| --- | --- |
| **LinuxRunner Desktop** | 輕量的 Openbox 預設桌面與備援環境，含面板與檔案管理員。 |
| **Xfce** | Debian、Ubuntu、Pop!_OS、Zorin OS、Void 與 Kali（Kali 原生桌面）。 |
| **Zorin Desktop** | Zorin OS 原生 GNOME 桌面，含 Zorin 選單、工作列與佈景主題；需要較多記憶體。 |
| **MATE、Cinnamon、Budgie** | Debian 與 Ubuntu，可由各發行版套件安裝。 |
| **COSMIC** | **實驗性，僅支援 Pop!_OS。** 桌面與應用程式可使用 GPU；目前尚未顯示面板與 Dock。 |
| **LXQt** | X11 桌面，包含 LXQt 面板、PCManFM-Qt、QTerminal 與 Openbox；建議使用 Debian 或 Arch。 |
| **Enlightenment** | Arch 可用。Debian 版目前啟動會停留在啟動畫面，因此已停用。 |
| **Wayfire** | Debian/Arch 上的實驗性 Wayland 合成器；Arch 可使用 GPU 整合。 |
| **Hyprland** | **實驗性，僅支援 Arch，至少需要 8 GB RAM。建議使用 Metal。** |
| **KDE Plasma** | Debian、Arch 與 Fedora 上的實驗性版本，含 Dolphin 與 Konsole。 |

Hyprland 仍在最佳化中。首次啟動偶爾會顯示錯誤；若出現 **重試**，請點選重試。此已知啟動問題預計改善。若問題持續，請改用 LinuxRunner Desktop 或 LXQt。[桌面控制與復原](docs/DESKTOP_CONTROLS.md)

## 真正的 GPU 加速，由 Metal 驅動

相容的 Linux 圖形工作負載可使用以下路徑：

**Linux 圖形 API → 來賓 Mesa/virgl → virglrenderer → ANGLE → Apple Metal**

支援的 Linux 應用程式與合成器因此可使用 Apple GPU。這與僅以 Metal 呈現檢視器畫面不同，也不會加速所有應用程式或圖形 API。

**檢視繪圖器：**開啟 **設定 → 圖形 → Linux GPU**，檢視目前使用的繪圖器。**設定 → 圖形 → 應用程式**可選擇 OpenGL 應用程式的繪圖方式：建議使用 **GPU（Metal）**；支援時也可選擇 **Vulkan（Zink）**；疑難排解時可改用 **軟體（Mesa）**。**自動**會在 Linux 啟動時啟用虛擬 GPU；若啟動失敗，LinuxRunner 會改用軟體繪圖並說明原因。變更設定後，請完全關閉再重新開啟 LinuxRunner。仍可選擇 **軟體繪圖**以確保相容性，但處理高負載圖形工作時可能明顯較慢。

<p align="center"><a href="assets/screenshots/applications/freecad-metal-iphone.jpg"><img src="assets/screenshots/applications/freecad-metal-iphone.jpg" alt="iPhone 上 LinuxRunner 使用 Metal GPU 執行 FreeCAD" width="280"></a></p>

**FreeCAD** — 擷取畫面時已選取 Metal GPU。

**實機 iPhone 結果：**維護者回報，在執行 Hyprland 的 **iPhone 16 Pro、iOS 27.2** 上，軟體繪圖約 **10 FPS**，Metal 約 **55–60 FPS**。這是回報的觀察數據，並非受控基準測試；未提供計數器/方法與測試時間。Hyprland 與 FreeCAD 畫面也使用 GPU 加速。維護者表示其他桌面可達更高速度；實際結果會依工作負載與顯示路徑而異。[效能詳情](docs/PERFORMANCE.md)

<a id="blender-gpu-加速"></a>
## Blender GPU 加速

Blender 4 和 5 可在 Apple GPU 上繪製檢視區。LinuxRunner 的 Mesa/Metal 橋接會將 Blender 的 OpenGL 繪圖送至 Metal，並在多次繪圖之間將材質與算繪目標保留在 GPU。此版本新增幾何著色器線條、整數外框材質、大型 uniform 區塊、實例化、程式點大小、精確 GPU 材質複製與共用內容，因此測試場景的每次繪圖都會在 Metal 上執行。

**iPhone 16 Pro（iOS 27.2）實測：**使用 GPU（Metal）執行 Blender 約 20 FPS。畫面速率會因場景、檢視區大小與裝置而異。

使用 **設定 → 圖形 → 應用程式 → GPU（Metal）**（預設值），並選用 Debian 或 Arch。

**我們還會繼續改善。** Blender 效能仍在積極開發中：後續版本將持續把更多工作移至 GPU，並加速 JIT，讓檢視區更流暢、提高畫面速率。

## Vulkan 與 OpenGL 4.6 · 實驗性功能

LinuxRunner 可為 Linux 應用程式提供 **Vulkan 1.4**：發行版內的 Mesa **Venus** 驅動程式會透過 LinuxRunner 虛擬 GPU，將 Vulkan 指令送至 App 內建的 **KosmicKrisp**（Mesa 的 Metal Vulkan 驅動程式）。此外，Mesa **Zink** 驅動程式可在 Vulkan 上執行 OpenGL 應用程式，提供 **OpenGL 4.6**。

**Linux Vulkan → Mesa Venus → virtio-gpu → virglrenderer（Venus）→ KosmicKrisp → Apple Metal**

1. 開啟支援的發行版：**Arch Linux ARM、Manjaro、Fedora、openSUSE 或 NixOS**。
2. 開啟 **設定 → 圖形 → Vulkan**，啟用並重新啟動 LinuxRunner。若 Vulkan 已啟動，資訊卡會顯示 **啟用中**。
3. 選用：**設定 → 圖形 → 應用程式 → Vulkan（Zink）**可讓 OpenGL 應用程式使用 Vulkan。LinuxRunner 會在首次使用時安裝該發行版的 Vulkan 驅動程式。

需求：**Metal 4**（A14 或更新晶片，以及 iOS 26）。若 Vulkan 無法啟動，OpenGL 仍會透過 Metal 橋接正常運作，資訊卡也會說明原因。其他發行版（包括 Mesa 尚未支援 Zink 的 Debian 13）會保留 Metal 路徑；資訊卡會說明限制，而不會顯示切換選項。此功能已在開發用 Mac 測試，iPhone 測試結果仍在蒐集。

<a id="自架服務與模式"></a>
## 自架服務與模式

**設定 → 模式**可將 LinuxRunner 變成口袋伺服器，並提供多種即用工作流程。所有模式都採選擇性啟用：只有你點選後才會安裝或啟動。

### 運作方式

- **使用上游原版軟體。** 每種模式都會在目前 Linux 環境中安裝專案原版建置（官方 ARM64 版本或發行版套件），不是模擬畫面，也沒有雲端中繼服務。
- **以你的 Linux 使用者身分執行。** 服務會以你的 Linux 帳號啟動（Pi-hole 為了使用 DNS 連接埠會以 root 執行），資料會儲存在家目錄，例如 <code>~/.local/share/audiobookshelf</code>。媒體與檔案會儲存在一般資料夾（<code>~/Media</code>、<code>~/Audiobooks</code>、<code>~/Sync</code>、<code>~/Projects</code>），可從 **檔案 → LinuxRunner**存取，或將模式設為使用掛載在 <code>/mnt/…</code> 的外接磁碟。
- **透過 Wi-Fi 連線。** 每張資訊卡會顯示兩個位址：此 iPhone 上使用的 <code>http://localhost:連接埠</code>，以及同一網路其他裝置使用的 <code>http://&lt;iPhone Wi-Fi 位址&gt;:連接埠</code>，並提供 QR Code。產生的密碼會顯示在資訊卡上，直到你解除安裝為止。
- **從任何地方私密連線。** 安裝 **Tailscale** 後，其他 Tailscale 裝置就能端對端加密連線至所有執行中的模式，iPhone 不需要 VPN 設定檔。
- **即時狀態。** 檢視執行中、已停止或錯誤狀態、CPU 使用量與記錄（位於「桌面報告」）。**停止**、**重新啟動**與**解除安裝**都會保留資料；解除安裝只會移除伺服器程式。
- **背景執行。** iOS 會暫停未顯示於畫面的 App。請開啟 **設定 → 一般 → 在背景保持 Linux 執行**（使用粗略定位工作階段，之後不會保留位置資料；iOS 會顯示狀態指示），或使用下方的 **伺服器模式**。

### 自架服務

| 服務 | 連接埠 | 功能 |
| --- | --- | --- |
| **Jellyfin** | 8096 | 將 <code>~/Media</code> 中的電影、影集與音樂串流至 Jellyfin App 和瀏覽器。轉碼由 CPU 執行，因此直接播放效果最佳。適用於 Debian/Ubuntu 系列。 |
| **Plex Media Server** | 32400 | Plex 官方 ARMv8 伺服器（需要免費 Plex 帳號）；先從此 iPhone 認領一次，之後 Plex App 就能在 Wi-Fi 網路找到伺服器。 |
| **Audiobookshelf** | 13378 | 有播放進度同步的有聲書與 Podcast，Audiobookshelf iPhone/Android App 可連線使用。現在約 30 秒即可啟動（安裝時會下載 FFmpeg，僅需一次）。 |
| **Code Server** | 8090 | 在此 iPhone 或電腦的 Safari 中使用 VS Code，開啟 <code>~/Projects</code>；需要密碼。擴充功能來自 Open VSX。 |
| **File Browser** | 8082 | 在任何瀏覽器上上傳、下載、編輯與分享 Linux 檔案；管理員密碼會顯示在資訊卡上。 |
| **Syncthing** | 8384 | 將 <code>~/Sync</code>（或任意資料夾）與電腦同步；網頁介面使用自動產生的密碼保護。 |
| **Pi-hole · 新功能** | 8053（網頁）、53（DNS） | 使用 Pi-hole 官方版本與 Steven Black hosts 清單（約 80,000 個網域），封鎖整個網路中的廣告與追蹤器。將裝置的 DNS 指向 iPhone 的 Wi-Fi 位址即可。DHCP 維持關閉，由路由器繼續分配位址。資訊卡會顯示 iOS 是否允許 LinuxRunner 透過連接埠 53 接收其他裝置的連線；即使無法使用 DNS，網頁介面仍可使用。 |

### 模式

| 模式 | 功能 |
| --- | --- |
| **Agent Mode** | 安裝 Node.js、git、ripgrep 與 Python，再安裝 **Claude Code、Codex CLI 與 OpenCode**。開啟 Agent 終端機後會在 <code>~/Projects</code> 中啟動；各工具分別使用你自己的帳號登入（LinuxRunner 不會取得你的金鑰）。 |
| **RDP Mode** | 透過連接埠 3389，將目前開啟的桌面分享給 Windows、Mac/iPad/Android 上的 Windows App 或 Remmina 等遠端桌面用戶端，並使用每個工作階段各自的密碼。 |
| **SSH Mode** | 透過連接埠 2222 提供 OpenSSH，可用於終端機、VS Code Remote-SSH、scp、rsync 與 SFTP；使用 Linux 使用者密碼登入（禁止 root 登入）。 |
| **Liftoff** | 提供 Python、Node.js 與 git；透過 QR Code 在連接埠 8080 提供 <code>~/Sites</code>。任何監聽 <code>0.0.0.0</code> 的開發伺服器也能透過相同方式連線。 |
| **Pocket Cloud** | 將 iPhone 變成 Wi-Fi NAS：透過連接埠 8081 提供 SMB（Finder、Windows 檔案總管、「檔案」App）與 WebDAV，並使用固定的使用者名稱與密碼。 |
| **Tailscale** | 以使用者空間模式將 iPhone 加入你的 tailnet，讓所有執行中的模式都能從任何地方連線。 |
| **Arcadia** | 提供 RetroArch 與經典主機核心；可用藍牙控制器或鍵盤在桌面上遊玩（請自行準備合法取得的遊戲）。 |

### 伺服器模式（24/7）

自架服務清單頂端的 **伺服器模式**會將持續接上電源的 iPhone 設定為家庭伺服器：

- **保持運作：** LinuxRunner 開啟時保持螢幕喚醒（iOS 不會暫停正在畫面上執行的 App），並啟用「在背景保持 Linux 執行」，供你離開 App 後使用。
- **自動恢復：** LinuxRunner 重新開啟後，先前正在執行的服務會在 Linux 啟動後依序自動恢復。
- **防烙印：** 螢幕閒置 1、2、5 或 10 分鐘後，會以最低亮度顯示黑色螢幕保護程式，內容包括低亮度時鐘、執行中的服務、Wi-Fi 位址、電池與溫度；畫面每 20 秒移動一次，避免 OLED 螢幕的固定像素持續亮著。點一下即可返回。
- **裝置狀態：** 顯示電池電量、充電狀態與溫度；拔除充電器時會發出提醒。

讓手機長時間插電的小技巧：開啟 **iOS 設定 → 電池 → 充電 → 80% 上限**（或最佳化電池充電）、保持低溫並盡量取下保護殼、優先使用 Wi-Fi，並透過 **引導使用模式**讓 LinuxRunner 保持在畫面上。

## 想用時再啟用 JIT；不使用時由直譯器執行

**使用 LinuxRunner 不需要 JIT。** ARM64 直譯器是預設執行方式，不啟用 JIT 也能使用。當 iOS 允許時，可選擇 JIT 將來賓程式碼轉譯為原生 ARM64 指令；遇到不支援的指令時會回退至直譯器，因此程式在兩種模式下的行為相同。

### 1.1.3 新功能：內建 JIT

現在 LinuxRunner 可**直接在 App 中啟用 JIT，不必開啟其他 App**。App 內的小型輔助程式會執行 StikDebug 過去負責的工作：透過 LocalDevVPN 與 iOS 開發者服務通訊、掛載 Apple Developer Disk Image 並連線至 LinuxRunner；LinuxRunner 接著會確認 JIT 確實可用後才回報啟用狀態。

開啟 **設定 → JIT**（位於「圖形與效能」下方），依照 **內建 JIT** 資訊卡操作：

1. **與這支 iPhone 配對一次。**
   - **iOS 27 及更新版本：不需要電腦。** 點選 **在此裝置上配對**，再開啟 **iOS 設定 → 隱私權與安全性 → 開發者模式**，點選 **配對裝置**，選擇 **LinuxRunner** 並輸入 LinuxRunner 顯示的配對碼。配對資訊會自動儲存。
   - **較舊的 iOS 版本：**使用電腦建立一次配對檔（jitterbugpair 或 iloader），或從 SideStore 匯出，然後點選 **匯入配對檔**。
   - 配對資料會儲存在你的裝置上。
2. 從 App Store 安裝 **LocalDevVPN**，並在 Wi-Fi 上連線。iOS 開發者服務會透過 LocalDevVPN 存取，不會有資料離開 iPhone。
3. 若 iOS 顯示提示，請在 **iOS 設定 → 隱私權與安全性**中開啟 **開發者模式**。
4. 點選 **檢查設定**，再點選 **啟用 JIT**。首次檢查會下載 Apple Developer Disk Image（約 20 MB）。完成後資訊卡會顯示 **JIT 已啟用**。
5. 可選擇開啟 **啟動時啟用**：每次開啟 LinuxRunner 時，只要 LocalDevVPN 已連線就會啟用 JIT。

需求：iOS 17.4 或更新版本的 iPhone/iPad；簽署 IPA 時必須保留 App 延伸功能（JIT 輔助程式屬於其中之一）。內建 JIT 無法在 LiveContainer 中使用；請改用 StikDebug。

### 或改用 StikDebug

StikDebug 仍可照常使用：安裝 StikDebug、匯入配對檔、連線 LocalDevVPN，再前往 **設定 → JIT**點選 **使用 StikDebug 啟用**（或 **改用 StikDebug**）。iOS 26 及更新版本的裝置上，StikDebug 使用 universal.js 指令碼；系統詢問時請允許執行。

### 啟用 JIT 之後

只有啟用 JIT 時需要 Wi-Fi 與 LocalDevVPN；JIT 啟用後會持續生效，直到 LinuxRunner 關閉。**設定 → JIT**頁面會顯示 **JIT 狀態**、執行中的後端與已轉譯區塊數，並可選擇 **直譯器**、**自動**或 **JIT**。若 iOS 不允許使用 JIT，LinuxRunner 會繼續透過直譯器運作。JIT 最適合長時間運算工作；轉譯額外負擔可能讓短程式變慢。[執行方式詳情](docs/engine/IOS_JIT.md)

## 更完善的 ARM64 執行環境

1.1.3 版修正 JIT 處理自我修改程式碼（JavaScript 引擎、Java、LuaJIT）的問題、支援更多原生轉譯指令（exclusive load/store、memset 的 DC ZVA、浮點轉換），並以符合 Linux 的方式回報網路與能力查詢。先前版本改善 NEON 比較/成對運算、exclusive-store 處理與髒頁篩選、加入 ARMv8 AES 與 SHA 指令的 JIT 轉譯、回報已驗證的 PMULL/SHA1/SHA2/CRC32 能力，並修正向量 RBIT 與 JIT 記憶體位移正確性。這些變更可減少已涵蓋指令的故障，並改善相容軟體的執行效率。

[已記錄的直譯器與 JIT 效能比較](docs/PERFORMANCE.md)包含工作負載詳情、效能範圍，以及 JIT 轉譯額外負擔反而較慢的案例。

## 執行更多 Linux 應用程式

<table>
<tr>
<td align="center"><a href="assets/screenshots/applications/vscode.jpg"><img src="assets/screenshots/applications/vscode.jpg" alt="LinuxRunner 中的 Visual Studio Code 正在編輯 C 檔案" width="420"></a><br><b>Visual Studio Code</b></td>
<td align="center"><a href="assets/screenshots/applications/vesktop-redacted.png"><img src="assets/screenshots/applications/vesktop-redacted.png" alt="Vesktop 的 Discord 登入畫面，QR Code 已遮蔽" width="420"></a><br><b>Vesktop / Discord</b></td>
</tr>
<tr>
<td align="center"><a href="assets/screenshots/applications/firefox-github.jpg"><img src="assets/screenshots/applications/firefox-github.jpg" alt="LinuxRunner 中的 Firefox" width="420"></a><br><b>Firefox</b></td>
<td align="center"><a href="assets/screenshots/linuxrunner-blender-viewport.jpg"><img src="assets/screenshots/linuxrunner-blender-viewport.jpg" alt="LinuxRunner 中的 Blender 檢視區" width="420"></a><br><b>Blender</b></td>
</tr>
</table>

Firefox、VS Code、FreeCAD、ONLYOFFICE、Blender 與 Dolphin 都能在 LinuxRunner 中執行。Vesktop 也可使用；Arch 上的 Telegram 支援登入、傳訊與通話。

[應用程式相容性與測試範圍](docs/COMPATIBILITY.md)

## 網路與檔案

Linux 網路通訊端會使用裝置可用的網路連線。Build 900 透過相容 Linux 的查詢改善位址、介面與路由回報：

<pre><code>ip addr
ip link
ip route</code></pre>

上述指令顯示 LinuxRunner 透過 iOS API 與相容層可取得的網路資訊，不代表 Linux 程式可不受限制地存取無線電、原始封包或主機路由設定。**不支援藍牙網路。**

使用 **設定 → 檔案共享**匯入/匯出檔案，或透過 <code>/mnt/LinuxRunnerShared</code> 存取目前環境的共用資料夾。若該名稱尚未使用，系統也會建立 <code>~/Shared</code> 連結。[檔案](docs/FILE_SHARING.md) · [網路](docs/NETWORKING_AND_DISPLAYS.md)

<details>
<summary><b>更多 LinuxRunner 畫面：Arch 與安裝流程</b></summary>

<table>
<tr>
<td align="center"><img src="assets/screenshots/linuxrunner-install-progress.png" alt="Linux 安裝進度" width="210"><br><b>安裝 Linux</b></td>
<td align="center"><img src="assets/screenshots/arch-telegram-iphone.jpg" alt="Arch Linux ARM 上的 Telegram Desktop" width="210"><br><b>Arch 上的 Telegram Desktop</b></td>
</tr>
</table>

較舊畫面展示了操作流程，介面可能與目前版本不同。更多圖片請參閱[螢幕截圖](assets/screenshots/README.md)。

</details>

## LinuxRunner 的運作方式

1. 載入器會對映 ARM64 Linux ELF 可執行檔與共享程式庫。
2. 直譯器會執行支援的 ARM64 指令；平台允許時，可選擇 JIT 轉譯程式區塊。
3. 相容層會實作 Linux 系統呼叫、行程／執行緒行為、訊號、記憶體對映與檔案系統中繼資料。
4. 每個環境各自提供來賓檔案系統與 Linux 套件；通訊端使用主機網路 API。
5. X11 工作階段使用 Xvfb/x11vnc。支援的 Wayland 合成器可透過 LinuxRunner 的虛擬顯示／繪圖裝置執行，並將顯示與輸入轉送至 App 檢視器和外接顯示器。

此架構結合**指令直譯/轉譯與使用者空間相容性**，不是硬體虛擬化，也不是完整系統核心模擬。[架構](docs/ARCHITECTURE.md)

## 相容性與限制

- 僅支援 ARM64 使用者空間；不支援 x86 應用程式、啟動 Linux 核心、核心模組，或將一般 systemd 作為 init/container 執行。
- 系統呼叫、圖形與應用程式支援仍不完整。大型桌面可能超出裝置記憶體或溫度限制。
- Hyprland、Wayfire、KDE Plasma 與 Metal 後端仍有實驗性路徑；桌面與發行版組合會影響相容性。
- JIT 取決於平台權限；仍可使用軟體繪圖與直譯器執行。
- iOS/iPadOS 可能會暫停或終止 LinuxRunner。點選 **完成**會讓工作階段在 App 中繼續執行；若 App 被終止，Linux 行程也會結束。已儲存的檔案會保留。
- 來賓帳號與權限屬於相容性功能，不是用來隔離不受信任軟體的安全邊界。

[相容性](docs/COMPATIBILITY.md) · [已知限制](docs/KNOWN_LIMITATIONS.md) · [安全性](SECURITY.md)

## 疑難排解與貢獻

重新安裝環境之前，請先參閱[疑難排解](docs/TROUBLESHOOTING.md)。**應用程式管理員 → 修復中心**提供診斷與套件修復。**設定 → 進階 → 匯出已開啟桌面報告**可蒐集工作階段資訊；分享前請先檢查記錄中是否含有個人資料。

[回報問題](https://github.com/mxhm11cr/LinuxRunner/issues/new/choose)時，請附上裝置、作業系統、版本/Build、發行版、桌面、圖形/後端狀態與可重現步驟。歡迎貢獻程式碼與範圍明確的相容性回報：[貢獻指南](CONTRIBUTING.md)。

## 從原始碼建置

大多數使用者應安裝 IPA。開發者請依照[建置指南](docs/BUILDING.md)，包括 Metal 版本需要額外固定版本的圖形相依套件。本版本為 **1.1.3（915）**，Bundle ID 是 <code>dev.linuxrunner.app</code>；<code>scripts/gpu/build-ios-venus.sh</code> 可建置實驗性的 Vulkan 元件。

## 授權與致謝

由 **Leminos（[mxhm11cr](https://github.com/mxhm11cr)）**維護。LinuxRunner 衍生自 Theodore Dubois 與貢獻者維護的 [iSH](https://github.com/ish-app/ish)，並參考 Rui Carmo 與貢獻者的 [ios-linuxkit](https://github.com/rcarmo/ios-linuxkit)。

整合後的應用程式適用 GPL-3.0。請保留上游各項貢獻的授權條款、作者標示與 App Store 條款，詳見 [LICENSE.md](LICENSE.md) 和 [LICENSE.IOS](LICENSE.IOS)。圖形、終端機、字型、Linux 發行版、桌面環境與應用程式各自保留其授權與作者資訊。特別是 Metal 整合使用 Mesa/virgl、virglrenderer、libepoxy 與 ANGLE；實驗性 Vulkan 路徑使用 Mesa 的 KosmicKrisp 與 Venus。[第三方聲明](THIRD_PARTY_NOTICES.md)
