// Host renderer for LinuxRunner's virtio-gpu node: virglrenderer executing the
// guest's virgl command streams with OpenGL ES contexts from ANGLE's Metal
// backend, so guest GL runs on the Apple GPU. virglrenderer is used through its
// embedder API (contexts from our callbacks, VIRGL_RENDERER_USE_GLES): on Apple
// platforms there is no GBM for its built-in EGL winsys.
// All GL work happens on one GPU thread; guest ioctls from any thread are
// handed to it and wait for completion (including a fence after submissions).
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <EGL/eglext_angle.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <unistd.h>
#include <virgl/virglrenderer.h>
#include "graphics/virgl_backend.h"
#include "graphics/virgl_caps.h"
#include "graphics/virgl_zero_border.h"

// Private bridge for the transparent-zero border used by desktop samplers.
// ANGLE keeps the full GLES border-color extension unadvertised. virglrenderer
// validates that the border is zero before calling the Metal operation.
// When both optional symbols are exported by a compatible GPU dependency
// bundle, registration happens at startup. Older bundles remain unchanged.

// virglrenderer's public header declares the transfer box opaquely; this is
// its layout (src/virgl_hw.h), part of the transfer ABI.
struct virgl_box { uint32_t x, y, z, w, h, d; };

static EGLDisplay display;
static EGLConfig config;
static EGLContext root;
static EGLSurface pbuffer = EGL_NO_SURFACE;   // only when surfaceless contexts are unavailable
static uint32_t fence_issued, fence_done;
static int cookie;   // virglrenderer passes it back to the callbacks; unused
static bool timer_queries_supported;
static struct iovec **backing;   // per resource handle: virglrenderer keeps the iovec pointer
static uint32_t backing_count;

static void on_fence(void *cookie, uint32_t fence) { (void) cookie; if (fence > fence_done) fence_done = fence; }
// Per-context fences (Venus rings): context_fence_wait issues one and waits
// for this callback. Fence ids are unique across contexts and rings and each
// ring signals in order, so the highest id signalled per (ctx, ring) suffices.
#define CONTEXT_FENCE_SLOTS 64
static struct { uint32_t ctx, ring; _Atomic uint64_t done; } context_fences[CONTEXT_FENCE_SLOTS];
static _Atomic uint64_t context_fence_issued;
static void on_context_fence(void *cookie, uint32_t ctx_id, uint32_t ring_idx, uint64_t fence_id) {
    (void) cookie;
    for (int i = 0; i < CONTEXT_FENCE_SLOTS; i++)
        if (context_fences[i].ctx == ctx_id && context_fences[i].ring == ring_idx) {
            if (fence_id > context_fences[i].done) context_fences[i].done = fence_id;
            return;
        }
}
// Venus: Vulkan contexts on the host's Vulkan driver (KosmicKrisp on Metal),
// served by virglrenderer's render server in a thread of this process (no
// fork/exec). Opt-in while experimental: LINUXRUNNER_VENUS=1.
#define VIRTGPU_CAPSET_VIRGL 1
#define VIRTGPU_CAPSET_VIRGL2 2
#define VIRTGPU_CAPSET_VENUS 4
static uint32_t capsets;
static bool venus_requested(void) { const char *v = getenv("LINUXRUNNER_VENUS"); return v && v[0] == '1'; }
static virgl_renderer_gl_context on_create_context(void *cookie, int scanout, struct virgl_renderer_gl_ctx_param *p) {
    (void) cookie; (void) scanout;
    const EGLint attributes[] = {EGL_CONTEXT_MAJOR_VERSION, p->major_ver, EGL_CONTEXT_MINOR_VERSION, p->minor_ver, EGL_NONE};
    // virglrenderer's contexts share objects (resources, fences) with the one
    // current when they are created: its own context 0, which shares with our root.
    EGLContext current = eglGetCurrentContext();
    EGLContext context = eglCreateContext(display, config, current != EGL_NO_CONTEXT ? current : root, attributes);
    return context == EGL_NO_CONTEXT ? NULL : (virgl_renderer_gl_context) context;
}
static void on_destroy_context(void *cookie, virgl_renderer_gl_context context) { (void) cookie; eglDestroyContext(display, (EGLContext) context); }
static int on_make_current(void *cookie, int scanout, virgl_renderer_gl_context context) {
    (void) cookie; (void) scanout;
    return eglMakeCurrent(display, pbuffer, pbuffer, context ? (EGLContext) context : EGL_NO_CONTEXT) ? 0 : -1;
}
static struct virgl_renderer_callbacks callbacks = {
    .version = 1, .write_fence = on_fence, .create_gl_context = on_create_context,
    .destroy_gl_context = on_destroy_context, .make_current = on_make_current,
    .write_context_fence = on_context_fence,
};

