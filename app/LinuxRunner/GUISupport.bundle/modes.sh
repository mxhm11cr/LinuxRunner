#!/bin/sh
[ ! -d /run/current-system/sw/bin ] || . "${0%/*}/nixos-path.sh"  # NixOS: commands live in Nix profiles
# LinuxRunner Modes (Settings > Modes): opt-in services, run as root.
#   modes.sh status              write modes-status for the app
#   modes.sh start rdp|ssh       start a mode in the background
#   modes.sh start liftoff|pocket <user>   Liftoff (~/Sites on :8080) and
#                                Pocket Cloud (~/Pocket Cloud over WebDAV on
#                                :8081), run as that Linux user
#   modes.sh stop <mode>         stop it
#   modes.sh agent <user> [claude|codex|opencode [new|continue [<id>]]]
#                                start that agent as <user>, or without one the
#                                launcher's menu; continue: Claude's last chat;
#                                id: Claude's hooks report to the app in
#                                iphone-requests/agent-<id>.status
#   modes.sh start jellyfin|audiobookshelf|filebrowser|syncthing <user> [folder]
#                                self-hosted services, run as that user; folder
#                                is relative to the user's home
# Nothing here starts by itself; the app runs it only when the user asks.
# RDP Mode shares the desktop that is already running (its local, password
# protected VNC bridge) through xrdp; the RDP password is that desktop's
# session password, shown in the app and typed on xrdp's own login screen
# (no autorun: Remote Desktop clients do not pass their saved password to
# xrdp without NLA, which xrdp's VNC sessions do not use). SSH Mode uses the Linux users' own
# passwords; root login is refused.
set -u
cd "$(dirname "$0")" || exit 1
state=/run/linuxrunner-modes
# The iphone command for every Linux user (see support-common.sh).
if [ "$(id -u)" = 0 ] && [ -f ./iphone.sh ]; then
    cmp -s ./iphone.sh /usr/local/bin/iphone 2>/dev/null || { mkdir -p /usr/local/bin && cp ./iphone.sh /usr/local/bin/iphone.new && chmod 755 /usr/local/bin/iphone.new && mv -f /usr/local/bin/iphone.new /usr/local/bin/iphone; } 2>/dev/null
    chmod a+x /home/mobile /home/mobile/Downloads .. . 2>/dev/null
    mkdir -p ./iphone-requests 2>/dev/null && chmod 1777 ./iphone-requests 2>/dev/null
fi
mkdir -p "$state" && chmod 700 "$state"
# Node.js keeps compiled modules between starts when NODE_COMPILE_CACHE is set
# (Node 22.1+; older versions ignore it): on LinuxRunner a Node program's start
# is dominated by compiling its JavaScript (Audiobookshelf: 44 s to 25 s).
# For every user's login shells: AI agents, npm tools, servers started by hand.
if [ "$(id -u)" = 0 ] && [ -d /etc/profile.d ]; then
    node_profile='export NODE_COMPILE_CACHE="${NODE_COMPILE_CACHE:-${HOME:-/tmp}/.cache/node-compile-cache}"'
    [ "$(cat /etc/profile.d/linuxrunner-node.sh 2>/dev/null)" = "$node_profile" ] ||
        { printf '%s\n' "$node_profile" > /etc/profile.d/linuxrunner-node.sh.new && chmod 644 /etc/profile.d/linuxrunner-node.sh.new &&
          mv -f /etc/profile.d/linuxrunner-node.sh.new /etc/profile.d/linuxrunner-node.sh; } 2>/dev/null
fi
rdp_port=3389 ssh_port=2222 liftoff_port=8080 pocket_port=8081
jellyfin_port=8096 audiobookshelf_port=13378 filebrowser_port=8082 syncthing_port=8384 codeserver_port=8090 plex_port=32400 pihole_port=8053
services='jellyfin audiobookshelf filebrowser syncthing codeserver plex pihole'
have() { command -v "$1" >/dev/null 2>&1; }
alive() { [ -s "$state/$1.pid" ] && kill -0 "$(cat "$state/$1.pid")" 2>/dev/null; }

# Port of the running desktop's x11vnc (newest session whose x11vnc is alive).
desktop_port() {
    for port_file in $(ls -t session-*/port 2>/dev/null); do
        port=$(cat "$port_file" 2>/dev/null) || continue
        for cmdline in /proc/[0-9]*/cmdline; do
            tr '\0' ' ' < "$cmdline" 2>/dev/null | grep -q "x11vnc.*-rfbport $port " && { echo "$port"; return 0; }
        done
    done
    return 1
}

