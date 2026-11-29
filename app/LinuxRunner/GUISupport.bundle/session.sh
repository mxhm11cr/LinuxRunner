#!/bin/sh
[ ! -d /run/current-system/sw/bin ] || . "${0%/*}/nixos-path.sh"  # NixOS: commands live in Nix profiles
set -eu
# Arguments identify an app-owned session directory, not arbitrary commands.
cd "$(dirname "$0")"
session=$1
mode=$2
. ./xorg-native.sh
case "$session" in session-????????-????-????-????-????????????|/home/mobile/Downloads/.linuxrunner/gui/session-????????-????-????-????-????????????) ;; *) echo 'Invalid session'; exit 2;; esac
case "$mode" in test|xterm|qt|custom|desktop) ;; *) exit 2;; esac
case "$session" in /*) ;; *) session="$PWD/$session";; esac
exec >> "$session/session.log" 2>&1
# New sessions and process-group signals: busybox where the distribution ships it
# (Debian, Alpine), otherwise util-linux setsid and the shell's kill builtin
# (Arch Linux ARM has no busybox).
if [ -x /bin/busybox ]; then setsid_cmd='/bin/busybox setsid'; group_kill() { /bin/busybox kill "$@"; }
elif command -v setsid >/dev/null; then setsid_cmd=setsid; group_kill() { kill "$@"; }
else echo 'GUI_SESSION: support missing: setsid (busybox or util-linux); run Install Desktop Support'; exit 7; fi
# The display and all its clients share the selected virtual Linux identity.
# Administration/bootstrap remains root; login is performed by the distro's
# actual su, including supplementary groups and HOME/USER/LOGNAME.
guest_user=root
[ ! -f "$session/guest-user" ] || guest_user=$(cat "$session/guest-user")
case "$guest_user" in ''|*[!a-z0-9_-]*|[0-9-]*) echo 'GUI_SESSION: invalid guest account'; exit 2;; esac
# GNOME and Budgie (budgie-session is a gnome-session fork) need a real
# system bus and logind, provided by the root supervisor for a regular user.
case "$mode:$(cat "$session/desktop-environment" 2>/dev/null || true):$guest_user" in
    desktop:gnome:root) echo 'GUI_SESSION: GNOME requires a regular Linux user'; exit 10;;
    desktop:budgie:root) echo 'GUI_SESSION: Budgie requires a regular Linux user'; exit 10;;
esac
# Terminal login shells find the running desktop through this root-owned
# profile hook (desktop-env.sh parses and validates; it never evaluates).
if [ "$(id -u)" = 0 ] && [ -d /etc/profile.d ] && ! cmp -s ./desktop-env.sh /etc/profile.d/linuxrunner-desktop.sh; then
    if cp ./desktop-env.sh /etc/profile.d/linuxrunner-desktop.sh.new && chmod 644 /etc/profile.d/linuxrunner-desktop.sh.new &&
        mv /etc/profile.d/linuxrunner-desktop.sh.new /etc/profile.d/linuxrunner-desktop.sh; then echo 'GUI_SESSION: terminal_desktop_hook=installed'
    else rm -f /etc/profile.d/linuxrunner-desktop.sh.new; echo 'GUI_SESSION: terminal_desktop_hook=unavailable'; fi
fi
if [ "$(id -u)" = 0 ] && [ "$guest_user" != root ]; then
    entry=$(awk -F: -v name="$guest_user" '$1==name {print; count++} END {if(count!=1)exit 1}' /etc/passwd) || {
        echo 'GUI_SESSION: selected account missing; root fallback refused'; exit 10;
    }
    uid=$(printf '%s\n' "$entry" | cut -d: -f3)
    gid=$(printf '%s\n' "$entry" | cut -d: -f4)
    case "$uid:$gid" in *[!0-9:]*|0:*) echo 'GUI_SESSION: invalid non-root identity'; exit 10;; esac
    shell=$(printf '%s\n' "$entry" | cut -d: -f7)
    case "$shell" in */nologin|*/false|'') echo 'GUI_SESSION: account has no login shell'; exit 10;; esac
    # Only immutable support resources become readable. Authentication and
    # request files remain private to this selected user's owned session.
    chmod 711 .. .
    for resource in ./*; do
        [ -f "$resource" ] && [ ! -L "$resource" ] || continue
        case "$resource" in *.sh) chmod 755 "$resource";;
            *) if [ -x "$resource" ]; then chmod 755 "$resource"; else chmod 644 "$resource"; fi;;
        esac
    done
    [ ! -x ./window-observer ] || /bin/sh ./prepare-window-observer.sh || true
    # Hyprland draws on LinuxRunner's software KMS device: its nodes, a seat
    # (seatd without a virtual terminal) and udev's seat tag exist only for this
    # desktop; every other desktop runs without a DRM device, as before.
    # Wayfire uses it too, but only with the GPU (virtio-gpu card answering);
    # in software it stays nested in the X server as before.
    # Custom/application sessions need no desktop preference. Under set -e,
    # a missing optional file must not abort before the selected user logs in.
    kms_desktop=$(cat "$session/desktop-environment" 2>/dev/null || printf linuxrunner)
    if [ "$mode" = desktop ] && [ "$kms_desktop" = wayfire ] && command -v seatd >/dev/null; then
        mkdir -p /dev/dri
        [ -c /dev/dri/card1 ] || mknod -m 660 /dev/dri/card1 c 226 1
        if (exec 3<>/dev/dri/card1) 2>/dev/null; then kms_desktop=wayfire-gpu; else rm -f /dev/dri/card1; fi
    fi
    if [ "$mode" = desktop ] && [ "$kms_desktop" = plasma ] &&
        [ "$(sed -n 's/^ID=//p' /etc/os-release | tr -d '\"')" = steamos ]; then
        /bin/sh ./steamos-desktop.sh tags-policy "$guest_user" || echo 'STEAMOS_TAGS: optional workaround unavailable; custom paths preserved, desktop startup continues'
        rm -f /dev/dri/card0 /dev/dri/renderD128
        mkdir -p /dev/dri
        [ -c /dev/dri/card1 ] || mknod -m 660 /dev/dri/card1 c 226 1
        [ -c /dev/dri/renderD129 ] || mknod -m 660 /dev/dri/renderD129 c 226 129
        if (exec 3<>/dev/dri/card1) 2>/dev/null && [ -x /usr/lib/Xorg ] &&
            /bin/sh ./steamos-gpu.sh; then
            chown "root:$gid" /dev/dri/card1 /dev/dri/renderD129
            chmod 660 /dev/dri/card1 /dev/dri/renderD129
            printf 'enabled\n' > "$session/steamos-gpu"
            echo 'GUI_SESSION: SteamOS gpu=virgl-metal (Xorg glamor and Qt; KWin effects off)'
        else
            rm -f /dev/dri/card1 /dev/dri/renderD129
            echo 'GUI_SESSION: SteamOS gpu=software (GPU device or overlay unavailable)'
        fi
    elif [ "$mode" = desktop ] && { [ "$kms_desktop" = hyprland ] || [ "$kms_desktop" = wayfire-gpu ]; } && command -v seatd >/dev/null; then
        mkdir -p /dev/dri /run/udev/data
        [ -c /dev/dri/card0 ] || mknod -m 660 /dev/dri/card0 c 226 0
        [ -c /dev/dri/renderD128 ] || mknod -m 666 /dev/dri/renderD128 c 226 128
        chown "root:$gid" /dev/dri/card0
        # GPU acceleration (Settings › Graphics, virgl on Metal): its virtio-gpu
        # nodes stay only when the device answers; otherwise software KMS only.
        [ -c /dev/dri/card1 ] || mknod -m 660 /dev/dri/card1 c 226 1
        [ -c /dev/dri/renderD129 ] || mknod -m 666 /dev/dri/renderD129 c 226 129
        if (exec 3<>/dev/dri/card1) 2>/dev/null; then chown "root:$gid" /dev/dri/card1; echo "GUI_SESSION: gpu=virgl-metal"
        else rm -f /dev/dri/card1 /dev/dri/renderD129; fi
        for minor in 0 1 128 129; do printf 'E:ID_SEAT=seat0\nG:seat\nG:master-of-seat\n' > "/run/udev/data/c226:$minor"; done
        if ! [ -S /run/seatd.sock ] || ! pgrep -x seatd >/dev/null 2>&1; then
            rm -f /run/seatd.sock
            SEATD_VTBOUND=0 seatd -u "$guest_user" -g "$(id -gn "$guest_user")" > "$session/seatd.log" 2>&1 &
        fi
        echo "GUI_SESSION: software_kms=prepared seat=seatd"
    elif [ "$mode" = desktop ] && [ -c /dev/dri/card0 ]; then
        rm -f /dev/dri/card0 /dev/dri/renderD128 /dev/dri/card1 /dev/dri/renderD129
    fi
    if [ "$mode" = desktop ] && [ "$kms_desktop" = plasma ] && ! { command -v startplasma-x11 >/dev/null && command -v kwin_x11 >/dev/null; }; then
        case "$(sed -n 's/^ID=//p' /etc/os-release | tr -d '"')" in arch|archarm|manjaro-arm|manjaro|fedora)
            /bin/sh ./prepare-plasma-bridge.sh || { echo 'GUI_SESSION: Plasma bridge build failed; install Plasma support'; exit 7; }
            # The virtual KWin backend needs a render node and anonymous
            # dma-buf export, without acquiring a physical seat or display.
            mkdir -p /dev/dri
            for node in card0:0 renderD128:128 card1:1 renderD129:129; do
                name=${node%:*}; [ -c "/dev/dri/$name" ] || mknod "/dev/dri/$name" c 226 "${node#*:}"
                chown "$uid:$gid" "/dev/dri/$name"; chmod 660 "/dev/dri/$name"
            done
            [ -c /dev/udmabuf ] || mknod /dev/udmabuf c 10 254
            chown "$uid:$gid" /dev/udmabuf; chmod 660 /dev/udmabuf
            echo 'GUI_SESSION: plasma virtual-output devices prepared';;
        esac
    fi
    if lr_native_xorg_requested "$session" "$mode" "$kms_desktop"; then
        mkdir -p /dev/dri
        [ -c /dev/dri/card1 ] || mknod -m 660 /dev/dri/card1 c 226 1
        [ -c /dev/dri/renderD129 ] || mknod -m 660 /dev/dri/renderD129 c 226 129
        if (exec 3<>/dev/dri/renderD129) 2>/dev/null; then
            chown "$uid:$gid" /dev/dri/card1 /dev/dri/renderD129
            chmod 660 /dev/dri/card1 /dev/dri/renderD129
            echo enabled > "$session/native-xorg"
            echo 'GUI_SESSION: native distribution Mesa/Xorg candidate prepared'
        else
            echo 'GUI_SESSION: native Xorg GPU unavailable; retaining Xvfb'
        fi
    fi
    # Native-created exchange files are imported with ordinary guest modes.
    # Establish guest credential privacy before either X11 or Plasma starts;
    # Plasma dispatches before the later X11 xauth setup/chmod path.
    chmod 700 "$session"
    for credential in password cookie authority; do
        [ ! -L "$session/$credential" ] || { echo 'GUI_SESSION: credential symlink refused'; exit 10; }
        [ ! -f "$session/$credential" ] || chmod 600 "$session/$credential"
    done
    chown -R "$uid:$gid" "$session"
    absolute_session="$session"
    case "$PWD" in /home/mobile/Downloads/.linuxrunner/gui) ;; *) echo 'GUI_SESSION: unexpected support path'; exit 10;; esac
    echo "GUI_SESSION: login user=$guest_user uid=$uid gid=$gid"
    if [ "$mode" = desktop ] && { [ "$kms_desktop" = gnome ] || [ "$kms_desktop" = budgie ]; }; then
        exec /bin/sh ./gnome-root-session.sh "$absolute_session" "$guest_user" "$PWD" "$mode"
    fi
    exec su -l -s /bin/sh -c "exec /bin/sh '$PWD/session.sh' '$absolute_session' '$mode'" "$guest_user"
fi
if [ "$guest_user" != root ] && [ "$(id -un)" != "$guest_user" ]; then
    echo 'GUI_SESSION: selected identity mismatch'; exit 10
fi
echo "GUI_SESSION: effective_uid=$(id -u) effective_gid=$(id -g) user=$(id -un) home=$HOME"
# Root sessions do not pass through the account switch above, which prepares
# the virtual GPU's nodes for native Xorg. Prepare them here too, or a root
# desktop would always fall back to the software display.
if [ "$(id -u)" = 0 ] && [ "$guest_user" = root ] && lr_native_xorg_requested "$session" "$mode" "$(cat "$session/desktop-environment" 2>/dev/null || printf linuxrunner)"; then
    mkdir -p /dev/dri
    [ -c /dev/dri/card1 ] || mknod -m 660 /dev/dri/card1 c 226 1
    [ -c /dev/dri/renderD129 ] || mknod -m 660 /dev/dri/renderD129 c 226 129
    if (exec 3<>/dev/dri/renderD129) 2>/dev/null; then
        echo enabled > "$session/native-xorg"
        echo 'GUI_SESSION: native distribution Mesa/Xorg candidate prepared (root session)'
    else
        echo 'GUI_SESSION: native Xorg GPU unavailable; retaining Xvfb'
    fi
fi
# Read-only metadata evidence for packaged Chromium/Electron sandbox helpers.
# Never grant set-ID privileges or disable sandboxing from a launcher.
helper_count=0
for helper in /usr/share/*/chrome-sandbox /usr/lib/*/chrome-sandbox /opt/*/*/chrome-sandbox; do
    [ -f "$helper" ] || continue
    helper_count=$((helper_count + 1))
    [ "$helper_count" -le 32 ] || break
    stat -c 'SANDBOX_HELPER: mode=%a uid=%u gid=%g path=%n' "$helper" || true
