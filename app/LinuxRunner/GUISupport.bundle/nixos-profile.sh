#!/bin/sh
# NixOS: the LinuxRunner desktop (Openbox, LXPanel, PCManFM, xterm) from
# nixpkgs, installed with Nix itself into the system-wide default profile
# (/nix/var/nix/profiles/default, on every user's PATH through NixOS's
# /etc/profile and nixos-path.sh). Display helpers are compiled in a nix-shell
# with gcc and libX11 from the same channel. Nothing is installed outside Nix.
#   nixos-profile.sh check | repair [accounts]
set -u
cd "$(dirname "$0")"
. ./nixos-path.sh
. ./support-common.sh
verify_resources
mode=${1:-check}
have() { command -v "$1" >/dev/null 2>&1; }
# The app starts this with a minimal environment, without NixOS's /etc/profile:
# the same Nix settings initialize-nixos.sh writes to /etc/profile.local
# (no kernel namespaces or seccomp: no build sandbox or syscall filter; root
# uses the store directly).
export NIX_CONFIG="sandbox = false
filter-syscalls = false" NIX_REMOTE=local HOME=${HOME:-/root}
# nix-shell -p looks up <nixpkgs>: the configured NixOS channel provides it.
export NIX_PATH="nixpkgs=$HOME/.nix-defexpr/channels/nixos:$HOME/.nix-defexpr/channels"
stage() { echo "PROFILE_STAGE: $*"; }
log="$SUPPORT_DIR/nix-profile.log"
profile=/nix/var/nix/profiles/default
channel=nixos
# Package attributes of the channel (nixpkgs names) and the commands they give.
gui_packages='xorg-server x11vnc xauth xterm xset xrandr xprop xwininfo xdpyinfo xsetroot xmodmap setxkbmap xclock dejavu_fonts fontconfig dbus procps gawk findutils gnused gnugrep binutils util-linux'
desktop_packages='openbox lxpanel pcmanfm lxmenu-data menu-cache adwaita-icon-theme xdg-user-dirs'
audio_packages='pulseaudio'
shell_packages='gcc pkg-config libx11 libxcb'
# GPU display server: Nix's own Xorg (in xorg-server) with Mesa's virgl driver
# on LinuxRunner's virtual GPU, found through /run/opengl-driver as NixOS's
# hardware.graphics sets it up. Optional: the software display stays.
gpu_packages='mesa mesa-demos'
xfce_packages='xfce4-session xfce4-panel xfwm4 xfdesktop xfce4-settings xfconf thunar xfce4-terminal xfce4-notifyd'
i3_packages='i3 dmenu xterm'
gui_commands='Xvfb x11vnc xauth xterm fc-match readelf dbus-daemon setsid awk find sed grep xset xrandr xprop setxkbmap xmodmap'
desktop_commands='openbox lxpanel pcmanfm'
helpers='gui-test focus-manager desktop-probe window-observer'
# LXPanel's Applications menu reads the LXDE menu definition (lxmenu-data).
desktop_menu=$profile/etc/xdg/menus/lxde-applications.menu

helper_key() { { cat support-version; for h in $helpers; do sha256sum "$h.c"; done; } | sha256sum | awk '{print $1}'; }
missing_commands() { for c in "$@"; do have "$c" || return 0; done; return 1; }
helpers_missing() {
    for h in $helpers; do [ -x "$h" ] || return 0; done
    [ "$(cat nixos-helpers.key 2>/dev/null || true)" = "$(helper_key)" ] || return 0
    return 1
}

last() { grep -E "$1" "$log" | tail -n 1 | grep .; }
classify() { # stage
    if line=$(last 'No space left'); then category=INSUFFICIENT_STORAGE
    elif line=$(last 'unable to download|Could not resolve|Couldn.t resolve|Connection timed out|Network is unreachable|Failed to connect'); then category=NETWORK_UNAVAILABLE
    elif line=$(last 'does not provide attribute|attribute .* missing|undefined variable'); then category=PACKAGE_NOT_FOUND
    elif line=$(last 'Permission denied|Read-only file system|Input/output error'); then category=FILESYSTEM_ERROR
    else category=UNKNOWN; line=$(grep -E '^error' "$log" | tail -n 1); fi
    echo "PROFILE_FAILURE: category=$category stage=$1 detail=$line"
}