// ---- GPU thread ----------------------------------------------------------------
static pthread_mutex_t call_lock = PTHREAD_MUTEX_INITIALIZER, slot_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t slot_cond = PTHREAD_COND_INITIALIZER;
static void (*job)(void *);
static void *job_arg;
static bool job_done, ready, init_ok;
// What the start found, for the app's Graphics settings: renderer or failure.
static char status[192];
const char *lr_virgl_host_status(void) { return status; }

static void *gpu_main(void *unused) {
    (void) unused;
    if (lr_register_zero_border_bridge())
        fprintf(stderr, "VIRGL_HOST: optional zero-border sampler bridge registered\n");
    display = eglGetPlatformDisplayEXT(EGL_PLATFORM_ANGLE_ANGLE, (void *) EGL_DEFAULT_DISPLAY,
        (const EGLint[]) {EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE, EGL_NONE});
    EGLint major = 0, minor = 0, count = 0;
    bool ok = display != EGL_NO_DISPLAY && eglInitialize(display, &major, &minor) && eglBindAPI(EGL_OPENGL_ES_API) &&
        eglChooseConfig(display, (const EGLint[]) {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE}, &config, 1, &count) && count == 1;
    if (ok) {
        const char *extensions = eglQueryString(display, EGL_EXTENSIONS);
        if (!extensions || !strstr(extensions, "EGL_KHR_surfaceless_context"))
            pbuffer = eglCreatePbufferSurface(display, config, (const EGLint[]) {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE});
        root = eglCreateContext(display, config, EGL_NO_CONTEXT, (const EGLint[]) {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE});
        ok = root != EGL_NO_CONTEXT && eglMakeCurrent(display, pbuffer, pbuffer, root);
        if (ok) {
            PFNGLGETQUERYIVEXTPROC query = (void *) eglGetProcAddress("glGetQueryivEXT");
            GLint timestamp = 0, elapsed = 0;
            const char *extensions = (const char *) glGetString(GL_EXTENSIONS);
            if (query && extensions && strstr(extensions, "GL_EXT_disjoint_timer_query")) {
                query(GL_TIMESTAMP_EXT, GL_QUERY_COUNTER_BITS_EXT, &timestamp);
                GLenum timestamp_error = glGetError();
                query(GL_TIME_ELAPSED_EXT, GL_QUERY_COUNTER_BITS_EXT, &elapsed);
                GLenum elapsed_error = glGetError();
                timer_queries_supported = timestamp_error == GL_NO_ERROR && elapsed_error == GL_NO_ERROR && timestamp > 0 && elapsed > 0;
            }
            fprintf(stderr, "VIRGL_HOST: timer queries timestamp_bits=%d elapsed_bits=%d supported=%s\n", timestamp, elapsed, timer_queries_supported ? "yes" : "no");
            int flags = VIRGL_RENDERER_USE_GLES;
            if (venus_requested()) { flags |= VIRGL_RENDERER_VENUS | VIRGL_RENDERER_RENDER_SERVER; callbacks.version = 3; }
            ok = virgl_renderer_init(&cookie, flags, &callbacks) == 0;
            if (!ok && (flags & VIRGL_RENDERER_VENUS)) {
                // Renderer without Venus (or no host Vulkan driver): keep OpenGL.
                fprintf(stderr, "VIRGL_HOST: Venus unavailable; OpenGL (virgl) only\n");
                virgl_renderer_cleanup(&cookie);
                callbacks.version = 1;
                ok = virgl_renderer_init(&cookie, VIRGL_RENDERER_USE_GLES, &callbacks) == 0;
            }
            if (ok) {
                uint32_t version = 0, size = 0;
                capsets = 1u << VIRTGPU_CAPSET_VIRGL | 1u << VIRTGPU_CAPSET_VIRGL2;
                virgl_renderer_get_cap_set(VIRTGPU_CAPSET_VENUS, &version, &size);
                if (size) capsets |= 1u << VIRTGPU_CAPSET_VENUS;   // Venus reports version 0
                fprintf(stderr, "VIRGL_HOST: capsets %#x venus=%s\n", capsets, capsets & 1u << VIRTGPU_CAPSET_VENUS ? "yes" : "no");
            }
        }
    }
    fprintf(stderr, "VIRGL_HOST: EGL %d.%d (%s) renderer=%s init=%s\n", major, minor,
        display ? eglQueryString(display, EGL_VENDOR) : "-", ok ? (const char *) "virglrenderer" : "-", ok ? "ok" : "FAILED");
    if (ok) {
        const char *renderer = (const char *) glGetString(GL_RENDERER);
        snprintf(status, sizeof status, "%s", renderer ? renderer : "ANGLE (Metal)");
    } else if (display == EGL_NO_DISPLAY) snprintf(status, sizeof status, "ANGLE could not open a Metal display");
    else if (!major) snprintf(status, sizeof status, "EGL initialisation failed (error %#x)", eglGetError());
    else if (count != 1) snprintf(status, sizeof status, "no RGBA8 GLES 3 configuration");
    else if (root == EGL_NO_CONTEXT) snprintf(status, sizeof status, "could not create a GLES 3 context (error %#x)", eglGetError());
    else snprintf(status, sizeof status, "virglrenderer did not initialise");
    pthread_mutex_lock(&slot_lock);
    init_ok = ok; ready = true;
    pthread_cond_broadcast(&slot_cond);
    while (true) {
        while (!job) pthread_cond_wait(&slot_cond, &slot_lock);
        void (*run)(void *) = job; void *arg = job_arg;
        pthread_mutex_unlock(&slot_lock);
        // Context creation and global resource operations can change actual
        // GL bindings without going through virglrenderer's guest-context
        // cache. Start every embedder operation on its host context so later
        // submissions switch to the right guest context and retain its FBOs.
        virgl_renderer_force_ctx_0();
        run(arg);
        pthread_mutex_lock(&slot_lock);
        job = NULL; job_done = true;
        pthread_cond_broadcast(&slot_cond);
    }
    return NULL;
}
// iOS must not receive GPU work from an app in the background: work submitted
// then is aborted and ANGLE's Metal context is lost, after which every later
// guest frame fails (a frozen or black desktop on return). While suspended,
// guest GPU calls wait here (the guest's X server simply pauses) and nothing
// reaches Metal. lr_virgl_host_set_suspended() drains in-flight work first.
static bool gpu_suspended;
static pthread_cond_t resume_cond = PTHREAD_COND_INITIALIZER;
static void dispatch_locked(void (*run)(void *), void *arg) {   // call_lock held
    pthread_mutex_lock(&slot_lock);
    job = run; job_arg = arg; job_done = false;
    pthread_cond_broadcast(&slot_cond);
    while (!job_done) pthread_cond_wait(&slot_cond, &slot_lock);
    pthread_mutex_unlock(&slot_lock);
}
static void on_gpu(void (*run)(void *), void *arg) {
    pthread_mutex_lock(&call_lock);
    while (gpu_suspended) pthread_cond_wait(&resume_cond, &call_lock);
    dispatch_locked(run, arg);
    pthread_mutex_unlock(&call_lock);
}
// Completion of all GPU work issued so far (virgl fence on context 0).
static int finish(void) {
    uint32_t fence = ++fence_issued;
    int error = virgl_renderer_create_fence((int) fence, 0);
    // An allocation/GL failure creates no fence and will never issue a
    // completion callback. Propagate it instead of trapping the GPU worker
    // and every waiting guest ioctl in an endless poll loop.
    if (error) {
        fprintf(stderr, "VIRGL_HOST: completion fence creation failed: %d\n", error);
        return error;
    }
    while (fence_done < fence) { virgl_renderer_poll(); if (fence_done < fence) usleep(50); }
    return 0;
}