done

# Current Arch/Fedora Plasma no longer provides an X11 session. Dispatch before
# Xvfb/transport startup so one managed desktop owns the existing viewer port.
if [ "$mode" = desktop ] && [ "$(cat "$session/desktop-environment" 2>/dev/null || true)" = plasma ] && ! { command -v startplasma-x11 >/dev/null && command -v kwin_x11 >/dev/null; }; then
    case "$(sed -n 's/^ID=//p' /etc/os-release | tr -d '"')" in arch|archarm|manjaro-arm|manjaro|fedora)
        exec /bin/sh ./plasma-session.sh "$session";;
    esac
fi

xpid= vpid= wpid= mpid= bpid= apid= spid= appgroup= runtime_dir= desktop_env=
# Startup timeline from the guest's monotonic clock (/proc/uptime, 10 ms):
#   DESKTOP_STARTUP: stage=<name> at_ms=<since session start> duration_ms=<since previous stage>
lr_ms() { lr_t=$(date +%s%N 2>/dev/null); case "$lr_t" in *[!0-9]*|'') awk '{printf "%d", $1 * 1000}' /proc/uptime 2>/dev/null || echo 0;; *) echo $((lr_t / 1000000));; esac; }
lr_session_start_ms=$(lr_ms); lr_stage_ms=$lr_session_start_ms
lr_stage() { lr_now=$(lr_ms); echo "DESKTOP_STARTUP: stage=$1 at_ms=$((lr_now - lr_session_start_ms)) duration_ms=$((lr_now - lr_stage_ms))${2:+ $2}"; lr_stage_ms=$lr_now; }
cleanup() {
    trap - EXIT HUP INT TERM
    touch "$session/stop"
    # Generic custom apps get a separate guest session/process group. Never
    # signal the CLI's group or guest init; children retain the owned group ID.
    if [ -n "$appgroup" ] && [ "$appgroup" -gt 1 ] && [ "$(cat "$session/application-group" 2>/dev/null || true)" = "$appgroup" ]; then
        group_kill -TERM "-$appgroup" 2>/dev/null || true
    fi
    if [ "$mode" = desktop ] && [ -n "$bpid" ] && [ "$(cat "$session/bus-group" 2>/dev/null || true)" = "$bpid" ]; then
        group_kill -TERM "-$bpid" 2>/dev/null || true
    fi
    if [ -n "$spid" ] && [ "$(cat "$session/audio-group" 2>/dev/null || true)" = "$spid" ]; then
        group_kill -TERM "-$spid" 2>/dev/null || true
    fi
    for pid in "$apid" "$vpid" "$wpid" "$mpid" "$spid" "$bpid" "$xpid"; do [ -z "$pid" ] || kill "$pid" 2>/dev/null || true; done
    # A client may be blocked in X I/O while the display disappears. Bound
    # graceful shutdown, then stop remaining owned children. Check their
    # parent before escalation; do not signal another session on PID reuse.
    i=0
    while [ "$i" -lt 20 ]; do
        live=false
        for pid in "$apid" "$vpid" "$wpid" "$mpid" "$spid" "$bpid" "$xpid"; do
            [ -z "$pid" ] || ! kill -0 "$pid" 2>/dev/null || {
                state=$(sed 's/.*) //' "/proc/$pid/stat" 2>/dev/null | cut -d ' ' -f 1)
                [ "$state" = Z ] || live=true
            }
        done
        [ "$live" = true ] || break
        i=$((i+1)); sleep .1
    done
    if [ -n "$appgroup" ] && [ "$appgroup" -gt 1 ] && [ "$(cat "$session/application-group" 2>/dev/null || true)" = "$appgroup" ]; then
        group_kill -KILL "-$appgroup" 2>/dev/null || true
        echo "GUI_SESSION: stopped owned application process group=$appgroup"
    fi
    if [ "$mode" = desktop ] && [ -n "$bpid" ] && [ "$(cat "$session/bus-group" 2>/dev/null || true)" = "$bpid" ]; then
        group_kill -KILL "-$bpid" 2>/dev/null || true
    fi
    if [ -n "$spid" ] && [ "$(cat "$session/audio-group" 2>/dev/null || true)" = "$spid" ]; then
        group_kill -KILL "-$spid" 2>/dev/null || true
    fi
    for pid in "$apid" "$vpid" "$wpid" "$mpid" "$spid" "$bpid" "$xpid"; do
        [ -n "$pid" ] || continue
        owner=$(sed 's/.*) //' "/proc/$pid/stat" 2>/dev/null | cut -d ' ' -f 2)
        [ "$owner" != "$$" ] || kill -KILL "$pid" 2>/dev/null || true
    done
    for pid in "$apid" "$vpid" "$wpid" "$mpid" "$spid" "$bpid" "$xpid"; do [ -z "$pid" ] || wait "$pid" 2>/dev/null || true; done
    # The terminal hook's record of this desktop, only while it names this display.
    if [ -n "$desktop_env" ] && grep -qx "DISPLAY=${DISPLAY:-none}" "$desktop_env" 2>/dev/null; then rm -f "$desktop_env"; fi
    # Only our uniquely created runtime directory; preserve user profiles.
    [ -z "$runtime_dir" ] || rm -rf "$runtime_dir"
    rm -f "$session/password" "$session/cookie" "$session/authority"
    echo 'GUI_SESSION: cleaned up display children; CLI runtime retained'
}
trap cleanup EXIT HUP INT TERM
[ -x ./focus-manager ] && command -v Xvfb >/dev/null && command -v x11vnc >/dev/null || { echo 'GUI_SESSION: support missing; run Install GUI Support'; exit 3; }
# Refresh only the optional diagnostic helper on source changes, using the
# existing GUI compiler. Failure must not interrupt the proven display path.
observer_ready=no
if [ -x ./window-observer ] && [ "$(id -u)" != 0 ]; then observer_ready=yes
elif /bin/sh ./prepare-window-observer.sh; then observer_ready=yes
else echo 'X11_STARTUP: observer_unavailable (display/application launch continues)'; fi
port=$(cat "$session/port")
display=$(cat "$session/display")
case "$port:$display" in *[!0-9:]*|:*) exit 2;; esac
export DISPLAY=:$display
# Debian and Arch Mesa need server GLX for real desktop OpenGL contexts. This is
# software rendering, independent of optional Metal framebuffer presentation.
distro=$(sed -n 's/^ID=//p' /etc/os-release | tr -d '"')
[ "$distro" != kali ] || distro=debian # Debian-based: same Mesa/GLX packages
case "$distro" in pop|zorin) distro=ubuntu;; manjaro-arm|manjaro) distro=archarm;; esac # Ubuntu-based flavors behave exactly as Ubuntu
if [ "$distro" = steamos ]; then
    # Breeze's QWidget painter crashed in the supplied image. Fusion keeps
    # both direct children and D-Bus-activated Qt applications on one style.
    export QT_STYLE_OVERRIDE=Fusion
