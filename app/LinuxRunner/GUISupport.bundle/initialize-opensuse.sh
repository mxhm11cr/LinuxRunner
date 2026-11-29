#!/bin/sh
# openSUSE Tumbleweed first start. Called by the app's PID 1. The official
# container image is used as published: its signed zypper repositories, RPM
# database and keys. No systemd boot.
set -eu
umask 022
mkdir -p /var/lib/linuxrunner /var/log /run /tmp /root
chmod 1777 /tmp
[ -f /var/lib/linuxrunner/initialized ] && exit 0
. /etc/os-release
case "$ID" in opensuse-tumbleweed|opensuse-leap|opensuse*) ;; *) echo 'OPENSUSE_INIT: FAIL wrong distribution'; exit 1;; esac
[ "$(uname -m)" = aarch64 ] || { echo 'OPENSUSE_INIT: FAIL wrong architecture'; exit 1; }
for tool in /usr/bin/zypper /usr/bin/rpm /usr/sbin/useradd; do
    [ -x "$tool" ] || { echo "OPENSUSE_INIT: FAIL required executable missing: $tool"; exit 1; }
done
ls /etc/zypp/repos.d/repo-oss.repo >/dev/null 2>&1 || { echo 'OPENSUSE_INIT: FAIL repository configuration missing'; exit 1; }
rpm -q --quiet zypper || { echo 'OPENSUSE_INIT: FAIL RPM database unreadable'; exit 1; }
[ -s /etc/resolv.conf ] || printf 'nameserver 1.1.1.1\nnameserver 8.8.8.8\n' > /etc/resolv.conf
# The image is shared by every download: this installation's own machine id.
if [ ! -f /var/lib/linuxrunner/machine-id-regenerated ]; then
    od -An -N16 -tx1 /dev/urandom | tr -d ' \n' > /etc/machine-id.new
    [ "$(wc -c < /etc/machine-id.new)" -eq 32 ] || { echo 'OPENSUSE_INIT: FAIL machine-id generation'; exit 1; }
    echo >> /etc/machine-id.new; chmod 0444 /etc/machine-id.new; mv /etc/machine-id.new /etc/machine-id
    mkdir -p /var/lib/dbus; ln -sf /etc/machine-id /var/lib/dbus/machine-id
    : > /var/lib/linuxrunner/machine-id-regenerated
fi
# Containers skip documentation; a desktop system keeps it (man pages, licences).
sed -i 's/^rpm.install.excludedocs = yes/# rpm.install.excludedocs = yes (LinuxRunner)/' /etc/zypp/zypp.conf 2>/dev/null || true
printf 'distribution=opensuse\nbase_validation=passed\n' > /var/lib/linuxrunner/initialized.new
mv /var/lib/linuxrunner/initialized.new /var/lib/linuxrunner/initialized
echo 'OPENSUSE_INIT: PASS'