nix_install() { # label, attributes...
    label=$1; shift
    attrs=; for a in "$@"; do attrs="$attrs $channel.$a"; done
    stage "Installing $label (Nix)"
    # shellcheck disable=SC2086
    if ! nix-env -p "$profile" -iA $attrs > "$log" 2>&1; then cat "$log"; classify "$label"; return 1; fi
    grep -c '^copying path' "$log" | sed 's/^/PROFILE: nix-store-paths-downloaded=/'
}

gpu_ready() { [ -x "$profile/bin/Xorg" ] && have glxinfo && [ -d "$profile/lib/dri" ]; }
gpu_link() {
    # NixOS's driver location (hardware.graphics): libglvnd, GBM and the DRI
    # loader of Nix's Mesa look here. Never replace a different existing one.
    [ -d "$profile/lib/dri" ] || return 0
    if [ -L /run/opengl-driver ] || [ ! -e /run/opengl-driver ]; then ln -sfn "$profile" /run/opengl-driver; fi
}
gpu_prepare() {
    if ! gpu_ready; then
        nix_install "GPU display server (Xorg, Mesa)" $gpu_packages || { echo 'PROFILE: GPU display server not installed; the software display remains available'; return 0; }
    fi
    gpu_link
}
check() {
    missing= optional=
    missing_commands $gui_commands && missing=gui
    helpers_missing && missing=${missing:+$missing,}helpers
    { missing_commands $desktop_commands || [ ! -r "$desktop_menu" ]; } && missing=${missing:+$missing,}desktop
    { have pulseaudio && have parec && [ -x audio-relay ]; } || optional=audio
    { have useradd && have passwd; } || optional=${optional:+$optional,}accounts
    {
        if [ -n "$missing" ]; then echo "missing=$missing"; else echo ready; fi
        [ -z "$optional" ] || echo "optional-missing=$optional"
        echo distribution=nixos
        echo desktop-components=openbox,lxpanel,pcmanfm
        echo package-manager=nix
        echo plasma=missing
        if have startxfce4 && have xfce4-panel && have xfwm4 && have xfdesktop; then echo xfce=installed; else echo xfce=missing; fi
        if have i3 && have xterm && have dmenu_run; then echo i3=installed; else echo i3=missing; fi
        if gpu_ready; then echo gpu-display=installed; else echo gpu-display=missing; fi
    } > profile-check.result.tmp
    mv profile-check.result.tmp profile-check.result
    cat profile-check.result
    [ -z "$missing" ]
}