// Command streams are pipelined: each submission issues a completion fence but
// returns once at most LR_GPU_IN_FLIGHT earlier submissions are still running,
// so the guest prepares the next frame while the GPU draws this one. Guest
// memory is never written by the GPU behind the guest's back: results reach
// guest pages only through TRANSFER_FROM_HOST, which still waits for all work
// (finish), and uploads are copied when submitted. LR_GPU_SYNC=1 restores a
// full wait after every submission (diagnostics).
#define LR_GPU_IN_FLIGHT 2
static int pipeline(void) {
    static int synchronous = -1;
    if (synchronous < 0) { const char *v = getenv("LR_GPU_SYNC"); synchronous = v && v[0] == '1'; }
    if (synchronous) return finish();
    uint32_t fence = ++fence_issued;
    int error = virgl_renderer_create_fence((int) fence, 0);
    if (error) {
        fprintf(stderr, "VIRGL_HOST: completion fence creation failed: %d\n", error);
        return error;
    }
    virgl_renderer_poll();
    while (fence_issued - fence_done > LR_GPU_IN_FLIGHT) { usleep(50); virgl_renderer_poll(); }
    return 0;
}

// ---- backend operations ------------------------------------------------------------
struct op { int result; uint32_t a, b, c, d, e; const void *data; void *out; size_t size; const struct lr_virgl_box *box; uint64_t offset; uint32_t *outp, *outq; const struct lr_virgl_resource_args *args; const char *name; };

