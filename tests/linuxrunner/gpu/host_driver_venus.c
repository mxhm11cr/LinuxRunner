// macOS test runtime: CLI ish with the virtio-gpu render node (virglrenderer
// on ANGLE/Metal; Venus on KosmicKrisp when built with it). Not an iPhone build.
#include <stdio.h>
#include <unistd.h>
#include "graphics/virgl_backend.h"
const struct lr_virgl_backend *lr_virgl_host_start(void);
extern int lr_cli_main(int, char *const[]);
int main(int argc, char *const argv[]) {
    const struct lr_virgl_backend *backend = lr_virgl_host_start();
    if (!backend) fprintf(stderr, "VIRGL_HOST: unavailable, virtio-gpu node disabled\n");
    lr_virgl_install(backend);
    // virglrenderer's in-process render server parses its own argv with
    // getopt: start the CLI's option parsing afresh.
    optind = 1; optreset = 1;
    return lr_cli_main(argc, argv);
}
