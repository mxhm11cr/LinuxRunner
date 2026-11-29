#!/bin/bash
# Experimental Vulkan (Venus) dependencies for the iOS app, built apart from the
# release GPU cache (build/gpu): KosmicKrisp (Mesa's Vulkan-on-Metal driver) as
# a framework the app embeds and loads at run time, and virglrenderer with
# Venus and its in-process render server.
#
#   scripts/gpu/build-ios-venus.sh <mesa checkout> <output dir>
#
# The Mesa checkout must already carry the KosmicKrisp patches in this folder
# (transform feedback, RGB32 texel buffers, kosmickrisp-ios.patch). Host tools
# mesa_clc, vtn_bindgen2 and kk_clc come from a macOS build of the same tree
# (KK_HOST_TOOLS, a folder holding the three). GPU_DEPS holds the virglrenderer
# checkout at e0a1caf; build/gpu/iphoneos must exist (scripts/build-gpu-deps.sh).
# Output: <out>/KosmicKrisp.framework and <out>/prefix/lib/libvirglrenderer.a.
set -euo pipefail
cd "$(dirname "$0")/../.."
mesa=$1; out=$2
: "${KK_HOST_TOOLS:?folder with mesa_clc, vtn_bindgen2 and kk_clc built for the Mac}"
GPU_DEPS=${GPU_DEPS:-$PWD/../gpu-deps}
gpu=$PWD/build/gpu/iphoneos
test -f "$gpu/work/cross.txt" || { echo "run scripts/build-gpu-deps.sh iphoneos first" >&2; exit 1; }
mkdir -p "$out"; out=$(cd "$out" && pwd)
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
export PATH="$KK_HOST_TOOLS:$PATH"

# KosmicKrisp needs Metal 4 (A14 and later) at run time; the app loads it
# only when Settings > Graphics > Vulkan is on and falls back to OpenGL if the
# device lacks it. Built for the app's own minimum (iOS 15) so the embedded
# framework never asks for a newer system than the app does.
flags="'-arch', 'arm64', '-isysroot', '$sdk', '-miphoneos-version-min=15.0', '-Wno-unguarded-availability-new', '-Wno-unguarded-availability'"
# The Mac build links these through its framework dependencies; name them so
# nothing is left to -undefined dynamic_lookup.
link="$flags, '-framework', 'Metal', '-framework', 'QuartzCore', '-framework', 'CoreGraphics', '-framework', 'IOSurface'"
cat > "$out/kk-cross.txt" <<EOF
[binaries]
c = ['xcrun', '--sdk', 'iphoneos', 'clang']
cpp = ['xcrun', '--sdk', 'iphoneos', 'clang++']
objc = ['xcrun', '--sdk', 'iphoneos', 'clang']
objcpp = ['xcrun', '--sdk', 'iphoneos', 'clang++']
ar = ['xcrun', '--sdk', 'iphoneos', 'ar']
strip = ['xcrun', '--sdk', 'iphoneos', 'strip']
pkg-config = 'false'
[built-in options]
c_args = [$flags]
cpp_args = [$flags]
objc_args = [$flags]
objcpp_args = [$flags]
c_link_args = [$link]
cpp_link_args = [$link]
objc_link_args = [$link]
[properties]
needs_exe_wrapper = true
[host_machine]
system = 'darwin'
subsystem = 'ios'
cpu_family = 'aarch64'
cpu = 'arm64'
endian = 'little'
EOF
meson setup --wipe "$out/kk-build" "$mesa" --cross-file "$out/kk-cross.txt" -Dbuildtype=release \
    -Dvulkan-drivers=kosmickrisp -Dgallium-drivers= -Dplatforms= -Dopengl=false -Dglx=disabled -Degl=disabled \
    -Dgles1=disabled -Dgles2=disabled -Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system -Dzstd=disabled \
    -Dexpat=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled -Dshader-cache=disabled \
    -Dvulkan-layers= -Dtools= -Dbuild-tests=false -Dspirv-tools=disabled >/dev/null
ninja -C "$out/kk-build" src/kosmickrisp/vulkan/libvulkan_kosmickrisp.dylib
fw="$out/KosmicKrisp.framework"; rm -rf "$fw"; mkdir -p "$fw"
cp "$out/kk-build/src/kosmickrisp/vulkan/libvulkan_kosmickrisp.dylib" "$fw/KosmicKrisp"
install_name_tool -id @rpath/KosmicKrisp.framework/KosmicKrisp "$fw/KosmicKrisp"
xcrun --sdk iphoneos strip -x "$fw/KosmicKrisp"
cat > "$fw/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>KosmicKrisp</string>
<key>CFBundleIdentifier</key><string>dev.linuxrunner.KosmicKrisp</string>
<key>CFBundleName</key><string>KosmicKrisp</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>15.0</string>
</dict></plist>
EOF

# virglrenderer with Venus (vulkan-dload: no Vulkan library is linked; the app
# points LR_VENUS_ICD at the framework). Headers only for the vulkan dependency.
mkdir -p "$out/pkgconfig"
cat > "$out/pkgconfig/vulkan.pc" <<EOF
Name: vulkan
Description: Vulkan headers only (the driver is loaded at run time)
Version: 1.4.335
Cflags: -I$mesa/include
Libs:
EOF
cp "$gpu/lib/pkgconfig/epoxy.pc" "$out/pkgconfig/"
rm -rf "$out/virglrenderer"; cp -R "$GPU_DEPS/virglrenderer" "$out/virglrenderer"
(cd "$out/virglrenderer" && git apply "$OLDPWD/scripts/gpu/virglrenderer-venus-linuxrunner-cumulative.patch")
angle_args="'-target', 'arm64-apple-ios15.0', '-isysroot', '$sdk', '-I$gpu/include/angle', '-DEPOXY_EGL_IN_PROCESS_IMAGE', '-DLINUXRUNNER_ANGLE_ZERO_BORDER'"
sed "s|^ar = |objc = ['xcrun', '--sdk', 'iphoneos', 'clang']\nar = |; s|^c_link_args|objc_args = [$angle_args]\nc_link_args|" "$gpu/work/cross.txt" > "$out/virgl-cross.txt"
PKG_CONFIG_LIBDIR=$out/pkgconfig meson setup --wipe "$out/virgl-build" "$out/virglrenderer" --cross-file "$out/virgl-cross.txt" \
    --prefix="$out/prefix" -Dplatforms=egl -Dvenus=true -Drender-server-mode=thread -Drender-server-worker=thread \
    -Dvideo=false -Dtests=false >/dev/null
PKG_CONFIG_LIBDIR=$out/pkgconfig ninja -C "$out/virgl-build" install >/dev/null
printf 'mesa %s\nvirglrenderer %s +venus-cumulative\n' "$(git -C "$mesa" rev-parse --short HEAD)" \
    "$(git -C "$GPU_DEPS/virglrenderer" rev-parse --short HEAD)" > "$out/REVISIONS"
echo "IOS_VENUS_DEPS $out"
