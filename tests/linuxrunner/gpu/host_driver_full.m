// macOS test runtime with both guest GPU paths the app installs at boot
// (RuntimeBridge.m): the virtio-gpu render node (virglrenderer on
// ANGLE/Metal, graphics/virgl_host.c) and /dev/linuxrunner-gpu (the Metal
// backend used by the GPU-Resident Mesa bridge). Same CLI as ish. Not an
// iPhone result.
#import "app/LinuxRunner/GuestMetalBackend.h"
#include "graphics/virgl_backend.h"
const struct lr_virgl_backend *lr_virgl_host_start(void);
extern int lr_cli_main(int, char *const[]);
int main(int argc, char *const argv[]) { @autoreleasepool {
    LRInstallGuestMetalBackend();
    const struct lr_virgl_backend *backend = lr_virgl_host_start();
    if (!backend) fprintf(stderr, "VIRGL_HOST: unavailable, virtio-gpu node disabled\n");
    lr_virgl_install(backend);
    return lr_cli_main(argc, argv);
} }