static void do_caps(void *p) {
    struct op *o = p; uint32_t max_version = 0, max_size = 0;
    virgl_renderer_get_cap_set(o->a, &max_version, &max_size);
    // Venus's capability set has only version 0; the others start at 1.
    if (!max_size || (!max_version && o->a != VIRTGPU_CAPSET_VENUS) || o->b > max_version) { o->result = -1; return; }
    void *caps = calloc(1, max_size);
    if (!caps) { o->result = -1; return; }
    virgl_renderer_fill_caps(o->a, o->b, caps);
    lr_virgl_limit_timer_caps(o->a, caps, max_size, timer_queries_supported);
    memcpy(o->out, caps, o->size < max_size ? o->size : max_size);
    *o->outp = max_size;
    free(caps);
    o->result = 0;
}
static int get_caps(uint32_t set, uint32_t version, void *out, uint32_t size, uint32_t *written) {
    struct op o = {.a = set, .b = version, .out = out, .size = size, .outp = written}; on_gpu(do_caps, &o); return o.result;
}
static void do_context_create(void *p) {
    struct op *o = p; o->result = virgl_renderer_context_create(o->a, (uint32_t) strlen(o->name), o->name);
    if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRGL_HOST: context %u -> %d\n", o->a, o->result);
}
static int context_create(uint32_t ctx, const char *name) { struct op o = {.a = ctx, .name = name}; on_gpu(do_context_create, &o); return o.result; }
static void do_context_destroy(void *p) {
    uint32_t ctx = ((struct op *) p)->a;
    virgl_renderer_context_destroy(ctx);
    for (int i = 0; i < CONTEXT_FENCE_SLOTS; i++) if (context_fences[i].ctx == ctx) context_fences[i].ctx = 0;
}
static void context_destroy(uint32_t ctx) { struct op o = {.a = ctx}; on_gpu(do_context_destroy, &o); }
static void do_resource_create(void *p) {
    struct op *o = p; const struct lr_virgl_resource_args *a = o->args;
    if (a->handle >= backing_count) {
        uint32_t count = a->handle * 2 + 64;
        struct iovec **grown = realloc(backing, count * sizeof *grown);
        if (!grown) { o->result = -1; return; }
        memset(grown + backing_count, 0, (count - backing_count) * sizeof *grown);
        backing = grown; backing_count = count;
    }
    struct iovec *iov = malloc(sizeof *iov);
    if (!iov) { o->result = -1; return; }
    *iov = (struct iovec) {.iov_base = o->out, .iov_len = o->size};
    struct virgl_renderer_resource_create_args args = {.handle = a->handle, .target = a->target, .format = a->format,
        .bind = a->bind, .width = a->width, .height = a->height, .depth = a->depth, .array_size = a->array_size,
        .last_level = a->last_level, .nr_samples = a->nr_samples, .flags = a->flags};
    // As virtio-gpu does: create, then attach the backing (ATTACH_BACKING), which
    // is what gives the renderer's own resource its guest pages for transfers.
    o->result = virgl_renderer_resource_create(&args, NULL, 0);
    if (!o->result && virgl_renderer_resource_attach_iov((int) a->handle, iov, 1)) {
        virgl_renderer_resource_unref(a->handle);
        o->result = -1;
    }
    if (getenv("LR_VIRGL_TRACE"))
        fprintf(stderr, "VIRGL_HOST: resource %u target %u format %u bind %#x %ux%ux%u layers %u levels %u samples %u flags %#x -> %d\n",
            a->handle, a->target, a->format, a->bind, a->width, a->height, a->depth, a->array_size, a->last_level, a->nr_samples, a->flags, o->result);
    if (o->result) free(iov); else backing[a->handle] = iov;
}
static int resource_create(const struct lr_virgl_resource_args *args, void *map, size_t size) {
    struct op o = {.args = args, .out = map, .size = size}; on_gpu(do_resource_create, &o); return o.result;
}
static void do_resource_unref(void *p) {
    uint32_t handle = ((struct op *) p)->a;
    virgl_renderer_resource_unref(handle);
    if (handle < backing_count) { free(backing[handle]); backing[handle] = NULL; }
}
static void resource_unref(uint32_t handle) { struct op o = {.a = handle}; on_gpu(do_resource_unref, &o); }
static void do_attach(void *p) {
    struct op *o = p; virgl_renderer_ctx_attach_resource((int) o->a, (int) o->b);
    if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRGL_HOST: attach ctx %u resource %u\n", o->a, o->b);
}
static void context_attach(uint32_t ctx, uint32_t handle) { struct op o = {.a = ctx, .b = handle}; on_gpu(do_attach, &o); }
static void do_submit(void *p) {
    struct op *o = p;
    o->result = virgl_renderer_submit_cmd((void *) o->data, (int) o->a, (int) o->b);
    int completion_error = pipeline();
    if (!o->result) o->result = completion_error;
    if (getenv("LR_VIRGL_TRACE")) {
        static unsigned submits;
        fprintf(stderr, "VIRGL_HOST: submit %u ctx %u dwords %u -> %d;", ++submits, o->a, o->b, o->result);
        for (uint32_t h = 1; h < backing_count && h < 16; h++) if (backing[h]) {
            const uint8_t *p = backing[h]->iov_base; uint64_t sum = 0; size_t n = backing[h]->iov_len < 65536 ? backing[h]->iov_len : 65536;
            for (size_t i = 0; i < n; i++) sum += p[i];
            fprintf(stderr, " r%u=%llx", h, (unsigned long long) sum);
        }
        fputc('\n', stderr);
    }
}
static int submit(uint32_t ctx, const void *commands, uint32_t dwords) {
    struct op o = {.a = ctx, .b = dwords, .data = commands}; on_gpu(do_submit, &o); return o.result;
}
static void do_transfer(void *p) {
    struct op *o = p;
    struct virgl_box box = {o->box->x, o->box->y, o->box->z, o->box->w, o->box->h, o->box->d};
    if (o->c) o->result = virgl_renderer_transfer_write_iov(o->b, o->a, (int) o->d, o->e, (uint32_t) o->size, &box, o->offset, NULL, 0);
    else if (!(o->result = finish()))
        o->result = virgl_renderer_transfer_read_iov(o->b, o->a, o->d, o->e, (uint32_t) o->size, &box, o->offset, NULL, 0);
    if (getenv("LR_VIRGL_TRACE"))
        fprintf(stderr, "VIRGL_HOST: transfer %s ctx %u res %u level %u stride %u layer %zu box %u,%u,%u %ux%ux%u offset %llu -> %d\n",
            o->c ? "to-host" : "from-host", o->a, o->b, o->d, o->e, o->size, box.x, box.y, box.z, box.w, box.h, box.d, (unsigned long long) o->offset, o->result);
}
static int transfer(uint32_t ctx, uint32_t handle, int to_host, uint32_t level, uint32_t stride, uint32_t layer_stride,
                    const struct lr_virgl_box *box, uint64_t offset) {
    struct op o = {.a = ctx, .b = handle, .c = (uint32_t) to_host, .d = level, .e = stride, .size = layer_stride, .box = box, .offset = offset};
    on_gpu(do_transfer, &o); return o.result;
}
static void do_texture(void *p) {
    struct op *o = p; struct virgl_renderer_resource_info info;
    if (virgl_renderer_resource_get_info((int) o->a, &info)) { o->result = 0; return; }
    *o->outp = info.width; *o->outq = info.height; o->result = (int) info.tex_id;
}
static uint32_t resource_texture(uint32_t handle, uint32_t *width, uint32_t *height) {
    struct op o = {.a = handle, .outp = width, .outq = height}; on_gpu(do_texture, &o); return (uint32_t) o.result;
}

