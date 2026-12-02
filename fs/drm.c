// Software KMS device: the DRM subset that libdrm, GBM and Mesa's kms_swrast
// driver use to allocate CPU-rendered buffers (dumb buffers) and share them
// (PRIME), plus legacy modesetting on one virtual output (connector, encoder,
// CRTC, primary plane) so KMS compositors such as Hyprland can present. It
// lets EGL/GBM clients run with llvmpipe. No display hardware, GPU or fence is
// invented: rendering stays on the CPU, buffers are sealed memfds, a PRIME
// export is the existing software dmabuf of the same pages, and the scanout
// framebuffer is read by LinuxRunner's display bridge (GETCRTC + GETFB2).
// Opt-in: ISH_SOFTWARE_DRM=1 (like the software udmabuf device).
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kernel/calls.h"
#include "fs/drm.h"
#include "fs/dmabuf.h"
#include "fs/real.h"
#include "fs/poll.h"
#include "graphics/virgl_backend.h"
#include <sys/mman.h>

#define DRM_VERSION_ 0xc0406400U
#define DRM_GET_MAGIC_ 0x80046402U
#define DRM_GEM_CLOSE_ 0x40086409U
#define DRM_GET_CAP_ 0xc010640cU
#define DRM_SET_CLIENT_CAP_ 0x4010640dU
#define DRM_AUTH_MAGIC_ 0x40046411U
#define DRM_SET_MASTER_ 0x0000641eU
#define DRM_DROP_MASTER_ 0x0000641fU
#define DRM_PRIME_HANDLE_TO_FD_ 0xc00c642dU
#define DRM_PRIME_FD_TO_HANDLE_ 0xc00c642eU
#define DRM_MODE_CREATE_DUMB_ 0xc02064b2U
#define DRM_MODE_MAP_DUMB_ 0xc01064b3U
#define DRM_MODE_DESTROY_DUMB_ 0xc00464b4U
#define DRM_MODE_GETRESOURCES_ 0xc04064a0U
#define DRM_MODE_GETCRTC_ 0xc06864a1U
#define DRM_MODE_SETCRTC_ 0xc06864a2U
#define DRM_MODE_CURSOR_ 0xc01c64a3U
#define DRM_MODE_GETGAMMA_ 0xc02064a4U
#define DRM_MODE_SETGAMMA_ 0xc02064a5U
#define DRM_MODE_GETENCODER_ 0xc01464a6U
#define DRM_MODE_GETCONNECTOR_ 0xc05064a7U
#define DRM_MODE_GETPROPERTY_ 0xc04064aaU
#define DRM_MODE_SETPROPERTY_ 0xc01064abU
#define DRM_MODE_GETPROPBLOB_ 0xc01064acU
#define DRM_MODE_GETFB_ 0xc01c64adU
#define DRM_MODE_ADDFB_ 0xc01c64aeU
#define DRM_MODE_RMFB_ 0xc00464afU
#define DRM_MODE_PAGE_FLIP_ 0xc01864b0U
#define DRM_MODE_DIRTYFB_ 0xc01864b1U
#define DRM_MODE_GETPLANERESOURCES_ 0xc01064b5U
#define DRM_MODE_GETPLANE_ 0xc02064b6U
#define DRM_MODE_SETPLANE_ 0xc03064b7U
#define DRM_MODE_ADDFB2_ 0xc06864b8U
#define DRM_MODE_OBJ_GETPROPERTIES_ 0xc02064b9U
#define DRM_MODE_OBJ_SETPROPERTY_ 0xc01864baU
#define DRM_MODE_CURSOR2_ 0xc02464bbU
#define DRM_MODE_GETFB2_ 0xc06864ceU
#define DRM_CRTC_GET_SEQUENCE_ 0xc018643bU
#define DRM_CRTC_QUEUE_SEQUENCE_ 0xc018643cU
#define DRM_WAIT_VBLANK_ 0xc018643aU
#define DRM_MODE_CREATE_LEASE_ 0xc01864c6U
#define DRM_MODE_CLOSEFB_ 0xc00864d0U
// Atomic modesetting and property blobs
#define DRM_MODE_ATOMIC_ 0xc03864bcU
#define DRM_MODE_CREATEPROPBLOB_ 0xc01064bdU
#define DRM_MODE_DESTROYPROPBLOB_ 0xc00464beU
// Syncobjs (binary and timeline); every host operation completes synchronously
#define DRM_SYNCOBJ_CREATE_ 0xc00864bfU
#define DRM_SYNCOBJ_DESTROY_ 0xc00864c0U
#define DRM_SYNCOBJ_HANDLE_TO_FD_ 0xc01864c1U
#define DRM_SYNCOBJ_FD_TO_HANDLE_ 0xc01864c2U
#define DRM_SYNCOBJ_WAIT_ 0xc02864c3U
#define DRM_SYNCOBJ_RESET_ 0xc01064c4U
#define DRM_SYNCOBJ_SIGNAL_ 0xc01064c5U
#define DRM_SYNCOBJ_TIMELINE_WAIT_ 0xc03064caU
#define DRM_SYNCOBJ_QUERY_ 0xc01864cbU
#define DRM_SYNCOBJ_TRANSFER_ 0xc02064ccU
#define DRM_SYNCOBJ_TIMELINE_SIGNAL_ 0xc01864cdU
// virtio-gpu (include/uapi/drm/virtgpu_drm.h), render node LR_VIRGL_RENDER_MINOR
#define VIRTGPU_MAP_ 0xc0106441U
#define VIRTGPU_EXECBUFFER_ 0xc0406442U
#define VIRTGPU_EXECBUFFER_V1_ 0xc0206442U   // before ring_idx/syncobjs (same leading fields)
#define VIRTGPU_GETPARAM_ 0xc0106443U
#define VIRTGPU_RESOURCE_CREATE_ 0xc0386444U
#define VIRTGPU_RESOURCE_INFO_ 0xc0106445U
#define VIRTGPU_TRANSFER_FROM_HOST_ 0xc02c6446U
#define VIRTGPU_TRANSFER_TO_HOST_ 0xc02c6447U
#define VIRTGPU_WAIT_ 0xc0086448U
#define VIRTGPU_GET_CAPS_ 0xc0186449U
#define VIRTGPU_RESOURCE_CREATE_BLOB_ 0xc030644aU
#define VIRTGPU_RESOURCE_CREATE_BLOB_PAD_ 0xc038644aU   // same leading fields, 8 trailing bytes ignored
#define VIRTGPU_CONTEXT_INIT_ 0xc010644bU
#define VIRTGPU_PARAM_3D_FEATURES 1
#define VIRTGPU_PARAM_CAPSET_QUERY_FIX 2
#define VIRTGPU_PARAM_RESOURCE_BLOB 3
#define VIRTGPU_PARAM_HOST_VISIBLE 4
#define VIRTGPU_PARAM_CROSS_DEVICE 5
#define VIRTGPU_PARAM_CONTEXT_INIT 6
#define VIRTGPU_PARAM_SUPPORTED_CAPSET_IDS 7
#define VIRTGPU_BLOB_MEM_GUEST 1
#define VIRTGPU_BLOB_MEM_HOST3D 2
#define VIRTGPU_BLOB_MEM_HOST3D_GUEST 3
#define VIRTGPU_EXECBUF_RING_IDX 4
#define VIRTGPU_CONTEXT_PARAM_CAPSET_ID 1
#define VIRTGPU_CONTEXT_PARAM_NUM_RINGS 2
#define VIRTGPU_CONTEXT_PARAM_POLL_RINGS_MASK 3
#define VIRTGPU_MAX_RINGS 64
#define VIRTGPU_COMMAND_LIMIT (16U << 20)

#define CAP_DUMB_BUFFER 1
#define CAP_DUMB_PREFERRED_DEPTH 3
#define CAP_DUMB_PREFER_SHADOW 4
#define CAP_PRIME 5
#define CAP_TIMESTAMP_MONOTONIC 6
#define CAP_CURSOR_WIDTH 8
#define CAP_CURSOR_HEIGHT 9
#define CAP_CRTC_IN_VBLANK_EVENT 0x12
#define CLIENT_CAP_STEREO_3D 1
#define CLIENT_CAP_UNIVERSAL_PLANES 2
#define CLIENT_CAP_ATOMIC 3
#define CLIENT_CAP_ASPECT_RATIO 4
#define CAP_SYNCOBJ 0x13
#define CAP_SYNCOBJ_TIMELINE 0x14
#define DRM_CLOEXEC_ 02000000U

#define MAX_HANDLES 1024
#define BUFFER_LIMIT (64ULL << 20)
#define TOTAL_BUDGET (512ULL << 20)

struct version { int32_t major, minor, patch, pad; uint64_t name_len, name, date_len, date, desc_len, desc; };
struct get_cap { uint64_t capability, value; };
struct gem_close { uint32_t handle, pad; };
struct prime { uint32_t handle, flags; int32_t fd; };
struct create_dumb { uint32_t height, width, bpp, flags, handle, pitch; uint64_t size; };
struct map_dumb { uint32_t handle, pad; uint64_t offset; };
struct card_res { uint64_t fbs, crtcs, connectors, encoders; uint32_t count_fbs, count_crtcs, count_connectors, count_encoders, min_width, max_width, min_height, max_height; };
struct modeinfo { uint32_t clock; uint16_t hdisplay, hsync_start, hsync_end, htotal, hskew, vdisplay, vsync_start, vsync_end, vtotal, vscan; uint32_t vrefresh, flags, type; char name[32]; };
struct mode_crtc { uint64_t set_connectors; uint32_t count_connectors, crtc_id, fb_id, x, y, gamma_size, mode_valid; struct modeinfo mode; };
struct get_encoder { uint32_t encoder_id, encoder_type, crtc_id, possible_crtcs, possible_clones; };
struct get_connector { uint64_t encoders, modes, props, prop_values; uint32_t count_modes, count_props, count_encoders, encoder_id, connector_id, connector_type, connector_type_id, connection, mm_width, mm_height, subpixel, pad; };
struct get_property { uint64_t values, enum_blobs; uint32_t prop_id, flags; char name[32]; uint32_t count_values, count_enum_blobs; };
struct property_enum { uint64_t value; char name[32]; };
struct blob_get { uint32_t blob_id, length; uint64_t data; };
struct blob_create { uint64_t data; uint32_t length, blob_id; };
struct atomic_cmd { uint32_t flags, count_objs; uint64_t objs, count_props, props, prop_values, reserved, user_data; };
struct syncobj_create { uint32_t handle, flags; };
struct syncobj_handle { uint32_t handle, flags; int32_t fd; uint32_t pad; uint64_t point; };
struct syncobj_wait { uint64_t handles; int64_t timeout_nsec; uint32_t count_handles, flags, first_signaled, pad; uint64_t deadline_nsec; };
struct syncobj_array { uint64_t handles; uint32_t count_handles, pad; };
struct syncobj_timeline_wait { uint64_t handles, points; int64_t timeout_nsec; uint32_t count_handles, flags, first_signaled, pad; uint64_t deadline_nsec; };
struct syncobj_timeline_array { uint64_t handles, points; uint32_t count_handles, flags; };
struct syncobj_transfer { uint32_t src_handle, dst_handle; uint64_t src_point, dst_point; uint32_t flags, pad; };
struct fb_cmd { uint32_t fb_id, width, height, pitch, bpp, depth, handle; };
struct fb_cmd2 { uint32_t fb_id, width, height, pixel_format, flags, handles[4], pitches[4], offsets[4]; uint64_t modifier[4]; };
struct page_flip { uint32_t crtc_id, fb_id, flags, reserved; uint64_t user_data; };
struct plane_res { uint64_t planes; uint32_t count_planes, pad; };
struct get_plane { uint32_t plane_id, crtc_id, fb_id, possible_crtcs, gamma_size, count_format_types; uint64_t format_types; };
struct obj_get_properties { uint64_t props, prop_values; uint32_t count_props, obj_id, obj_type, pad; };
struct obj_set_property { uint64_t value; uint32_t prop_id, obj_id, obj_type, pad; };
struct crtc_sequence { uint32_t crtc_id, active; uint64_t sequence; int64_t sequence_ns; };
struct queue_sequence { uint32_t crtc_id, flags; uint64_t sequence, user_data; };
union wait_vblank {
    struct { uint32_t type, sequence; uint64_t signal; } request;
    struct { uint32_t type, sequence; int64_t sec, usec; } reply;
};
struct vblank_event { uint32_t type, length; uint64_t user_data; uint32_t tv_sec, tv_usec, sequence, crtc_id; };
struct sequence_event { uint32_t type, length; uint64_t user_data; int64_t time_ns; uint64_t sequence; };
union display_event { struct vblank_event vblank; struct sequence_event sequence; };
_Static_assert(sizeof(struct card_res) == 64 && sizeof(struct modeinfo) == 68 && sizeof(struct mode_crtc) == 104 &&
    sizeof(struct get_connector) == 80 && sizeof(struct get_property) == 64 && sizeof(struct fb_cmd2) == 104 &&
    sizeof(struct get_plane) == 32 && sizeof(struct obj_get_properties) == 32 && sizeof(union display_event) == 32 &&
    sizeof(struct queue_sequence) == 24 && sizeof(union wait_vblank) == 24 && sizeof(struct atomic_cmd) == 56 &&
    sizeof(struct syncobj_handle) == 24 && sizeof(struct syncobj_wait) == 40 && sizeof(struct syncobj_timeline_wait) == 48 &&
    sizeof(struct syncobj_transfer) == 32 && sizeof(struct syncobj_timeline_array) == 24,
    "struct layouts must match Linux's drm_mode.h");

