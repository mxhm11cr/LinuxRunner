#!/bin/bash
# Builds LinuxRunner's built-in JIT helper (app extension) and embeds it, with
# StikJIT.framework, into an archived LinuxRunner.app:
#   scripts/build-jit-helper.sh <LinuxRunner.app> <bundle id>
# The helper needs iOS 17.4 (StikJIT's minimum); the app itself keeps its own
# minimum and offers the built-in method only where the helper can run.
set -euo pipefail
cd "$(dirname "$0")/.."
app=$1 bundle_id=$2
framework=deps/StikJIT/StikJIT.xcframework/ios-arm64
test -f "$framework/StikJIT.framework/StikJIT" || { echo "Missing $framework" >&2; exit 1; }
work=build/jit-helper
appex="$work/LinuxRunnerJITHelper.appex"
mkdir -p "$work"
[ ! -e "$appex" ] || mv "$appex" "$work/previous-$$.appex"
mkdir -p "$appex"
xcrun -sdk iphoneos swiftc -target arm64-apple-ios17.4 -O -parse-as-library -application-extension \
    -module-name LinuxRunnerJITHelper -F "$framework" -framework StikJIT \
    -Xlinker -e -Xlinker _NSExtensionMain \
    -Xlinker -rpath -Xlinker @executable_path/../../Frameworks \
    app/LinuxRunnerJITHelper/JITHelper.swift -o "$appex/LinuxRunnerJITHelper"
info=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$app/Info.plist")
build=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$app/Info.plist")
sed -e "s/\$(BUNDLE_ID)/$bundle_id/" -e "s/\$(VERSION)/$info/" -e "s/\$(BUILD)/$build/" app/LinuxRunnerJITHelper/Info.plist > "$appex/Info.plist"
plutil -lint "$appex/Info.plist" >/dev/null
mkdir -p "$app/PlugIns" "$app/Frameworks"
[ ! -e "$app/PlugIns/LinuxRunnerJITHelper.appex" ] || mv "$app/PlugIns/LinuxRunnerJITHelper.appex" "$work/replaced-$$.appex"
[ ! -e "$app/Frameworks/StikJIT.framework" ] || mv "$app/Frameworks/StikJIT.framework" "$work/replaced-$$.framework"
ditto "$framework/StikJIT.framework" "$app/Frameworks/StikJIT.framework"
# The shipped framework has no Info.plist, and iOS refuses to install an app
# whose embedded framework lacks one (the install ends and the old version
# stays). StikJIT finds its scripts relative to its own bundle.
if [ ! -f "$app/Frameworks/StikJIT.framework/Info.plist" ]; then
    cat > "$app/Frameworks/StikJIT.framework/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key><string>en</string>
	<key>CFBundleExecutable</key><string>StikJIT</string>
	<key>CFBundleIdentifier</key><string>com.stik.StikJIT</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>StikJIT</string>
	<key>CFBundlePackageType</key><string>FMWK</string>
	<key>CFBundleShortVersionString</key><string>1.9.0</string>
	<key>CFBundleVersion</key><string>1</string>
	<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
	<key>DTPlatformName</key><string>iphoneos</string>
	<key>MinimumOSVersion</key><string>17.4</string>
	<key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
</dict>
</plist>
PLIST
fi
plutil -lint "$app/Frameworks/StikJIT.framework/Info.plist" >/dev/null
ditto "$appex" "$app/PlugIns/LinuxRunnerJITHelper.appex"
# Nested code is signed before the app (ad-hoc here; sideloading tools re-sign).
codesign --force --sign - --timestamp=none "$app/Frameworks/StikJIT.framework"
printf '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0"><dict><key>com.apple.security.application-groups</key><array><string>group.%s</string></array></dict></plist>\n' "$bundle_id" > "$work/helper.entitlements"
codesign --force --sign - --timestamp=none --generate-entitlement-der --entitlements "$work/helper.entitlements" "$app/PlugIns/LinuxRunnerJITHelper.appex"
echo "JIT helper embedded: $app/PlugIns/LinuxRunnerJITHelper.appex"
