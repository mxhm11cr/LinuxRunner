#!/bin/sh
# OpenGL 4.x applications on a GPU desktop. The desktop's own driver (virgl on
# ANGLE/Metal) offers OpenGL 2.1 only, so Blender (OpenGL 4.3 core) cannot
# start there. session.sh puts a launcher for such programs first in the GPU
# desktop's PATH; it runs the real program through the GPU-Resident Metal
# bridge (Mesa's OpenGL 4.5 core profile, eligible draws on Metal), or through
# software Mesa where the bridge is unavailable. Nothing else changes: the X
# server, compositor and other applications keep the desktop's driver.
#   gl-core-launch.sh NAME [ARGS...]   (run by $session/gl-core-bin/NAME)
name=$1; shift
support=${LR_GUI_SUPPORT:-/home/mobile/Downloads/.linuxrunner/gui}
# The real program: the first NAME in PATH outside the launcher directory.
real=
old_ifs=$IFS; IFS=:
for dir in $PATH; do
    case "$dir" in */gl-core-bin) continue;; esac
    if [ -x "$dir/$name" ] && [ ! -d "$dir/$name" ]; then real="$dir/$name"; break; fi
done
IFS=$old_ifs
[ -n "$real" ] || { echo "$name: command not found" >&2; exit 127; }
unset LR_GUI_NATIVE_VIRGL
if [ -r "$support/gpu-env.sh" ]; then
    . "$support/gpu-env.sh"
    lr_gpu_route "${LR_GUI_GPU_MODE:-mesa-metal-resident}" "$support" "${LR_GUI_GPU_STATS:-}" >&2
fi
# Software Mesa (also OpenGL 4.5 core) when the bridge was not selected.
[ "${LR_GUI_GPU_ACTIVE:-mesa}" != mesa ] || export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe
exec "$real" "$@"