// A buffer is a page-aligned range of a memfd: its own (dumb) or the one
// behind an imported software dmabuf.
struct buffer {
    atomic_uint refs;
    struct fd *source; // retained
    uint64_t offset, size, map_offset;
    bool dumb;
    // virtio-gpu: host resource and the host mapping of its guest-visible backing.
    uint32_t res_id;
    uint32_t blob_res_id;      // guest-only blob resource id (no host resource behind it)
    uint32_t blob_mem;
    void *host_map;
    struct buffer *next_virgl; // virgl_buffers list (PRIME imports find the same resource)
};
#define EVENT_QUEUE 16
#define MAX_SYNCOBJS 64
struct syncobj { bool used, signaled; uint64_t point; };
struct drm_file {
    lock_t lock;
    bool atomic;           // DRM_CLIENT_CAP_ATOMIC
    bool context_init;     // VIRTGPU_CONTEXT_INIT done
    uint32_t num_rings;
    struct syncobj syncobjs[MAX_SYNCOBJS];  // handle n is syncobjs[n - 1]
    bool virgl;            // virtio-gpu render node: one host virgl context per open file
    bool ctx_created;
    uint32_t ctx_id;
    struct buffer *handles[MAX_HANDLES]; // handle n is handles[n - 1]
    union display_event events[EVENT_QUEUE];
    unsigned event_count;
    struct { uint64_t sequence, user_data; uint32_t type; } pending[EVENT_QUEUE];
    unsigned pending_count, flip_reservations;
    pthread_t vblank_thread;
    pthread_cond_t vblank_wake;
    bool vblank_started, vblank_stop;
};

static atomic_ullong allocated;
static atomic_ullong next_map = 1;

static const struct lr_virgl_backend *virgl;
void lr_virgl_install(const struct lr_virgl_backend *backend) { virgl = backend; }
static atomic_ullong virgl_scanout_seq;
static atomic_bool virgl_scanout_on;
static lock_t virgl_lock = LOCK_INITIALIZER;   // virgl_buffers
static struct buffer *virgl_buffers;
static atomic_uint next_virgl_ctx = 1, next_virgl_res = 1;

static void buffer_put(struct buffer *b) {
    if (atomic_fetch_sub(&b->refs, 1) != 1) return;
    if (b->res_id) {
        lock(&virgl_lock);
        for (struct buffer **p = &virgl_buffers; *p; p = &(*p)->next_virgl)
            if (*p == b) { *p = b->next_virgl; break; }
        unlock(&virgl_lock);
        virgl->resource_unref(b->res_id);
        if (b->host_map) munmap(b->host_map, b->size);
    }
    if (b->dumb) atomic_fetch_sub(&allocated, b->size);
    fd_close(b->source);
    free(b);
}

static int install_handle(struct drm_file *f, struct buffer *b, uint32_t *handle) {
    for (unsigned i = 0; i < MAX_HANDLES; i++) {
        if (!f->handles[i]) { f->handles[i] = b; *handle = i + 1; return 0; }
    }
    return _ENOSPC;
}
static struct buffer *lookup(struct drm_file *f, uint32_t handle) {
    return handle && handle <= MAX_HANDLES ? f->handles[handle - 1] : NULL;
}

static int create_dumb(struct drm_file *f, struct create_dumb *c) {
    if (!c->width || !c->height || !c->bpp || c->bpp > 32 || c->flags || c->width > 16384 || c->height > 16384)
        return _EINVAL;
    uint64_t pitch = ((uint64_t) c->width * ((c->bpp + 7) / 8) + 63) & ~63ULL;
    uint64_t size = (pitch * c->height + PAGE_SIZE - 1) & ~(uint64_t) (PAGE_SIZE - 1);
    if (size > BUFFER_LIMIT) return _EINVAL;
    unsigned long long old = atomic_load(&allocated);
    do { if (size > TOTAL_BUDGET - old) return _ENOMEM; }
    while (!atomic_compare_exchange_weak(&allocated, &old, old + size));
    int error = 0;
    struct fd *memfd = memfd_new("drm-dumb", 0, &error);
    if (memfd && ftruncate(memfd->real_fd, size) != 0) { error = errno_map(); fd_close(memfd); memfd = NULL; }
    if (!memfd) { atomic_fetch_sub(&allocated, size); return error; }
    // Fixed size, as a GEM object: the software dmabuf exporter requires it.
    memfd->memfd->seals = F_SEAL_SHRINK_ | F_SEAL_GROW_ | F_SEAL_SEAL_;
    struct buffer *b = calloc(1, sizeof *b);
    if (!b) { fd_close(memfd); atomic_fetch_sub(&allocated, size); return _ENOMEM; }
    *b = (struct buffer) {.source = memfd, .size = size, .dumb = true,
        .map_offset = atomic_fetch_add(&next_map, 1) << 32};
    atomic_init(&b->refs, 1);
    lock(&f->lock);
    error = install_handle(f, b, &c->handle);
    unlock(&f->lock);
    if (error) { buffer_put(b); return error; }
    c->pitch = (uint32_t) pitch;
    c->size = size;
    return 0;
}

static int release_handle(struct drm_file *f, uint32_t handle) {
    lock(&f->lock);
    struct buffer *b = lookup(f, handle);
    if (b) f->handles[handle - 1] = NULL;
    unlock(&f->lock);
    if (!b) return _EINVAL;
    buffer_put(b);
    return 0;
}

static void exported_buffer_put(void *buffer) { buffer_put(buffer); }

static int handle_to_fd(struct drm_file *f, struct prime *p) {
    lock(&f->lock);
    struct buffer *b = lookup(f, p->handle);
    struct fd *source = b ? fd_retain(b->source) : NULL;
    if (b) atomic_fetch_add(&b->refs, 1);
    uint64_t offset = b ? b->offset : 0, size = b ? b->size : 0;
    unlock(&f->lock);
    if (!source) return _ENOENT;
    // A dma-buf owns the GEM object, not only its CPU pages. KWin exports a
    // GBM BO, destroys the BO and subsequently imports the still-live dma-buf.
    int fd = software_dmabuf_export_owned(source, offset, size, p->flags & DRM_CLOEXEC_ ? 1 : 0,
            b, exported_buffer_put);
    if (fd < 0) return fd;
    p->fd = fd;
    return 0;
}

static int fd_to_handle(struct drm_file *f, struct prime *p) {
    struct fd *dmabuf = f_get(p->fd);
    struct fd *source;
    uint64_t offset, size;
    if (!dmabuf || !software_dmabuf_source(dmabuf, &source, &offset, &size)) return _EINVAL;
    if (f->virgl) {
        // A virtio-gpu buffer imported again is the same host resource.
        lock(&virgl_lock);
        struct buffer *shared = NULL;
        for (struct buffer *b = virgl_buffers; b; b = b->next_virgl)
            if (b->source == source && b->offset == offset) { shared = b; atomic_fetch_add(&shared->refs, 1); break; }
        unlock(&virgl_lock);
        if (shared) {
            lock(&f->lock);
            for (unsigned i = 0; i < MAX_HANDLES; i++)
                if (f->handles[i] == shared) { p->handle = i + 1; unlock(&f->lock); buffer_put(shared); return 0; }
            int error = install_handle(f, shared, &p->handle);
            unlock(&f->lock);
            if (error) { buffer_put(shared); return error; }
            return 0;
        }
    }
    lock(&f->lock);
    // The same buffer imported twice is the same handle, as in the kernel.
    for (unsigned i = 0; i < MAX_HANDLES; i++) {
        struct buffer *b = f->handles[i];
        if (b && b->source == source && b->offset == offset && b->size == size) {
            p->handle = i + 1;
            unlock(&f->lock);
            return 0;
        }
    }
    struct buffer *b = calloc(1, sizeof *b);
    int error = b ? 0 : _ENOMEM;
    if (b) {
        *b = (struct buffer) {.source = fd_retain(source), .offset = offset, .size = size,
            .map_offset = atomic_fetch_add(&next_map, 1) << 32};
        atomic_init(&b->refs, 1);
        error = install_handle(f, b, &p->handle);
    }
    unlock(&f->lock);
    if (error && b) buffer_put(b);
    return error;
}

static int write_string(uint64_t address, uint64_t *length, const char *text) {
    size_t n = strlen(text);
    if (address && *length && user_write((addr_t) address, text, n < *length ? n : *length))
        return _EFAULT;
    *length = n;
    return 0;
}

// ---- Legacy modesetting on one virtual output -------------------------------
// Object ids are fixed; framebuffers are device-wide like in the kernel.
enum { CONNECTOR_ID = 31, ENCODER_ID = 32, CRTC_ID = 33, PLANE_ID = 34, PROP_TYPE = 40, PROP_DPMS = 41, FB_BASE = 100 };
#define OBJ_CONNECTOR 0xc0c0c0c0U
#define OBJ_CRTC 0xccccccccU
#define OBJ_PLANE 0xeeeeeeeeU
#define FOURCC(a, b, c, d) ((uint32_t) (a) | (uint32_t) (b) << 8 | (uint32_t) (c) << 16 | (uint32_t) (d) << 24)
#define MAX_FBS 64
#define MAX_MODES 4
struct framebuffer { uint32_t width, height, format, pitch, offset; struct buffer *buffer; const void *owner; bool closed; };
static struct {
    lock_t lock;
    struct framebuffer fbs[MAX_FBS];   // fb id FB_BASE + i
    uint32_t scanout;                  // fb id on the CRTC, 0 when off
    bool mode_valid;
    struct modeinfo mode, modes[MAX_MODES];
    unsigned mode_count;
    uint64_t last_flip_ns;
    uint32_t mode_blob;                // MODE_ID blob of the active mode (0 for a legacy SETCRTC)
} kms;
static pthread_once_t kms_once = PTHREAD_ONCE_INIT;

static void make_mode(struct modeinfo *m, unsigned w, unsigned h, bool preferred) {
    *m = (struct modeinfo) {.hdisplay = w, .hsync_start = w + 48, .hsync_end = w + 80, .htotal = w + 160,
        .vdisplay = h, .vsync_start = h + 3, .vsync_end = h + 8, .vtotal = h + 30, .vrefresh = 60,
        .type = 1 << 6 | (preferred ? 1 << 3 : 0)};
    m->clock = (uint32_t) ((uint64_t) m->htotal * m->vtotal * 60 / 1000);
    snprintf(m->name, sizeof m->name, "%ux%u", w, h);
}
// The first (preferred) mode is the session's display size, so compositors
// that only use listed modes (wlroots/Wayfire) fill the viewer exactly.
static void kms_set_modes(unsigned w, unsigned h) {
    static const unsigned extra[][2] = {{1920, 1080}, {1280, 720}, {1024, 768}};
    kms.mode_count = 0;
    make_mode(&kms.modes[kms.mode_count++], w, h, true);
    for (unsigned i = 0; i < 3 && kms.mode_count < MAX_MODES; i++)
        if (extra[i][0] != w || extra[i][1] != h) make_mode(&kms.modes[kms.mode_count++], extra[i][0], extra[i][1], false);
}
// Start-up size: ISH_SOFTWARE_DRM_MODE=WxH (test runtimes), else 1280x720.
static void kms_init(void) {
    lock_init(&kms.lock);
    unsigned w = 0, h = 0;
    const char *mode = getenv("ISH_SOFTWARE_DRM_MODE");
    if (!mode || sscanf(mode, "%ux%u", &w, &h) != 2 || w < 320 || h < 240 || w > 4096 || h > 4096) { w = 1280; h = 720; }
    kms_set_modes(w, h);
}
// The app sets each desktop session's size before the compositor starts.
void drm_set_display_size(unsigned width, unsigned height) {
    if (width < 320 || height < 240 || width > 4096 || height > 4096) return;
    pthread_once(&kms_once, kms_init);
    lock(&kms.lock);
    kms_set_modes(width, height);
    unlock(&kms.lock);
}

static uint64_t monotonic_ns(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t) t.tv_sec * 1000000000 + t.tv_nsec;
}
// The virtual 60 Hz display keeps scanning even when no client flips a
// buffer. Xorg/Present query this clock while scheduling swaps; counting only
// page flips leaves their media-stream counter frozen and stalls KWin.
#define VBLANK_PERIOD_NS 16666667ULL
static struct crtc_sequence vblank_now(void) {
    uint64_t sequence = monotonic_ns() / VBLANK_PERIOD_NS;
    return (struct crtc_sequence) {.sequence = sequence,
        .sequence_ns = (int64_t) (sequence * VBLANK_PERIOD_NS)};
}

// One sleeping worker per card file that requests vblank notifications.
// close() wakes and joins it before freeing the file; no callback retains a
// stale fd, and an idle file has no periodic timer wakeups.
static void *vblank_worker(void *opaque) {
    struct fd *fd = opaque;
    struct drm_file *f = fd->data;
    lock(&f->lock);
    while (!f->vblank_stop) {
        if (!f->pending_count) {
            pthread_cond_wait(&f->vblank_wake, &f->lock.m);
            f->lock.owner = pthread_self();
            continue;
        }
        struct crtc_sequence sample = vblank_now();
        bool wake = false;
        uint64_t next = UINT64_MAX;
        for (unsigned i = 0; i < f->pending_count;) {
            if (f->pending[i].sequence > sample.sequence) {
                if (f->pending[i].sequence < next) next = f->pending[i].sequence;
                i++; continue;
            }
            union display_event *event = &f->events[f->event_count++];
            if (f->pending[i].type == 3) {
                event->sequence = (struct sequence_event) {.type = 3, .length = sizeof *event,
                    .user_data = f->pending[i].user_data, .time_ns = sample.sequence_ns,
                    .sequence = sample.sequence};
            } else {
                event->vblank = (struct vblank_event) {.type = 1, .length = sizeof *event,
                    .user_data = f->pending[i].user_data, .tv_sec = sample.sequence_ns / 1000000000,
                    .tv_usec = sample.sequence_ns % 1000000000 / 1000,
                    .sequence = (uint32_t) sample.sequence, .crtc_id = CRTC_ID};
            }
            f->pending[i] = f->pending[--f->pending_count];
            wake = true;
        }
        if (wake) {
            unlock(&f->lock); poll_wakeup(fd, POLL_READ); lock(&f->lock);
            continue;
        }
        uint64_t due = next * VBLANK_PERIOD_NS, now = monotonic_ns();
        if (now >= due) continue;
        uint64_t remaining = due - now;
        struct timespec wait = {.tv_sec = remaining / 1000000000, .tv_nsec = remaining % 1000000000};
#ifdef __APPLE__
        pthread_cond_timedwait_relative_np(&f->vblank_wake, &f->lock.m, &wait);
#else
        struct timespec deadline = {.tv_sec = due / 1000000000, .tv_nsec = due % 1000000000};
        pthread_cond_timedwait(&f->vblank_wake, &f->lock.m, &deadline);
#endif
        f->lock.owner = pthread_self();
    }
    unlock(&f->lock);
    return NULL;
}