static void do_context_capset(void *p) {
    struct op *o = p;
    o->result = virgl_renderer_context_create_with_flags(o->a, o->b, (uint32_t) strlen(o->name), o->name);
    if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRGL_HOST: context %u capset %u -> %d\n", o->a, o->b, o->result);
}
static int context_create_capset(uint32_t ctx, uint32_t capset, const char *name) {
    if (!(capsets & 1u << capset)) return -1;
    struct op o = {.a = ctx, .b = capset, .name = name}; on_gpu(do_context_capset, &o); return o.result;
}
struct blob_op { int result; uint32_t ctx, handle, blob_mem, blob_flags, dwords; uint64_t blob_id, size; const void *commands; int fd; };
static void do_blob(void *p) {
    struct blob_op *o = p;
    o->fd = -1;
    if (o->dwords && (o->result = virgl_renderer_submit_cmd((void *) o->commands, (int) o->ctx, (int) o->dwords))) return;
    struct virgl_renderer_resource_create_blob_args args = {.res_handle = o->handle, .ctx_id = o->ctx,
        .blob_mem = o->blob_mem, .blob_flags = o->blob_flags, .blob_id = o->blob_id, .size = o->size};
    if ((o->result = virgl_renderer_resource_create_blob(&args))) {
        if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRGL_HOST: blob %u id %llu create failed %d\n", o->handle, (unsigned long long) o->blob_id, o->result);
        return;
    }
    if (o->blob_flags & VIRGL_RENDERER_BLOB_FLAG_USE_MAPPABLE) {
        uint32_t type = 0; int fd = -1;
        // Only host shared memory can back the guest mapping (macOS Venus
        // allocates host-visible Vulkan memory as shm wrapped in an MTLBuffer).
        int exported = virgl_renderer_resource_export_blob(o->handle, &type, &fd);
        if (exported || type != VIRGL_RENDERER_BLOB_FD_TYPE_SHM) {
            if (getenv("LR_VIRGL_TRACE")) fprintf(stderr, "VIRGL_HOST: blob %u export %d type %u (shared memory needed)\n", o->handle, exported, type);
            if (fd >= 0) close(fd);
            virgl_renderer_resource_unref(o->handle);
            o->result = -1;
            return;
        }
        o->fd = fd;
    }
    if (getenv("LR_VIRGL_TRACE"))
        fprintf(stderr, "VIRGL_HOST: blob %u ctx %u mem %u flags %#x id %llu size %llu fd %d -> %d\n", o->handle, o->ctx,
            o->blob_mem, o->blob_flags, (unsigned long long) o->blob_id, (unsigned long long) o->size, o->fd, o->result);
}
static int resource_create_blob(uint32_t ctx, uint32_t handle, uint32_t blob_mem, uint32_t blob_flags,
                                uint64_t blob_id, uint64_t size, const void *commands, uint32_t dwords, int *fd) {
    struct blob_op o = {.ctx = ctx, .handle = handle, .blob_mem = blob_mem, .blob_flags = blob_flags,
        .blob_id = blob_id, .size = size, .commands = commands, .dwords = dwords};
    on_gpu(do_blob, &o);
    *fd = o.fd;
    return o.result;
}

