#!/bin/bash
# Builds LinuxRunner's loopback tunnel (packet tunnel app extension) and embeds
# it into an archived LinuxRunner.app, so the built-in JIT needs no separate
# VPN app:
#   scripts/build-jit-tunnel.sh <LinuxRunner.app> <bundle id>
# The app and the extension must both be signed with the packet-tunnel-provider
# Network Extension entitlement, which needs a paid Apple Developer team.
# Without it LinuxRunner falls back to an external loopback VPN.
set -euo pipefail
cd "$(dirname "$0")/.."
app=$1 bundle_id=$2
work=build/jit-tunnel
appex="$work/LinuxRunnerTunnel.appex"
mkdir -p "$work"
[ ! -e "$appex" ] || mv "$appex" "$work/previous-$$.appex"
mkdir -p "$appex"
xcrun -sdk iphoneos swiftc -target arm64-apple-ios17.4 -O -parse-as-library -application-extension \
    -module-name LinuxRunnerTunnel -framework NetworkExtension \
    -Xlinker -e -Xlinker _NSExtensionMain \
    app/LinuxRunnerTunnel/PacketTunnelProvider.swift -o "$appex/LinuxRunnerTunnel"
info=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$app/Info.plist")
build=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$app/Info.plist")
sed -e "s/\$(BUNDLE_ID)/$bundle_id/" -e "s/\$(VERSION)/$info/" -e "s/\$(BUILD)/$build/" app/LinuxRunnerTunnel/Info.plist > "$appex/Info.plist"
plutil -lint "$appex/Info.plist" >/dev/null
mkdir -p "$app/PlugIns"
[ ! -e "$app/PlugIns/LinuxRunnerTunnel.appex" ] || mv "$app/PlugIns/LinuxRunnerTunnel.appex" "$work/replaced-$$.appex"
ditto "$appex" "$app/PlugIns/LinuxRunnerTunnel.appex"
codesign --force --sign - --timestamp=none --generate-entitlement-der --entitlements app/LinuxRunnerTunnel/Tunnel.entitlements "$app/PlugIns/LinuxRunnerTunnel.appex"
echo "Loopback tunnel embedded: $app/PlugIns/LinuxRunnerTunnel.appex"