static int queue_vblank(struct fd *fd, uint64_t sequence, uint64_t user_data, uint32_t type) {
    if (sequence > INT64_MAX / VBLANK_PERIOD_NS) return _EINVAL;
    struct drm_file *f = fd->data;
    lock(&f->lock);
    if (f->event_count + f->pending_count + f->flip_reservations >= EVENT_QUEUE) { unlock(&f->lock); return _EBUSY; }
    unsigned n = f->pending_count++;
    f->pending[n].sequence = sequence; f->pending[n].user_data = user_data; f->pending[n].type = type;
    if (!f->vblank_started) {
        int err = pthread_create(&f->vblank_thread, NULL, vblank_worker, fd);
        if (err) { f->pending_count--; unlock(&f->lock); return _EAGAIN; }
        f->vblank_started = true;
    }
    pthread_cond_signal(&f->vblank_wake);
    unlock(&f->lock);
    return 0;
}

// Match the kernel's guest-aware sleep protocol: a pending guest signal can
// outlive its host SIGUSR1 notification, so host nanosleep alone is insufficient.
static int wait_vblank_deadline(uint64_t due) {
    cond_t condition;
    lock_t mutex;
    cond_init(&condition);
    lock_init(&mutex);
    int error = 0;
    lock(&mutex);
    for (;;) {
        uint64_t now = monotonic_ns();
        if (now >= due) break;
        uint64_t remaining = due - now;
        struct timespec wait = {.tv_sec = remaining / 1000000000, .tv_nsec = remaining % 1000000000};
        int result = wait_for(&condition, &mutex, &wait);
        if (result < 0 && result != _ETIMEDOUT) { error = result; break; }
        // Blocked signals and spurious wakeups must not complete the wait early.
    }
    unlock(&mutex);
    cond_destroy(&condition);
    pthread_mutex_destroy(&mutex.m);
    return error;
}

static int wait_vblank(struct fd *fd, union wait_vblank *v) {
    uint32_t type = v->request.type;
    if (type & ~(1U | 0x04000000U | 0x10000000U)) return _EINVAL;
    struct crtc_sequence sample = vblank_now();
    int32_t delta = (int32_t) (v->request.sequence - (uint32_t) sample.sequence);
    uint64_t target = type & 1 ? sample.sequence + v->request.sequence :
        sample.sequence + (delta > 0 ? delta : 0);
    if (target <= sample.sequence && (type & 0x10000000U)) target = sample.sequence + 1;
    if (type & 0x04000000U) {
        int err = queue_vblank(fd, target, v->request.signal, 1);
        if (!err) v->reply.sequence = (uint32_t) target;
        return err;
    }
    int error = wait_vblank_deadline(target * VBLANK_PERIOD_NS);
    if (error) return error;
    sample = vblank_now();
    v->reply.sequence = (uint32_t) sample.sequence;
    v->reply.sec = sample.sequence_ns / 1000000000;
    v->reply.usec = sample.sequence_ns % 1000000000 / 1000;
    return 0;
}
static int put_ids(uint64_t address, uint32_t capacity, const uint32_t *ids, uint32_t count) {
    if (address && capacity >= count && count && user_write((addr_t) address, ids, count * sizeof *ids)) return _EFAULT;
    return 0;
}
static struct framebuffer *fb_lookup(uint32_t id) {
    return id >= FB_BASE && id < FB_BASE + MAX_FBS && kms.fbs[id - FB_BASE].buffer && !kms.fbs[id - FB_BASE].closed ? &kms.fbs[id - FB_BASE] : NULL;
}
// A framebuffer removed with CLOSEFB stays on screen until the next frame
// replaces it, as in the kernel; called with kms.lock held, returns the
// buffer to release (after unlocking).
static struct buffer *drop_closed_scanout(uint32_t previous) {
    if (previous < FB_BASE || previous >= FB_BASE + MAX_FBS || previous == kms.scanout) return NULL;
    struct framebuffer *f = &kms.fbs[previous - FB_BASE];
    if (!f->buffer || !f->closed) return NULL;
    struct buffer *b = f->buffer;
    *f = (struct framebuffer) {0};
    return b;
}

// ---- Object properties (legacy and atomic) -----------------------------------
enum {
    PROP_FB_ID = 42, PROP_PLANE_CRTC_ID, PROP_SRC_X, PROP_SRC_Y, PROP_SRC_W, PROP_SRC_H,
    PROP_CRTC_X, PROP_CRTC_Y, PROP_CRTC_W, PROP_CRTC_H, PROP_IN_FENCE_FD,
    PROP_ACTIVE, PROP_MODE_ID, PROP_OUT_FENCE_PTR, PROP_CONNECTOR_CRTC_ID,
};
#define OBJ_FB 0xfbfbfbfbU
#define OBJ_BLOB 0xbbbbbbbbU
#define PROP_RANGE (1U << 1)
#define PROP_IMMUTABLE (1U << 2)
#define PROP_ENUM (1U << 3)
#define PROP_BLOB (1U << 4)
#define PROP_OBJECT (1U << 6)
#define PROP_SIGNED_RANGE (2U << 6)
#define PROP_ATOMIC 0x80000000U
struct prop_def { uint32_t id, flags; const char *name; int64_t min, max; uint32_t object_type; };
static const struct prop_def prop_defs[] = {
    {PROP_TYPE, PROP_ENUM | PROP_IMMUTABLE, "type", 0, 0, 0},
    {PROP_DPMS, PROP_ENUM, "DPMS", 0, 0, 0},
    {PROP_FB_ID, PROP_OBJECT | PROP_ATOMIC, "FB_ID", 0, 0, OBJ_FB},
    {PROP_PLANE_CRTC_ID, PROP_OBJECT | PROP_ATOMIC, "CRTC_ID", 0, 0, OBJ_CRTC},
    {PROP_SRC_X, PROP_RANGE | PROP_ATOMIC, "SRC_X", 0, UINT32_MAX, 0},
    {PROP_SRC_Y, PROP_RANGE | PROP_ATOMIC, "SRC_Y", 0, UINT32_MAX, 0},
    {PROP_SRC_W, PROP_RANGE | PROP_ATOMIC, "SRC_W", 0, UINT32_MAX, 0},
    {PROP_SRC_H, PROP_RANGE | PROP_ATOMIC, "SRC_H", 0, UINT32_MAX, 0},
    {PROP_CRTC_X, PROP_SIGNED_RANGE | PROP_ATOMIC, "CRTC_X", INT32_MIN, INT32_MAX, 0},
    {PROP_CRTC_Y, PROP_SIGNED_RANGE | PROP_ATOMIC, "CRTC_Y", INT32_MIN, INT32_MAX, 0},
    {PROP_CRTC_W, PROP_RANGE | PROP_ATOMIC, "CRTC_W", 0, INT32_MAX, 0},
    {PROP_CRTC_H, PROP_RANGE | PROP_ATOMIC, "CRTC_H", 0, INT32_MAX, 0},
    {PROP_IN_FENCE_FD, PROP_SIGNED_RANGE | PROP_ATOMIC, "IN_FENCE_FD", -1, INT32_MAX, 0},
    {PROP_ACTIVE, PROP_RANGE | PROP_ATOMIC, "ACTIVE", 0, 1, 0},
    {PROP_MODE_ID, PROP_BLOB | PROP_ATOMIC, "MODE_ID", 0, 0, 0},
    {PROP_OUT_FENCE_PTR, PROP_RANGE | PROP_ATOMIC, "OUT_FENCE_PTR", 0, INT64_MAX, 0},
    {PROP_CONNECTOR_CRTC_ID, PROP_OBJECT | PROP_ATOMIC, "CRTC_ID", 0, 0, OBJ_CRTC},
};
static const struct prop_def *prop_find(uint32_t id) {
    for (unsigned i = 0; i < sizeof prop_defs / sizeof *prop_defs; i++) if (prop_defs[i].id == id) return &prop_defs[i];
    return NULL;
}
static const uint32_t plane_props[] = {PROP_TYPE, PROP_FB_ID, PROP_PLANE_CRTC_ID, PROP_SRC_X, PROP_SRC_Y, PROP_SRC_W, PROP_SRC_H,
    PROP_CRTC_X, PROP_CRTC_Y, PROP_CRTC_W, PROP_CRTC_H, PROP_IN_FENCE_FD};
static const uint32_t crtc_props[] = {PROP_ACTIVE, PROP_MODE_ID, PROP_OUT_FENCE_PTR};
static const uint32_t connector_props[] = {PROP_DPMS, PROP_CONNECTOR_CRTC_ID};

static uint32_t object_kind(uint32_t obj_type, uint32_t obj_id) {
    bool any = obj_type == 0;   // DRM_MODE_OBJECT_ANY: the id alone selects the object
    if ((any || obj_type == OBJ_PLANE) && obj_id == PLANE_ID) return OBJ_PLANE;
    if ((any || obj_type == OBJ_CONNECTOR) && obj_id == CONNECTOR_ID) return OBJ_CONNECTOR;
    if ((any || obj_type == OBJ_CRTC) && obj_id == CRTC_ID) return OBJ_CRTC;
    return 0;
}
static const uint32_t *kind_props(uint32_t kind, unsigned *count) {
    if (kind == OBJ_PLANE) { *count = sizeof plane_props / 4; return plane_props; }
    if (kind == OBJ_CRTC) { *count = sizeof crtc_props / 4; return crtc_props; }
    *count = sizeof connector_props / 4; return connector_props;
}
// Current value of a property; called with kms.lock held.
static uint64_t prop_value(uint32_t id) {
    uint32_t w = kms.mode_valid ? kms.mode.hdisplay : 0, h = kms.mode_valid ? kms.mode.vdisplay : 0;
    switch (id) {
        case PROP_TYPE: return 1;   // primary
        case PROP_FB_ID: return kms.mode_valid ? kms.scanout : 0;
        case PROP_PLANE_CRTC_ID: case PROP_CONNECTOR_CRTC_ID: return kms.mode_valid ? CRTC_ID : 0;
        case PROP_SRC_W: return (uint64_t) w << 16;
        case PROP_SRC_H: return (uint64_t) h << 16;
        case PROP_CRTC_W: return w;
        case PROP_CRTC_H: return h;
        case PROP_IN_FENCE_FD: return (uint64_t) -1;
        case PROP_ACTIVE: return kms.mode_valid;
        case PROP_MODE_ID: return kms.mode_valid ? kms.mode_blob : 0;
    }
    return 0;
}

static int get_property(struct get_property *p) {
    static const struct property_enum types[] = {{0, "Overlay"}, {1, "Primary"}, {2, "Cursor"}};
    static const struct property_enum dpms[] = {{0, "On"}, {1, "Standby"}, {2, "Suspend"}, {3, "Off"}};
    const struct prop_def *d = prop_find(p->prop_id);
    if (!d) return _ENOENT;
    const struct property_enum *e = NULL; uint32_t n = 0, values = 0;
    uint64_t v[2];
    memset(p->name, 0, sizeof p->name);
    strncpy(p->name, d->name, sizeof p->name - 1);
    p->flags = d->flags;
    if (d->flags & PROP_ENUM) { e = d->id == PROP_TYPE ? types : dpms; n = d->id == PROP_TYPE ? 3 : 4; }
    if (e) {
        if (p->values && p->count_values >= n)
            for (uint32_t i = 0; i < n; i++) if (user_write((addr_t) p->values + i * 8, &e[i].value, 8)) return _EFAULT;
        if (p->enum_blobs && p->count_enum_blobs >= n && user_write((addr_t) p->enum_blobs, e, n * sizeof *e)) return _EFAULT;
        p->count_values = p->count_enum_blobs = n;
        return 0;
    }
    if (d->flags & (PROP_RANGE | PROP_SIGNED_RANGE)) { v[0] = (uint64_t) d->min; v[1] = (uint64_t) d->max; values = 2; }
    else if (d->flags & PROP_OBJECT) { v[0] = d->object_type; values = 1; }
    if (values && p->values && p->count_values >= values && user_write((addr_t) p->values, v, values * 8)) return _EFAULT;
    p->count_values = values; p->count_enum_blobs = 0;
    return 0;
}

static int object_properties(struct obj_get_properties *o) {
    uint32_t kind = object_kind(o->obj_type, o->obj_id);
    if (!kind) return _ENOENT;
    unsigned n; const uint32_t *ids = kind_props(kind, &n);
    if (o->props && o->count_props >= n) {
        uint64_t values[16];
        lock(&kms.lock);
        for (unsigned i = 0; i < n; i++) values[i] = ids[i] == PROP_DPMS ? 0 : prop_value(ids[i]);
        unlock(&kms.lock);
        if (user_write((addr_t) o->props, ids, n * 4) || (o->prop_values && user_write((addr_t) o->prop_values, values, n * 8))) return _EFAULT;
    }
    o->count_props = n;
    return 0;
}