fi
# Session graphics default chosen in Settings; a launcher's own
# LR_GUI_GPU_MODE (command.sh) takes precedence for that application.
gpu_mode=mesa
[ ! -f "$session/gpu-mode" ] || gpu_mode=$(cat "$session/gpu-mode")
case "$gpu_mode" in mesa|mesa-metal-resident|mesa-metal-verify|zink) ;; *) gpu_mode=mesa;; esac
export LR_GUI_GPU_MODE="$gpu_mode" LR_GUI_SESSION_DIR="$session"
# Vulkan (Venus, Settings › Graphics, experimental): the virtio-gpu render node
# that Vulkan and Zink open, kept only while the device answers.
vulkan=off
[ ! -f "$session/vulkan" ] || vulkan=$(cat "$session/vulkan")
if [ "$vulkan" = venus ]; then
    mkdir -p /dev/dri
    [ -c /dev/dri/renderD129 ] || mknod -m 666 /dev/dri/renderD129 c 226 129
    if (exec 3<>/dev/dri/renderD129) 2>/dev/null; then chmod 666 /dev/dri/renderD129
    else rm -f /dev/dri/renderD129; vulkan=off; fi
else vulkan=off; fi
export LR_GUI_VULKAN="$vulkan"
# Desktop environment chosen in Settings › Desktop (desktop mode): linuxrunner or plasma (experimental).
desktop_environment=linuxrunner
[ ! -f "$session/desktop-environment" ] || desktop_environment=$(cat "$session/desktop-environment")
case "$desktop_environment" in linuxrunner|plasma|lxqt|enlightenment|wayfire|hyprland|xfce|i3|gnome|mate|cinnamon|budgie|cosmic) ;; *) desktop_environment=linuxrunner;; esac
export LR_DESKTOP_ENVIRONMENT="$desktop_environment"
steamos_gpu=0
if [ "$distro" = steamos ] && [ "$mode" = desktop ] && [ "$desktop_environment" = plasma ] &&
    [ "$(cat "$session/steamos-gpu" 2>/dev/null || true)" = enabled ] && [ -c /dev/dri/card1 ]; then
    steamos_gpu=1
    export LD_LIBRARY_PATH=/opt/linuxrunner/steamos-gpu/lib
    export LIBGL_DRIVERS_PATH=/opt/linuxrunner/steamos-gpu/lib/dri
    export __EGL_VENDOR_LIBRARY_FILENAMES=/opt/linuxrunner/steamos-gpu/share/glvnd/egl_vendor.d/50_mesa.json
    export MESA_LOADER_DRIVER_OVERRIDE=virtio_gpu GALLIUM_DRIVER=virgl LR_STEAMOS_GPU=1
