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
#define VIRTGPU_CONTEXT_INIT_ 0xc010644bU
#define VIRTGPU_RESOURCE_CREATE_BLOB_HINTS_ 0xc038644aU   // Linux 6.19+: trailing blob_hints, pad2
#define VIRTGPU_BLOB_HINT_DEFER_MAPPING 1
#define VIRTGPU_PARAM_3D_FEATURES 1
#define VIRTGPU_PARAM_CAPSET_QUERY_FIX 2
#define VIRTGPU_PARAM_RESOURCE_BLOB 3
#define VIRTGPU_PARAM_HOST_VISIBLE 4
#define VIRTGPU_PARAM_CROSS_DEVICE 5
#define VIRTGPU_PARAM_CONTEXT_INIT 6
#define VIRTGPU_PARAM_SUPPORTED_CAPSET_IDS 7
#define VIRTGPU_PARAM_EXPLICIT_DEBUG_NAME 8
#define VIRTGPU_PARAM_BLOB_ALIGNMENT 9   // shared with the downstream GUEST_VRAM
#define VIRTGPU_CONTEXT_PARAM_CAPSET_ID 1
#define VIRTGPU_CONTEXT_PARAM_NUM_RINGS 2
#define VIRTGPU_CONTEXT_PARAM_POLL_RINGS_MASK 3
#define VIRTGPU_BLOB_MEM_HOST3D 2
#define VIRTGPU_BLOB_FLAG_USE_MAPPABLE 1
#define VIRTGPU_BLOB_FLAG_USE_SHAREABLE 2
#define VIRTGPU_EXECBUF_RING_IDX 0x04
#define VIRTGPU_EXECBUF_FENCE_FD_OUT 0x02
#define VIRTGPU_COMMAND_LIMIT (16U << 20)

#define CAP_DUMB_BUFFER 1
#define CAP_DUMB_PREFERRED_DEPTH 3
#define CAP_DUMB_PREFER_SHADOW 4
#define CAP_PRIME 5
#define CAP_TIMESTAMP_MONOTONIC 6
#define CAP_CURSOR_WIDTH 8
#define CAP_CURSOR_HEIGHT 9
#define CAP_CRTC_IN_VBLANK_EVENT 0x12
#define CAP_ASYNC_PAGE_FLIP 0x7
#define CAP_ADDFB2_MODIFIERS 0x10
#define CAP_PAGE_FLIP_TARGET 0x11
#define CAP_SYNCOBJ 0x13
#define CAP_SYNCOBJ_TIMELINE 0x14
#define CAP_ATOMIC_ASYNC_PAGE_FLIP 0x15
#define CLIENT_CAP_STEREO_3D 1
#define CLIENT_CAP_UNIVERSAL_PLANES 2
#define CLIENT_CAP_ASPECT_RATIO 4
#define DRM_CLOEXEC_ 02000000U

// GEM handles per open file grow on demand (games keep thousands of textures
// and buffers alive; the kernel has no such limit). One submission may
// reference up to MAX_SUBMIT_HANDLES of them.
#define MAX_HANDLES 65536
#define MAX_SUBMIT_HANDLES 4096
#define BUFFER_LIMIT (64ULL << 20)
#define TOTAL_BUDGET (512ULL << 20)
// Venus blobs: Vulkan device memory the renderer allocates as host shared
// memory (drivers suballocate from large blocks); not part of the guest
// display buffer budget above.
#define BLOB_LIMIT (1ULL << 30)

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
    sizeof(struct queue_sequence) == 24 && sizeof(union wait_vblank) == 24,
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
    void *host_map;
    struct buffer *next_virgl; // virgl_buffers list (PRIME imports find the same resource)
    // Scanout readback cache: the virgl_generation at which this buffer's guest
    // pages last matched the host resource (0: unknown). See scanout_sync_box.
    atomic_ullong synced_generation;
};
#define EVENT_QUEUE 16
struct drm_file {
    lock_t lock;
    bool virgl;            // virtio-gpu render node: one host virgl context per open file
    bool ctx_created;
    uint32_t ctx_id;
    // CONTEXT_INIT: the context's capability set (0: implicit virgl context)
    // and its rings (Venus); a file's context is initialised at most once.
    uint32_t capset, num_rings;
    struct buffer **handles;   // handle n is handles[n - 1]; grows up to MAX_HANDLES
    uint32_t handle_capacity, handle_hint;   // hint: no free slot below it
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
static lock_t virgl_lock = LOCK_INITIALIZER;   // virgl_buffers
static struct buffer *virgl_buffers;
static atomic_uint next_virgl_ctx = 1, next_virgl_res = 1;
// Counts command submissions to any context: GPU work that may change any
// resource. A scanout synced at the current generation needs no readback.
static atomic_ullong virgl_generation = 1;
static bool readback_cache_enabled(void) {
    static int enabled = -1;
    if (enabled < 0) { const char *v = getenv("LR_SCANOUT_READBACK_CACHE"); enabled = !(v && v[0] == '0'); }
    return enabled;
}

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
    if (b->source) fd_close(b->source);   // blobs that are not mappable have none
    free(b);
}