// ---- Property blobs (MODE_ID and friends) ---------------------------------------
#define MAX_BLOBS 16
#define BLOB_LIMIT 65536
#define BLOB_BASE 200
static struct { uint32_t id; uint32_t length; void *data; const void *owner; } blobs[MAX_BLOBS];   // under kms.lock
static uint32_t next_blob = BLOB_BASE;
static int blob_create(struct drm_file *f, struct blob_create *c) {
    if (!c->length || c->length > BLOB_LIMIT) return _EINVAL;
    void *data = malloc(c->length);
    if (!data) return _ENOMEM;
    if (user_read((addr_t) c->data, data, c->length)) { free(data); return _EFAULT; }
    int err = _ENOSPC;
    lock(&kms.lock);
    for (unsigned i = 0; i < MAX_BLOBS; i++) {
        if (blobs[i].id) continue;
        blobs[i].id = next_blob++; blobs[i].length = c->length; blobs[i].data = data; blobs[i].owner = f;
        c->blob_id = blobs[i].id; err = 0; break;
    }
    unlock(&kms.lock);
    if (err) free(data);
    return err;
}
static int blob_destroy(const struct drm_file *f, uint32_t id) {
    void *data = NULL; int err = _ENOENT;
    lock(&kms.lock);
    for (unsigned i = 0; i < MAX_BLOBS; i++) {
        if (!id || blobs[i].id != id) continue;
        if (blobs[i].owner != f) { err = _EPERM; break; }
        data = blobs[i].data; blobs[i] = (typeof(blobs[0])) {0}; err = 0;
        break;
    }
    unlock(&kms.lock);
    free(data);
    return err;
}
static void blobs_release(const struct drm_file *f) {
    lock(&kms.lock);
    for (unsigned i = 0; i < MAX_BLOBS; i++)
        if (blobs[i].id && blobs[i].owner == f) { free(blobs[i].data); blobs[i] = (typeof(blobs[0])) {0}; }
    unlock(&kms.lock);
}
static int blob_get(struct blob_get *g) {
    int err = _ENOENT;
    lock(&kms.lock);
    for (unsigned i = 0; i < MAX_BLOBS; i++) {
        if (!g->blob_id || blobs[i].id != g->blob_id) continue;
        err = 0;
        if (g->data && g->length >= blobs[i].length && user_write((addr_t) g->data, blobs[i].data, blobs[i].length)) err = _EFAULT;
        g->length = blobs[i].length;
        break;
    }
    unlock(&kms.lock);
    return err;
}

static int get_resources(struct card_res *r) {
    uint32_t crtc = CRTC_ID, connector = CONNECTOR_ID, encoder = ENCODER_ID, fbs[MAX_FBS], n = 0;
    lock(&kms.lock);
    for (unsigned i = 0; i < MAX_FBS; i++) if (kms.fbs[i].buffer) fbs[n++] = FB_BASE + i;
    unlock(&kms.lock);
    int err = put_ids(r->fbs, r->count_fbs, fbs, n);
    if (!err) err = put_ids(r->crtcs, r->count_crtcs, &crtc, 1);
    if (!err) err = put_ids(r->connectors, r->count_connectors, &connector, 1);
    if (!err) err = put_ids(r->encoders, r->count_encoders, &encoder, 1);
    r->count_fbs = n; r->count_crtcs = r->count_connectors = r->count_encoders = 1;
    r->min_width = r->min_height = 1; r->max_width = r->max_height = 8192;
    return err;
}

static int get_connector(struct get_connector *c) {
    if (c->connector_id != CONNECTOR_ID) return _ENOENT;
    uint32_t encoder = ENCODER_ID, props[2] = {PROP_DPMS, PROP_CONNECTOR_CRTC_ID};
    uint64_t values[2] = {0, 0};
    lock(&kms.lock); values[1] = prop_value(PROP_CONNECTOR_CRTC_ID); unlock(&kms.lock);
    if (c->modes && c->count_modes >= kms.mode_count &&
            user_write((addr_t) c->modes, kms.modes, kms.mode_count * sizeof(struct modeinfo))) return _EFAULT;
    int err = put_ids(c->encoders, c->count_encoders, &encoder, 1);
    if (!err) err = put_ids(c->props, c->count_props, props, 2);
    if (!err && c->prop_values && c->count_props >= 2 && user_write((addr_t) c->prop_values, values, sizeof values)) err = _EFAULT;
    c->count_modes = kms.mode_count; c->count_encoders = 1; c->count_props = 2;
    c->encoder_id = ENCODER_ID;
    c->connector_type = 15; // DRM_MODE_CONNECTOR_VIRTUAL
    c->connector_type_id = 1;
    c->connection = 1;      // connected
    c->mm_width = kms.modes[0].hdisplay * 254 / 960; // 96 DPI
    c->mm_height = kms.modes[0].vdisplay * 254 / 960;
    c->subpixel = 1;
    return err;
}

static void fill_crtc(struct mode_crtc *c) {
    lock(&kms.lock);
    c->fb_id = kms.scanout; c->x = c->y = 0; c->gamma_size = 0;
    c->mode_valid = kms.mode_valid; c->mode = kms.mode;
    unlock(&kms.lock);
}

// A framebuffer rendered by the host GPU (virtio-gpu resource) is copied into
// its shared guest memory once before it is shown, so the display bridge and
// everything after it read the finished frame. The owning file's context is
// taken under kms.lock (drm_close drops a file's framebuffers under it).
static void scanout_sync(uint32_t fb_id) {
    if (virgl && virgl->resource_metal_texture && !getenv("LR_FORCE_SHM_SCANOUT"))
        return;
    lock(&kms.lock);
    struct framebuffer *fb = fb_lookup(fb_id);
    struct framebuffer copy = fb && fb->buffer->res_id ? *fb : (struct framebuffer) {0};
    const struct drm_file *owner = copy.owner;
    uint32_t ctx = owner && owner->ctx_created ? owner->ctx_id : 0;
    if (copy.buffer) atomic_fetch_add(&copy.buffer->refs, 1);
    unlock(&kms.lock);
    if (!copy.buffer) return;
    struct lr_virgl_box box = {0, 0, 0, copy.width, copy.height, 1};
    int err = virgl->transfer(ctx, copy.buffer->res_id, 0, 0, copy.pitch, 0, &box, copy.offset);
    static atomic_uint reported;
    if (err && atomic_fetch_add(&reported, 1) < 8)
        fprintf(stderr, "VIRGL_SCANOUT: readback of resource %u (%ux%u pitch %u) failed: %d\n", copy.buffer->res_id, copy.width, copy.height, copy.pitch, err);
    buffer_put(copy.buffer);
}

static void notify_virgl_scanout(void) {
    uint32_t res_id = 0, w = 0, h = 0;
    uint64_t seq = 0;
    lock(&kms.lock);
    uint32_t id = kms.scanout;
    struct framebuffer *fb = fb_lookup(id);
    if (!fb && id >= FB_BASE && id < FB_BASE + MAX_FBS && kms.fbs[id - FB_BASE].buffer)
        fb = &kms.fbs[id - FB_BASE];
    if (fb && fb->buffer && fb->buffer->res_id) {
        res_id = fb->buffer->res_id;
        w = fb->width;
        h = fb->height;
        atomic_store_explicit(&virgl_scanout_on, true, memory_order_release);
        seq = atomic_fetch_add_explicit(&virgl_scanout_seq, 1, memory_order_acq_rel) + 1;
    } else {
        atomic_store_explicit(&virgl_scanout_on, false, memory_order_release);
    }
    unlock(&kms.lock);
    if (res_id && virgl && virgl->on_scanout)
        virgl->on_scanout(res_id, w, h, seq);
}

bool drm_virgl_scanout_active(void) {
    return virgl && virgl->resource_metal_texture &&
           atomic_load_explicit(&virgl_scanout_on, memory_order_acquire);
}

void *drm_copy_virgl_scanout_metal_texture(uint64_t *seq_inout, uint32_t *width_out, uint32_t *height_out, uint32_t *flags_out) {
    if (!virgl || !virgl->resource_metal_texture)
        return NULL;
    uint64_t cur = atomic_load_explicit(&virgl_scanout_seq, memory_order_acquire);
    if (!cur || (seq_inout && cur == *seq_inout))
        return NULL;
    lock(&kms.lock);
    uint32_t id = kms.scanout;
    struct framebuffer *fb = fb_lookup(id);
    if (!fb && id >= FB_BASE && id < FB_BASE + MAX_FBS && kms.fbs[id - FB_BASE].buffer)
        fb = &kms.fbs[id - FB_BASE];
    struct buffer *b = (fb && fb->buffer && fb->buffer->res_id) ? fb->buffer : NULL;
    uint32_t res_id = b ? b->res_id : 0;
    uint32_t w = fb ? fb->width : 0, h = fb ? fb->height : 0;
    if (b) atomic_fetch_add(&b->refs, 1);
    unlock(&kms.lock);
    if (!b)
        return NULL;
    uint32_t tw = 0, th = 0, flags = 0;
    void *tex = virgl->resource_metal_texture(res_id, &tw, &th, &flags);
    buffer_put(b);
    if (tex) {
        if (seq_inout) *seq_inout = cur;
        if (width_out) *width_out = w ? w : tw;
        if (height_out) *height_out = h ? h : th;
        if (flags_out) *flags_out = flags;
    }
    return tex;
}

static int set_crtc(struct mode_crtc *c) {
    if (c->crtc_id != CRTC_ID) return _ENOENT;
    if (c->count_connectors > 1) return _EINVAL;
    if (c->count_connectors) {
        uint32_t connector;
        if (user_read((addr_t) c->set_connectors, &connector, sizeof connector)) return _EFAULT;
        if (connector != CONNECTOR_ID) return _ENOENT;
    }
    if (c->mode_valid && c->fb_id != UINT32_MAX) scanout_sync(c->fb_id);
    lock(&kms.lock);
    int err = 0;
    uint32_t previous = kms.scanout;
    if (!c->mode_valid) { kms.mode_valid = false; kms.scanout = 0; kms.mode_blob = 0; }
    else {
        uint32_t fb = c->fb_id == UINT32_MAX ? kms.scanout : c->fb_id;
        struct framebuffer *f = fb_lookup(fb);
        if (!f || f->width < c->mode.hdisplay || f->height < c->mode.vdisplay) err = _EINVAL;
        else { kms.mode = c->mode; kms.mode_valid = true; kms.scanout = fb; kms.mode_blob = 0; }
    }
    struct buffer *dropped = drop_closed_scanout(previous);
    unlock(&kms.lock);
    if (dropped) buffer_put(dropped);
    if (!err) notify_virgl_scanout();
    return err;
}

static void queue_event(struct fd *fd, struct drm_file *f, uint64_t user_data) {
    struct crtc_sequence sample = vblank_now();
    uint64_t now = (uint64_t) sample.sequence_ns;
    lock(&f->lock);
    assert(f->flip_reservations > 0);
    f->flip_reservations--;
    f->events[f->event_count++].vblank = (struct vblank_event) {.type = 2 /* FLIP_COMPLETE */, .length = sizeof(struct vblank_event),
            .user_data = user_data, .tv_sec = (uint32_t) (now / 1000000000), .tv_usec = (uint32_t) (now % 1000000000 / 1000),
            .sequence = (uint32_t) sample.sequence, .crtc_id = CRTC_ID};
    unlock(&f->lock);
    poll_wakeup(fd, POLL_READ);
}

static int page_flip(struct fd *fd, struct drm_file *f, struct page_flip *p) {
    if (p->crtc_id != CRTC_ID || (p->flags & ~3U)) return _EINVAL;
    lock(&kms.lock);
    bool ok = kms.mode_valid && fb_lookup(p->fb_id);
    uint64_t due = kms.last_flip_ns + VBLANK_PERIOD_NS;
    unlock(&kms.lock);
    if (!ok) return _EINVAL;
    if (p->flags & 1) {
        lock(&f->lock);
        if (f->event_count + f->pending_count + f->flip_reservations >= EVENT_QUEUE) {
            unlock(&f->lock); return _EBUSY;
        }
        f->flip_reservations++;
        unlock(&f->lock);
    }
    scanout_sync(p->fb_id);
    // One flip per refresh: the flip completes at the next 60 Hz slot, so a
    // software compositor is paced as by vblank instead of spinning.
    uint64_t now = monotonic_ns();
    if (now < due) { struct timespec wait = {.tv_nsec = (long) (due - now)}; nanosleep(&wait, NULL); }
    lock(&kms.lock);
    uint32_t previous = kms.scanout;
    kms.scanout = p->fb_id; kms.last_flip_ns = monotonic_ns();
    struct buffer *dropped = drop_closed_scanout(previous);
    unlock(&kms.lock);
    if (dropped) buffer_put(dropped);
    notify_virgl_scanout();
    if (p->flags & 1) queue_event(fd, f, p->user_data);
    return 0;
}