fi
native_xorg=0
xorg_binary=
if lr_native_xorg_requested "$session" "$mode" "$desktop_environment" &&
    [ "$(cat "$session/native-xorg" 2>/dev/null || true)" = enabled ]; then
    xorg_binary=$(lr_xorg_binary)
    native_xorg=1
fi
xorg_gpu=$steamos_gpu
[ "$native_xorg" != 1 ] || xorg_gpu=1
[ "$steamos_gpu" != 1 ] || xorg_binary=/usr/lib/Xorg
glx_mode=off
case "$distro" in debian|arch|archarm|manjaro-arm|manjaro) glx_mode=software;; esac
[ ! -f "$session/glx-mode" ] || glx_mode=$(cat "$session/glx-mode")
case "$glx_mode" in
 off) glx_switch=-extension;;
 software) glx_switch=+extension;;
 *) echo 'GUI_SESSION: invalid GLX mode (off or software required)'; exit 2;;
esac
[ "$native_xorg" != 1 ] || glx_mode=virgl
echo "GUI_GRAPHICS: GLX=$glx_mode application-renderer=selected-by-guest-library final-presentation=host"
# Keep the established socket-image path as rollback. Shared images are a
# session-scoped experiment until real client and IPC lifetime tests pass.
shm_mode=off
[ ! -f "$session/shm-mode" ] || shm_mode=$(cat "$session/shm-mode")
case "$shm_mode" in
 off) shm_switch=-extension; vnc_shm_option=-noshm;;
 sysv) shm_switch=+extension; vnc_shm_option=;;
 *) echo 'GUI_SESSION: invalid shared-image mode (off or sysv required)'; exit 2;;
esac
capture_launcher=
if [ "$shm_mode" = sysv ]; then
    if [ -x ./capture-shm-guard.arm64 ] && ./capture-shm-guard.arm64 --probe; then
        capture_launcher=./capture-shm-guard.arm64
    else
        echo 'GUI_CAPTURE: cleanup unavailable; using socket capture'
        shm_mode=off; shm_switch=-extension; vnc_shm_option=-noshm
    fi
fi
echo "GUI_CAPTURE: shared-images=$shm_mode"
# Wayfire draws into this X server through MIT-SHM (wlroots' X11 backend with its
# software renderer); x11vnc keeps the capture path chosen above.
[ "$mode" != desktop ] || [ "$desktop_environment" != wayfire ] || shm_switch=+extension
export XDG_SESSION_TYPE=x11
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-xcb}
export QT_FORCE_STDERR_LOGGING=${QT_FORCE_STDERR_LOGGING:-1}
export QT_WIDGETS_RHI=${QT_WIDGETS_RHI:-0} QT_QUICK_BACKEND=${QT_QUICK_BACKEND:-software}
export QT_OPENGL=${QT_OPENGL:-software} LIBGL_ALWAYS_SOFTWARE=${LIBGL_ALWAYS_SOFTWARE:-1}
if [ "$steamos_gpu" = 1 ]; then
    unset LIBGL_ALWAYS_SOFTWARE QT_QUICK_BACKEND QT_OPENGL
    export QT_XCB_GL_INTEGRATION=xcb_egl QSG_RHI_BACKEND=opengl QSG_RHI_GL_USE_GLES=1 QSG_INFO=1