// Venus context fence: issued after everything already submitted on the ring,
// then awaited without holding the GPU thread (other guest threads keep
// submitting). 0 once the host finished that work.
static void do_context_fence(void *p) {
    struct op *o = p; int slot = -1, free_slot = -1;
    for (int i = 0; i < CONTEXT_FENCE_SLOTS; i++) {
        if (context_fences[i].ctx == o->a && context_fences[i].ring == o->b) { slot = i; break; }
        if (!context_fences[i].ctx && free_slot < 0) free_slot = i;
    }
    if (slot < 0 && free_slot < 0) { o->result = -1; return; }
    if (slot < 0) { slot = free_slot; context_fences[slot].ring = o->b; context_fences[slot].done = 0; context_fences[slot].ctx = o->a; }
    o->offset = ++context_fence_issued; o->c = (uint32_t) slot;
    o->result = virgl_renderer_context_create_fence(o->a, 0, o->b, o->offset);
    virgl_renderer_poll();
}
static void do_poll(void *p) { (void) p; virgl_renderer_poll(); }
static int context_fence_wait(uint32_t ctx, uint32_t ring) {
    struct op o = {.a = ctx, .b = ring}; on_gpu(do_context_fence, &o);
    if (o.result) { fprintf(stderr, "VIRGL_HOST: context fence creation failed: ctx %u ring %u -> %d\n", ctx, ring, o.result); return o.result; }
    for (unsigned spins = 0; context_fences[o.c].done < o.offset; spins++) {
        if (spins > 600000) {   // ~30 s: report a hung ring instead of blocking the guest forever
            fprintf(stderr, "VIRGL_HOST: context fence %llu on ctx %u ring %u timed out\n", (unsigned long long) o.offset, ctx, ring);
            return -1;
        }
        usleep(50); on_gpu(do_poll, NULL);
    }
    return 0;
}