// DRM_IOCTL_MODE_ATOMIC: one output, one primary plane. The requested state is
// gathered and validated first (TEST_ONLY stops there), then applied as one step.
#define ATOMIC_PAGE_FLIP_EVENT 1U
#define ATOMIC_PAGE_FLIP_ASYNC 2U
#define ATOMIC_TEST_ONLY 0x100U
#define ATOMIC_NONBLOCK 0x200U
#define ATOMIC_ALLOW_MODESET 0x400U
#define ATOMIC_MAX_OBJECTS 8
#define ATOMIC_MAX_PROPS 32
static int atomic_commit(struct fd *fd, struct drm_file *f, struct atomic_cmd *a) {
    if (!f->atomic) return _EINVAL;
    if ((a->flags & ~(ATOMIC_PAGE_FLIP_EVENT | ATOMIC_PAGE_FLIP_ASYNC | ATOMIC_TEST_ONLY | ATOMIC_NONBLOCK | ATOMIC_ALLOW_MODESET)) ||
            a->reserved || ((a->flags & ATOMIC_PAGE_FLIP_EVENT) && (a->flags & ATOMIC_TEST_ONLY)) ||
            a->count_objs > ATOMIC_MAX_OBJECTS) return _EINVAL;
    lock(&kms.lock);
    uint32_t fb = kms.scanout, mode_blob = kms.mode_blob;
    bool active = kms.mode_valid, plane_on = kms.mode_valid, connector_on = kms.mode_valid;
    struct modeinfo mode = kms.mode;
    unlock(&kms.lock);
    bool fb_set = false, mode_set = false, crtc_touched = false;
    uint64_t out_fence = 0;
    uint32_t total = 0;
    for (uint32_t i = 0; i < a->count_objs; i++) {
        uint32_t obj, count;
        if (user_read((addr_t) a->objs + 4 * i, &obj, 4) || user_read((addr_t) a->count_props + 4 * i, &count, 4)) return _EFAULT;
        uint32_t kind = object_kind(0, obj);
        if (!kind) return _ENOENT;
        if (count > ATOMIC_MAX_PROPS || total + count > ATOMIC_MAX_PROPS * ATOMIC_MAX_OBJECTS) return _EINVAL;
        unsigned n; const uint32_t *allowed = kind_props(kind, &n);
        for (uint32_t j = 0; j < count; j++, total++) {
            uint32_t id; uint64_t value;
            if (user_read((addr_t) a->props + 4 * (uint64_t) total, &id, 4) ||
                    user_read((addr_t) a->prop_values + 8 * (uint64_t) total, &value, 8)) return _EFAULT;
            bool ok = false;
            for (unsigned k = 0; k < n; k++) ok |= allowed[k] == id;
            if (!ok) return _ENOENT;
            const struct prop_def *d = prop_find(id);
            if ((d->flags & PROP_IMMUTABLE) && id != PROP_TYPE) return _EINVAL;
            switch (id) {
                case PROP_TYPE: break;   // immutable: a rewrite of the same value is ignored
                case PROP_DPMS: if (value > 3) return _EINVAL; break;
                case PROP_FB_ID: fb = (uint32_t) value; fb_set = true; if (value > UINT32_MAX) return _EINVAL; break;
                case PROP_PLANE_CRTC_ID: if (value && value != CRTC_ID) return _ENOENT; plane_on = value != 0; break;
                case PROP_CONNECTOR_CRTC_ID: if (value && value != CRTC_ID) return _ENOENT; connector_on = value != 0; break;
                case PROP_ACTIVE: if (value > 1) return _EINVAL; active = value; crtc_touched = true; break;
                case PROP_MODE_ID: {
                    mode_blob = (uint32_t) value; mode_set = true; crtc_touched = true;
                    if (!value) break;
                    int err = _ENOENT;
                    lock(&kms.lock);
                    for (unsigned b = 0; b < MAX_BLOBS; b++)
                        if (blobs[b].id == value) { err = blobs[b].length == sizeof mode ? 0 : _EINVAL; if (!err) memcpy(&mode, blobs[b].data, sizeof mode); }
                    unlock(&kms.lock);
                    if (err) return err;
                    break;
                }
                case PROP_OUT_FENCE_PTR: out_fence = value; break;
                case PROP_SRC_X: case PROP_SRC_Y: case PROP_SRC_W: case PROP_SRC_H:
                case PROP_CRTC_X: case PROP_CRTC_Y: case PROP_CRTC_W: case PROP_CRTC_H: break;   // no scaling or panning
                case PROP_IN_FENCE_FD: if ((int64_t) value < -1) return _EINVAL; break;   // host work is already complete
            }
        }
    }
    (void) crtc_touched;
    // The plane, connector and CRTC must agree: all on, or all off.
    bool on = active && plane_on && connector_on && fb;
    bool off = !active || (!plane_on && !fb) || !connector_on;
    if (!on && !off) return _EINVAL;
    struct framebuffer fbcopy = {0};
    lock(&kms.lock);
    if (on) {
        struct framebuffer *found = fb_lookup(fb);
        if (!found) { unlock(&kms.lock); return _ENOENT; }
        fbcopy = *found;
        bool have_mode = mode_set ? mode_blob != 0 : kms.mode_valid;
        if (!have_mode) { unlock(&kms.lock); return _EINVAL; }
        if (fbcopy.width < mode.hdisplay || fbcopy.height < mode.vdisplay) { unlock(&kms.lock); return _EINVAL; }
    }
    bool modeset = on != kms.mode_valid || (on && memcmp(&mode, &kms.mode, sizeof mode));
    unlock(&kms.lock);
    if (modeset && !(a->flags & (ATOMIC_ALLOW_MODESET | ATOMIC_TEST_ONLY))) return _EINVAL;
    if (a->flags & ATOMIC_TEST_ONLY) return 0;
    (void) fb_set;
    if (a->flags & ATOMIC_PAGE_FLIP_EVENT) {
        lock(&f->lock);
        if (f->event_count + f->pending_count + f->flip_reservations >= EVENT_QUEUE) { unlock(&f->lock); return _EBUSY; }
        f->flip_reservations++;
        unlock(&f->lock);
    }
    if (on) scanout_sync(fb);
    lock(&kms.lock);
    uint64_t due = kms.last_flip_ns + VBLANK_PERIOD_NS;
    unlock(&kms.lock);
    if (on && !modeset) {   // one flip per refresh, as page_flip does
        uint64_t now = monotonic_ns();
        if (now < due) { struct timespec wait = {.tv_nsec = (long) (due - now)}; nanosleep(&wait, NULL); }
    }
    lock(&kms.lock);
    uint32_t previous = kms.scanout;
    if (on) { kms.mode = mode; kms.mode_valid = true; kms.scanout = fb; kms.mode_blob = mode_set ? mode_blob : kms.mode_blob; kms.last_flip_ns = monotonic_ns(); }
    else { kms.mode_valid = false; kms.scanout = 0; kms.mode_blob = 0; }
    struct buffer *dropped = drop_closed_scanout(previous);
    unlock(&kms.lock);
    if (dropped) buffer_put(dropped);
    notify_virgl_scanout();
    if (out_fence) { int32_t none = -1; if (user_write((addr_t) out_fence, &none, sizeof none)) return _EFAULT; }
    if (a->flags & ATOMIC_PAGE_FLIP_EVENT) queue_event(fd, f, a->user_data);
    return 0;
}

static int add_fb(struct drm_file *f, uint32_t width, uint32_t height, uint32_t format, uint32_t handle, uint32_t pitch, uint32_t offset, uint32_t *id) {
    if (format != FOURCC('X', 'R', '2', '4') && format != FOURCC('A', 'R', '2', '4')) return _EINVAL;
    if (!width || !height || pitch < width * 4) return _EINVAL;
    lock(&f->lock);
    struct buffer *b = lookup(f, handle);
    if (b) atomic_fetch_add(&b->refs, 1);
    unlock(&f->lock);
    if (!b) return _ENOENT;
    if ((uint64_t) offset + (uint64_t) pitch * height > b->size) { buffer_put(b); return _EINVAL; }
    lock(&kms.lock);
    int err = _ENOSPC;
    for (unsigned i = 0; i < MAX_FBS; i++) {
        if (kms.fbs[i].buffer) continue;
        kms.fbs[i] = (struct framebuffer) {width, height, format, pitch, offset, b, f};
        *id = FB_BASE + i; err = 0; break;
    }
    unlock(&kms.lock);
    if (err) buffer_put(b);
    return err;
}

static int close_fb(uint32_t id) {
    lock(&kms.lock);
    struct framebuffer *f = fb_lookup(id);
    struct buffer *b = NULL;
    if (f && kms.scanout == id) f->closed = true;           // keep showing it
    else if (f) { b = f->buffer; *f = (struct framebuffer) {0}; }
    bool found = f != NULL;
    unlock(&kms.lock);
    if (b) buffer_put(b);
    return found ? 0 : _ENOENT;
}

static int remove_fb(uint32_t id) {
    lock(&kms.lock);
    struct framebuffer *f = fb_lookup(id);
    struct buffer *b = f ? f->buffer : NULL;
    bool cleared = false;
    if (f) { *f = (struct framebuffer) {0}; if (kms.scanout == id) { kms.scanout = 0; kms.mode_valid = false; cleared = true; } }
    unlock(&kms.lock);
    if (cleared) atomic_store_explicit(&virgl_scanout_on, false, memory_order_release);
    if (!b) return _ENOENT;
    buffer_put(b);
    return 0;
}

// GETFB/GETFB2 give the caller its own handle for the framebuffer's buffer;
// LinuxRunner's display bridge reads the scanout this way.
static int get_fb(struct drm_file *f, uint32_t id, struct fb_cmd2 *out) {
    lock(&kms.lock);
    struct framebuffer *fb = fb_lookup(id);
    // A closed framebuffer that is still on screen can be read.
    if (!fb && id == kms.scanout && id >= FB_BASE && id < FB_BASE + MAX_FBS && kms.fbs[id - FB_BASE].buffer)
        fb = &kms.fbs[id - FB_BASE];
    struct framebuffer copy = fb ? *fb : (struct framebuffer) {0};
    if (fb) atomic_fetch_add(&fb->buffer->refs, 1);
    unlock(&kms.lock);
    if (!fb) return _ENOENT;
    lock(&f->lock);
    uint32_t handle = 0;
    int err = install_handle(f, copy.buffer, &handle);
    unlock(&f->lock);
    if (err) { buffer_put(copy.buffer); return err; }
    memset(out, 0, sizeof *out);
    *out = (struct fb_cmd2) {.fb_id = id, .width = copy.width, .height = copy.height, .pixel_format = copy.format};
    out->handles[0] = handle; out->pitches[0] = copy.pitch; out->offsets[0] = copy.offset;
    return 0;
}

static int get_plane(struct get_plane *p) {
    if (p->plane_id != PLANE_ID) return _ENOENT;
    uint32_t formats[] = {FOURCC('X', 'R', '2', '4'), FOURCC('A', 'R', '2', '4')};
    if (p->format_types && p->count_format_types >= 2 && user_write((addr_t) p->format_types, formats, sizeof formats)) return _EFAULT;
    lock(&kms.lock);
    p->crtc_id = kms.mode_valid ? CRTC_ID : 0; p->fb_id = kms.scanout;
    unlock(&kms.lock);
    p->possible_crtcs = 1; p->gamma_size = 0; p->count_format_types = 2;
    return 0;
}

static ssize_t drm_ioctl_size(int command) {
    switch ((uint32_t) command) {
        case DRM_VERSION_: return sizeof(struct version);
        case VIRTGPU_MAP_: case VIRTGPU_GETPARAM_: case VIRTGPU_RESOURCE_INFO_: return 16;
        case VIRTGPU_EXECBUFFER_: return 64;
        case VIRTGPU_EXECBUFFER_V1_: return 32;
        case VIRTGPU_RESOURCE_CREATE_: return 56;
        case VIRTGPU_TRANSFER_FROM_HOST_: case VIRTGPU_TRANSFER_TO_HOST_: return 44;
        case VIRTGPU_WAIT_: return 8;
        case VIRTGPU_GET_CAPS_: return 24;
        case VIRTGPU_RESOURCE_CREATE_BLOB_: return 48;
        case VIRTGPU_RESOURCE_CREATE_BLOB_PAD_: return 56;
        case VIRTGPU_CONTEXT_INIT_: return 16;
        case DRM_MODE_ATOMIC_: return sizeof(struct atomic_cmd);
        case DRM_MODE_CREATEPROPBLOB_: return sizeof(struct blob_create);
        case DRM_MODE_DESTROYPROPBLOB_: return 4;
        case DRM_SYNCOBJ_CREATE_: case DRM_SYNCOBJ_DESTROY_: return sizeof(struct syncobj_create);
        case DRM_SYNCOBJ_HANDLE_TO_FD_: case DRM_SYNCOBJ_FD_TO_HANDLE_: return sizeof(struct syncobj_handle);
        case DRM_SYNCOBJ_WAIT_: return sizeof(struct syncobj_wait);
        case DRM_SYNCOBJ_RESET_: case DRM_SYNCOBJ_SIGNAL_: return sizeof(struct syncobj_array);
        case DRM_SYNCOBJ_TIMELINE_WAIT_: return sizeof(struct syncobj_timeline_wait);
        case DRM_SYNCOBJ_QUERY_: case DRM_SYNCOBJ_TIMELINE_SIGNAL_: return sizeof(struct syncobj_timeline_array);
        case DRM_SYNCOBJ_TRANSFER_: return sizeof(struct syncobj_transfer);
        case DRM_GET_MAGIC_: case DRM_AUTH_MAGIC_: return 4;
        case DRM_GEM_CLOSE_: return sizeof(struct gem_close);
        case DRM_GET_CAP_: case DRM_SET_CLIENT_CAP_: return sizeof(struct get_cap);
        case DRM_PRIME_HANDLE_TO_FD_: case DRM_PRIME_FD_TO_HANDLE_: return sizeof(struct prime);
        case DRM_MODE_CREATE_DUMB_: return sizeof(struct create_dumb);
        case DRM_MODE_MAP_DUMB_: return sizeof(struct map_dumb);
        case DRM_MODE_DESTROY_DUMB_: return 4;
        case DRM_SET_MASTER_: case DRM_DROP_MASTER_: return 0;
        case DRM_MODE_GETRESOURCES_: return sizeof(struct card_res);
        case DRM_MODE_GETCRTC_: case DRM_MODE_SETCRTC_: return sizeof(struct mode_crtc);
        case DRM_MODE_GETENCODER_: return sizeof(struct get_encoder);
        case DRM_MODE_GETCONNECTOR_: return sizeof(struct get_connector);
        case DRM_MODE_GETPROPERTY_: return sizeof(struct get_property);
        case DRM_MODE_GETPROPBLOB_: case DRM_MODE_SETPROPERTY_: case DRM_MODE_GETPLANERESOURCES_: return 16;
        case DRM_MODE_GETFB_: case DRM_MODE_ADDFB_: return sizeof(struct fb_cmd);
        case DRM_MODE_ADDFB2_: case DRM_MODE_GETFB2_: return sizeof(struct fb_cmd2);
        case DRM_MODE_RMFB_: return 4;
        case DRM_MODE_PAGE_FLIP_: return sizeof(struct page_flip);
        case DRM_MODE_DIRTYFB_: return 24;
        case DRM_MODE_GETPLANE_: return sizeof(struct get_plane);
        case DRM_MODE_SETPLANE_: return 48;
        case DRM_MODE_OBJ_GETPROPERTIES_: return sizeof(struct obj_get_properties);
        case DRM_MODE_OBJ_SETPROPERTY_: return sizeof(struct obj_set_property);
        case DRM_MODE_CURSOR_: return 28;
        case DRM_MODE_CURSOR2_: return 36;
        case DRM_MODE_GETGAMMA_: case DRM_MODE_SETGAMMA_: return 32;
        case DRM_CRTC_GET_SEQUENCE_: return sizeof(struct crtc_sequence);
        case DRM_CRTC_QUEUE_SEQUENCE_: return sizeof(struct queue_sequence);
        case DRM_WAIT_VBLANK_: return sizeof(union wait_vblank);
        case DRM_MODE_CREATE_LEASE_: return 24;
        case DRM_MODE_CLOSEFB_: return 8;
    }
    return -1;
}

