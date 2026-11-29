#!/bin/sh
# Manjaro ARM first start. Called by the app's PID 1. The official Manjaro ARM
# root filesystem is used as published (pacman, Manjaro's signed repositories);
# no systemd boot. Same steps as LinuxRunner's Arch Linux ARM first start.
set -u
umask 022
mkdir -p /tmp /run /var/lib/linuxrunner /var/cache/pacman/pkg /var/log /root
chmod 1777 /tmp
[ -f /var/lib/linuxrunner/initialized ] && exit 0
. /etc/os-release
case "$ID" in manjaro-arm|manjaro) ;; *) echo 'MANJARO_INIT: FAIL wrong distribution'; exit 1;; esac
[ -x /usr/bin/pacman ] || { echo 'MANJARO_INIT: FAIL pacman missing'; exit 1; }
# The image's resolv.conf names systemd-resolved's stub (127.0.0.53), which
# does not run here; the app writes the device's resolvers at each boot.
grep -v '^nameserver 127\.0\.0\.53' /etc/resolv.conf 2>/dev/null | grep -q '^nameserver [0-9]' || { rm -f /etc/resolv.conf; printf 'nameserver 1.1.1.1\nnameserver 8.8.8.8\n' > /etc/resolv.conf; }
echo 'MANJARO_INIT: system users and runtime files'
systemd-sysusers >/dev/null 2>&1 || echo 'MANJARO_INIT: systemd-sysusers reported errors'
systemd-tmpfiles --create >/dev/null 2>&1
ldconfig 2>/dev/null
# The image is shared by every download: this installation's own machine id.
if [ ! -f /var/lib/linuxrunner/machine-id-regenerated ]; then
    od -An -N16 -tx1 /dev/urandom | tr -d ' \n' > /etc/machine-id.new
    [ "$(wc -c < /etc/machine-id.new)" -eq 32 ] || { echo 'MANJARO_INIT: FAIL machine-id generation'; exit 1; }
    echo >> /etc/machine-id.new; chmod 0444 /etc/machine-id.new; mv /etc/machine-id.new /etc/machine-id
    : > /var/lib/linuxrunner/machine-id-regenerated
fi
# The image's root account has an empty password: lock it. LinuxRunner's
# account step creates the user's own account.
hash=$(grep '^root:' /etc/shadow | cut -d: -f2)
case "$hash" in '!'*|'*'*) ;; *) passwd -l root >/dev/null 2>&1 && echo 'MANJARO_INIT: locked the empty root password';; esac
echo 'MANJARO_INIT: pacman download sandbox'
# pacman 7 confines downloads with Landlock and seccomp, which LinuxRunner does
# not implement yet; use pacman's documented switches (downloads stay signed).
sed -i -e 's/^#DisableSandboxFilesystem$/DisableSandboxFilesystem/' -e 's/^#DisableSandboxSyscalls$/DisableSandboxSyscalls/' /etc/pacman.conf
grep -q '^Server' /etc/pacman.d/mirrorlist 2>/dev/null ||
    printf 'Server = https://mirror.manjaro.org/arm-stable/$repo/$arch\nServer = https://ftp.halifax.rwth-aachen.de/manjaro/arm-stable/$repo/$arch\n' > /etc/pacman.d/mirrorlist
echo 'MANJARO_INIT: certificates and pacman keyring'
update-ca-trust >/dev/null 2>&1
pacman-key --init >/dev/null 2>&1 || { echo 'MANJARO_INIT: FAIL pacman keyring'; exit 1; }
pacman-key --populate archlinuxarm manjaro manjaro-arm >/dev/null 2>&1 || pacman-key --populate >/dev/null 2>&1 ||
    { echo 'MANJARO_INIT: FAIL pacman keyring'; exit 1; }
printf 'distribution=manjaro\nbase_validation=passed\n' > /var/lib/linuxrunner/initialized
echo 'MANJARO_INIT: PASS'