static struct lr_virgl_backend backend = {
    .get_caps = get_caps, .context_create = context_create, .context_destroy = context_destroy,
    .resource_create = resource_create, .resource_unref = resource_unref, .context_attach = context_attach,
    .submit = submit, .transfer = transfer, .resource_texture = resource_texture,
};

// Starts the GPU thread; returns the backend once ANGLE and virglrenderer are up, NULL otherwise.
static void do_drain(void *p) { (void) p; finish(); glFinish(); }
static bool host_started;
// Suspend before the app enters the background (waits until the GPU has
// finished everything already submitted); resume when it returns.
static void lr_virgl_host_set_suspended(bool suspended) {
    if (!host_started) return;
    pthread_mutex_lock(&call_lock);
    if (suspended && !gpu_suspended) {
        dispatch_locked(do_drain, NULL);
        gpu_suspended = true;
    } else if (!suspended && gpu_suspended) {
        gpu_suspended = false;
        pthread_cond_broadcast(&resume_cond);
    }
    pthread_mutex_unlock(&call_lock);
}

const struct lr_virgl_backend *lr_virgl_host_start(void) {
    pthread_t thread;
    if (pthread_create(&thread, NULL, gpu_main, NULL)) return NULL;
    pthread_detach(thread);
    pthread_mutex_lock(&slot_lock);
    while (!ready) pthread_cond_wait(&slot_cond, &slot_lock);
    bool ok = init_ok;
    pthread_mutex_unlock(&slot_lock);
    host_started = ok;
    if (ok && (capsets & 1u << VIRTGPU_CAPSET_VENUS)) {
        backend.capsets = capsets;
        backend.context_create_capset = context_create_capset;
        backend.resource_create_blob = resource_create_blob;
        backend.context_fence_wait = context_fence_wait;
    }
    return ok ? &backend : NULL;
}