static int drm_ioctl_dispatch(struct fd *fd, int command, void *arg);
// ISH_DRM_TRACE=1: one line per ioctl with its result (development only).
static int drm_trace_enabled(void) {
    static int trace = -1;
    if (trace < 0) { const char *v = getenv("ISH_DRM_TRACE"); trace = v && v[0] == '1'; }
    return trace;
}
static int drm_ioctl(struct fd *fd, int command, void *arg) {
    int result = drm_ioctl_dispatch(fd, command, arg);
    if (drm_trace_enabled()) {
        struct drm_file *f = fd->data;
        uint32_t flags = (command & 0xff) == 0xb0 ? ((struct page_flip *) arg)->flags : 0;
        fprintf(stderr, "DRM_IOCTL pid=%d file=%p nr=%#x flags=%#x result=%d scanout=%u seq=%llu queued=%u\n", current->pid, (void *) f,
            (uint32_t) command & 0xff, flags, result, kms.scanout,
            (unsigned long long) vblank_now().sequence, f ? f->event_count : 0);
    }
    return result;
}

// ---- Syncobjs ---------------------------------------------------------------------
// Host work completes before a call returns, so a syncobj is signalled the
// moment its producing ioctl finishes. Waits poll for another thread's SIGNAL.
#define SYNCOBJ_CREATE_SIGNALED 1U
#define SYNCOBJ_WAIT_ALL 1U
#define SYNCOBJ_WAIT_FOR_SUBMIT 2U
#define SYNCOBJ_WAIT_AVAILABLE 4U
#define SYNCOBJ_MAX_WAIT_NS (5ULL * 1000000000ULL)
static struct syncobj *syncobj_lookup(struct drm_file *f, uint32_t handle) {
    return handle && handle <= MAX_SYNCOBJS && f->syncobjs[handle - 1].used ? &f->syncobjs[handle - 1] : NULL;
}
static int syncobj_create(struct drm_file *f, struct syncobj_create *c) {
    if (c->flags & ~SYNCOBJ_CREATE_SIGNALED) return _EINVAL;
    lock(&f->lock);
    int err = _ENOSPC;
    for (unsigned i = 0; i < MAX_SYNCOBJS; i++) {
        if (f->syncobjs[i].used) continue;
        f->syncobjs[i] = (struct syncobj) {.used = true, .signaled = c->flags & SYNCOBJ_CREATE_SIGNALED, .point = (c->flags & SYNCOBJ_CREATE_SIGNALED) ? 0 : 0};
        c->handle = i + 1; err = 0; break;
    }
    unlock(&f->lock);
    return err;
}
static int syncobj_destroy(struct drm_file *f, uint32_t handle) {
    lock(&f->lock);
    struct syncobj *o = syncobj_lookup(f, handle);
    if (o) *o = (struct syncobj) {0};
    unlock(&f->lock);
    return o ? 0 : _ENOENT;
}
// Signals a point (0 for a binary syncobj); the timeline never moves backwards.
static void syncobj_signal_locked(struct syncobj *o, uint64_t point) {
    o->signaled = true;
    if (point > o->point) o->point = point;
}
static bool syncobj_ready_locked(struct syncobj *o, uint64_t point) {
    return point ? o->point >= point : o->signaled;
}
static int syncobj_read_handles(uint64_t address, uint32_t count, uint32_t **out) {
    *out = NULL;
    if (!count || count > MAX_SYNCOBJS) return _EINVAL;
    uint32_t *h = malloc(count * sizeof *h);
    if (!h) return _ENOMEM;
    if (user_read((addr_t) address, h, count * sizeof *h)) { free(h); return _EFAULT; }
    *out = h;
    return 0;
}
// deadline: absolute CLOCK_MONOTONIC ns (0 = poll once); points NULL for binary waits.
static int syncobj_wait(struct drm_file *f, const uint32_t *handles, const uint64_t *points, uint32_t count,
        uint32_t flags, int64_t timeout_nsec, uint32_t *first) {
    uint64_t now = monotonic_ns();
    uint64_t limit = now + SYNCOBJ_MAX_WAIT_NS;
    uint64_t deadline = timeout_nsec <= 0 ? now : (uint64_t) timeout_nsec;
    if (deadline > limit) deadline = limit;
    for (;;) {
        uint32_t signaled = 0, first_ready = 0;
        bool missing = false;
        lock(&f->lock);
        for (uint32_t i = 0; i < count; i++) {
            struct syncobj *o = syncobj_lookup(f, handles[i]);
            if (!o) { missing = true; break; }
            if (syncobj_ready_locked(o, points ? points[i] : 0)) { if (!signaled++) first_ready = i; }
        }
        unlock(&f->lock);
        if (missing) return _ENOENT;
        bool done = (flags & SYNCOBJ_WAIT_ALL) ? signaled == count : signaled > 0;
        if (done) { if (first) *first = first_ready; return 0; }
        if (monotonic_ns() >= deadline) return _ETIME;
        struct timespec nap = {.tv_nsec = 1000000};
        nanosleep(&nap, NULL);
    }
}
static int syncobj_ioctl(struct drm_file *f, uint32_t command, void *arg) {
    switch (command) {
        case DRM_SYNCOBJ_CREATE_: return syncobj_create(f, arg);
        case DRM_SYNCOBJ_DESTROY_: return syncobj_destroy(f, ((struct syncobj_create *) arg)->handle);
        case DRM_SYNCOBJ_HANDLE_TO_FD_: case DRM_SYNCOBJ_FD_TO_HANDLE_: return _EOPNOTSUPP;   // no sync_file or shareable syncobj fds
        case DRM_SYNCOBJ_WAIT_: {
            struct syncobj_wait *w = arg;
            if (w->flags & ~(SYNCOBJ_WAIT_ALL | SYNCOBJ_WAIT_FOR_SUBMIT | SYNCOBJ_WAIT_AVAILABLE)) return _EINVAL;
            uint32_t *h; int err = syncobj_read_handles(w->handles, w->count_handles, &h);
            if (err) return err;
            err = syncobj_wait(f, h, NULL, w->count_handles, w->flags, w->timeout_nsec, &w->first_signaled);
            free(h);
            return err;
        }
        case DRM_SYNCOBJ_TIMELINE_WAIT_: {
            struct syncobj_timeline_wait *w = arg;
            if (w->flags & ~(SYNCOBJ_WAIT_ALL | SYNCOBJ_WAIT_FOR_SUBMIT | SYNCOBJ_WAIT_AVAILABLE)) return _EINVAL;
            uint32_t *h; int err = syncobj_read_handles(w->handles, w->count_handles, &h);
            if (err) return err;
            uint64_t *points = malloc(w->count_handles * sizeof *points);
            if (!points) { free(h); return _ENOMEM; }
            if (user_read((addr_t) w->points, points, w->count_handles * sizeof *points)) err = _EFAULT;
            if (!err) err = syncobj_wait(f, h, points, w->count_handles, w->flags, w->timeout_nsec, &w->first_signaled);
            free(points); free(h);
            return err;
        }
        case DRM_SYNCOBJ_RESET_: case DRM_SYNCOBJ_SIGNAL_: {
            struct syncobj_array *a = arg;
            uint32_t *h; int err = syncobj_read_handles(a->handles, a->count_handles, &h);
            if (err) return err;
            lock(&f->lock);
            for (uint32_t i = 0; i < a->count_handles && !err; i++) {
                struct syncobj *o = syncobj_lookup(f, h[i]);
                if (!o) err = _ENOENT;
                else if (command == DRM_SYNCOBJ_RESET_) { o->signaled = false; o->point = 0; }
                else syncobj_signal_locked(o, 0);
            }
            unlock(&f->lock);
            free(h);
            return err;
        }
        case DRM_SYNCOBJ_TIMELINE_SIGNAL_: case DRM_SYNCOBJ_QUERY_: {
            struct syncobj_timeline_array *a = arg;
            uint32_t *h; int err = syncobj_read_handles(a->handles, a->count_handles, &h);
            if (err) return err;
            uint64_t *points = calloc(a->count_handles, sizeof *points);
            if (!points) { free(h); return _ENOMEM; }
            if (command == DRM_SYNCOBJ_TIMELINE_SIGNAL_ && a->points && user_read((addr_t) a->points, points, a->count_handles * sizeof *points)) err = _EFAULT;
            lock(&f->lock);
            for (uint32_t i = 0; i < a->count_handles && !err; i++) {
                struct syncobj *o = syncobj_lookup(f, h[i]);
                if (!o) err = _ENOENT;
                else if (command == DRM_SYNCOBJ_QUERY_) points[i] = o->point;
                else syncobj_signal_locked(o, points[i]);
            }
            unlock(&f->lock);
            if (!err && command == DRM_SYNCOBJ_QUERY_ && user_write((addr_t) a->points, points, a->count_handles * sizeof *points)) err = _EFAULT;
            free(points); free(h);
            return err;
        }
        case DRM_SYNCOBJ_TRANSFER_: {
            struct syncobj_transfer *t = arg;
            int err = 0;
            lock(&f->lock);
            struct syncobj *src = syncobj_lookup(f, t->src_handle), *dst = syncobj_lookup(f, t->dst_handle);
            if (!src || !dst) err = _ENOENT;
            else if (!syncobj_ready_locked(src, t->src_point)) err = _EAGAIN;
            else syncobj_signal_locked(dst, t->dst_point);
            unlock(&f->lock);
            return err;
        }
    }
    return _ENOTTY;
}

// ---- virtio-gpu (virgl) -----------------------------------------------------
// The guest's Mesa virgl driver submits virgl command streams; the host
// backend (virglrenderer on Metal through ANGLE) executes them. Every call
// completes its GPU work before returning, so the node reports driver version
// 0.0 (no fence fds) and WAIT never blocks.
struct virtgpu_getparam { uint64_t param, value; };
struct virtgpu_resource_create { uint32_t target, format, bind, width, height, depth, array_size, last_level, nr_samples, flags, bo_handle, res_handle, size, stride; };
struct virtgpu_resource_info { uint32_t bo_handle, res_handle, size, blob_mem; };
struct virtgpu_map { uint64_t offset; uint32_t handle, pad; };
struct virtgpu_execbuffer { uint32_t flags, size; uint64_t command, bo_handles; uint32_t num_bo_handles; int32_t fence_fd;
    uint32_t ring_idx, syncobj_stride, num_in_syncobjs, num_out_syncobjs; uint64_t in_syncobjs, out_syncobjs; };
struct virtgpu_transfer { uint32_t bo_handle; struct lr_virgl_box box; uint32_t level, offset, stride, layer_stride; };
struct virtgpu_wait { uint32_t handle, flags; };
struct virtgpu_execbuffer_syncobj { uint32_t handle, flags; uint64_t point; };
struct virtgpu_resource_create_blob { uint32_t blob_mem, blob_flags, bo_handle, res_handle; uint64_t size; uint32_t pad, cmd_size; uint64_t cmd, blob_id; };
struct virtgpu_context_init { uint32_t num_params, pad; uint64_t ctx_set_params; };
struct virtgpu_context_set_param { uint64_t param, value; };
struct virtgpu_get_caps { uint32_t cap_set_id, cap_set_ver; uint64_t addr; uint32_t size, pad; };
_Static_assert(sizeof(struct virtgpu_resource_create) == 56 && sizeof(struct virtgpu_execbuffer) == 64 &&
    sizeof(struct virtgpu_transfer) == 44 && sizeof(struct virtgpu_get_caps) == 24 &&
    sizeof(struct virtgpu_resource_create_blob) == 48 && sizeof(struct virtgpu_context_init) == 16, "virtgpu_drm.h layouts");

static void virgl_context(struct drm_file *f) {
    if (f->ctx_created) return;
    f->ctx_created = virgl->context_create(f->ctx_id, "linuxrunner") == 0;
}
// The handle's resource, attached to this file's context (as the kernel does when a GEM object is opened).
static uint32_t virgl_resource(struct drm_file *f, uint32_t handle) {
    lock(&f->lock);
    struct buffer *b = lookup(f, handle);
    uint32_t res = b ? b->res_id : 0;
    unlock(&f->lock);
    if (res) { virgl_context(f); virgl->context_attach(f->ctx_id, res); }
    return res;
}

static int virgl_resource_create(struct drm_file *f, struct virtgpu_resource_create *c) {
    uint64_t size = c->size ? c->size : PAGE_SIZE;
    size = (size + PAGE_SIZE - 1) & ~(uint64_t) (PAGE_SIZE - 1);
    if (size > BUFFER_LIMIT || !c->width) return _EINVAL;
    unsigned long long old = atomic_load(&allocated);
    do { if (size > TOTAL_BUDGET - old) return _ENOMEM; }
    while (!atomic_compare_exchange_weak(&allocated, &old, old + size));
    int error = 0;
    struct fd *memfd = memfd_new("virtio-gpu", 0, &error);
    if (memfd && ftruncate(memfd->real_fd, (off_t) size) != 0) { error = errno_map(); fd_close(memfd); memfd = NULL; }
    void *map = memfd ? mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, memfd->real_fd, 0) : MAP_FAILED;
    if (memfd && map == MAP_FAILED) { error = errno_map(); fd_close(memfd); memfd = NULL; }
    if (!memfd) { atomic_fetch_sub(&allocated, size); return error; }
    memfd->memfd->seals = F_SEAL_SHRINK_ | F_SEAL_GROW_ | F_SEAL_SEAL_;
    struct buffer *b = calloc(1, sizeof *b);
    if (!b) { munmap(map, size); fd_close(memfd); atomic_fetch_sub(&allocated, size); return _ENOMEM; }
    *b = (struct buffer) {.source = memfd, .size = size, .dumb = true, .host_map = map,
        .map_offset = atomic_fetch_add(&next_map, 1) << 32};
    atomic_init(&b->refs, 1);
    struct lr_virgl_resource_args args = {.handle = atomic_fetch_add(&next_virgl_res, 1), .target = c->target, .format = c->format,
        .bind = c->bind, .width = c->width, .height = c->height, .depth = c->depth, .array_size = c->array_size,
        .last_level = c->last_level, .nr_samples = c->nr_samples, .flags = c->flags};
    if (virgl->resource_create(&args, map, size) != 0) { buffer_put(b); return _EINVAL; }
    b->res_id = args.handle;
    lock(&virgl_lock); b->next_virgl = virgl_buffers; virgl_buffers = b; unlock(&virgl_lock);
    lock(&f->lock);
    error = install_handle(f, b, &c->bo_handle);
    unlock(&f->lock);
    if (error) { buffer_put(b); return error; }
    virgl_context(f);
    virgl->context_attach(f->ctx_id, b->res_id);
    c->res_handle = b->res_id;
    return 0;
}