static int install_handle(struct drm_file *f, struct buffer *b, uint32_t *handle) {
    for (uint32_t i = f->handle_hint; i < f->handle_capacity; i++) {
        if (!f->handles[i]) { f->handles[i] = b; *handle = i + 1; f->handle_hint = i + 1; return 0; }
    }
    if (f->handle_capacity >= MAX_HANDLES) return _ENOSPC;
    uint32_t capacity = f->handle_capacity ? f->handle_capacity * 2 : 256;
    if (capacity > MAX_HANDLES) capacity = MAX_HANDLES;
    struct buffer **grown = realloc(f->handles, capacity * sizeof *grown);
    if (!grown) return _ENOMEM;
    memset(grown + f->handle_capacity, 0, (capacity - f->handle_capacity) * sizeof *grown);
    uint32_t slot = f->handle_capacity;
    f->handles = grown; f->handle_capacity = capacity;
    f->handles[slot] = b; *handle = slot + 1; f->handle_hint = slot + 1;
    return 0;
}
static struct buffer *lookup(struct drm_file *f, uint32_t handle) {
    return handle && handle <= f->handle_capacity ? f->handles[handle - 1] : NULL;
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
    if (b) { f->handles[handle - 1] = NULL; if (handle - 1 < f->handle_hint) f->handle_hint = handle - 1; }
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
            for (uint32_t i = 0; i < f->handle_capacity; i++)
                if (f->handles[i] == shared) { p->handle = i + 1; unlock(&f->lock); buffer_put(shared); return 0; }
            int error = install_handle(f, shared, &p->handle);
            unlock(&f->lock);
            if (error) { buffer_put(shared); return error; }
            return 0;
        }
    }
    lock(&f->lock);
    // The same buffer imported twice is the same handle, as in the kernel.
    for (uint32_t i = 0; i < f->handle_capacity; i++) {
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
    uint32_t encoder = ENCODER_ID, prop = PROP_DPMS;
    uint64_t dpms = 0;
    if (c->modes && c->count_modes >= kms.mode_count &&
            user_write((addr_t) c->modes, kms.modes, kms.mode_count * sizeof(struct modeinfo))) return _EFAULT;
    int err = put_ids(c->encoders, c->count_encoders, &encoder, 1);
    if (!err) err = put_ids(c->props, c->count_props, &prop, 1);
    if (!err && c->prop_values && c->count_props >= 1 && user_write((addr_t) c->prop_values, &dpms, sizeof dpms)) err = _EFAULT;
    c->count_modes = kms.mode_count; c->count_encoders = 1; c->count_props = 1;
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
static void presentation_damage(uint32_t fb_id, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
static uint64_t monotonic_ns(void);
// Measurement counters (written with ISH_SCANOUT_DUMP statistics).
static atomic_ullong stat_dirtyfb, stat_dirtyfb_overflow, stat_readbacks, stat_readback_ns, stat_readback_pixels;
static void scanout_sync_box(uint32_t fb_id, const struct lr_virgl_box *area) {
    lock(&kms.lock);
    struct framebuffer *fb = fb_lookup(fb_id);
    struct framebuffer copy = fb && fb->buffer->res_id ? *fb : (struct framebuffer) {0};
    const struct drm_file *owner = copy.owner;
    uint32_t ctx = owner && owner->ctx_created ? owner->ctx_id : 0;
    if (copy.buffer) atomic_fetch_add(&copy.buffer->refs, 1);
    unlock(&kms.lock);
    if (!copy.buffer) return;
    // LR_SCANOUT_READBACK=0 (measurement only): skip presentation readbacks to
    // isolate their cost. Nothing reaches the viewer in that mode.
    static int readback = -1;
    if (readback < 0) { const char *v = getenv("LR_SCANOUT_READBACK"); readback = !(v && v[0] == '0'); }
    if (!readback) { buffer_put(copy.buffer); return; }
    struct lr_virgl_box box = {0, 0, 0, copy.width, copy.height, 1};
    if (area) {
        // Clamp the damaged rectangle to the framebuffer (as the kernel's
        // virtio-gpu dirtyfb does) and read back only that part.
        uint32_t x = area->x < copy.width ? area->x : copy.width, y = area->y < copy.height ? area->y : copy.height;
        uint32_t w = area->w < copy.width - x ? area->w : copy.width - x, h = area->h < copy.height - y ? area->h : copy.height - y;
        if (!w || !h) { buffer_put(copy.buffer); return; }
        box = (struct lr_virgl_box) {x, y, 0, w, h, 1};
    }
    uint64_t offset = copy.offset + (uint64_t) box.y * copy.pitch + (uint64_t) box.x * 4;
    // Generation before the readback: a submission racing with it leaves the
    // buffer marked stale. A partial (damage) readback keeps the pages current
    // only if they were current before: DIRTYFB reports all damage since the
    // previous report.
    unsigned long long generation = atomic_load(&virgl_generation);
    uint64_t transfer_start = monotonic_ns();
    int err = virgl->transfer(ctx, copy.buffer->res_id, 0, 0, copy.pitch, 0, &box, offset);
    atomic_fetch_add(&stat_readbacks, 1); atomic_fetch_add(&stat_readback_ns, monotonic_ns() - transfer_start);
    atomic_fetch_add(&stat_readback_pixels, (unsigned long long) box.w * box.h);
    if (!err && (!area || atomic_load(&copy.buffer->synced_generation)))
        atomic_store(&copy.buffer->synced_generation, generation);
    if (!err) presentation_damage(fb_id, box.x, box.y, box.w, box.h);
    else if (err)
        atomic_store(&copy.buffer->synced_generation, 0);
    static atomic_uint reported;
    if (err && atomic_fetch_add(&reported, 1) < 8)
        fprintf(stderr, "VIRGL_SCANOUT: readback of resource %u (%ux%u pitch %u) failed: %d\n", copy.buffer->res_id, copy.width, copy.height, copy.pitch, err);
    buffer_put(copy.buffer);
}

static void scanout_sync(uint32_t fb_id) { scanout_sync_box(fb_id, NULL); }

// ---- direct presentation (lr_drm_scanout_copy) -------------------------------
static struct {
    lock_t lock;
    uint64_t serial;                  // advances with each successful scanout readback
    uint32_t fb_id;                   // framebuffer the damage refers to
    uint32_t x1, y1, x2, y2;          // damage since the last copy (x2 == 0: none)
} presented = {.lock = LOCK_INITIALIZER};

// ISH_SCANOUT_DUMP=<file> (host test runs only): poll lr_drm_scanout_copy as
// the viewer does, count new frames, and write the last one (BGRA) plus
// <file>.txt statistics at exit.
static const char *dump_path;
static uint8_t *dump_frame; static struct lr_scanout_frame dump_info;
static atomic_ullong dump_frames, dump_polls, dump_damage_pixels; static uint64_t dump_started_ns;
static void dump_write(void) {
    if (!dump_frame || !dump_info.width) return;
    FILE *f = fopen(dump_path, "wb");
    if (f) { fwrite(dump_frame, 4, (size_t) dump_info.width * dump_info.height, f); fclose(f); }
    char stats[4096]; snprintf(stats, sizeof stats, "%s.txt", dump_path);
    f = fopen(stats, "w");
    if (f) {
        double seconds = (monotonic_ns() - dump_started_ns) / 1e9;
        fprintf(f, "frames=%llu polls=%llu seconds=%.2f fps=%.2f damage_pixels=%llu width=%u height=%u\n",
            (unsigned long long) dump_frames, (unsigned long long) dump_polls, seconds, dump_frames / (seconds > 0 ? seconds : 1),
            (unsigned long long) dump_damage_pixels, dump_info.width, dump_info.height);
        unsigned long long readbacks = atomic_load(&stat_readbacks);
        fprintf(f, "dirtyfb_over_max_clips=%llu\n", (unsigned long long) atomic_load(&stat_dirtyfb_overflow));
        fprintf(f, "dirtyfb=%llu readbacks=%llu readback_ms_total=%.1f readback_ms_avg=%.3f readback_mpixels=%.1f\n",
            (unsigned long long) atomic_load(&stat_dirtyfb), readbacks, atomic_load(&stat_readback_ns) / 1e6,
            readbacks ? atomic_load(&stat_readback_ns) / 1e6 / readbacks : 0.0, atomic_load(&stat_readback_pixels) / 1e6);
        fclose(f);
    }
}
static void *dump_thread(void *unused) {
    (void) unused;
    size_t capacity = 4096 * 4096 * 4;
    dump_frame = malloc(capacity);
    uint64_t serial = 0;
    for (;;) {
        struct lr_scanout_frame frame;
        if (dump_frame && lr_drm_scanout_copy(dump_frame, capacity, serial, &frame) == 1) {
            serial = frame.serial; dump_info = frame;
            // ISH_SCANOUT_SNAPSHOT_SECONDS=<n> (host test runs only): also keep
            // the current frame as <file>.<seconds>.bgra every n seconds.
            static long snapshot_every = -1; static uint64_t last_snapshot;
            if (snapshot_every < 0) { const char *v = getenv("ISH_SCANOUT_SNAPSHOT_SECONDS"); snapshot_every = v ? atol(v) : 0; }
            uint64_t snap_now = monotonic_ns();
            if (snapshot_every > 0 && snap_now - last_snapshot >= (uint64_t) snapshot_every * 1000000000ULL) {
                last_snapshot = snap_now;
                char name[4096]; snprintf(name, sizeof name, "%s.%04.0f.bgra", dump_path, (snap_now - dump_started_ns) / 1e9);
                FILE *snap = fopen(name, "wb");
                if (snap) { fwrite(dump_frame, 4, (size_t) frame.width * frame.height, snap); fclose(snap); }
            }
            atomic_fetch_add(&dump_frames, 1);
            atomic_fetch_add(&dump_damage_pixels, (unsigned long long) frame.damage_width * frame.damage_height);
        }
        atomic_fetch_add(&dump_polls, 1);
        // <file>.fps: one line per second "<second> <frames> <damage pixels>"
        // so a drag's frame rate can be read apart from idle time.
        static uint64_t second_start; static unsigned long long second_frames, second_damage; static FILE *fps;
        uint64_t now = monotonic_ns();
        if (!second_start) second_start = now;
        if (now - second_start >= 1000000000ULL) {
            if (!fps) { char name[4096]; snprintf(name, sizeof name, "%s.fps", dump_path); fps = fopen(name, "w"); }
            unsigned long long frames = atomic_load(&dump_frames), damage = atomic_load(&dump_damage_pixels);
            if (fps) { fprintf(fps, "%.0f %llu %llu\n", (now - dump_started_ns) / 1e9, frames - second_frames, damage - second_damage); fflush(fps); }
            second_frames = frames; second_damage = damage; second_start = now;
        }
        struct timespec wait = {0, 4000000}; nanosleep(&wait, NULL);   // 250 Hz, above any display rate
    }
    return NULL;
}
static void dump_start(void) {
    static atomic_bool started;
    if (atomic_exchange(&started, true)) return;
    dump_path = getenv("ISH_SCANOUT_DUMP");
    if (!dump_path || !dump_path[0]) return;
    dump_started_ns = monotonic_ns();
    pthread_t thread;
    if (pthread_create(&thread, NULL, dump_thread, NULL) == 0) { pthread_detach(thread); atexit(dump_write); }
}

static void presentation_damage(uint32_t fb_id, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    dump_start();
    lock(&presented.lock);
    if (presented.fb_id != fb_id) { presented.fb_id = fb_id; presented.x2 = 0; x = 0; y = 0; w = h = UINT32_MAX / 2; }
    if (!presented.x2) { presented.x1 = x; presented.y1 = y; presented.x2 = x + w; presented.y2 = y + h; }
    else {
        presented.x1 = x < presented.x1 ? x : presented.x1; presented.y1 = y < presented.y1 ? y : presented.y1;
        presented.x2 = x + w > presented.x2 ? x + w : presented.x2; presented.y2 = y + h > presented.y2 ? y + h : presented.y2;
    }
    presented.serial++;
    unlock(&presented.lock);
}

// Deferred presentation readback. Xorg reports damage with DIRTYFB many times
// per frame while a window is dragged; reading each rectangle back from the
// GPU at once made the X server wait for the whole GPU pipeline every time.
// DIRTYFB now only records the union of the damage; the viewer's copy (once
// per displayed frame) performs one readback of everything damaged since the
// previous copy, from its own thread. LR_SCANOUT_DEFERRED=1 enables it (off by
// default until device measurements confirm it).
static struct { lock_t lock; uint32_t fb_id; uint32_t x1, y1, x2, y2; } pending_readback = {.lock = LOCK_INITIALIZER};
// Last time a viewer copied the scanout (monotonic ns; 0: never).
static atomic_ullong last_viewer_copy_ns;
static bool scanout_deferred(void) {
    // Automatic: deferred while a viewer is polling lr_drm_scanout_copy (it
    // performs the readback at most 500 ms later, once per displayed frame);
    // immediate otherwise, so nothing is left unread when no viewer runs.
    // Mac drag benchmark (Xfce, 960x540): the same window positions per
    // second, GPU readback time 2.37 s -> 0.74 s. LR_SCANOUT_DEFERRED=0/1
    // forces either mode (measurement).
    static int forced = -2;
    if (forced == -2) { const char *v = getenv("LR_SCANOUT_DEFERRED"); forced = v && v[0] == '1' ? 1 : v && v[0] == '0' ? 0 : -1; }
    if (forced >= 0) return forced;
    // Off by default again after 1.1.2: window trails were reported on iPhone
    // with GNOME after 1.1.2 enabled the automatic mode, and they could not be
    // reproduced on the Mac. Immediate readback is the 1.1.1 behaviour.
    // LR_SCANOUT_DEFERRED=2 restores the automatic mode for testing.
    static int automatic = -1;
    if (automatic < 0) { const char *v = getenv("LR_SCANOUT_DEFERRED"); automatic = v && v[0] == '2'; }
    if (!automatic) return false;
    unsigned long long last = atomic_load(&last_viewer_copy_ns);
    return last && monotonic_ns() - last < 500000000ULL;
}
static void defer_readback(uint32_t fb_id, const struct lr_virgl_box *box) {
    lock(&pending_readback.lock);
    if (pending_readback.fb_id != fb_id) {
        // A different framebuffer (compositors that alternate buffers, e.g.
        // GNOME's mutter): read the previous one's pending damage back now.
        // Dropping it left stale regions there, shown as window trails.
        uint32_t old_fb = pending_readback.fb_id, x1 = pending_readback.x1, y1 = pending_readback.y1, x2 = pending_readback.x2, y2 = pending_readback.y2;
        pending_readback.fb_id = fb_id; pending_readback.x2 = 0;
        if (x2 > x1 && y2 > y1) {
            unlock(&pending_readback.lock);
            struct lr_virgl_box old = {x1, y1, 0, x2 - x1, y2 - y1, 1};
            scanout_sync_box(old_fb, &old);
            lock(&pending_readback.lock);
            if (pending_readback.fb_id != fb_id) { pending_readback.fb_id = fb_id; pending_readback.x2 = 0; }
        }
    }
    uint32_t x2 = box->x + box->w, y2 = box->y + box->h;
    if (!pending_readback.x2) { pending_readback.x1 = box->x; pending_readback.y1 = box->y; pending_readback.x2 = x2; pending_readback.y2 = y2; }
    else {
        if (box->x < pending_readback.x1) pending_readback.x1 = box->x;
        if (box->y < pending_readback.y1) pending_readback.y1 = box->y;
        if (x2 > pending_readback.x2) pending_readback.x2 = x2;
        if (y2 > pending_readback.y2) pending_readback.y2 = y2;
    }
    unlock(&pending_readback.lock);
}
static void flush_deferred_readback(void) {
    lock(&pending_readback.lock);
    uint32_t fb_id = pending_readback.fb_id, x1 = pending_readback.x1, y1 = pending_readback.y1, x2 = pending_readback.x2, y2 = pending_readback.y2;
    pending_readback.x2 = 0;
    unlock(&pending_readback.lock);
    if (!x2) return;
    struct lr_virgl_box box = {x1, y1, 0, x2 - x1, y2 - y1, 1};
    scanout_sync_box(fb_id, &box);   // reads back and records presentation damage
}

int lr_drm_scanout_copy(void *dst, size_t capacity, uint64_t serial, struct lr_scanout_frame *frame) {
    atomic_store(&last_viewer_copy_ns, monotonic_ns());
    flush_deferred_readback();
    lock(&presented.lock);
    uint64_t current = presented.serial;
    uint32_t x1 = presented.x1, y1 = presented.y1, x2 = presented.x2, y2 = presented.y2, damaged_fb = presented.fb_id;
    unlock(&presented.lock);
    lock(&kms.lock);
    struct framebuffer *fb = kms.mode_valid ? fb_lookup(kms.scanout) : NULL;
    if (!fb && kms.mode_valid && kms.scanout >= FB_BASE && kms.scanout < FB_BASE + MAX_FBS && kms.fbs[kms.scanout - FB_BASE].buffer)
        fb = &kms.fbs[kms.scanout - FB_BASE];   // closed but still displayed
    struct framebuffer copy = fb ? *fb : (struct framebuffer) {0};
    uint32_t scanout = kms.scanout;
    if (fb) atomic_fetch_add(&copy.buffer->refs, 1);
    unlock(&kms.lock);
    if (!fb) return _ENODEV;
    int result = 0;
    if (!copy.buffer->res_id || !copy.buffer->host_map) { result = _ENOTSUP; goto out; }
    if (current == serial || damaged_fb != scanout) goto out;   // nothing new for the displayed framebuffer
    size_t row = (size_t) copy.width * 4;
    if (capacity < row * copy.height) { result = _ENOSPC; goto out; }
    const uint8_t *source = (const uint8_t *) copy.buffer->host_map + copy.offset;
    uint8_t *out = dst;
    for (uint32_t y = 0; y < copy.height; y++) {
        uint32_t *pixels = (uint32_t *) (out + y * row);
        memcpy(pixels, source + (size_t) y * copy.pitch, row);
        if (copy.format == FOURCC('X', 'R', '2', '4'))
            for (uint32_t x = 0; x < copy.width; x++) pixels[x] |= 0xff000000u;   // undefined X byte -> opaque
    }
    x2 = x2 < copy.width ? x2 : copy.width; y2 = y2 < copy.height ? y2 : copy.height;
    if (x1 >= x2 || y1 >= y2) { x1 = y1 = 0; x2 = copy.width; y2 = copy.height; }
    *frame = (struct lr_scanout_frame) {copy.width, copy.height, x1, y1, x2 - x1, y2 - y1, current};
    lock(&presented.lock);
    if (presented.serial == current) presented.x2 = 0;   // consumed; later damage starts a new rectangle
    unlock(&presented.lock);
    result = 1;
out:
    buffer_put(copy.buffer);
    return result;
}

// DRM_IOCTL_MODE_DIRTYFB: front-buffer renderers (Xorg modesetting/glamor)
// draw into the scanout and report the changed rectangles instead of
// flipping. Copy the union of those rectangles from the host GPU so the
// display bridge and X11 readback see the frame the GPU produced.
struct fb_dirty { uint32_t fb_id, flags, color, num_clips; uint64_t clips_ptr; };
struct clip_rect { uint16_t x1, y1, x2, y2; };
_Static_assert(sizeof(struct fb_dirty) == 24 && sizeof(struct clip_rect) == 8, "drm_mode.h layouts");
#define DIRTY_CLIPS_MAX 256
static int dirty_fb(struct fb_dirty *d) {
    atomic_fetch_add(&stat_dirtyfb, 1);
    lock(&kms.lock);
    struct framebuffer *fb = fb_lookup(d->fb_id);
    bool host = fb && fb->buffer->res_id;
    uint32_t width = fb ? fb->width : 0, height = fb ? fb->height : 0;
    unlock(&kms.lock);
    if (!fb) return _ENOENT;
    if (d->flags & ~3U) return _EINVAL;
    if (!host) return 0;  // dumb buffers already live in guest memory
    if (!d->num_clips) { scanout_sync(d->fb_id); return 0; }
    // More rectangles than one read takes (fast window drags under GNOME):
    // read the whole framebuffer back. Only the first DIRTY_CLIPS_MAX used to
    // count, so the rest of the damage was never read back and stayed on
    // screen as window trails.
    if (d->num_clips > DIRTY_CLIPS_MAX) { atomic_fetch_add(&stat_dirtyfb_overflow, 1); scanout_sync(d->fb_id); return 0; }
    uint32_t count = d->num_clips;
    struct clip_rect clips[DIRTY_CLIPS_MAX];
    if (user_read((addr_t) d->clips_ptr, clips, sizeof(clips[0]) * count)) return _EFAULT;
    // DRM_MODE_FB_DIRTY_ANNOTATE_COPY (1) lists source/destination pairs: both are damage.
    uint32_t x1 = UINT32_MAX, y1 = UINT32_MAX, x2 = 0, y2 = 0;
    for (uint32_t i = 0; i < count; i++) {
        struct clip_rect r = clips[i];
        if (r.x2 <= r.x1 || r.y2 <= r.y1) continue;
        x1 = r.x1 < x1 ? r.x1 : x1;
        y1 = r.y1 < y1 ? r.y1 : y1;
        x2 = r.x2 > x2 ? r.x2 : x2;
        y2 = r.y2 > y2 ? r.y2 : y2;
    }
    if (x1 >= x2 || y1 >= y2 || x1 >= width || y1 >= height) return 0;
    struct lr_virgl_box box = {x1, y1, 0, x2 - x1, y2 - y1, 1};
    if (scanout_deferred()) { defer_readback(d->fb_id, &box); dump_start(); return 0; }
    scanout_sync_box(d->fb_id, &box);
    return 0;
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
    if (!c->mode_valid) { kms.mode_valid = false; kms.scanout = 0; }
    else {
        uint32_t fb = c->fb_id == UINT32_MAX ? kms.scanout : c->fb_id;
        struct framebuffer *f = fb_lookup(fb);
        if (!f || f->width < c->mode.hdisplay || f->height < c->mode.vdisplay) err = _EINVAL;
        else { kms.mode = c->mode; kms.mode_valid = true; kms.scanout = fb; }
    }
    struct buffer *dropped = drop_closed_scanout(previous);
    unlock(&kms.lock);
    if (dropped) buffer_put(dropped);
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
    if (p->flags & 1) queue_event(fd, f, p->user_data);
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
    if (f) { *f = (struct framebuffer) {0}; if (kms.scanout == id) { kms.scanout = 0; kms.mode_valid = false; } }
    unlock(&kms.lock);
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

static int get_property(struct get_property *p) {
    static const struct property_enum types[] = {{0, "Overlay"}, {1, "Primary"}, {2, "Cursor"}};
    static const struct property_enum dpms[] = {{0, "On"}, {1, "Standby"}, {2, "Suspend"}, {3, "Off"}};
    const struct property_enum *e; uint32_t n;
    if (p->prop_id == PROP_TYPE) { e = types; n = 3; strcpy(p->name, "type"); p->flags = 8 | 4; } // ENUM | IMMUTABLE
    else if (p->prop_id == PROP_DPMS) { e = dpms; n = 4; strcpy(p->name, "DPMS"); p->flags = 8; }
    else return _ENOENT;
    if (p->values && p->count_values >= n)
        for (uint32_t i = 0; i < n; i++) if (user_write((addr_t) p->values + i * 8, &e[i].value, 8)) return _EFAULT;
    if (p->enum_blobs && p->count_enum_blobs >= n && user_write((addr_t) p->enum_blobs, e, n * sizeof *e)) return _EFAULT;
    p->count_values = p->count_enum_blobs = n;
    return 0;
}

static int object_properties(struct obj_get_properties *o) {
    uint32_t prop; uint64_t value; uint32_t n = 1;
    // obj_type 0 is DRM_MODE_OBJECT_ANY: the id alone selects the object.
    bool any = o->obj_type == 0;
    if ((any || o->obj_type == OBJ_PLANE) && o->obj_id == PLANE_ID) { prop = PROP_TYPE; value = 1; } // primary
    else if ((any || o->obj_type == OBJ_CONNECTOR) && o->obj_id == CONNECTOR_ID) { prop = PROP_DPMS; value = 0; }
    else if ((any || o->obj_type == OBJ_CRTC) && o->obj_id == CRTC_ID) { n = 0; prop = 0; value = 0; }
    else return _ENOENT;
    if (n && o->props && o->count_props >= n &&
            (user_write((addr_t) o->props, &prop, 4) || user_write((addr_t) o->prop_values, &value, 8))) return _EFAULT;
    o->count_props = n;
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
        case VIRTGPU_RESOURCE_CREATE_BLOB_HINTS_: return 56;
        case VIRTGPU_CONTEXT_INIT_: return 16;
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
        case DRM_MODE_DIRTYFB_: return sizeof(struct fb_dirty);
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
    if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "DRM: ioctl %#x unknown\n", (uint32_t) command);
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
        uint32_t target_fb = (command & 0xff) == 0xb1 ? ((struct fb_dirty *) arg)->fb_id : (command & 0xff) == 0xb0 ? ((struct page_flip *) arg)->fb_id : 0;
        fprintf(stderr, "DRM_IOCTL pid=%d file=%p nr=%#x flags=%#x result=%d scanout=%u fb=%u seq=%llu queued=%u\n", current->pid, (void *) f,
            (uint32_t) command & 0xff, flags, result, kms.scanout, target_fb,
            (unsigned long long) vblank_now().sequence, f ? f->event_count : 0);
    }
    return result;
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
struct virtgpu_get_caps { uint32_t cap_set_id, cap_set_ver; uint64_t addr; uint32_t size, pad; };
_Static_assert(sizeof(struct virtgpu_resource_create) == 56 && sizeof(struct virtgpu_execbuffer) == 64 &&
    sizeof(struct virtgpu_transfer) == 44 && sizeof(struct virtgpu_get_caps) == 24, "virtgpu_drm.h layouts");

static void virgl_context(struct drm_file *f) {
    if (f->ctx_created) return;
    f->ctx_created = (f->capset ? virgl->context_create_capset(f->ctx_id, f->capset, "linuxrunner")
                                : virgl->context_create(f->ctx_id, "linuxrunner")) == 0;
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

struct virtgpu_context_init { uint32_t num_params, pad; uint64_t params; };
struct virtgpu_context_param { uint64_t param, value; };
struct virtgpu_resource_create_blob {
    uint32_t blob_mem, blob_flags, bo_handle, res_handle;
    uint64_t size;
    uint32_t pad, cmd_size;
    uint64_t cmd, blob_id;
};
_Static_assert(sizeof(struct virtgpu_context_init) == 16 && sizeof(struct virtgpu_resource_create_blob) == 48, "virtgpu_drm.h layouts");

// CONTEXT_INIT: a context for one capability set (Venus), before first use.
static int virgl_context_init(struct drm_file *f, struct virtgpu_context_init *c) {
    if (!virgl->capsets) return _EINVAL;
    if (c->num_params > 8) return _EINVAL;
    uint32_t capset = 0, rings = 0;
    for (uint32_t i = 0; i < c->num_params; i++) {
        struct virtgpu_context_param p;
        if (user_read((addr_t) (c->params + i * sizeof p), &p, sizeof p)) return _EFAULT;
        switch (p.param) {
            case VIRTGPU_CONTEXT_PARAM_CAPSET_ID: capset = (uint32_t) p.value; break;
            case VIRTGPU_CONTEXT_PARAM_NUM_RINGS: rings = (uint32_t) p.value; break;
            case VIRTGPU_CONTEXT_PARAM_POLL_RINGS_MASK: break;   // completion is synchronous here
            default:
                if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRTGPU: context param %llu unsupported\n", (unsigned long long) p.param);
                return _EINVAL;
        }
    }
    if (!capset || capset >= 32 || !(virgl->capsets & 1u << capset) || rings > 64) return _EINVAL;
    lock(&f->lock);
    int err = f->ctx_created || f->capset ? _EEXIST : 0;
    if (!err) { f->capset = capset; f->num_rings = rings; }
    unlock(&f->lock);
    if (err) return err;
    virgl_context(f);
    return f->ctx_created ? 0 : _EINVAL;
}

// A host file descriptor (shared memory from the renderer) as a mappable source.
static struct fd *host_memory_fd(int host_fd) {
    struct fd *fd = adhoc_fd_create(&realfs_fdops);
    if (!fd) { close(host_fd); return NULL; }
    fd->real_fd = host_fd;
    return fd;
}

// RESOURCE_CREATE_BLOB: host-allocated blobs (HOST3D). Mappable ones are host
// shared memory that the guest maps through this node, like other buffers.
static int virgl_resource_create_blob(struct drm_file *f, struct virtgpu_resource_create_blob *c) {
    if (getenv("LR_VIRGL_TRACE"))
        fprintf(stderr, "VIRTGPU: create_blob mem %u flags %#x size %llu cmd %u id %llu\n", c->blob_mem, c->blob_flags,
            (unsigned long long) c->size, c->cmd_size, (unsigned long long) c->blob_id);
    if (!virgl->capsets || !f->capset) return _EINVAL;
    if (c->blob_mem != VIRTGPU_BLOB_MEM_HOST3D) return _EINVAL;   // guest/VRAM blobs: not offered
    if (c->blob_flags & ~(uint32_t) (VIRTGPU_BLOB_FLAG_USE_MAPPABLE | VIRTGPU_BLOB_FLAG_USE_SHAREABLE)) return _EINVAL;
    if (!c->size || c->size > BLOB_LIMIT || c->cmd_size % 4 || c->cmd_size > VIRTGPU_COMMAND_LIMIT) return _EINVAL;
    uint64_t size = (c->size + PAGE_SIZE - 1) & ~(uint64_t) (PAGE_SIZE - 1);
    void *commands = NULL;
    if (c->cmd_size) {
        if (!(commands = malloc(c->cmd_size))) return _ENOMEM;
        if (user_read((addr_t) c->cmd, commands, c->cmd_size)) { free(commands); return _EFAULT; }
    }
    virgl_context(f);
    uint32_t handle = atomic_fetch_add(&next_virgl_res, 1);
    int host_fd = -1;
    int result = f->ctx_created ? virgl->resource_create_blob(f->ctx_id, handle, c->blob_mem, c->blob_flags, c->blob_id,
                                                              size, commands, c->cmd_size / 4, &host_fd) : -1;
    free(commands);
    if (result) return _EINVAL;
    struct fd *source = NULL;
    if (host_fd >= 0 && !(source = host_memory_fd(host_fd))) { virgl->resource_unref(handle); return _ENOMEM; }
    struct buffer *b = calloc(1, sizeof *b);
    if (!b) { if (source) fd_close(source); virgl->resource_unref(handle); return _ENOMEM; }
    *b = (struct buffer) {.source = source, .size = size, .res_id = handle,
        .map_offset = atomic_fetch_add(&next_map, 1) << 32};
    atomic_init(&b->refs, 1);
    lock(&virgl_lock); b->next_virgl = virgl_buffers; virgl_buffers = b; unlock(&virgl_lock);
    lock(&f->lock);
    int error = install_handle(f, b, &c->bo_handle);
    unlock(&f->lock);
    if (error) { buffer_put(b); return error; }
    c->res_handle = handle;
    return 0;
}

// A fence fd that is already signalled: readable (POLLIN) for good. Only
// handed out after the host finished the work it stands for.
static int signalled_fence_fd(void) {
    int pipefd[2];
    if (pipe(pipefd)) return _ENOMEM;
    char one = 1;
    ssize_t written = write(pipefd[1], &one, 1);
    close(pipefd[1]);
    if (written != 1) { close(pipefd[0]); return _EIO; }
    struct fd *fd = host_memory_fd(pipefd[0]);
    if (!fd) return _ENOMEM;
    fd->flags = O_RDONLY_;
    return f_install(fd, O_CLOEXEC_);
}

static int virgl_execbuffer(struct drm_file *f, struct virtgpu_execbuffer *e, bool v1) {
    // Syncobjs are not offered (DRM_CAP_SYNCOBJ 0). RING_IDX only selects a
    // Venus ring, whose commands this host runs in order. FENCE_FD_OUT (Venus
    // without syncobjs) waits for a host context fence on that ring and returns
    // a signalled fd; input fences are refused.
    bool ring = !v1 && f->capset && e->ring_idx < f->num_rings;
    uint32_t accepted = ring ? VIRTGPU_EXECBUF_RING_IDX : 0;
    if (!v1 && f->capset && virgl->context_fence_wait) accepted |= VIRTGPU_EXECBUF_FENCE_FD_OUT;
    if ((e->flags & ~accepted) || (!v1 && (e->num_in_syncobjs || e->num_out_syncobjs))) {
        fprintf(stderr, "VIRTGPU: execbuffer refused: flags %#x syncobjs in %u out %u\n", e->flags, v1 ? 0 : e->num_in_syncobjs, v1 ? 0 : e->num_out_syncobjs);
        return _EINVAL;
    }
    if (e->size % 4 || e->size > VIRTGPU_COMMAND_LIMIT || e->num_bo_handles > MAX_SUBMIT_HANDLES) return _EINVAL;
    atomic_fetch_add(&virgl_generation, 1);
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
    if (err) return _EINVAL;
    if (e->flags & VIRTGPU_EXECBUF_FENCE_FD_OUT) {
        if (virgl->context_fence_wait(f->ctx_id, (e->flags & VIRTGPU_EXECBUF_RING_IDX) ? e->ring_idx : 0)) return _EIO;
        int fd = signalled_fence_fd();
        if (fd < 0) return fd;
        e->fence_fd = fd;
    }
    return 0;
}

static int virgl_transfer(struct drm_file *f, struct virtgpu_transfer *t, int to_host) {
    uint32_t res = virgl_resource(f, t->bo_handle);
    if (!res) return _ENOENT;
    if (!to_host && readback_cache_enabled()) {
        // X11 readers (x11vnc polling through glamor) read the scanout row by
        // row; each host readback also waits for all GPU work. Its pages are
        // already current when no command was submitted since the last sync.
        lock(&f->lock);
        struct buffer *b = lookup(f, t->bo_handle);
        bool current = b && atomic_load(&b->synced_generation) == atomic_load(&virgl_generation);
        unlock(&f->lock);
        if (current) return 0;
    }
    return virgl->transfer(f->ctx_id, res, to_host, t->level, t->stride, t->layer_stride, &t->box, t->offset) ? _EINVAL : 0;
}

static int virgl_ioctl(struct drm_file *f, uint32_t command, void *arg) {
    switch (command) {
        case VIRTGPU_GETPARAM_: {
            struct virtgpu_getparam *g = arg;
            uint64_t value;
            bool venus = virgl->capsets != 0;
            if (g->param == VIRTGPU_PARAM_3D_FEATURES || g->param == VIRTGPU_PARAM_CAPSET_QUERY_FIX) value = 1;
            // Blob resources, context init and host-visible (shared host memory)
            // blobs exist only with a Venus-capable renderer.
            else if (venus && (g->param == VIRTGPU_PARAM_RESOURCE_BLOB || g->param == VIRTGPU_PARAM_HOST_VISIBLE ||
                               g->param == VIRTGPU_PARAM_CONTEXT_INIT)) value = 1;
            else if (venus && g->param == VIRTGPU_PARAM_SUPPORTED_CAPSET_IDS) value = virgl->capsets;
            else if (venus && g->param == VIRTGPU_PARAM_BLOB_ALIGNMENT) value = (uint64_t) sysconf(_SC_PAGESIZE);
            else if (venus && g->param == VIRTGPU_PARAM_CROSS_DEVICE) value = 0;
            else { if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRTGPU: getparam %llu unsupported\n", (unsigned long long) g->param); return _EINVAL; }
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
        case VIRTGPU_CONTEXT_INIT_: return virgl_context_init(f, arg);
        case VIRTGPU_RESOURCE_CREATE_BLOB_: return virgl_resource_create_blob(f, arg);
        // The hint only lets the kernel map lazily; a mapping made at creation
        // satisfies it, so it is accepted and unknown hints are refused.
        case VIRTGPU_RESOURCE_CREATE_BLOB_HINTS_: {
            const uint32_t *tail = (const uint32_t *) ((const char *) arg + sizeof(struct virtgpu_resource_create_blob));
            if ((tail[0] & ~(uint32_t) VIRTGPU_BLOB_HINT_DEFER_MAPPING) || tail[1]) return _EINVAL;
            return virgl_resource_create_blob(f, arg);
        }
        case VIRTGPU_RESOURCE_INFO_: {
            struct virtgpu_resource_info *i = arg;
            lock(&f->lock);
            struct buffer *b = lookup(f, i->bo_handle);
            if (b) { i->res_handle = b->res_id; i->size = (uint32_t) b->size; i->blob_mem = 0; }
            unlock(&f->lock);
            return b && b->res_id ? 0 : _ENOENT;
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
    if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRTGPU: ioctl %#x unsupported\n", command);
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
                // Core caps a real kernel always answers; these features are not
                // offered here, so the honest answer is 0 rather than EINVAL.
                case CAP_ASYNC_PAGE_FLIP: case CAP_ADDFB2_MODIFIERS:
                case CAP_PAGE_FLIP_TARGET: case CAP_SYNCOBJ: case CAP_SYNCOBJ_TIMELINE:
                case CAP_ATOMIC_ASYNC_PAGE_FLIP: c->value = 0; return 0;
            }
            if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "DRM: get_cap %llu unsupported\n", (unsigned long long) c->capability);
            return _EINVAL;
        }
        // Legacy modesetting only: atomic and writeback are refused.
        case DRM_SET_CLIENT_CAP_: {
            uint64_t cap = ((struct get_cap *) arg)->capability;
            return cap == CLIENT_CAP_STEREO_3D || cap == CLIENT_CAP_UNIVERSAL_PLANES || cap == CLIENT_CAP_ASPECT_RATIO ? 0 : _EINVAL;
        }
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
        case DRM_MODE_DIRTYFB_: return dirty_fb(arg);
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
        case DRM_MODE_GETPROPBLOB_: return _ENOENT; // no EDID or format blobs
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
    for (uint32_t i = 0; i < f->handle_capacity && !found; i++) {
        struct buffer *b = f->handles[i];
        if (b && (uint64_t) offset >= b->map_offset && (uint64_t) offset - b->map_offset <= b->size &&
                bytes <= b->size - ((uint64_t) offset - b->map_offset))
            found = b;
    }
    struct fd *source = found && found->source ? fd_retain(found->source) : NULL;   // unmappable blobs have none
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
    unlock(&kms.lock);
    while (n) buffer_put(released[--n]);
    for (uint32_t i = 0; i < f->handle_capacity; i++)
        if (f->handles[i]) buffer_put(f->handles[i]);
    free(f->handles);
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
