#!/bin/sh
# gpu-env.sh "zink" route policy: it is taken only with Vulkan (Venus) active,
# the render node and the distribution's virtio Vulkan driver; otherwise the
# Metal bridge route is used and the reason is logged. The positive route is
# covered on fixtures (docs/development/ZINK_DISTROS_20261129.md).
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/lr-zink-route.XXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
. "$root/app/LinuxRunner/GUISupport.bundle/gpu-env.sh"
unset LD_PRELOAD LIBGL_ALWAYS_SOFTWARE GALLIUM_DRIVER MESA_LOADER_DRIVER_OVERRIDE LR_GUI_NATIVE_VIRGL
LR_GUI_VULKAN=off
out=$(lr_gpu_route zink "$work")
echo "$out" | grep -q 'requested=zink fallback=mesa-metal-resident reason=vulkan-off-in-settings-or-unavailable'
echo "$out" | grep -q 'requested=mesa-metal-resident active=mesa reason='   # no bridge here: Mesa, with its own reason
lr_gpu_route zink "$work" > /dev/null
[ "$LR_GUI_GPU_ACTIVE" != zink ] && [ -z "${MESA_LOADER_DRIVER_OVERRIDE:-}" ]
# Vulkan on, but not a distribution whose Mesa runs Zink (this host has no
# Linux os-release): the Metal bridge, with the reason.
if [ "$(sed -n 's/^ID=//p' /etc/os-release 2>/dev/null)" = "" ]; then
    LR_GUI_VULKAN=venus
    out=$(lr_gpu_route zink "$work")
    echo "$out" | grep -q 'reason=distribution-mesa-not-supported-for-zink'
fi
echo 'ZINK_ROUTE_POLICY PASS off-in-settings and unsupported distribution fall back with the reason'