repair() {
    [ "$(id -u)" = 0 ] || support_fail PROFILE root-required
    have nix-env || support_fail PROFILE nix-missing
    # The channel is configured at first start; it is downloaded on first use.
    if ! nix-instantiate --eval -E "with import <$channel> {}; true" >/dev/null 2>&1; then
        stage "Downloading the NixOS package channel"
        nix-channel --update "$channel" > "$log" 2>&1 || { cat "$log"; classify channel; support_fail PROFILE nix-channel; }
    fi
    if missing_commands $gui_commands; then nix_install "X server and display support" $gui_packages || support_fail PROFILE gui-packages; fi
    if missing_commands $desktop_commands || [ ! -r "$desktop_menu" ]; then nix_install "desktop (window manager, panel, file manager)" $desktop_packages || support_fail PROFILE desktop-packages; fi
    # Full-colour launcher icons (system-file-manager…): nixpkgs' Adwaita is
    # symbolic-only and the legacy set is separate. Both carry the same license
    # file, so Adwaita keeps priority in the profile.
    if [ ! -r "$profile/share/icons/AdwaitaLegacy/index.theme" ]; then
        nix-env -p "$profile" --set-flag priority 4 adwaita-icon-theme > /dev/null 2>&1 || true
        nix_install "desktop icons" adwaita-icon-theme-legacy || echo 'PROFILE: legacy icons unavailable; launchers use generic icons'
    fi
    gpu_prepare
    if helpers_missing; then
        stage "Building display helpers (nix-shell: gcc, libX11)"
        build=
        for h in $helpers; do build="$build gcc $h.c -O2 -Wall -Wextra -lX11 -o $h.new &&"; done
        nix-shell -p $shell_packages --run "set -e; $build true" > "$log" 2>&1 || { cat "$log"; classify helpers; support_fail PROFILE gui-helpers; }
        for h in $helpers; do chmod 755 "$h.new"; verify_elf PROFILE "$SUPPORT_DIR/$h.new" || support_fail PROFILE "helper-elf:$h"; mv "$h.new" "$h"; done
        # The generic checks' keys, so session startup does not rebuild them.
        sha256sum desktop-probe.c | awk '{print $1}' > desktop-probe.key
        sha256sum window-observer.c | awk '{print $1}' > window-observer.key
        helper_key > nixos-helpers.key
    fi
    if ! { have pulseaudio && have parec; }; then
        nix_install "sound" $audio_packages || echo 'PROFILE: sound packages unavailable; desktop continues without sound'
    fi
    if have parec && [ ! -x audio-relay ]; then
        stage "Preparing sound"
        if nix-shell -p gcc --run 'gcc audio-relay.c -O2 -Wall -Wextra -o audio-relay.new' > "$log" 2>&1; then
            chmod 755 audio-relay.new; mv audio-relay.new audio-relay
        else echo 'PROFILE: sound relay build failed; desktop continues without sound'; fi
    fi
    stage "Configuring desktop"
    /bin/sh ./desktop-configure.sh || support_fail PROFILE desktop-configure
    stage "Checking"
    check > /dev/null || { cat profile-check.result; support_fail PROFILE "still-$(head -n 1 profile-check.result)"; }
    cat profile-check.result
    echo 'PROFILE: result=PASS'
}

case "$mode" in
    check) check || true;;
    repair) repair;;
    xfce)
        # Xfce 4 from nixpkgs (session, panel, desktop, Thunar, terminal,
        # settings) on top of the LinuxRunner desktop, which stays the fallback.
        repair
        if ! { have startxfce4 && have xfce4-panel && have xfwm4 && have xfdesktop; }; then
            nix_install "Xfce" $xfce_packages || support_fail PROFILE xfce-packages
        fi
        have startxfce4 && have xfce4-panel && have xfwm4 && have xfdesktop || support_fail PROFILE xfce-missing
        echo 'PROFILE: xfce=PASS';;
    i3)
        repair
        if ! { have i3 && have dmenu_run; }; then nix_install "i3" $i3_packages || support_fail PROFILE i3-packages; fi
        have i3 && have xterm && have dmenu_run || support_fail PROFILE i3-missing
        echo 'PROFILE: i3=PASS';;
    accounts) have useradd && have passwd && echo 'PROFILE: accounts=PASS' || support_fail PROFILE account-tools-missing;;
    vulkan)
        # Vulkan (Venus) and Zink: Nix's Mesa ships the virtio Vulkan driver;
        # it is found through /run/opengl-driver like the GL drivers.
        gpu_prepare
        gpu_link
        ls /run/opengl-driver/share/vulkan/icd.d/virtio_icd*.json >/dev/null 2>&1 || support_fail PROFILE vulkan-driver-missing
        echo 'PROFILE: vulkan=PASS';;
    *) echo "PROFILE_FAILURE: category=PACKAGE_NOT_FOUND stage=desktop detail=$mode is not available on NixOS yet; use LinuxRunner Desktop"; exit 1;;
esac
