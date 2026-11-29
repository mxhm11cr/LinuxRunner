#!/bin/sh
# Gentoo first start. Called by the app's PID 1. The official arm64 stage3
# is used as published (OpenRC is not booted). Packages come from Gentoo's
# signed binary package host (prebuilt, no compiling for most packages) with
# the ebuild tree from emerge-webrsync, both verified by Portage's own keys.
set -eu
umask 022
mkdir -p /var/lib/linuxrunner /var/log /run /tmp /root
chmod 1777 /tmp
[ -f /var/lib/linuxrunner/initialized ] && exit 0
. /etc/os-release
[ "$ID" = gentoo ] || { echo 'GENTOO_INIT: FAIL wrong distribution'; exit 1; }
[ "$(uname -m)" = aarch64 ] || { echo 'GENTOO_INIT: FAIL wrong architecture'; exit 1; }
for tool in /usr/bin/emerge /usr/bin/emerge-webrsync /usr/sbin/useradd /usr/bin/getuto; do
    [ -x "$tool" ] || { echo "GENTOO_INIT: FAIL required executable missing: $tool"; exit 1; }
done
ls /etc/portage/binrepos.conf/*.conf >/dev/null 2>&1 || { echo 'GENTOO_INIT: FAIL binary package host configuration missing'; exit 1; }
grep -v '^nameserver 127\.0\.0\.53' /etc/resolv.conf 2>/dev/null | grep -q '^nameserver [0-9]' || { rm -f /etc/resolv.conf; printf 'nameserver 1.1.1.1\nnameserver 8.8.8.8\n' > /etc/resolv.conf; }
if [ ! -f /var/lib/linuxrunner/machine-id-regenerated ]; then
    od -An -N16 -tx1 /dev/urandom | tr -d ' \n' > /etc/machine-id.new
    [ "$(wc -c < /etc/machine-id.new)" -eq 32 ] || { echo 'GENTOO_INIT: FAIL machine-id generation'; exit 1; }
    echo >> /etc/machine-id.new; chmod 0444 /etc/machine-id.new; mv /etc/machine-id.new /etc/machine-id
    mkdir -p /var/lib/dbus; ln -sf /etc/machine-id /var/lib/dbus/machine-id
    : > /var/lib/linuxrunner/machine-id-regenerated
fi
# Prefer Gentoo signed binary packages; compile only what has none. Portage
# namespace sandboxes need kernel namespaces LinuxRunner does not provide (as
# in containers); its LD_PRELOAD sandbox stays on.
if ! grep -q 'LinuxRunner' /etc/portage/make.conf; then
    printf '\n# LinuxRunner: prebuilt packages from the binary package host\nFEATURES="${FEATURES} getbinpkg binpkg-request-signature -ipc-sandbox -network-sandbox -pid-sandbox -mount-sandbox"\nEMERGE_DEFAULT_OPTS="${EMERGE_DEFAULT_OPTS} --getbinpkg"\n' >> /etc/portage/make.conf
fi
echo 'GENTOO_INIT: trust for the binary package signatures'
getuto || { echo 'GENTOO_INIT: FAIL getuto'; exit 1; }
if [ ! -d /var/db/repos/gentoo/profiles ]; then
    echo 'GENTOO_INIT: downloading the ebuild tree (emerge-webrsync, network needed)'
    emerge-webrsync -q || { echo 'GENTOO_INIT: FAIL emerge-webrsync'; exit 1; }
fi
[ -d /var/db/repos/gentoo/profiles ] || { echo 'GENTOO_INIT: FAIL ebuild tree missing'; exit 1; }
printf 'distribution=gentoo\nbase_validation=passed\n' > /var/lib/linuxrunner/initialized.new
mv /var/lib/linuxrunner/initialized.new /var/lib/linuxrunner/initialized
echo 'GENTOO_INIT: PASS'