fi
if [ "$native_xorg" = 1 ]; then
    unset LIBGL_ALWAYS_SOFTWARE GALLIUM_DRIVER MESA_LOADER_DRIVER_OVERRIDE
    export LR_GUI_NATIVE_VIRGL=1
    # The desktop's virgl driver offers OpenGL 2.1; programs that need an
    # OpenGL 4.x core profile (Blender) start through gl-core-launch.sh (the
    # Metal bridge's OpenGL 4.5) from a launcher first in this desktop's PATH.
    if mkdir -p "$session/gl-core-bin" 2>/dev/null; then
        for lr_gl_app in blender; do
            printf '#!/bin/sh\nexec /bin/sh "${LR_GUI_SUPPORT:-%s}/gl-core-launch.sh" %s "$@"\n' "$PWD" "$lr_gl_app" > "$session/gl-core-bin/$lr_gl_app" &&
                chmod 755 "$session/gl-core-bin/$lr_gl_app"
        done
        chmod 755 "$session/gl-core-bin"
        export PATH="$session/gl-core-bin:$PATH" LR_GUI_SUPPORT="$PWD" LR_GUI_GPU_STATS="$session/gpu-stats"
        echo 'GUI_GRAPHICS: OpenGL 4.x programs (blender) use the Metal bridge on this GPU desktop'
    fi
