// virtio-gpu uapi that newer guest Mesa (26.3+) Venus needs from LinuxRunner's
// render node: DRM core caps answered like a kernel (SYNCOBJ = 0, unknown =
// EINVAL), the 56-byte RESOURCE_CREATE_BLOB with blob_hints (Linux 6.19+), and
// EXECBUFFER with FENCE_FD_OUT returning a fence fd that is readable once the
// host finished the work. Needs a Venus-capable host (LINUXRUNNER_VENUS=1);
// prints VENUS_UAPI_SKIP otherwise. renderD129 is the virtio-gpu node (fs/sys.c). Build: cc -O2 venus_uapi_contract.c
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct get_cap { uint64_t capability, value; };
struct getparam { uint64_t param, value; };
struct ctx_param { uint64_t param, value; };
struct context_init { uint32_t num_params, pad; uint64_t params; };
struct blob_v2 {
    uint32_t blob_mem, blob_flags, bo_handle, res_handle;
    uint64_t size;
    uint32_t pad, cmd_size;
    uint64_t cmd, blob_id;
    uint32_t blob_hints, pad2;
};
struct execbuffer {
    uint32_t flags, size; uint64_t command, bo_handles; uint32_t num_bo_handles; int32_t fence_fd;
    uint32_t ring_idx, syncobj_stride, num_in_syncobjs, num_out_syncobjs; uint64_t in_syncobjs, out_syncobjs;
};
struct gem_close { uint32_t handle, pad; };

#define DRM_IOCTL_GET_CAP _IOWR('d', 0x0c, struct get_cap)
#define DRM_IOCTL_GEM_CLOSE _IOW('d', 0x09, struct gem_close)
#define VIRTGPU_GETPARAM _IOWR('d', 0x43, struct getparam)
#define VIRTGPU_CONTEXT_INIT _IOWR('d', 0x4b, struct context_init)
#define VIRTGPU_CREATE_BLOB_V2 _IOWR('d', 0x4a, struct blob_v2)
#define VIRTGPU_EXECBUFFER _IOWR('d', 0x42, struct execbuffer)

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("VENUS_UAPI_FAIL %s (errno %d)\n", what, errno); failures++; } } while (0)

int main(void) {
    int fd = open("/dev/dri/renderD129", O_RDWR | O_CLOEXEC);
    if (fd < 0) { printf("VENUS_UAPI_SKIP no render node\n"); return 0; }

    struct get_cap cap = {.capability = 0x13 /* SYNCOBJ */, .value = 7};
    CHECK(ioctl(fd, DRM_IOCTL_GET_CAP, &cap) == 0 && cap.value == 0, "DRM_CAP_SYNCOBJ answered 0");
    cap = (struct get_cap) {.capability = 0x14 /* SYNCOBJ_TIMELINE */, .value = 7};
    CHECK(ioctl(fd, DRM_IOCTL_GET_CAP, &cap) == 0 && cap.value == 0, "DRM_CAP_SYNCOBJ_TIMELINE answered 0");
    cap = (struct get_cap) {.capability = 0xffff};
    CHECK(ioctl(fd, DRM_IOCTL_GET_CAP, &cap) == -1 && errno == EINVAL, "unknown cap refused with EINVAL");

    uint64_t capsets = 0;
    struct getparam gp = {.param = 7 /* SUPPORTED_CAPSET_IDS */, .value = (uintptr_t) &capsets};
    if (ioctl(fd, VIRTGPU_GETPARAM, &gp) || !(capsets & (1u << 4))) {
        if (failures) return 1;
        printf("VENUS_UAPI_SKIP no Venus capset (caps checked)\n");
        return 0;
    }
    struct ctx_param params[] = {{1 /* CAPSET_ID */, 4 /* VENUS */}};
    struct context_init ci = {.num_params = 1, .params = (uintptr_t) params};
    CHECK(ioctl(fd, VIRTGPU_CONTEXT_INIT, &ci) == 0, "Venus context init");

    struct blob_v2 b = {.blob_mem = 2 /* HOST3D */, .blob_flags = 1 /* MAPPABLE */, .size = 65536,
                        .blob_hints = 1 /* DEFER_MAPPING */};
    CHECK(ioctl(fd, VIRTGPU_CREATE_BLOB_V2, &b) == 0 && b.bo_handle && b.res_handle, "blob with DEFER_MAPPING hint");
    if (b.bo_handle) { struct gem_close gc = {.handle = b.bo_handle}; ioctl(fd, DRM_IOCTL_GEM_CLOSE, &gc); }
    b = (struct blob_v2) {.blob_mem = 2, .blob_flags = 1, .size = 65536, .blob_hints = 2};
    CHECK(ioctl(fd, VIRTGPU_CREATE_BLOB_V2, &b) == -1 && errno == EINVAL, "unknown blob hint refused");

    struct execbuffer e = {.flags = 2 /* FENCE_FD_OUT */, .fence_fd = -1};
    CHECK(ioctl(fd, VIRTGPU_EXECBUFFER, &e) == 0 && e.fence_fd >= 0, "execbuffer FENCE_FD_OUT returns an fd");
    if (e.fence_fd >= 0) {
        struct pollfd p = {.fd = e.fence_fd, .events = POLLIN};
        CHECK(poll(&p, 1, 0) == 1 && (p.revents & POLLIN), "fence fd signalled when execbuffer returns");
        CHECK(fcntl(e.fence_fd, F_GETFD) & FD_CLOEXEC, "fence fd is close-on-exec");
        close(e.fence_fd);
    }
    e = (struct execbuffer) {.flags = 1 /* FENCE_FD_IN */, .fence_fd = -1};
    CHECK(ioctl(fd, VIRTGPU_EXECBUFFER, &e) == -1 && errno == EINVAL, "FENCE_FD_IN refused");

    close(fd);
    if (failures) return 1;
    printf("VENUS_UAPI_CONTRACT_PASS caps blob-hints fence-fd-out\n");
    return 0;
}