write_status() {
    {
        if have xrdp; then echo rdp_installed=1; fi
        if [ -x /usr/sbin/sshd ]; then echo ssh_installed=1; fi
        agents=
        for command in claude codex opencode; do have "$command" && agents="$agents $command"; done
        echo "agents=${agents# }"
        if alive rdp; then echo "rdp=running port=$rdp_port"; else echo rdp=stopped; fi
        if alive ssh; then echo "ssh=running port=$ssh_port"; else echo ssh=stopped; fi
        for m in liftoff pocket arcadia; do [ -f "/var/lib/linuxrunner/mode-$m" ] && echo "${m}_installed=1"; done
        if alive liftoff; then echo "liftoff=running port=$liftoff_port"; else echo liftoff=stopped; fi
        if alive pocket; then
            echo "pocket=running port=$pocket_port user=linuxrunner password=$(cat "$state/pocket.password" 2>/dev/null) folder=$(tr ' ' '+' < "$state/pocket.folder" 2>/dev/null)"
            if alive pocket-smb; then echo "pocket_smb=running user=$(sed -n 's/^ *valid users = //p' /var/lib/linuxrunner/samba/smb.conf 2>/dev/null)"; else echo pocket_smb=stopped; fi
        else echo pocket=stopped; fi
        [ ! -x /usr/sbin/smbd ] || echo pocket_smb_installed=1
        if port=$(desktop_port); then echo "desktop=running vnc_port=$port"; else echo desktop=stopped; fi
        for m in $services; do
            [ -f "/var/lib/linuxrunner/mode-$m" ] && echo "${m}_installed=1"
            eval "port=\$${m}_port"
            if alive "$m"; then
                echo "$m=running port=$port folder=$(tr ' ' '+' < "$state/$m.folder" 2>/dev/null) $(usage "$m")"
            elif [ -s "$state/$m.failed" ]; then echo "$m=failed reason=$(cat "$state/$m.failed")"
            else echo "$m=stopped"; fi
        done
        [ ! -s "$state/filebrowser.secret" ] || echo "filebrowser_login=admin password=$(cat "$state/filebrowser.secret")"
        [ ! -s "$state/syncthing.secret" ] || echo "syncthing_login=linuxrunner password=$(cat "$state/syncthing.secret")"
        [ ! -f /var/lib/linuxrunner/mode-tailscale ] || echo tailscale_installed=1
        if alive tailscale; then echo tailscale=running; tailscale_status; elif [ -s "$state/tailscale.failed" ]; then echo "tailscale=failed reason=$(cat "$state/tailscale.failed")"; else echo tailscale=stopped; fi
        [ ! -s "$state/pihole.secret" ] || echo "pihole_login=admin password=$(cat "$state/pihole.secret") dns=$(cat "$state/pihole.dns" 2>/dev/null || echo checking) blocklist=$(cat "$state/pihole.gravity" 2>/dev/null || echo none)"
        [ ! -s "$state/codeserver.secret" ] || echo "codeserver_login=password password=$(cat "$state/codeserver.secret")"
        [ ! -s "$state/jellyfin.transcoding" ] || echo "jellyfin_transcoding=$(cat "$state/jellyfin.transcoding")"
        true   # the block's status decides whether modes-status is replaced
    } > modes-status.tmp && mv modes-status.tmp modes-status
    # Service logs for the Desktop Report (no passwords are logged).
    for m in rdp ssh liftoff pocket pocket-smb tailscale $services; do [ -f "$state/$m.log" ] && { echo "== $m"; tail -n 60 "$state/$m.log"; }; done > modes.log 2>/dev/null
    [ ! -f /var/log/xrdp-linuxrunner.log ] || { echo "== xrdp"; tail -n 80 /var/log/xrdp-linuxrunner.log; } >> modes.log
    cat modes-status
}

start_rdp() {
    have xrdp || { echo 'MODES: rdp=FAIL reason=not-installed'; return 1; }
    port=$(desktop_port) || { echo 'MODES: rdp=FAIL reason=desktop-not-running'; return 1; }
    alive rdp && kill "$(cat "$state/rdp.pid")" 2>/dev/null
    mkdir -p /etc/xrdp /run/xrdp /var/run/xrdp
    # TLS identity (self-signed, made on this device) and the legacy RDP keys.
    if [ ! -s /etc/xrdp/cert.pem ] || [ ! -s /etc/xrdp/key.pem ]; then
        have openssl && openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj /CN=LinuxRunner \
            -keyout /etc/xrdp/key.pem -out /etc/xrdp/cert.pem >/dev/null 2>&1
        chmod 600 /etc/xrdp/key.pem 2>/dev/null
    fi
    [ -s /etc/xrdp/rsakeys.ini ] || { have xrdp-keygen && xrdp-keygen xrdp /etc/xrdp/rsakeys.ini >/dev/null 2>&1; }
    # LinuxRunner's own configuration; the distribution's xrdp.ini is kept.
    # ip=::ffff:127.0.0.1: xrdp turns "127.0.0.1" into IPv6 ::1, where the
    # desktop's x11vnc (-localhost -no6) does not listen; the IPv4-mapped
    # form reaches its IPv4 loopback socket.
    cat > /etc/xrdp/linuxrunner.ini <<EOF
[Globals]
ini_version=1
fork=true
port=$rdp_port
tcp_nodelay=true
tcp_keepalive=true
security_layer=negotiate
crypt_level=high
certificate=/etc/xrdp/cert.pem
key_file=/etc/xrdp/key.pem
ssl_protocols=TLSv1.2, TLSv1.3
allow_channels=true
allow_multimon=false
bitmap_cache=true
bitmap_compression=true
bulk_compression=true
max_bpp=24
new_cursors=true
use_fastpath=both
ls_title=LinuxRunner Desktop - enter the password shown in LinuxRunner
[Logging]
LogFile=/var/log/xrdp-linuxrunner.log
LogLevel=INFO
EnableSyslog=false
[Channels]
rdpdr=false
rdpsnd=false
drdynvc=false
cliprdr=true
rail=false
xrdpvr=false
[LinuxRunner]
name=LinuxRunner Desktop
lib=libvnc.so
ip=::ffff:127.0.0.1
port=$port
username=na
password=ask
EOF
    chmod 600 /etc/xrdp/linuxrunner.ini
    setsid nohup xrdp --nodaemon --config /etc/xrdp/linuxrunner.ini > "$state/rdp.log" 2>&1 < /dev/null &
    echo $! > "$state/rdp.pid"
    sleep 2
    alive rdp || { echo 'MODES: rdp=FAIL reason=xrdp-exited'; tail -n 5 "$state/rdp.log"; return 1; }
    echo "MODES: rdp=PASS port=$rdp_port desktop_vnc_port=$port"
}