fi
steamos_software_fallback() {
    steamos_gpu=0; xorg_gpu=0
    unset LD_LIBRARY_PATH LIBGL_DRIVERS_PATH __EGL_VENDOR_LIBRARY_FILENAMES MESA_LOADER_DRIVER_OVERRIDE GALLIUM_DRIVER LR_STEAMOS_GPU
    unset QSG_RHI_BACKEND QSG_RHI_GL_USE_GLES QSG_INFO
    export QT_QUICK_BACKEND=software QT_OPENGL=software LIBGL_ALWAYS_SOFTWARE=1 QT_XCB_GL_INTEGRATION=none
    echo 'GUI_SESSION: SteamOS GPU check failed; starting the software desktop (see graphics.log and xorg.log)'
}
# A fresh X server belongs to this guest root; DISPLAY is session-scoped.
width=640 height=480
if [ -f "$session/geometry" ]; then
    geometry=$(cat "$session/geometry")
    # A preset or the app's "Fit Screen" size: even WxH within 320x240..2560x1600.
    case "$geometry" in ''|*[!0-9x]*|x*|*x|*x*x*) echo 'GUI_SESSION: invalid display geometry'; exit 2;; esac
    width=${geometry%x*};height=${geometry#*x}
    if [ "$width" -lt 320 ] || [ "$width" -gt 2560 ] || [ "$height" -lt 240 ] || [ "$height" -gt 1600 ] || [ $((width % 2)) -ne 0 ] || [ $((height % 2)) -ne 0 ]; then echo 'GUI_SESSION: invalid display geometry'; exit 2; fi
fi
if [ "$steamos_gpu" = 1 ] && ! /opt/linuxrunner/steamos-gpu/bin/graphics-check > "$session/graphics.log" 2>&1; then
    steamos_software_fallback
fi
export XAUTHORITY="$session/authority"
umask 077
xauth -f "$XAUTHORITY" add "$DISPLAY" . "$(cat "$session/cookie")"
start_x_display() {
    if [ "$xorg_gpu" = 1 ]; then
        cp ./steamos-xorg.conf "$session/xorg.conf"
        echo xorg-virgl > "$session/display-backend"
        echo "GUI_SESSION: starting Xorg/glamor with distribution Mesa, ${width}x${height}"
        "$xorg_binary" "$DISPLAY" -config "$session/xorg.conf" -logfile "$session/xorg.log" -noreset -nolisten tcp \
            -novtswitch -sharevts -auth "$XAUTHORITY" > "$session/xvfb.log" 2>&1 & xpid=$!
    else
        echo xvfb-software > "$session/display-backend"
        echo "GUI_SESSION: starting X.Org software display, ${width}x${height}, no JIT"
        Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp -auth "$XAUTHORITY" "$shm_switch" MIT-SHM "$glx_switch" GLX > "$session/xvfb.log" 2>&1 & xpid=$!
    fi
}
wait_x_display() {
    # Time based: native Xorg loads the distribution's whole Mesa/LLVM before
    # it listens (Void Linux: ~46 s on the Mac under the interpreter), so it
    # gets 150 s; Xvfb 10 s. A dead server still ends the wait at once.
    lr_x_limit=10; [ "${native_xorg:-0}" != 1 ] || lr_x_limit=150
    lr_x_deadline=$(( $(date +%s) + lr_x_limit ))
    # i counts the polls; the x11-ready line reports it (set -u: it must be set).
    i=0
    while [ ! -S "/tmp/.X11-unix/X$display" ]; do
        [ ! -f "$session/stop" ] || return 1
        kill -0 "$xpid" 2>/dev/null || return 1
        [ "$(date +%s)" -lt "$lr_x_deadline" ] || return 1
        i=$((i+1)); sleep .1
    done
}
start_x_display
x_ready=0
if wait_x_display; then x_ready=1; fi
# The client-side GL qualification (glxinfo) loads the whole Mesa driver a
# second time, seconds under the interpreter. Once it has passed for this exact
# Mesa driver, Xorg binary and runtime, later starts verify the server side
# only: Xorg's own log must report glamor on virgl/ANGLE/Metal (waits for it).
# Any change to those files or to the runtime runs the full check again.
xorg_qualification_key() {
    {
        cat /proc/version 2>/dev/null
        stat -L -c '%n %s %Y' "$xorg_binary" /usr/lib/*/dri/virtio_gpu_dri.so /usr/lib/dri/virtio_gpu_dri.so \
            /usr/lib/*/libgallium*.so /usr/lib/libgallium*.so 2>/dev/null
    } | cksum | cut -d' ' -f1
}
xorg_qualified_marker="${XDG_CACHE_HOME:-$HOME/.cache}/linuxrunner/native-xorg-qualified"
xorg_glamor_ready() {
    i=0
    until grep -qi 'glamor X acceleration enabled on.*virgl.*ANGLE.*Metal' "$session/xorg.log" 2>/dev/null &&
        grep -q 'AIGLX: Loaded and initialized' "$session/xorg.log" 2>/dev/null; do
        kill -0 "$xpid" 2>/dev/null || return 1
        i=$((i+1)); [ "$i" -lt 150 ] || return 1
        sleep .1
    done
}
if [ "$native_xorg" = 1 ]; then
    xorg_key=$(xorg_qualification_key)
    xorg_qualified=0
    if [ "$x_ready" = 1 ] && [ -n "$xorg_key" ] && [ "$(cat "$xorg_qualified_marker" 2>/dev/null)" = "$xorg_key" ]; then
        if xorg_glamor_ready; then xorg_qualified=1; { echo 'Client GL check cached for this Mesa/Xorg/runtime; server evidence:'; grep -i 'glamor X acceleration enabled\|AIGLX: Loaded' "$session/xorg.log"; } > "$session/graphics.log" 2>&1; echo 'GUI_GRAPHICS: native Mesa GLX on virgl/ANGLE/Metal initialized (server verified; client check cached)'
        else rm -f "$xorg_qualified_marker"; fi
    fi
    if [ "$xorg_qualified" = 0 ] && [ "$x_ready" = 1 ] && timeout 90 glxinfo -B > "$session/graphics.log" 2>&1 &&
        grep -qi 'renderer.*virgl.*ANGLE.*Metal' "$session/graphics.log" &&
        grep -qi 'glamor X acceleration enabled on.*virgl.*ANGLE.*Metal' "$session/xorg.log"; then
        xorg_qualified=1
        mkdir -p "${xorg_qualified_marker%/*}" 2>/dev/null && printf '%s\n' "$xorg_key" > "$xorg_qualified_marker" 2>/dev/null || true
        echo 'GUI_GRAPHICS: native Mesa GLX on virgl/ANGLE/Metal initialized'
    fi
    if [ "$xorg_qualified" = 1 ]; then :
    else
        rm -f "$xorg_qualified_marker"
        echo 'GUI_GRAPHICS: native Xorg failed qualification; retaining logs and falling back once to Xvfb'
        kill "$xpid" 2>/dev/null || true; wait "$xpid" 2>/dev/null || true
        native_xorg=0; xorg_gpu=0
        unset LR_GUI_NATIVE_VIRGL
        export LIBGL_ALWAYS_SOFTWARE=1
        start_x_display
        x_ready=0
        if wait_x_display; then x_ready=1; fi
    fi
fi
[ "$x_ready" = 1 ] || { echo 'GUI_SESSION: X server failed or timed out'; cat "$session/xvfb.log"; exit 4; }
echo "GUI_SESSION: root=${LINUXRUNNER_ENVIRONMENT:-current} distribution=$distro DISPLAY=$DISPLAY geometry=${width}x${height} backend=$(cat "$session/display-backend") interpreter-baseline"
echo "GUI_SESSION: stage=x11-ready socket=/tmp/.X11-unix/X$display polls=$i"
lr_stage display_init "server=$(cat "$session/display-backend")"
if [ "$mode" != desktop ]; then
# Session-wide focus policy for all X11 clients; no app-name/key special cases.
./focus-manager "$session/stop" > "$session/focus.log" 2>&1 & wpid=$!
i=0
# Up to 60 s: the focus manager retries while Xvfb starts listening (15 s
# timed out on a loaded Mac fixture; a busy phone can be as slow).
while ! grep -q 'FOCUS: ready' "$session/focus.log"; do
    kill -0 "$wpid" 2>/dev/null || { echo 'GUI_SESSION: focus manager failed'; cat "$session/focus.log"; exit 6; }
    [ ! -f "$session/stop" ] || exit 0
    i=$((i+1)); [ "$i" -lt 1200 ] || { echo 'GUI_SESSION: focus manager timeout'; exit 6; }; sleep .05
done
fi
if [ "$observer_ready" = yes ]; then
    ./window-observer 86400 "$session/window-state" "$session/stop" > "$session/window.log" 2>&1 & mpid=$!
fi
# Keyboard diagnostics only (support reports read keymap.log). Two X clients
# took ~5 s of interpreted startup before the desktop could begin; record them
# beside the session instead of in front of it.
{ setxkbmap -query; xmodmap -pm; } > "$session/keymap.log" 2>&1 &
xkb=-xkb
if [ -f "$session/xkb-mode" ] && [ "$(cat "$session/xkb-mode")" = noxkb ]; then xkb=-noxkb; fi
focus_policy=managed; [ "$mode" != desktop ] || focus_policy=window-manager
echo "GUI_SESSION: keyboard=$xkb focus=$focus_policy encoding=Hextile/Raw renderer=$([ "$xorg_gpu" = 1 ] && echo virgl-metal || echo software)"
# A Linux sockaddr_un path holds at most 107 bytes. A support-directory UUID
# path plus GVFS/Qt socket suffix exceeds it. Use a uniquely owned short path
# for every GUI mode, with restrictive permissions and no preexisting reuse.
runtime_dir=$(mktemp -d /tmp/lr-runtime.XXXXXXXXXX) || { echo 'GUI_SESSION: runtime-directory-create-failed'; exit 9; }
chmod 700 "$runtime_dir"
export XDG_RUNTIME_DIR="$runtime_dir"
echo "GUI_SESSION: runtime_directory=$XDG_RUNTIME_DIR (short Unix socket namespace)"
lr_stage session_environment
export SHELL="${SHELL:-/bin/sh}" LANG="${LANG:-C.UTF-8}"
if [ "$mode" = desktop ]; then export XDG_CURRENT_DESKTOP=LXDE DESKTOP_SESSION=LinuxRunner; fi
# Reusable session bus, when installed. This is not a systemd/system bus.
# Keep it foreground in an owned child so display shutdown also stops it.
if command -v dbus-daemon >/dev/null; then
    if [ "$mode" = desktop ]; then
        $setsid_cmd /bin/sh -c 'echo $$ > "$1/bus-group"; exec dbus-daemon --session --nofork --print-address' sh "$session" > "$session/bus.address" 2> "$session/bus.log" & bpid=$!
    else dbus-daemon --session --nofork --print-address > "$session/bus.address" 2> "$session/bus.log" & bpid=$!; fi
    i=0
    while [ ! -s "$session/bus.address" ] && kill -0 "$bpid" 2>/dev/null; do
        i=$((i+1)); [ "$i" -lt 100 ] || break; sleep .02
    done
    address=$(head -n 1 "$session/bus.address" 2>/dev/null || true)
    case "$address" in unix:*) export DBUS_SESSION_BUS_ADDRESS="$address"; echo 'GUI_SESSION: dbus_session=ready'
        if command -v dbus-update-activation-environment >/dev/null; then
            if dbus-update-activation-environment DISPLAY XAUTHORITY XDG_RUNTIME_DIR HOME PATH DBUS_SESSION_BUS_ADDRESS; then
                echo 'GUI_SESSION: dbus_activation_environment=PASS (explicit session variables, no systemd required)'
            else echo 'GUI_SESSION: dbus_activation_environment=FAIL; inspect bus.log'; fi
            [ "$native_xorg" != 1 ] || dbus-update-activation-environment LR_GUI_NATIVE_VIRGL
            if [ "$steamos_gpu" = 1 ]; then
                dbus-update-activation-environment LD_LIBRARY_PATH LIBGL_DRIVERS_PATH __EGL_VENDOR_LIBRARY_FILENAMES \
                    MESA_LOADER_DRIVER_OVERRIDE GALLIUM_DRIVER LR_STEAMOS_GPU QT_STYLE_OVERRIDE \
                    QT_XCB_GL_INTEGRATION QSG_RHI_BACKEND QSG_RHI_GL_USE_GLES || true
            fi
        fi;;
        *) echo 'GUI_SESSION: dbus_session=unavailable; inspect bus.log (applications still attempted)';;
    esac