static int virgl_execbuffer(struct drm_file *f, struct virtgpu_execbuffer *e, bool v1) {
    // No fence fds (the host is synchronous); syncobjs and a ring index are honoured.
    if ((e->flags & ~VIRTGPU_EXECBUF_RING_IDX) || (v1 && (e->flags || e->num_in_syncobjs || e->num_out_syncobjs))) {
        fprintf(stderr, "VIRTGPU: execbuffer refused: flags %#x syncobjs in %u out %u\n", e->flags, v1 ? 0 : e->num_in_syncobjs, v1 ? 0 : e->num_out_syncobjs);
        return _EINVAL;
    }
    if (!v1 && (e->flags & VIRTGPU_EXECBUF_RING_IDX) && e->ring_idx >= f->num_rings) return _EINVAL;
    if (e->size % 4 || e->size > VIRTGPU_COMMAND_LIMIT || e->num_bo_handles > MAX_HANDLES) return _EINVAL;
    uint32_t nsync = v1 ? 0 : e->num_in_syncobjs + e->num_out_syncobjs;
    if (nsync && (e->syncobj_stride < sizeof(struct virtgpu_execbuffer_syncobj) || e->num_in_syncobjs > MAX_SYNCOBJS || e->num_out_syncobjs > MAX_SYNCOBJS))
        return _EINVAL;
    struct virtgpu_execbuffer_syncobj in_objs[MAX_SYNCOBJS], out_objs[MAX_SYNCOBJS];
    for (uint32_t i = 0; !v1 && i < e->num_in_syncobjs; i++) {
        if (user_read((addr_t) (e->in_syncobjs + (uint64_t) i * e->syncobj_stride), &in_objs[i], sizeof in_objs[i])) return _EFAULT;
        int err = syncobj_wait(f, &in_objs[i].handle, &in_objs[i].point, 1, 0, 0, NULL);
        if (err) return err == _ETIME ? _EAGAIN : err;
    }
    for (uint32_t i = 0; !v1 && i < e->num_out_syncobjs; i++) {
        if (user_read((addr_t) (e->out_syncobjs + (uint64_t) i * e->syncobj_stride), &out_objs[i], sizeof out_objs[i])) return _EFAULT;
        lock(&f->lock); bool known = syncobj_lookup(f, out_objs[i].handle) != NULL; unlock(&f->lock);
        if (!known) return _ENOENT;
    }
    for (uint32_t i = 0; i < e->num_bo_handles; i++) {
        uint32_t handle;
        if (user_read((addr_t) (e->bo_handles + 4 * i), &handle, 4)) return _EFAULT;
        if (!virgl_resource(f, handle)) return _ENOENT;
    }
    void *commands = malloc(e->size ? e->size : 4);
    if (!commands) return _ENOMEM;
    if (e->size && user_read((addr_t) e->command, commands, e->size)) { free(commands); return _EFAULT; }
    virgl_context(f);
    int err = e->size ? virgl->submit(f->ctx_id, commands, e->size / 4) : 0;
    if (err) fprintf(stderr, "VIRTGPU: command stream rejected by the renderer (%d), ctx %u, %u dwords\n", err, f->ctx_id, e->size / 4);
    free(commands);
    if (!err && e->size && atomic_load_explicit(&virgl_scanout_on, memory_order_acquire))
        notify_virgl_scanout();
    if (err) return _EINVAL;
    if (!v1 && e->num_out_syncobjs) {
        lock(&f->lock);
        for (uint32_t i = 0; i < e->num_out_syncobjs; i++) {
            struct syncobj *o = syncobj_lookup(f, out_objs[i].handle);
            if (o) syncobj_signal_locked(o, out_objs[i].point);
        }
        unlock(&f->lock);
    }
    return 0;
}

static int virgl_transfer(struct drm_file *f, struct virtgpu_transfer *t, int to_host) {
    uint32_t res = virgl_resource(f, t->bo_handle);
    if (!res) return _ENOENT;
    return virgl->transfer(f->ctx_id, res, to_host, t->level, t->stride, t->layer_stride, &t->box, t->offset) ? _EINVAL : 0;
}

static bool virgl_blob_supported(void) { return virgl && virgl->resource_create_blob; }

// Guest blobs are plain shared memory; host3d blobs need the renderer to own the memory.
static int virgl_resource_create_blob(struct drm_file *f, struct virtgpu_resource_create_blob *c) {
    if (c->blob_mem != VIRTGPU_BLOB_MEM_GUEST && c->blob_mem != VIRTGPU_BLOB_MEM_HOST3D && c->blob_mem != VIRTGPU_BLOB_MEM_HOST3D_GUEST)
        return _EINVAL;
    if (c->blob_mem != VIRTGPU_BLOB_MEM_GUEST && !virgl_blob_supported()) return _EOPNOTSUPP;
    if (!c->size || c->size > BUFFER_LIMIT || (c->cmd_size && c->cmd_size > VIRTGPU_COMMAND_LIMIT) || (c->blob_flags & ~7U)) return _EINVAL;
    uint64_t size = (c->size + PAGE_SIZE - 1) & ~(uint64_t) (PAGE_SIZE - 1);
    unsigned long long old = atomic_load(&allocated);
    do { if (size > TOTAL_BUDGET - old) return _ENOMEM; }
    while (!atomic_compare_exchange_weak(&allocated, &old, old + size));
    int error = 0;
    struct fd *memfd = memfd_new("virtio-gpu-blob", 0, &error);
    if (memfd && ftruncate(memfd->real_fd, (off_t) size) != 0) { error = errno_map(); fd_close(memfd); memfd = NULL; }
    void *map = memfd ? mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, memfd->real_fd, 0) : MAP_FAILED;
    if (memfd && map == MAP_FAILED) { error = errno_map(); fd_close(memfd); memfd = NULL; }
    if (!memfd) { atomic_fetch_sub(&allocated, size); return error; }
    memfd->memfd->seals = F_SEAL_SHRINK_ | F_SEAL_GROW_ | F_SEAL_SEAL_;
    struct buffer *b = calloc(1, sizeof *b);
    if (!b) { munmap(map, size); fd_close(memfd); atomic_fetch_sub(&allocated, size); return _ENOMEM; }
    *b = (struct buffer) {.source = memfd, .size = size, .dumb = true, .host_map = map, .blob_mem = c->blob_mem,
        .map_offset = atomic_fetch_add(&next_map, 1) << 32};
    atomic_init(&b->refs, 1);
    uint32_t res = atomic_fetch_add(&next_virgl_res, 1);
    virgl_context(f);
    if (virgl_blob_supported()) {
        if (virgl->resource_create_blob(f->ctx_id, res, c->blob_mem, c->blob_flags, c->blob_id, map, size) != 0) {
            munmap(map, size); b->host_map = NULL; buffer_put(b); return _EINVAL;
        }
        b->res_id = res;
        lock(&virgl_lock); b->next_virgl = virgl_buffers; virgl_buffers = b; unlock(&virgl_lock);
        virgl->context_attach(f->ctx_id, res);
    } else {
        b->blob_res_id = res;
    }
    lock(&f->lock);
    error = install_handle(f, b, &c->bo_handle);
    unlock(&f->lock);
    if (error) { buffer_put(b); return error; }
    c->res_handle = res;
    return 0;
}

static int virgl_context_init(struct drm_file *f, struct virtgpu_context_init *c) {
    if (c->num_params > 16 || (c->num_params && !c->ctx_set_params)) return _EINVAL;
    if (f->context_init || f->ctx_created) return _EEXIST;
    uint64_t capset = 0, rings = 0;
    for (uint32_t i = 0; i < c->num_params; i++) {
        struct virtgpu_context_set_param p;
        if (user_read((addr_t) (c->ctx_set_params + (uint64_t) i * sizeof p), &p, sizeof p)) return _EFAULT;
        switch (p.param) {
            case VIRTGPU_CONTEXT_PARAM_CAPSET_ID: capset = p.value; break;
            case VIRTGPU_CONTEXT_PARAM_NUM_RINGS: rings = p.value; break;
            case VIRTGPU_CONTEXT_PARAM_POLL_RINGS_MASK: break;
            default: return _EINVAL;
        }
    }
    // Only virgl (1) and virgl2 (2) contexts exist; Venus (4) and native contexts are not offered.
    if (capset > 2 || rings > VIRTGPU_MAX_RINGS) return _EINVAL;
    f->context_init = true; f->num_rings = (uint32_t) rings;
    virgl_context(f);
    return f->ctx_created ? 0 : _ENOMEM;
}

static int virgl_ioctl(struct drm_file *f, uint32_t command, void *arg) {
    switch (command) {
        case VIRTGPU_GETPARAM_: {
            struct virtgpu_getparam *g = arg;
            uint64_t value;
            switch (g->param) {
                case VIRTGPU_PARAM_3D_FEATURES: case VIRTGPU_PARAM_CAPSET_QUERY_FIX: case VIRTGPU_PARAM_CONTEXT_INIT: value = 1; break;
                case VIRTGPU_PARAM_RESOURCE_BLOB: case VIRTGPU_PARAM_HOST_VISIBLE: value = virgl_blob_supported(); break;
                case VIRTGPU_PARAM_CROSS_DEVICE: value = 0; break;
                case VIRTGPU_PARAM_SUPPORTED_CAPSET_IDS: value = 3; break;   // virgl and virgl2
                default: return _EINVAL;
            }
            return user_write((addr_t) g->value, &value, sizeof value) ? _EFAULT : 0;
        }
        case VIRTGPU_GET_CAPS_: {
            struct virtgpu_get_caps *c = arg;
            if (c->size > 65536) return _EINVAL;
            void *caps = calloc(1, c->size ? c->size : 1);
            if (!caps) return _ENOMEM;
            uint32_t written = 0;
            int err = virgl->get_caps(c->cap_set_id, c->cap_set_ver, caps, c->size, &written) ? _EINVAL : 0;
            if (!err && c->size && user_write((addr_t) c->addr, caps, c->size)) err = _EFAULT;
            free(caps);
            return err;
        }
        case VIRTGPU_RESOURCE_CREATE_: return virgl_resource_create(f, arg);
        case VIRTGPU_RESOURCE_CREATE_BLOB_: case VIRTGPU_RESOURCE_CREATE_BLOB_PAD_: return virgl_resource_create_blob(f, arg);
        case VIRTGPU_CONTEXT_INIT_: return virgl_context_init(f, arg);
        case VIRTGPU_RESOURCE_INFO_: {
            struct virtgpu_resource_info *i = arg;
            lock(&f->lock);
            struct buffer *b = lookup(f, i->bo_handle);
            if (b) { i->res_handle = b->res_id ? b->res_id : b->blob_res_id; i->size = (uint32_t) b->size; i->blob_mem = b->blob_mem; }
            unlock(&f->lock);
            return b && i->res_handle ? 0 : _ENOENT;
        }
        case VIRTGPU_MAP_: {
            struct virtgpu_map *m = arg;
            lock(&f->lock);
            struct buffer *b = lookup(f, m->handle);
            if (b) m->offset = b->map_offset;
            unlock(&f->lock);
            return b ? 0 : _ENOENT;
        }
        case VIRTGPU_EXECBUFFER_: return virgl_execbuffer(f, arg, false);
        case VIRTGPU_EXECBUFFER_V1_: return virgl_execbuffer(f, arg, true);
        case VIRTGPU_TRANSFER_TO_HOST_: return virgl_transfer(f, arg, 1);
        case VIRTGPU_TRANSFER_FROM_HOST_: return virgl_transfer(f, arg, 0);
        case VIRTGPU_WAIT_: {
            lock(&f->lock);
            bool known = lookup(f, ((struct virtgpu_wait *) arg)->handle) != NULL;
            unlock(&f->lock);
            return known ? 0 : _ENOENT;   // synchronous backend: never busy
        }
    }
    return _ENOTTY;
}