start_ssh() {
    [ -x /usr/sbin/sshd ] || { echo 'MODES: ssh=FAIL reason=not-installed'; return 1; }
    alive ssh && kill "$(cat "$state/ssh.pid")" 2>/dev/null
    mkdir -p /run/sshd && chmod 755 /run/sshd
    ssh-keygen -A >/dev/null 2>&1
    setsid nohup /usr/sbin/sshd -D -e -p "$ssh_port" -o PermitRootLogin=no -o PasswordAuthentication=yes \
        -o PidFile="$state/sshd.pid" > "$state/ssh.log" 2>&1 < /dev/null &
    echo $! > "$state/ssh.pid"
    sleep 2
    alive ssh || { echo 'MODES: ssh=FAIL reason=sshd-exited'; tail -n 5 "$state/ssh.log"; return 1; }
    echo "MODES: ssh=PASS port=$ssh_port"
}

# Run a command as a Linux user in its own session (process group); prints the pid.
as_user() { # user log command
    user=$1 log=$2; shift 2
    if [ "$user" = root ]; then setsid nohup /bin/sh -c "$*" > "$log" 2>&1 < /dev/null &
    else setsid nohup su -l "$user" -s /bin/sh -c "$*" > "$log" 2>&1 < /dev/null &
    fi
    echo $!
}
user_home() { home=$(getent passwd "$1" 2>/dev/null | cut -d: -f6); [ -n "$home" ] || home=/root; echo "$home"; }

start_liftoff() {
    user=$1; home=$(user_home "$user")
    have python3 || { echo 'MODES: liftoff=FAIL reason=not-installed'; return 1; }
    stop_mode liftoff > /dev/null
    if [ ! -d "$home/Sites" ]; then
        mkdir -p "$home/Sites"
        cp ./liftoff-index.html "$home/Sites/index.html" 2>/dev/null
        [ "$user" = root ] || chown -R "$user:" "$home/Sites" 2>/dev/null
    fi
    as_user "$user" "$state/liftoff.log" "cd '$home/Sites' && exec python3 -m http.server $liftoff_port --bind 0.0.0.0" > "$state/liftoff.pid"
    sleep 3
    alive liftoff || { echo 'MODES: liftoff=FAIL reason=server-exited'; tail -n 5 "$state/liftoff.log"; return 1; }
    echo "MODES: liftoff=PASS port=$liftoff_port"
}