else echo 'GUI_SESSION: dbus_session=not-installed'; fi
# Linux sound (desktop and app sessions): audio-session.sh runs PulseAudio,
# a low-latency recorder of its output and audio-relay, which offers the PCM
# only on the loopback port the app chose. Own process group, stopped below.
audio_port=
[ ! -s "$session/audio-port" ] || audio_port=$(cat "$session/audio-port")
case "$audio_port" in *[!0-9]*) audio_port=;; esac
if [ -n "$audio_port" ] && command -v pulseaudio >/dev/null && command -v parec >/dev/null && [ -x ./audio-relay ]; then
    $setsid_cmd /bin/sh ./audio-session.sh "$session" "$audio_port" > "$session/audio.log" 2>&1 & spid=$!
    echo "GUI_SESSION: audio=pulseaudio group=$spid"
elif [ -n "$audio_port" ]; then echo 'GUI_SESSION: audio=unavailable (Desktop > Install Desktop Support adds sound)'; fi
lr_stage dbus_audio
# Terminals of the same account join this desktop (DISPLAY, X authority,
# runtime directory, session bus); see desktop-env.sh. Private to the account.
if [ "$mode" = desktop ]; then
    desktop_env="$HOME/.cache/linuxrunner/desktop.env"
    if mkdir -p "$HOME/.cache/linuxrunner" && chmod 700 "$HOME/.cache/linuxrunner" &&
        ( umask 077; printf 'DISPLAY=%s\nXAUTHORITY=%s\nXDG_RUNTIME_DIR=%s\n' "$DISPLAY" "$XAUTHORITY" "$XDG_RUNTIME_DIR"
          [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] || printf 'DBUS_SESSION_BUS_ADDRESS=%s\n' "$DBUS_SESSION_BUS_ADDRESS"
          [ "${LR_GUI_NATIVE_VIRGL:-0}" != 1 ] || printf 'LR_GUI_NATIVE_VIRGL=1\n' ) > "$desktop_env.new" &&
        mv "$desktop_env.new" "$desktop_env"; then echo 'GUI_SESSION: terminal_desktop_environment=published'
    else rm -f "$desktop_env.new"; desktop_env=; echo 'GUI_SESSION: terminal_desktop_environment=unavailable'; fi
fi
# Only local authenticated RFB; ordinary X image operations, no guest/native SHM.
# Experimental input policy is session-scoped; legacy is the rollback/default.
input_mode=legacy
[ ! -f "$session/input-mode" ] || input_mode=$(cat "$session/input-mode")
input_option=
case "$input_mode" in
 legacy) ;;
 eager) input_option=-input_eagerly;;
 *) echo 'GUI_SESSION: invalid input mode (legacy or eager required)'; exit 2;;
esac
echo "GUI_INPUT: mode=$input_mode experimental=$([ "$input_mode" = eager ] && echo yes || echo no)"
# x11vnc update policy. default: poll every 25 ms, defer updates 16 ms, no
# XDAMAGE. threads (the app's "Low-latency input" switch) services client input
# on its own thread: Mac fixture click-to-repaint median 108 -> 50 ms, idle CPU
# +8%, keystrokes exact, but keys arriving one by one let Brave's omnibox
# autocomplete splice typed URLs (2 of 5 gate runs), so it stays opt-in.
# The others are latency experiments.
vnc_timing=default
[ "$xorg_gpu" != 1 ] || vnc_timing=adaptive
[ ! -f "$session/vnc-timing" ] || vnc_timing=$(cat "$session/vnc-timing")
if [ "$vnc_timing" = default ] && [ "$xorg_gpu" = 1 ]; then vnc_timing=adaptive; fi
case "$vnc_timing" in
 default|legacy) vnc_timing_options="-noxdamage -defer 16 -wait 25";;
 threads) vnc_timing_options="-noxdamage -defer 16 -wait 25 -threads";;
 fast) vnc_timing_options="-noxdamage -defer 5 -wait 10";;
 damage) vnc_timing_options="-defer 16 -wait 25";;
 fast-damage) vnc_timing_options="-defer 5 -wait 10";;
 # Poll at the idle rate, but -wait_ui divides the interval while input is
 # recent: interactive latency of "fast" without its idle polling cost.
 adaptive) vnc_timing_options="-noxdamage -defer 5 -wait 25 -wait_ui 2.5";;
 adaptive-slow) vnc_timing_options="-noxdamage -defer 5 -wait 40 -wait_ui 4";;
 balanced) vnc_timing_options="-noxdamage -defer 5 -wait 15";;
 threads-balanced) vnc_timing_options="-noxdamage -defer 5 -wait 15 -threads";;
 *) echo 'GUI_SESSION: invalid vnc timing'; exit 2;;
esac
# GPU desktops whose viewer reads the virtual GPU's scanout directly
# (direct-scanout): x11vnc then mainly carries input. Poll the screen at
# 10 Hz (RFB stays a working fallback) and every 20 ms while input is recent:
# x11vnc reads client input only between polls, so a slower rate during input
# delays the mouse by up to the poll interval.
if [ "$xorg_gpu" = 1 ] && [ "$(cat "$session/direct-scanout" 2>/dev/null || true)" = enabled ]; then
    # While a button is held (window drags, scrolling by drag) the screen is
    # not polled at all (-nodragging), and x11vnc's drag heuristics, which
    # query window geometry on every motion event, are off: the picture comes
    # from the GPU scanout, so x11vnc only forwards the pointer then.
    vnc_timing_options="-noxdamage -defer 20 -wait 100 -wait_ui 5 -nodragging -nowireframe -noscrollcopyrect"
    # Measurement only (A/B runs): the previous direct-scanout options.
    [ ! -f "$session/vnc-direct-legacy" ] || vnc_timing_options="-noxdamage -defer 20 -wait 100 -wait_ui 5"
    echo 'GUI_VNC: direct GPU scanout presentation requested; x11vnc polls at input rate only, never while dragging'
fi
echo "GUI_VNC: timing=$vnc_timing options=$vnc_timing_options"
vnc_lifetime="-once -timeout 60"
# -shared: RDP Mode's local bridge (modes.sh) views the same desktop
# alongside the app; still localhost-only and password protected.
[ "$mode" != desktop ] || vnc_lifetime="-forever -shared"
# Clipboard: only the CLIPBOARD selection (explicit copy, e.g. Ctrl+C) is
# offered to the app, which keeps it until the user copies it to iOS; PRIMARY
# (mere selection) is not synced.
# Cursor shapes go to the app (RFB Cursor pseudo-encoding), which draws the
# pointer itself: x11vnc did not repaint a framebuffer-drawn cursor when the
# app's own touchpad moved it. Viewers without cursor-shape support still get
# x11vnc's drawn cursor.
# KMS compositors (Hyprland; Wayfire on the GPU) draw their own pointer into
# the output the bridge shows: x11vnc must not paint a second one.
vnc_cursor_option=
case "$mode:$(cat "$session/desktop-environment" 2>/dev/null)" in
    desktop:hyprland) if command -v Hyprland >/dev/null && [ -c /dev/dri/card0 ]; then vnc_cursor_option=-nocursor; fi;;
    desktop:wayfire) if [ -c /dev/dri/card1 ] && command -v wayfire >/dev/null; then vnc_cursor_option=-nocursor; fi;;