static int drm_ioctl_dispatch(struct fd *fd, int command, void *arg) {
    struct drm_file *f = fd->data;
    if (f->virgl && ((uint32_t) command & 0xff) >= 0x40 && ((uint32_t) command & 0xff) < 0xa0)
        return virgl_ioctl(f, (uint32_t) command, arg);
    switch ((uint32_t) command) {
        case DRM_VERSION_: {
            struct version *v = arg;
            if (f->virgl) {
                v->major = 0; v->minor = 0; v->patch = 0;   // 0.0: no fence fds (synchronous host)
                int err = write_string(v->name, &v->name_len, "virtio_gpu");
                if (!err) err = write_string(v->date, &v->date_len, "20261101");
                if (!err) err = write_string(v->desc, &v->desc_len, "LinuxRunner virtio-gpu (virgl on Metal)");
                return err;
            }
            v->major = 1; v->minor = 0; v->patch = 0;
            int err = write_string(v->name, &v->name_len, "linuxrunner");
            if (!err) err = write_string(v->date, &v->date_len, "20261101");
            if (!err) err = write_string(v->desc, &v->desc_len, "LinuxRunner software KMS (CPU rendering)");
            return err;
        }
        case DRM_GET_CAP_: {
            struct get_cap *c = arg;
            switch (c->capability) {
                case CAP_DUMB_BUFFER: c->value = 1; return 0;
                case CAP_DUMB_PREFERRED_DEPTH: c->value = 24; return 0;
                case CAP_DUMB_PREFER_SHADOW: c->value = 0; return 0;
                case CAP_PRIME: c->value = 3; return 0; // import and export
                case CAP_TIMESTAMP_MONOTONIC: c->value = 1; return 0;
                case CAP_CURSOR_WIDTH: case CAP_CURSOR_HEIGHT: c->value = 64; return 0;
                case CAP_CRTC_IN_VBLANK_EVENT: c->value = 1; return 0;
                case CAP_SYNCOBJ: case CAP_SYNCOBJ_TIMELINE: c->value = 1; return 0;
            }
            return _EINVAL;
        }
        // Atomic needs the universal planes (the kernel enables them with it); writeback connectors are refused.
        case DRM_SET_CLIENT_CAP_: {
            struct get_cap *c = arg;
            if (c->capability == CLIENT_CAP_ATOMIC) {
                if (c->value > 1) return _EINVAL;
                f->atomic = c->value == 1;
                return 0;
            }
            return c->capability == CLIENT_CAP_STEREO_3D || c->capability == CLIENT_CAP_UNIVERSAL_PLANES || c->capability == CLIENT_CAP_ASPECT_RATIO ? 0 : _EINVAL;
        }
        case DRM_MODE_ATOMIC_: return atomic_commit(fd, f, arg);
        case DRM_MODE_CREATEPROPBLOB_: return blob_create(f, arg);
        case DRM_MODE_DESTROYPROPBLOB_: return blob_destroy(f, *(uint32_t *) arg);
        case DRM_SYNCOBJ_CREATE_: case DRM_SYNCOBJ_DESTROY_: case DRM_SYNCOBJ_HANDLE_TO_FD_: case DRM_SYNCOBJ_FD_TO_HANDLE_:
        case DRM_SYNCOBJ_WAIT_: case DRM_SYNCOBJ_RESET_: case DRM_SYNCOBJ_SIGNAL_: case DRM_SYNCOBJ_TIMELINE_WAIT_:
        case DRM_SYNCOBJ_QUERY_: case DRM_SYNCOBJ_TRANSFER_: case DRM_SYNCOBJ_TIMELINE_SIGNAL_:
            return syncobj_ioctl(f, (uint32_t) command, arg);
        case DRM_MODE_GETRESOURCES_: return get_resources(arg);
        case DRM_MODE_GETCONNECTOR_: return get_connector(arg);
        case DRM_MODE_GETENCODER_: {
            struct get_encoder *e = arg;
            if (e->encoder_id != ENCODER_ID) return _ENOENT;
            e->encoder_type = 5; // DRM_MODE_ENCODER_VIRTUAL
            lock(&kms.lock); e->crtc_id = kms.mode_valid ? CRTC_ID : 0; unlock(&kms.lock);
            e->possible_crtcs = 1; e->possible_clones = 0;
            return 0;
        }
        case DRM_MODE_GETCRTC_: {
            struct mode_crtc *c = arg;
            if (c->crtc_id != CRTC_ID) return _ENOENT;
            fill_crtc(c); return 0;
        }
        case DRM_MODE_SETCRTC_: return set_crtc(arg);
        case DRM_MODE_PAGE_FLIP_: return page_flip(fd, f, arg);
        case DRM_MODE_DIRTYFB_: notify_virgl_scanout(); return 0;
        case DRM_MODE_ADDFB_: {
            struct fb_cmd *c = arg;
            if (c->bpp != 32 || (c->depth != 24 && c->depth != 32)) return _EINVAL;
            return add_fb(f, c->width, c->height, c->depth == 32 ? FOURCC('A', 'R', '2', '4') : FOURCC('X', 'R', '2', '4'), c->handle, c->pitch, 0, &c->fb_id);
        }
        case DRM_MODE_ADDFB2_: {
            struct fb_cmd2 *c = arg;
            // DRM_MODE_FB_MODIFIERS: only the linear layout exists here.
            if ((c->flags & 2) && c->modifier[0]) return _EINVAL;
            if (c->handles[1] || c->handles[2] || c->handles[3]) return _EINVAL;
            return add_fb(f, c->width, c->height, c->pixel_format, c->handles[0], c->pitches[0], c->offsets[0], &c->fb_id);
        }
        case DRM_MODE_RMFB_: return remove_fb(*(uint32_t *) arg);
        case DRM_MODE_GETFB2_: { struct fb_cmd2 *c = arg; return get_fb(f, c->fb_id, c); }
        case DRM_MODE_GETFB_: {
            struct fb_cmd *c = arg; struct fb_cmd2 out;
            int err = get_fb(f, c->fb_id, &out);
            if (err) return err;
            *c = (struct fb_cmd) {c->fb_id, out.width, out.height, out.pitches[0], 32, out.pixel_format == FOURCC('A', 'R', '2', '4') ? 32 : 24, out.handles[0]};
            return 0;
        }
        case DRM_MODE_GETPLANERESOURCES_: {
            struct plane_res *p = arg; uint32_t plane = PLANE_ID;
            int err = put_ids(p->planes, p->count_planes, &plane, 1);
            p->count_planes = 1; return err;
        }
        case DRM_MODE_GETPLANE_: return get_plane(arg);
        case DRM_MODE_OBJ_GETPROPERTIES_: return object_properties(arg);
        case DRM_MODE_GETPROPERTY_: return get_property(arg);
        case DRM_MODE_OBJ_SETPROPERTY_: {
            struct obj_set_property *s = arg;
            return s->prop_id == PROP_DPMS && s->obj_id == CONNECTOR_ID && s->value <= 3 ? 0 : _EINVAL;
        }
        case DRM_MODE_SETPROPERTY_: {
            // Legacy connector property: DPMS is the only one, and accepted.
            struct { uint64_t value; uint32_t prop_id, connector_id; } *c = arg;
            return c->prop_id == PROP_DPMS && c->connector_id == CONNECTOR_ID && c->value <= 3 ? 0 : _EINVAL;
        }
        case DRM_MODE_CLOSEFB_: return close_fb(*(uint32_t *) arg);
        case DRM_MODE_GETPROPBLOB_: return blob_get(arg);   // MODE_ID blobs; no EDID or format blobs
        // No hardware cursor plane or gamma table: compositors draw the cursor.
        case DRM_MODE_CURSOR_: case DRM_MODE_CURSOR2_: {
            // Hiding the cursor (no buffer) is valid; showing one needs a plane.
            struct { uint32_t flags, crtc_id, x, y, width, height, handle; } *c = arg;
            return (c->flags & 1) && !c->handle ? 0 : _ENXIO;
        }
        case DRM_MODE_GETGAMMA_: case DRM_MODE_SETGAMMA_: case DRM_MODE_SETPLANE_: return _EINVAL;
        // No DRM leases: clients then open the render node instead.
        case DRM_MODE_CREATE_LEASE_: return _EOPNOTSUPP;
        case DRM_CRTC_GET_SEQUENCE_: {
            struct crtc_sequence *q = arg;
            if (q->crtc_id != CRTC_ID) return _ENOENT;
            struct crtc_sequence sample = vblank_now();
            lock(&kms.lock); q->active = kms.mode_valid; unlock(&kms.lock);
            q->sequence = sample.sequence; q->sequence_ns = sample.sequence_ns;
            return 0;
        }
        case DRM_CRTC_QUEUE_SEQUENCE_: {
            struct queue_sequence *q = arg;
            if (q->crtc_id != CRTC_ID) return _ENOENT;
            if (q->flags & ~3U) return _EINVAL;
            uint64_t sequence = vblank_now().sequence;
            if (q->flags & 1) {
                if (q->sequence > UINT64_MAX - sequence) return _EINVAL;
                q->sequence += sequence;
            }
            if (q->sequence <= sequence) q->sequence = sequence + ((q->flags & 2) != 0);
            return queue_vblank(fd, q->sequence, q->user_data, 3);
        }
        case DRM_WAIT_VBLANK_: return wait_vblank(fd, arg);
        case DRM_GET_MAGIC_: *(uint32_t *) arg = 1; return 0;
        case DRM_AUTH_MAGIC_: case DRM_SET_MASTER_: case DRM_DROP_MASTER_: return 0;
        case DRM_MODE_CREATE_DUMB_: return create_dumb(f, arg);
        case DRM_MODE_MAP_DUMB_: {
            struct map_dumb *m = arg;
            lock(&f->lock);
            struct buffer *b = lookup(f, m->handle);
            if (b) m->offset = b->map_offset;
            unlock(&f->lock);
            return b ? 0 : _ENOENT;
        }
        case DRM_MODE_DESTROY_DUMB_: return release_handle(f, *(uint32_t *) arg);
        case DRM_GEM_CLOSE_: return release_handle(f, ((struct gem_close *) arg)->handle);
        case DRM_PRIME_HANDLE_TO_FD_: return handle_to_fd(f, arg);
        case DRM_PRIME_FD_TO_HANDLE_: return fd_to_handle(f, arg);
    }
    return _ENOTTY;
}

static int drm_mmap(struct fd *fd, struct mem *mem, page_t start, pages_t pages, off_t offset, int prot, int flags) {
    struct drm_file *f = fd->data;
    uint64_t bytes = (uint64_t) pages * PAGE_SIZE;
    if (!(flags & MMAP_SHARED) || offset < 0) return _EINVAL;
    lock(&f->lock);
    struct buffer *found = NULL;
    for (unsigned i = 0; i < MAX_HANDLES && !found; i++) {
        struct buffer *b = f->handles[i];
        if (b && (uint64_t) offset >= b->map_offset && (uint64_t) offset - b->map_offset <= b->size &&
                bytes <= b->size - ((uint64_t) offset - b->map_offset))
            found = b;
    }
    struct fd *source = found ? fd_retain(found->source) : NULL;
    uint64_t at = found ? found->offset + ((uint64_t) offset - found->map_offset) : 0;
    unlock(&f->lock);
    if (!source) return _EINVAL;
    int err = realfs_mmap(source, mem, start, pages, at, prot, flags);
    fd_close(source);
    return err;
}

// Page-flip completion events, as read() returns them on Linux.
static ssize_t drm_read(struct fd *fd, void *buf, size_t size) {
    struct drm_file *f = fd->data;
    size_t done = 0;
    lock(&f->lock);
    unsigned n = 0;
    while (n < f->event_count && done + sizeof(struct vblank_event) <= size) {
        memcpy((char *) buf + done, &f->events[n++], sizeof(struct vblank_event));
        done += sizeof(struct vblank_event);
    }
    memmove(f->events, f->events + n, (f->event_count - n) * sizeof(struct vblank_event));
    f->event_count -= n;
    unsigned left = f->event_count;
    unlock(&f->lock);
    if (drm_trace_enabled()) fprintf(stderr, "DRM_READ pid=%d file=%p events=%u left=%u\n", current->pid, (void *) f, n, left);
    return done ? (ssize_t) done : _EAGAIN;
}
static int drm_poll(struct fd *fd) {
    struct drm_file *f = fd->data;
    lock(&f->lock);
    int ready = f->event_count ? POLL_READ : 0;
    unlock(&f->lock);
    return ready | POLL_WRITE;
}

static int drm_close(struct fd *fd) {
    struct drm_file *f = fd->data;
    if (!f) return 0;
    if (f->vblank_started) {
        lock(&f->lock); f->vblank_stop = true; pthread_cond_signal(&f->vblank_wake); unlock(&f->lock);
        pthread_join(f->vblank_thread, NULL);
    }
    pthread_cond_destroy(&f->vblank_wake);
    // A file's framebuffers go with it (and the output if it showed one).
    lock(&kms.lock);
    struct buffer *released[MAX_FBS]; unsigned n = 0;
    for (unsigned i = 0; i < MAX_FBS; i++) {
        if (!kms.fbs[i].buffer || kms.fbs[i].owner != f) continue;
        if (kms.scanout == FB_BASE + i) { kms.scanout = 0; kms.mode_valid = false; }
        released[n++] = kms.fbs[i].buffer;
        kms.fbs[i] = (struct framebuffer) {0};
    }
    if (!kms.scanout) atomic_store_explicit(&virgl_scanout_on, false, memory_order_release);
    unlock(&kms.lock);
    while (n) buffer_put(released[--n]);
    blobs_release(f);
    for (unsigned i = 0; i < MAX_HANDLES; i++)
        if (f->handles[i]) buffer_put(f->handles[i]);
    if (f->ctx_created) virgl->context_destroy(f->ctx_id);
    free(f);
    return 0;
}

static void vblank_cond_init(pthread_cond_t *condition) {
    pthread_condattr_t attributes;
    pthread_condattr_init(&attributes);
#ifdef __linux__
    pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(condition, &attributes);
    pthread_condattr_destroy(&attributes);
}

static int drm_open(int major, int minor, struct fd *fd) {
    (void) major;
    if (minor == LR_VIRGL_RENDER_MINOR || minor == LR_VIRGL_CARD_MINOR) {
        // virtio-gpu (render node, and card1 with the KMS output): only with a host renderer and ISH_VIRGL=1.
        const char *on = getenv("ISH_VIRGL");
        if (!virgl || !on || strcmp(on, "1")) return _ENXIO;
        struct drm_file *f = calloc(1, sizeof *f);
        if (!f) return _ENOMEM;
        lock_init(&f->lock);
        vblank_cond_init(&f->vblank_wake);
        f->virgl = true;
        f->ctx_id = atomic_fetch_add(&next_virgl_ctx, 1);
        if (minor == LR_VIRGL_CARD_MINOR) pthread_once(&kms_once, kms_init);
        fd->data = f;
        return 0;
    }
    const char *enabled = getenv("ISH_SOFTWARE_DRM");
    if ((minor != LR_DRM_CARD_MINOR && minor != LR_DRM_RENDER_MINOR) || !enabled || strcmp(enabled, "1"))
        return _ENXIO;
    pthread_once(&kms_once, kms_init);
    struct drm_file *f = calloc(1, sizeof *f);
    if (!f) return _ENOMEM;
    lock_init(&f->lock);
    vblank_cond_init(&f->vblank_wake);
    fd->data = f;
    return 0;
}

struct dev_ops software_drm_dev = {
    .open = drm_open,
    .fd = {.ioctl_size = drm_ioctl_size, .ioctl = drm_ioctl, .mmap = drm_mmap, .read = drm_read, .poll = drm_poll, .close = drm_close},
};