start_pocket() {
    user=$1; home=$(user_home "$user")
    venv=/opt/linuxrunner/pocket-cloud
    [ -x "$venv/bin/wsgidav" ] || { echo 'MODES: pocket=FAIL reason=not-installed'; return 1; }
    stop_mode pocket > /dev/null; stop_mode pocket-smb > /dev/null
    sub=${2:-Pocket Cloud}
    folder=$(service_folder "$user" "Pocket Cloud" "$sub"); sub=${folder#$home/}
    printf '%s\n' "$sub" > "$state/pocket.folder"
    # One password for the NAS, kept until the user asks for a new one
    # (modes.sh pocket-password), so computers can save it.
    secret=/var/lib/linuxrunner/pocket.password
    if [ ! -s "$secret" ]; then
        mkdir -p /var/lib/linuxrunner
        random_secret 12 > "$secret.new" && [ -s "$secret.new" ] && mv "$secret.new" "$secret" || { echo 'MODES: pocket=FAIL reason=no-random'; return 1; }
        chmod 600 "$secret"
    fi
    password=$(cat "$secret")
    cp "$secret" "$state/pocket.password"; chmod 600 "$state/pocket.password"
    config=/run/linuxrunner-pocket.yaml
    {
        echo 'host: 0.0.0.0'; echo "port: $pocket_port"; echo 'server: cheroot'
        echo 'provider_mapping:'; echo "  \"/\": \"$folder\""
        echo 'http_authenticator:'; echo '  domain_controller: null'; echo '  accept_basic: true'; echo '  accept_digest: true'; echo '  default_to_digest: true'
        echo 'simple_dc:'; echo '  user_mapping:'; echo '    "*":'; echo '      "linuxrunner":'; echo "        password: \"$password\""
        echo 'dir_browser:'; echo '  enable: true'
        echo 'verbose: 2'
    } > "$config"
    [ "$user" = root ] || chown "$user:" "$config"; chmod 600 "$config"
    as_user "$user" "$state/pocket.log" "exec $venv/bin/wsgidav --config=$config" > "$state/pocket.pid"
    # SMB (Samba) for Finder, Windows and the Files app, when installed. The
    # SMB login is the Linux user with the same password.
    if [ -x /usr/sbin/smbd ] && [ "$user" != root ]; then
        smb=/var/lib/linuxrunner/samba; mkdir -p "$smb/private" "$smb/lock" "$smb/state" "$smb/cache" "$state/samba" "$state/samba/ncalrpc" /run/samba
        cat > "$smb/smb.conf" <<EOF
[global]
    server string = LinuxRunner
    netbios name = LINUXRUNNER
    server role = standalone server
    workgroup = WORKGROUP
    security = user
    map to guest = never
    smb ports = 445 4450
    disable netbios = yes
    server min protocol = SMB2_10
    load printers = no
    printing = bsd
    printcap name = /dev/null
    disable spoolss = yes
    passdb backend = tdbsam:$smb/private/passdb.tdb
    private dir = $smb/private
    lock directory = $smb/lock
    state directory = $smb/state
    cache directory = $smb/cache
    pid directory = $state/samba
    ncalrpc dir = $state/samba/ncalrpc
    log file = $state/pocket-smb.log
    max log size = 200
    unix extensions = no
    ea support = no
    store dos attributes = no
    # LinuxRunner: plain synchronous file access (no kernel leases, share
    # modes, POSIX byte-range locks, sendfile or async I/O helpers).
    kernel oplocks = no
    kernel share modes = no
    posix locking = no
    use sendfile = no
    aio read size = 0
    aio write size = 0
    strict allocate = no
    strict sync = no
    change notify = no
    kernel change notify = no
    log level = 1
    oplocks = yes
    level2 oplocks = yes
[Pocket Cloud]
    path = $folder
    valid users = $user
    force user = $user
    read only = no
    browseable = yes
    create mask = 0644
    directory mask = 0755
EOF
        printf '%s\n%s\n' "$password" "$password" | smbpasswd -c "$smb/smb.conf" -s -a "$user" > "$state/pocket-smb.log" 2>&1
        setsid nohup /usr/sbin/smbd --foreground --no-process-group --configfile="$smb/smb.conf" >> "$state/pocket-smb.log" 2>&1 < /dev/null &
        echo $! > "$state/pocket-smb.pid"
    fi
    sleep 5
    alive pocket || { echo 'MODES: pocket=FAIL reason=server-exited'; tail -n 5 "$state/pocket.log"; return 1; }
    alive pocket-smb && echo "MODES: pocket-smb=PASS user=$user" || { [ -x /usr/sbin/smbd ] && echo 'MODES: pocket-smb=FAIL'; }
    echo "MODES: pocket=PASS port=$pocket_port"
}

# Memory and CPU time of a service's process group (its session): rss_mb is
# resident memory now, cpu_s the CPU seconds used since it started (the app
# turns successive values into a percentage).
usage() {
    pgid=$(cat "$state/$1.pid"); rss=0 ticks=0
    for stat in /proc/[0-9]*/stat; do
        read -r line < "$stat" 2>/dev/null || continue
        rest=${line##*) }; set -- $rest
        [ "${3:-}" = "$pgid" ] || continue
        ticks=$((ticks + ${12:-0} + ${13:-0}))
        dir=${stat%/stat}; kb=$(sed -n 's/^VmRSS: *\([0-9]*\).*/\1/p' "$dir/status" 2>/dev/null)
        rss=$((rss + ${kb:-0}))
    done
    hz=$(getconf CLK_TCK 2>/dev/null || echo 100)
    echo "rss_mb=$((rss / 1024)) cpu_s=$((ticks / hz))"
}
# A folder below the user's home: letters, digits, space and ._-/, no "..".
service_folder() { # user default [requested]
    folder=${3:-$2}
    home=$(user_home "$1")
    # An external drive or Files folder shared at /mnt/<name> (Settings ›
    # File Sharing) is used as it is; it is not created or re-owned.
    case "$folder" in
        /mnt/*) case "$folder" in *..*|*[!A-Za-z0-9\ ._/-]*) folder=$2;; *) [ -d "$folder" ] && { echo "$folder"; return; }; folder=$2;; esac;;
        *..*|/*|*[!A-Za-z0-9\ ._/-]*) folder=$2;;
    esac
    path="$home${folder:+/$folder}"
    mkdir -p "$path" && { [ "$1" = root ] || chown "$1:" "$path" 2>/dev/null; }
    echo "$path"
}
random_secret() { tr -dc 'A-HJ-NP-Za-km-z2-9' < /dev/urandom 2>/dev/null | head -c "${1:-16}"; }
# Wait until the service answers on its port (or exits); seconds as $3.
wait_http() { # mode port seconds
    i=0
    while [ $i -lt "$3" ]; do
        alive "$1" || return 1
        # Ready = an answer that is not 5xx (Jellyfin answers 503 while it starts).
        if have curl; then http_code=$(curl -s -o /dev/null -w '%{http_code}' --max-time 3 "http://127.0.0.1:$2/" 2>/dev/null)
        elif have python3; then http_code=$(python3 -c "
import urllib.request as u, urllib.error as e
try: print(u.urlopen('http://127.0.0.1:$2/', timeout=3).status)
except e.HTTPError as x: print(x.code)
except Exception: print(0)" 2>/dev/null)
        else http_code=0; fi
        case "${http_code:-0}" in 0|000|5??) ;; *) return 0;; esac
        sleep 2; i=$((i + 2))
    done
    return 2
}
service_started() { # mode port seconds
    : > "$state/$1.failed"
    wait_http "$1" "$2" "$3"; rc=$?
    if [ $rc = 1 ]; then echo exited > "$state/$1.failed"; echo "MODES: $1=FAIL reason=exited"; tail -n 8 "$state/$1.log"; return 1; fi
    [ $rc = 0 ] && echo "MODES: $1=PASS port=$2" || echo "MODES: $1=STARTING port=$2"
}

start_jellyfin() {
    user=$1; home=$(user_home "$user")
    [ -x /usr/lib/jellyfin/bin/jellyfin ] || { echo 'MODES: jellyfin=FAIL reason=not-installed'; return 1; }
    stop_mode jellyfin > /dev/null
    media=$(service_folder "$user" Media "${2:-}"); echo "${media#$home/}" > "$state/jellyfin.folder"
    data="$home/.local/share/jellyfin"; mkdir -p "$data" "$home/.cache/jellyfin"; [ "$user" = root ] || chown -R "$user:" "$data" "$home/.cache/jellyfin" 2>/dev/null
    # Transcoding: Jellyfin's FFmpeg in software. LinuxRunner exposes no video
    # decoder or encoder hardware to Linux, so hardware acceleration stays off.
    ffmpeg=/usr/lib/jellyfin-ffmpeg/ffmpeg
    if "$ffmpeg" -hide_banner -loglevel error -f lavfi -i testsrc=duration=0.2:size=64x64:rate=5 -c:v libx264 -f null - >/dev/null 2>&1; then
        echo software-h264 > "$state/jellyfin.transcoding"
    else echo unavailable > "$state/jellyfin.transcoding"; fi
    # .NET: bounded GC heap (LinuxRunner shares iOS's memory limit) and no
    # write-xor-execute double mapping of generated code.
    as_user "$user" "$state/jellyfin.log" "DOTNET_GCHeapHardLimit=0x30000000 DOTNET_EnableWriteXorExecute=0 DOTNET_TieredPGO=0 \
        exec /usr/lib/jellyfin/bin/jellyfin --datadir '$data' --cachedir '$home/.cache/jellyfin' --webdir /usr/share/jellyfin/web --ffmpeg $ffmpeg" > "$state/jellyfin.pid"
    service_started jellyfin $jellyfin_port 300
}

start_audiobookshelf() {
    user=$1; home=$(user_home "$user"); app=/opt/linuxrunner/audiobookshelf
    [ -f "$app/dist-server/index.js" ] || { echo 'MODES: audiobookshelf=FAIL reason=not-installed'; return 1; }
    stop_mode audiobookshelf > /dev/null
    books=$(service_folder "$user" Audiobooks "${2:-}"); echo "${books#$home/}" > "$state/audiobookshelf.folder"
    service_folder "$user" Podcasts > /dev/null
    data="$home/.local/share/audiobookshelf"; mkdir -p "$data/config" "$data/metadata"; [ "$user" = root ] || chown -R "$user:" "$data" 2>/dev/null
    node=$(cat "$app/.linuxrunner-node" 2>/dev/null); [ -x "$node" ] || node=$(command -v node)
    # Audiobookshelf accepts only FFmpeg 5.1 and checks every candidate with
    # "ffmpeg -version" at each start (tens of seconds here), then downloads
    # its own static 5.1 builds into its folder. Once those passed its own
    # check (marker below), they are named directly and the check is skipped.
    # Node's compile cache keeps compiled modules between starts.
    binaries="FFMPEG_PATH=$(command -v ffmpeg) FFPROBE_PATH=$(command -v ffprobe)"
    if [ -s "$app/.linuxrunner-binaries" ] && [ -x "$app/ffmpeg" ] && [ -x "$app/ffprobe" ]; then
        binaries="SKIP_BINARIES_CHECK=1 FFMPEG_PATH=$app/ffmpeg FFPROBE_PATH=$app/ffprobe"
        [ ! -f "$app/libnusqlite3.so" ] || binaries="$binaries NUSQLITE3_PATH=$app/libnusqlite3.so"
    fi
    mkdir -p "$data/compile-cache"; [ "$user" = root ] || chown "$user:" "$data/compile-cache" 2>/dev/null
    as_user "$user" "$state/audiobookshelf.log" "cd $app && PORT=$audiobookshelf_port HOST=0.0.0.0 NODE_ENV=production SOURCE=linuxrunner \
        CONFIG_PATH='$data/config' METADATA_PATH='$data/metadata' NODE_COMPILE_CACHE='$data/compile-cache' $binaries \
        exec $node dist-server/index.js" > "$state/audiobookshelf.pid"
    service_started audiobookshelf $audiobookshelf_port 240 || return 1
    if [ ! -s "$app/.linuxrunner-binaries" ] && grep -q 'Found valid executable ffmpeg at /opt/linuxrunner/audiobookshelf/ffmpeg' "$state/audiobookshelf.log" &&
        grep -q 'Found valid executable ffprobe at /opt/linuxrunner/audiobookshelf/ffprobe' "$state/audiobookshelf.log"; then
        echo "ffmpeg ffprobe validated $(date +%F)" > "$app/.linuxrunner-binaries"
    fi
}

start_filebrowser() {
    user=$1; home=$(user_home "$user"); bin=/opt/linuxrunner/filebrowser/filebrowser
    [ -x "$bin" ] || { echo 'MODES: filebrowser=FAIL reason=not-installed'; return 1; }
    stop_mode filebrowser > /dev/null
    root=$(service_folder "$user" "" "${2:-}"); echo "${root#$home}" | sed 's#^/##' > "$state/filebrowser.folder"
    config="$home/.config/linuxrunner-filebrowser"; db="$config/filebrowser.db"; mkdir -p "$config"
    # The admin password is made here once and kept with the database.
    if [ ! -s "$db" ] || [ ! -s "$config/admin-password" ]; then
        secret=$(random_secret 16); [ -n "$secret" ] || { echo 'MODES: filebrowser=FAIL reason=no-random'; return 1; }
        mv -f "$db" "$db.old" 2>/dev/null
        "$bin" -d "$db" config init > "$state/filebrowser.log" 2>&1 && "$bin" -d "$db" users add admin "$secret" --perm.admin >> "$state/filebrowser.log" 2>&1 ||
            { echo setup > "$state/filebrowser.failed"; echo 'MODES: filebrowser=FAIL reason=setup'; tail -n 5 "$state/filebrowser.log"; return 1; }
        printf '%s\n' "$secret" > "$config/admin-password"; chmod 600 "$config/admin-password"
    fi
    cp "$config/admin-password" "$state/filebrowser.secret" 2>/dev/null; chmod 600 "$state/filebrowser.secret" 2>/dev/null
    [ "$user" = root ] || chown -R "$user:" "$config" 2>/dev/null
    as_user "$user" "$state/filebrowser.log" "exec $bin -d '$db' -a 0.0.0.0 -p $filebrowser_port -r '$root'" > "$state/filebrowser.pid"
    service_started filebrowser $filebrowser_port 90
}

start_syncthing() {
    user=$1; home=$(user_home "$user")
    have syncthing || { echo 'MODES: syncthing=FAIL reason=not-installed'; return 1; }
    stop_mode syncthing > /dev/null
    folder=$(service_folder "$user" Sync "${2:-}"); echo "${folder#$home/}" > "$state/syncthing.folder"
    config="$home/.config/syncthing"; mkdir -p "$config"; [ "$user" = root ] || chown "$user:" "$config" 2>/dev/null
    secret_file="$config/linuxrunner-gui-password"
    if [ ! -s "$secret_file" ]; then
        secret=$(random_secret 16)
        # The web interface is reachable on the Wi-Fi: give it a login.
        if [ "$user" = root ]; then syncthing generate --home="$config" --gui-user=linuxrunner --gui-password="$secret" > "$state/syncthing.log" 2>&1
        else su -l "$user" -s /bin/sh -c "syncthing generate --home='$config' --gui-user=linuxrunner --gui-password='$secret'" > "$state/syncthing.log" 2>&1; fi
        grep -q '<user>linuxrunner</user>' "$config/config.xml" 2>/dev/null && { printf '%s\n' "$secret" > "$secret_file"; chmod 600 "$secret_file"; [ "$user" = root ] || chown "$user:" "$secret_file"; }
    fi
    cp "$secret_file" "$state/syncthing.secret" 2>/dev/null; chmod 600 "$state/syncthing.secret" 2>/dev/null
    as_user "$user" "$state/syncthing.log" "STNOUPGRADE=1 exec syncthing serve --no-browser --no-restart --home='$config' --gui-address=0.0.0.0:$syncthing_port" > "$state/syncthing.pid"
    service_started syncthing $syncthing_port 180
}

start_codeserver() {
    user=$1; home=$(user_home "$user"); dir=/opt/linuxrunner/code-server
    [ -x "$dir/bin/code-server" ] || { echo 'MODES: codeserver=FAIL reason=not-installed'; return 1; }
    stop_mode codeserver > /dev/null
    projects=$(service_folder "$user" Projects "${2:-}"); echo "${projects#$home/}" > "$state/codeserver.folder"
    config="$home/.config/linuxrunner-code-server"; mkdir -p "$config"
    # A password made once (shown in the app), kept until uninstall.
    [ -s "$config/password" ] || { random_secret 16 > "$config/password"; chmod 600 "$config/password"; }
    cp "$config/password" "$state/codeserver.secret"; chmod 600 "$state/codeserver.secret"
    [ "$user" = root ] || chown -R "$user:" "$config" 2>/dev/null
    as_user "$user" "$state/codeserver.log" "PASSWORD=\$(cat '$config/password') NODE_COMPILE_CACHE='$home/.cache/node-compile-cache' exec $dir/bin/code-server --bind-addr 0.0.0.0:$codeserver_port --auth password \
        --disable-telemetry --disable-update-check --user-data-dir '$home/.local/share/code-server' --extensions-dir '$home/.local/share/code-server/extensions' '$projects'" > "$state/codeserver.pid"
    service_started codeserver $codeserver_port 300
}

start_plex() {
    user=$1; home=$(user_home "$user"); dir=/usr/lib/plexmediaserver
    [ -x "$dir/Plex Media Server" ] || { echo 'MODES: plex=FAIL reason=not-installed'; return 1; }
    stop_mode plex > /dev/null
    media=$(service_folder "$user" Media "${2:-}"); echo "${media#$home/}" > "$state/plex.folder"
    data="$home/.local/share/plex"; mkdir -p "$data"; [ "$user" = root ] || chown -R "$user:" "$data" 2>/dev/null
    as_user "$user" "$state/plex.log" "cd '$dir' && PLEX_MEDIA_SERVER_APPLICATION_SUPPORT_DIR='$data' PLEX_MEDIA_SERVER_HOME='$dir' \
        PLEX_MEDIA_SERVER_MAX_PLUGIN_PROCS=2 PLEX_MEDIA_SERVER_INFO_VENDOR=LinuxRunner PLEX_MEDIA_SERVER_INFO_DEVICE=iPhone \
        LD_LIBRARY_PATH='$dir/lib' exec './Plex Media Server'" > "$state/plex.pid"
    service_started plex $plex_port 300
}

# Tailscale: tailscaled in userspace-networking mode (root; state kept in
# /var/lib/tailscale), then `tailscale up`; the sign-in link is shown in the
# app until the device is authorised, then the tailnet address and name.
ts=/opt/linuxrunner/tailscale
# Pi-hole: FTL as root (its DNS port and /etc/pihole); the admin password is
# made once and kept with the configuration. The first start downloads the
# blocklist (gravity) in the background; DNS on port 53 is reported as
# listening or refused, since iOS may not let the app bind it.
start_pihole() {
    ftl=/usr/bin/pihole-FTL
    { [ -x "$ftl" ] && [ -x /usr/local/bin/pihole ]; } || { echo 'MODES: pihole=FAIL reason=not-installed'; return 1; }
    stop_mode pihole > /dev/null
    mkdir -p /etc/pihole /var/log/pihole
    if [ ! -s /etc/pihole/linuxrunner-password ]; then
        secret=$(random_secret 16); [ -n "$secret" ] || { echo 'MODES: pihole=FAIL reason=no-random'; return 1; }
        "$ftl" --config webserver.api.password "$secret" > "$state/pihole.log" 2>&1 ||
            { echo setup > "$state/pihole.failed"; echo 'MODES: pihole=FAIL reason=setup'; tail -n 5 "$state/pihole.log"; return 1; }
        printf '%s\n' "$secret" > /etc/pihole/linuxrunner-password; chmod 600 /etc/pihole/linuxrunner-password
    fi
    cp /etc/pihole/linuxrunner-password "$state/pihole.secret"; chmod 600 "$state/pihole.secret"
    chown -R pihole:pihole /etc/pihole /var/log/pihole 2>/dev/null
    rm -f "$state/pihole.dns"; : > "$state/pihole.folder"
    as_user root "$state/pihole.log" "exec $ftl no-daemon" > "$state/pihole.pid"
    service_started pihole $pihole_port 180 || return 1
    # FTL's own log of this start says whether DNS got port 53.
    if tail -n 400 /var/log/pihole/FTL.log 2>/dev/null | grep -q 'listening on 0.0.0.0 port 53'; then echo listening > "$state/pihole.dns"
    else echo refused > "$state/pihole.dns"; fi
    count=$("$ftl" sqlite3 -ni /etc/pihole/gravity.db "SELECT value FROM info WHERE property='gravity_count';" 2>/dev/null)
    if [ -n "$count" ] && [ "$count" -gt 0 ] 2>/dev/null; then echo "$count" > "$state/pihole.gravity"
    else
        echo updating > "$state/pihole.gravity"
        # A database without gravity's tables (FTL opens an empty one when
        # none exists) cannot be migrated by gravity: it starts fresh instead.
        setsid nohup /bin/sh -c "rm -f /etc/pihole/gravity.db /etc/pihole/gravity_old.db; pihole -g > '$state/pihole-gravity.log' 2>&1; c=\$($ftl sqlite3 -ni /etc/pihole/gravity.db \"SELECT value FROM info WHERE property='gravity_count';\" 2>/dev/null); echo \${c:-failed} > '$state/pihole.gravity'" > /dev/null 2>&1 < /dev/null &
    fi
}

ts_cli() { "$ts/tailscale" --socket=/run/linuxrunner-modes/tailscaled.sock "$@"; }
start_tailscale() {
    [ -x "$ts/tailscaled" ] || { echo 'MODES: tailscale=FAIL reason=not-installed'; return 1; }
    stop_mode tailscale > /dev/null
    mkdir -p /var/lib/tailscale
    setsid nohup "$ts/tailscaled" --tun=userspace-networking --state=/var/lib/tailscale/tailscaled.state \
        --socket=/run/linuxrunner-modes/tailscaled.sock --port=41641 > "$state/tailscale.log" 2>&1 < /dev/null &
    echo $! > "$state/tailscale.pid"
    i=0; while [ $i -lt 60 ] && [ ! -S /run/linuxrunner-modes/tailscaled.sock ]; do alive tailscale || break; sleep 1; i=$((i + 1)); done
    alive tailscale || { echo exited > "$state/tailscale.failed"; echo 'MODES: tailscale=FAIL reason=exited'; tail -n 8 "$state/tailscale.log"; return 1; }
    : > "$state/tailscale.failed"
    # Non-blocking sign-in: the login URL lands in the log and status.
    hostname=$(hostname 2>/dev/null | tr -cd 'A-Za-z0-9-'); [ -n "$hostname" ] || hostname=linuxrunner
    setsid nohup sh -c "$ts/tailscale --socket=/run/linuxrunner-modes/tailscaled.sock up --hostname=linuxrunner-$hostname --timeout=600s" > "$state/tailscale-up.log" 2>&1 < /dev/null &
    sleep 5
    echo 'MODES: tailscale=PASS'
}
tailscale_status() {
    alive tailscale || return 0
    ip=$(ts_cli ip -4 2>/dev/null | head -n 1)
    if [ -n "$ip" ]; then
        name=$(ts_cli status --self --json 2>/dev/null | sed -n 's/.*"DNSName": *"\([^"]*\)".*/\1/p' | head -n 1)
        echo "tailscale_net=connected ip=$ip name=${name%.}"
    else
        url=$(grep -o 'https://login.tailscale.com/[A-Za-z0-9/._-]*' "$state/tailscale-up.log" 2>/dev/null | tail -n 1)
        [ -n "$url" ] && echo "tailscale_net=login url=$url" || echo "tailscale_net=starting"
    fi
}

stop_mode() {
    if alive "$1"; then pid=$(cat "$state/$1.pid"); kill -TERM -- "-$pid" 2>/dev/null || kill "$pid" 2>/dev/null; fi
    rm -f "$state/$1.pid" "$state/$1.failed"; echo "MODES: $1=stopped"
}

code=0
case "${1:-status}" in
    status) ;;
    start)
        user=${3:-root}
        case "$user" in *[!a-z0-9_-]*|'') exit 2;; esac
        case "${2:-}" in
            rdp) start_rdp || code=1;; ssh) start_ssh || code=1;;
            liftoff) start_liftoff "$user" || code=1;; pocket) start_pocket "$user" "${4:-}" || code=1;;
            jellyfin|audiobookshelf|filebrowser|syncthing|codeserver|plex) "start_$2" "$user" "${4:-}" || code=1;;
            pihole) start_pihole || code=1;;
            tailscale) start_tailscale || code=1;;
            *) exit 2;;
        esac;;
    stop)
        [ "${2:-}" != pocket ] || stop_mode pocket-smb > /dev/null
        case "${2:-}" in rdp|ssh|liftoff|pocket|jellyfin|audiobookshelf|filebrowser|syncthing|codeserver|plex|pihole|tailscale) stop_mode "$2";; *) exit 2;; esac;;
    pocket-password)
        # A new Pocket Cloud password (computers must sign in again).
        mv -f /var/lib/linuxrunner/pocket.password /var/lib/linuxrunner/pocket.password.old 2>/dev/null
        echo 'MODES: pocket-password=reset';;
    uninstall)
        # Removes the server program only; data in the users' homes stays.
        case "${2:-}" in jellyfin|audiobookshelf|filebrowser|syncthing|codeserver|plex|pihole) ;; *) exit 2;; esac
        stop_mode "$2" > /dev/null
        case "$2" in
            jellyfin) if have apt-get; then DEBIAN_FRONTEND=noninteractive apt-get remove -y jellyfin-server jellyfin-web jellyfin-ffmpeg7 > "$state/jellyfin.log" 2>&1 || code=1; fi;;
            syncthing) if have apt-get; then DEBIAN_FRONTEND=noninteractive apt-get remove -y syncthing > "$state/syncthing.log" 2>&1 || code=1
                elif have apk; then apk del syncthing > "$state/syncthing.log" 2>&1 || code=1
                elif have pacman; then pacman -R --noconfirm syncthing > "$state/syncthing.log" 2>&1 || code=1
                elif have dnf; then dnf -y remove syncthing > "$state/syncthing.log" 2>&1 || code=1; fi;;
            plex) if have dpkg; then dpkg -r plexmediaserver > "$state/plex.log" 2>&1 || code=1; else mv /usr/lib/plexmediaserver "/usr/lib/.plexmediaserver.removed.$$" && rm -rf "/usr/lib/.plexmediaserver.removed.$$"; fi;;
            codeserver) mv /opt/linuxrunner/code-server "/opt/linuxrunner/.code-server.removed.$$" 2>/dev/null; rm -rf "/opt/linuxrunner/.code-server.removed.$$";;
            pihole) rm -f /usr/bin/pihole-FTL /usr/local/bin/pihole; rm -rf /opt/pihole /etc/.pihole /var/www/html/admin;;   # /etc/pihole (settings, lists) stays
            audiobookshelf|filebrowser) mv "/opt/linuxrunner/$2" "/opt/linuxrunner/.$2.removed.$$" 2>/dev/null; rm -rf "/opt/linuxrunner/.$2.removed.$$";;
        esac
        [ "$code" = 0 ] && rm -f "/var/lib/linuxrunner/mode-$2" "$state/$2.secret"
        echo "MODES: $2=uninstalled";;
    agent)
        user=${2:-root}
        case "$user" in *[!a-z0-9_-]*|'') exit 2;; esac
        have lr-agent || { echo 'Agent Mode is not installed. Install it in Settings > Modes.'; exit 1; }
        case "${3:-}:${4:-}" in
            :) agent=;;
            claude:|codex:|opencode:|claude:new|codex:new|opencode:new) agent=" $3";;
            claude:continue) agent=" claude --continue";;
            *) exit 2;;
        esac
        report=
        case "${3:-}:${5:-}" in
            *:) ;;
            claude:*[!A-Za-z0-9-]*) exit 2;;
            claude:*) chmod a+r agent-hooks.json 2>/dev/null
                report="LR_AGENT_STATUS=$PWD/iphone-requests/agent-$5.status "
                agent="$agent --settings $PWD/agent-hooks.json";;
        esac
        if [ "$user" = root ]; then exec sh -c "${report}exec lr-agent$agent"; fi
        # util-linux: su -c starts a new session without a controlling terminal, so
        # the agent is never told that the screen was resized (keyboard, rotation)
        # and draws over its own lines.
        run=-c
        su --help 2>&1 | grep -q -- --session-command && run=--session-command
        exec su -l "$user" "$run" "${report}lr-agent$agent";;
    *) exit 2;;
esac
write_status > /dev/null
cat modes-status
exit "$code"