esac
[ -z "$vnc_cursor_option" ] || echo 'GUI_SESSION: pointer=compositor (x11vnc draws none)'
start_transport() {
    # A login/profile hook can inherit the previous desktop's Wayland socket.
    # x11vnc 0.9.17 rejects even an explicit Xvfb display when that variable is
    # present. Isolate only this X11 capture process; compositor/client Wayland
    # state belongs to their own process trees and must remain available.
    (
        unset WAYLAND_DISPLAY
        export XDG_SESSION_TYPE=x11
        echo 'GUI_TRANSPORT: backend=x11 WAYLAND_DISPLAY=unset'
        exec $capture_launcher "$(command -v x11vnc)" -norc -display "$DISPLAY" -auth "$XAUTHORITY" -localhost -no6 -rfbport "$port" -passwdfile "$session/password" $vnc_lifetime $vnc_shm_option $vnc_timing_options -noxrecord -noscr -noprimary $vnc_cursor_option -nolookup $input_option "$xkb"
    ) >> "$session/display.log" 2>&1 & vpid=$!
}
: > "$session/display.log"; start_transport
# Diagnostic identity for this owned child; consumers must recheck both its
# parent and start time before signalling it (a PID alone can be reused).
capture_start=$(sed 's/.*) //' "/proc/$vpid/stat" 2>/dev/null | cut -d ' ' -f 20)
[ -z "$capture_start" ] || printf '%s %s %s\n' "$vpid" "$$" "$capture_start" > "$session/capture-process"
echo "GUI_SESSION: stage=vnc-started port=$port"
lr_stage transport_init "transport=x11vnc"
if [ "$mode" = test ]; then ./gui-test > "$session/application.log" 2>&1 &
elif [ "$mode" = xterm ]; then xterm -geometry 80x24+0+0 -fn fixed -xrm 'XTerm*renderFont: false' > "$session/application.log" 2>&1 &
elif [ "$mode" = qt ]; then
    [ -x ./qt-test ] || { echo 'GUI_SESSION: Qt support missing; run Install Qt Support'; exit 7; }
    QT_QPA_PLATFORM=xcb ./qt-test > "$session/application.log" 2>&1 &
elif [ "$mode" = desktop ]; then
    # Desktop components and everything launched from the desktop inherit the
    # graphics routing; Xvfb and x11vnc above were started without it.
    ( . ./gpu-env.sh; lr_gpu_route "$LR_GUI_GPU_MODE" "$PWD" "$session/gpu-stats"
      exec $setsid_cmd /bin/sh -c 'echo $$ > "$1/application-group"; exec /bin/sh ./desktop-components.sh "$1"' sh "$session" ) > "$session/application.log" 2>&1 &
else
    [ -f "$session/command.sh" ] || { echo 'GUI_SESSION: launch configuration missing'; exit 8; }
    $setsid_cmd /bin/sh -c 'echo $$ > "$1/application-group"; exec /bin/sh "$1/command.sh"' sh "$session" > "$session/application.log" 2>&1 &
fi
apid=$!
case "$mode" in custom|desktop) appgroup=$apid;; esac
echo "GUI_SESSION: application started mode=$mode"
lr_stage application_started "mode=$mode desktop=$(cat "$session/desktop-environment" 2>/dev/null || echo none)"
# A launcher may hand off to a child and exit successfully. Keep its owned
# process group, rather than its initial PID, as the custom session lifetime.
application_live() {
    if [ -n "$apid" ]; then
        kill -0 "$apid" 2>/dev/null && return 0
        code=0; wait "$apid" || code=$?; apid=
        echo "GUI_SESSION: application leader exited status=$code (128+ may indicate signal; see application.log)"
        app_exit_code=$code
    fi
    [ -n "$appgroup" ] && [ "$appgroup" -gt 1 ] || return 1
    [ "$(cat "$session/application-group" 2>/dev/null || true)" = "$appgroup" ] || return 1
    group_kill -0 "-$appgroup" 2>/dev/null || return 1
    # Exclude zombies; a terminated orphan must not keep the viewer alive.
    ps -o pgid,stat | awk -v group="$appgroup" '$1 == group && $2 !~ /^Z/ { alive=1 } END { exit !alive }'
}
# The session ends when the user stops it, the desktop/application exits or the
# display server exits. The display transport (x11vnc) alone ending is not the
# desktop ending: while the X server and the desktop run it is restarted (at
# most 3 times), and the viewer reconnects to the same port.
# Every end is reported as DESKTOP_EXIT component=… exit_code=… reason=….
lr_exit() { echo "DESKTOP_EXIT: component=$1 exit_code=${2:-unknown} reason=$3"; }
lr_status() { code=0; wait "$1" 2>/dev/null || code=$?; if [ "$code" -gt 128 ] && [ "$code" -lt 160 ]; then echo "$code signal=$((code - 128))"; else echo "$code"; fi; }
transport_restarts=0 app_exit_code=
while :; do
    while [ ! -f "$session/stop" ] && application_live && kill -0 "$xpid" 2>/dev/null && kill -0 "$vpid" 2>/dev/null && { [ "$mode" = desktop ] || kill -0 "$wpid" 2>/dev/null; }; do sleep .2; done
    if [ -f "$session/stop" ]; then lr_exit session 0 user-stop; break; fi
    if ! application_live; then
        lr_exit "${mode}-application" "${app_exit_code:-unknown}" "application-exited (its log: application.log; compositor logs in the session directory)"; break
    fi
    if ! kill -0 "$xpid" 2>/dev/null; then
        lr_exit display-server "$(lr_status "$xpid")" display-server-exited; tail -n 20 "$session/xvfb.log" 2>/dev/null | sed 's/^/XVFB: /'; break
    fi
    if [ "$mode" != desktop ] && ! kill -0 "$wpid" 2>/dev/null; then
        lr_exit focus-manager "$(lr_status "$wpid")" focus-manager-exited; tail -n 10 "$session/focus.log" 2>/dev/null | sed 's/^/FOCUS: /'; break
    fi
    # Only the transport ended.
    status=$(lr_status "$vpid"); tail -n 10 "$session/display.log" 2>/dev/null | sed 's/^/X11VNC: /'
    if [ "$mode" = desktop ] && [ "$transport_restarts" -lt 3 ]; then
        transport_restarts=$((transport_restarts + 1))
        lr_exit transport "$status" "transport-exited; restarting it ($transport_restarts/3), desktop kept"
        start_transport; continue
    fi
    lr_exit transport "$status" transport-failed; break
done
if application_live; then echo 'GUI_SESSION: display disconnected'
else echo 'GUI_SESSION: application process group ended'; fi
