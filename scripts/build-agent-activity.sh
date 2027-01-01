#!/bin/bash
# Builds LinuxRunner's Live Activity (Dynamic Island and Lock Screen status of
# the coding agent) and embeds it into an archived LinuxRunner.app:
#   scripts/build-agent-activity.sh <LinuxRunner.app> <bundle id>
# The extension needs no special entitlement, only its own signature and a
# provisioning profile that covers <bundle id>.Activity.
set -euo pipefail
cd "$(dirname "$0")/.."
app=$1 bundle_id=$2
work=build/agent-activity
appex="$work/LinuxRunnerActivity.appex"
mkdir -p "$work"
[ ! -e "$appex" ] || mv "$appex" "$work/previous-$$.appex"
mkdir -p "$appex"
xcrun -sdk iphoneos swiftc -target arm64-apple-ios16.2 -O -parse-as-library -application-extension \
    -module-name LinuxRunnerActivity -framework WidgetKit -framework SwiftUI -framework ActivityKit \
    -Xlinker -e -Xlinker _NSExtensionMain \
    app/LinuxRunnerActivity/*.swift -o "$appex/LinuxRunnerActivity"
cp app/LinuxRunnerActivity/AgentSpinner.ttf "$appex/"
info=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$app/Info.plist")
build=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$app/Info.plist")
sed -e "s/\$(BUNDLE_ID)/$bundle_id/" -e "s/\$(VERSION)/$info/" -e "s/\$(BUILD)/$build/" app/LinuxRunnerActivity/Info.plist > "$appex/Info.plist"
plutil -lint "$appex/Info.plist" >/dev/null
mkdir -p "$app/PlugIns"
[ ! -e "$app/PlugIns/LinuxRunnerActivity.appex" ] || mv "$app/PlugIns/LinuxRunnerActivity.appex" "$work/replaced-$$.appex"
ditto "$appex" "$app/PlugIns/LinuxRunnerActivity.appex"
codesign --force --sign - --timestamp=none "$app/PlugIns/LinuxRunnerActivity.appex"
# Without this key the app does not offer the activity.
plutil -replace NSSupportsLiveActivities -bool YES "$app/Info.plist"
echo "Live Activity embedded: $app/PlugIns/LinuxRunnerActivity.appex"
