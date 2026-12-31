#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sqlite3.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>

#include "debug.h"
#include "kernel/errno.h"
#include "kernel/task.h"
#include "kernel/filecaps.h"
#include "fs/fd.h"
#include "fs/dev.h"
#include "fs/inode.h"
#include "fs/real.h"
#include "platform/platform.h"
#define ISH_INTERNAL
#include "fs/fake.h"

// TODO document database

/* ===== Bind Mount Support =====
 * Allows redirecting fakefs paths to external host directories via symlinks.
 * Files under bind-mounted paths get auto-created meta.db entries on access.
 * This avoids the need to copy files into the fakefs data/ directory. */

#define FAKEFS_MAX_BIND_MOUNTS 32

/* Compute a relative symlink target from link_dir to abs_target.
 * link_dir is the absolute path of the directory containing the symlink.
 * abs_target is the absolute path the symlink should point to.
 * Result is written to out (must be PATH_MAX). Returns 0 on success. */
static int compute_relative_path(const char *link_dir, const char *abs_target,
                                  char *out, size_t out_size) {
    /* Find common prefix (up to the last shared '/') */
    size_t common = 0;
    size_t last_slash = 0;
    for (size_t i = 0; link_dir[i] && abs_target[i]; i++) {
        if (link_dir[i] != abs_target[i])
            break;
        common = i + 1;
        if (link_dir[i] == '/')
            last_slash = common;
    }
    /* If both ended at common, check for trailing slash boundary */
    if (link_dir[common] == '\0' && abs_target[common] == '/') {
        last_slash = common;
    } else if (abs_target[common] == '\0' && link_dir[common] == '/') {
        last_slash = common;
    } else {
        common = last_slash;
    }

    /* Count remaining '/' in link_dir after common prefix => number of "../" */
    int ups = 0;
    for (const char *p = link_dir + common; *p; p++) {
        if (*p == '/')
            ups++;
    }
    /* If link_dir doesn't end with '/', the last component is the dir name */
    size_t ld_len = strlen(link_dir);
    if (ld_len > 0 && link_dir[ld_len - 1] != '/')
        ups++;

    out[0] = '\0';
    for (int i = 0; i < ups; i++) {
        if (i == 0)
            strlcpy(out, "..", out_size);
        else
            strlcat(out, "/..", out_size);
    }

    /* Append the remainder of abs_target after common prefix */
    const char *suffix = abs_target + common;
    if (*suffix == '/') suffix++; /* skip leading slash */
    if (*suffix) {
        if (ups > 0) strlcat(out, "/", out_size);
        strlcat(out, suffix, out_size);
    }

    if (out[0] == '\0') {
        strlcpy(out, ".", out_size);
    }

    return 0;
}

struct fakefs_bind_mount {
    char path[PATH_MAX];      /* Linux path prefix, e.g. "/var/minis/offloads" */
    char host_path[PATH_MAX]; /* Resolved host path the symlink points to */
    int  path_len;
    int  host_path_len;
    bool active;
    bool read_only;           /* Reject write syscalls with EROFS at fakefs layer. */
    /* Owner for host files that have no guest metadata yet (like vfat's
     * uid=/gid= mount options). Without it they are root-owned. */
    bool has_owner;
    uint32_t owner_uid, owner_gid;
};

static struct fakefs_bind_mount g_bind_mounts[FAKEFS_MAX_BIND_MOUNTS];
struct mount *g_fakefs_mount = NULL;

/* Translate a resolved host path back to a Linux path for bind mounts.
 * e.g. "/Users/.../MinisChat/minis/<sid>/attachments/file.mp4"
 *   -> "/var/minis/attachments/file.mp4"
 * Returns true and writes to out_path if a match was found. */
bool fakefs_bind_mount_resolve_path(const char *resolved, char *out_path, size_t out_size) {
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active)
            continue;
        int hlen = g_bind_mounts[i].host_path_len;
        /* Try matching as-is first */
        if (strncmp(resolved, g_bind_mounts[i].host_path, hlen) == 0 &&
            (resolved[hlen] == '/' || resolved[hlen] == '\0')) {
            snprintf(out_path, out_size, "%s%s",
                     g_bind_mounts[i].path, resolved + hlen);
            return true;
        }
        /* F_GETPATH resolves /var -> /private/var on iOS.
         * If host_path starts with /var/ but resolved starts with /private/var/,
         * try matching with the /private prefix stripped from resolved. */
        if (strncmp(g_bind_mounts[i].host_path, "/var/", 5) == 0 &&
            strncmp(resolved, "/private/var/", 13) == 0) {
            const char *resolved_no_private = resolved + 8; /* skip "/private" */
            if (strncmp(resolved_no_private, g_bind_mounts[i].host_path, hlen) == 0 &&
                (resolved_no_private[hlen] == '/' || resolved_no_private[hlen] == '\0')) {
                snprintf(out_path, out_size, "%s%s",
                         g_bind_mounts[i].path, resolved_no_private + hlen);
                return true;
            }
        }
    }
    return false;
}

/* Translate a Linux path to a host absolute path if under a bind mount.
 * E.g. "/var/minis/skills/foo" -> "/var/mobile/.../Library/MinisChat/skills/foo"
 * Handles both "/var/minis/..." (with leading /) and "var/minis/..." (without).
 * Returns true and writes to out_path if the path is under a bind mount. */
/* Public wrapper for native offload handlers. See fake.h. */
bool fakefs_bind_mount_translate_path(const char *path, char *out_path, size_t out_size);

static bool bind_mount_translate_path(const char *path, char *out_path, size_t out_size) {
    /* Normalize: if path lacks leading /, prepend it for comparison.
     * Bind mount table always stores paths with leading /. */
    char normalized[MAX_PATH];
    const char *cmp_path = path;
    if (path[0] != '/') {
        snprintf(normalized, sizeof(normalized), "/%s", path);
        cmp_path = normalized;
    }
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active)
            continue;
        int len = g_bind_mounts[i].path_len;
        if (strncmp(g_bind_mounts[i].path, cmp_path, len) == 0 &&
            (cmp_path[len] == '/' || cmp_path[len] == '\0')) {
            snprintf(out_path, out_size, "%s%s",
                     g_bind_mounts[i].host_path, cmp_path + len);
            return true;
        }
    }
    return false;
}

/* Check if a path is at or under a bind mount prefix.
 * Handles both "/var/minis/..." and "var/minis/..." (without leading /). */
static struct fakefs_bind_mount *bind_mount_for_path(const char *path) {
    char normalized[MAX_PATH];
    const char *cmp_path = path;
    if (path[0] != '/') {
        snprintf(normalized, sizeof(normalized), "/%s", path);
        cmp_path = normalized;
    }
    struct fakefs_bind_mount *best = NULL;
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active)
            continue;
        int len = g_bind_mounts[i].path_len;
        if (strncmp(g_bind_mounts[i].path, cmp_path, len) == 0 &&
            (cmp_path[len] == '/' || cmp_path[len] == '\0') &&
            (best == NULL || len > best->path_len))
            best = &g_bind_mounts[i];
    }
    return best;
}
static bool is_under_bind_mount(const char *path) {
    char normalized[MAX_PATH];
    const char *cmp_path = path;
    if (path[0] != '/') {
        snprintf(normalized, sizeof(normalized), "/%s", path);
        cmp_path = normalized;
    }
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active)
            continue;
        int len = g_bind_mounts[i].path_len;
        if (strncmp(g_bind_mounts[i].path, cmp_path, len) == 0 &&
            (cmp_path[len] == '/' || cmp_path[len] == '\0'))
            return true;
    }
    return false;
}

/* Return true if `path` is at or under a bind mount that was registered
 * with read_only=true. Used by the fakefs write entry points to reject
 * modifications with EROFS. Root bypasses the DAC access_check path, so
 * relying on the meta.db 0555 mode bits alone is insufficient — we enforce
 * it here instead. */
static bool is_under_readonly_bind_mount(const char *path) {
    char normalized[MAX_PATH];
    const char *cmp_path = path;
    if (path[0] != '/') {
        snprintf(normalized, sizeof(normalized), "/%s", path);
        cmp_path = normalized;
    }
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active || !g_bind_mounts[i].read_only)
            continue;
        int len = g_bind_mounts[i].path_len;
        if (strncmp(g_bind_mounts[i].path, cmp_path, len) == 0 &&
            (cmp_path[len] == '/' || cmp_path[len] == '\0'))
            return true;
    }
    return false;
}

/* Auto-create a meta.db entry for a path under a bind mount.
 * Probes the host filesystem to determine if it's a file or directory. */
static inode_t bind_mount_ensure_inode(struct fakefs_db *fs, struct mount *mount,
                                       const char *path) {
    db_begin_read(fs);
    inode_t ino = path_get_inode(fs, path);
    db_commit(fs);
    if (ino != 0)
        return ino;

    /* Check if it exists on host — use direct path for bind mounts */
    struct stat host_stat;
    char host_abs[PATH_MAX];
    if (bind_mount_translate_path(path, host_abs, sizeof(host_abs))) {
        if (stat(host_abs, &host_stat) < 0)
            return 0;
    } else if (fstatat(mount->root_fd, fix_path(path), &host_stat, AT_SYMLINK_NOFOLLOW) < 0) {
        if (fstatat(mount->root_fd, fix_path(path), &host_stat, 0) < 0)
            return 0;
    }

    uint32_t mode;
    if (S_ISDIR(host_stat.st_mode))
        mode = S_IFDIR | 0755;
    else if (S_ISLNK(host_stat.st_mode))
        mode = S_IFLNK | 0777;
    else
        // Preserve executable imports (ELF binaries and scripts). Keep the
        // existing root-owned import policy; do not copy host set-ID bits or
        // overwrite any previously established guest ownership/permissions.
        mode = S_IFREG | 0644 | (host_stat.st_mode & 0111);

    struct ish_stat ishstat = {.mode = mode, .uid = 0, .gid = 0, .rdev = 0};
    struct fakefs_bind_mount *bind = bind_mount_for_path(path);
    if (bind != NULL && bind->has_owner) {
        ishstat.uid = bind->owner_uid;
        ishstat.gid = bind->owner_gid;
    }
    db_begin_write(fs);
    ino = path_create(fs, path, &ishstat);
    db_commit(fs);
    return ino;
}

// this exists only to override readdir to fix the returned inode numbers
static struct fd_ops fakefs_fdops;

static bool fakefs_caps_allowed(struct fd *fd) {
    // Host-shared imports can change outside the guest write hooks. Never
    // attach executable privilege metadata to those externally writable files.
    return fd->file_caps_storage;
}
static ssize_t fakefs_get_file_caps(struct fd *fd, void *value, size_t size) {
    return fakefs_caps_allowed(fd) ? file_caps_host_get(fd->real_fd, value, size) : _EOPNOTSUPP;
}
static int fakefs_set_file_caps(struct fd *fd, const void *value, size_t size, int flags) {
    return fakefs_caps_allowed(fd) ? file_caps_host_set(fd->real_fd, value, size, flags) : _EOPNOTSUPP;
}
static int fakefs_remove_file_caps(struct fd *fd) {
    return fakefs_caps_allowed(fd) ? file_caps_host_remove(fd->real_fd) : _EOPNOTSUPP;
}

static int fakefs_strip_caps_path(struct mount *mount, const char *path) {
    if (is_under_bind_mount(path)) return 0;
    int fd = openat(mount->root_fd, fix_path(path), O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) return errno_map();
    int err = file_caps_host_remove(fd); close(fd);
    return err == _ENODATA || err == _EOPNOTSUPP ? 0 : err;
}

// The app can be killed between creating a host file and committing its record.
// The guest then cannot see the file, but its name stays taken: creating it
// fails and its directory cannot be removed.
//
// Whether the host has an entry with exactly this name. APFS treats names that
// differ only in Unicode normalization (or case, on most Macs) as equal, so
// EEXIST can also mean a different guest file, which must not be touched.
static bool host_has_exact_name(struct mount *mount, const char *path) {
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    char parent[MAX_PATH];
    snprintf(parent, sizeof(parent), "%.*s", slash ? (int) (slash - path) : 0, path);
    int dir_fd = openat(mount->root_fd, fix_path(parent), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *dir = dir_fd < 0 ? NULL : fdopendir(dir_fd);
    if (dir == NULL) {
        if (dir_fd >= 0) close(dir_fd);
        return false;
    }
    bool found = false;
    struct dirent *entry;
    while (!found && (entry = readdir(dir)) != NULL)
        found = strcmp(entry->d_name, name) == 0;
    closedir(dir);
    return found;
}

static bool remove_host_entry(struct mount *mount, const char *path) {
    return unlinkat(mount->root_fd, fix_path(path), 0) == 0 ||
        unlinkat(mount->root_fd, fix_path(path), AT_REMOVEDIR) == 0;
}

// Remove a host file without a record, so that the guest can use its name.
// Call in a write transaction: creators hold it from the host create to the
// commit, so an entry without a record is not one that is being created.
static bool remove_unrecorded(struct mount *mount, const char *path) {
    if (is_under_bind_mount(path) || path_get_inode(&mount->fakefs, path) != 0)
        return false;
    return host_has_exact_name(mount, path) && remove_host_entry(mount, path);
}

// The same for everything in a directory that is empty for the guest.
static bool remove_unrecorded_children(struct mount *mount, const char *path) {
    if (is_under_bind_mount(path))
        return false;
    int dir_fd = openat(mount->root_fd, fix_path(path), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *dir = dir_fd < 0 ? NULL : fdopendir(dir_fd);
    if (dir == NULL) {
        if (dir_fd >= 0) close(dir_fd);
        return false;
    }
    bool removable = true;
    // First make sure that no entry has a record, then remove them.
    for (int pass = 0; pass < 2 && removable; pass++) {
        struct dirent *entry;
        rewinddir(dir);
        while (removable && (entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                continue;
            char child[MAX_PATH];
            int length = snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
            if (length < 0 || (size_t) length >= sizeof(child))
                removable = false;
            else if (pass == 0)
                removable = path_get_inode(&mount->fakefs, child) == 0 && !is_under_bind_mount(child);
            else
                removable = remove_host_entry(mount, child);
        }
    }
    closedir(dir);
    return removable;
}

static struct fd *fakefs_open(struct mount *mount, const char *path, int flags, int mode) {
    struct fakefs_db *fs = &mount->fakefs;

    /* Reject any write-intent open under a read-only bind mount.
     * iSH processes run as root and bypass the meta.db mode DAC check,
     * so the 0555 bits on the mount dir don't actually block anything. */
    if ((flags & (O_WRONLY_ | O_RDWR_ | O_CREAT_ | O_TRUNC_ | O_APPEND_)) &&
        is_under_readonly_bind_mount(path)) {
        return ERR_PTR(_EROFS);
    }

    /* For bind-mounted paths, open directly via host absolute path
     * instead of relying on symlink traversal (which iOS sandbox may block). */
    char host_abs[PATH_MAX];
    struct fd *fd;
    bool writing = false;
    if (bind_mount_translate_path(path, host_abs, sizeof(host_abs))) {
        int real_flags = 0;
        if (flags & O_RDONLY_) real_flags |= O_RDONLY;
        if (flags & O_WRONLY_) real_flags |= O_WRONLY;
        if (flags & O_RDWR_) real_flags |= O_RDWR;
        if (flags & O_CREAT_) real_flags |= O_CREAT;
        if (flags & O_EXCL_) real_flags |= O_EXCL;
        // Truncate in generic_openat after guest DAC and file-cap invalidation.
        if (flags & O_APPEND_) real_flags |= O_APPEND;
        if (flags & O_NONBLOCK_) real_flags |= O_NONBLOCK;
        if (flags & O_NOFOLLOW_) real_flags |= O_NOFOLLOW;
        // Reserve the descriptor before a create/truncate can have effects.
        fd = fd_create(&realfs_fdops);
        if (fd == NULL)
            return ERR_PTR(_ENOMEM);
        int fd_no = open(host_abs, real_flags, 0666);
        if (fd_no < 0) {
            int err = errno_map();
            fd_discard_unopened(fd);
            return ERR_PTR(err);
        }
        fd->real_fd = fd_no;
        fd->dir = NULL;
    } else {
        // Create the host file and its record in one transaction. Not without
        // O_EXCL: opening an existing FIFO can block.
        writing = (flags & O_CREAT_) && (flags & O_EXCL_);
        if (writing)
            db_begin_write(fs);
        fd = realfs.open(mount, path, flags, 0666);
        if (writing && PTR_ERR(fd) == _EEXIST && remove_unrecorded(mount, path))
            fd = realfs.open(mount, path, flags, 0666);
        if (IS_ERR(fd)) {
            if (writing)
                db_rollback(fs);
            return fd;
        }
    }
    // Plain opens only read metadata; avoid acquiring SQLite's writer lock.
    if (flags & O_CREAT_) {
        if (!writing)
            db_begin_write(fs);
    } else {
        db_begin_read(fs);
    }
    fd->fake_inode = path_get_inode(fs, path);
    if (flags & O_CREAT_) {
        struct ish_stat ishstat;
        ishstat.mode = mode | S_IFREG;
        ishstat.uid = current->euid;
        ishstat.gid = current->egid;
        ishstat.rdev = 0;
        if (fd->fake_inode == 0) {
            path_create(fs, path, &ishstat);
            fd->fake_inode = path_get_inode(fs, path);
        }
    }
    db_commit(fs);
    if (fd->fake_inode == 0) {
        /* Auto-create for bind-mounted paths */
        if (is_under_bind_mount(path)) {
            fd->fake_inode = bind_mount_ensure_inode(fs, mount, path);
        }
        if (fd->fake_inode == 0) {
            fd_close(fd);
            return ERR_PTR(_ENOENT);
        }
    }
    // Retain the inode before generic_openat's fstat, keeping its expensive
    // metadata read outside the global inode lock (OpenMinis a1e8b1e2).
    fd->inode = inode_get(mount, fd->fake_inode);
    if (fd->inode == NULL) {
        fd_close(fd);
        return ERR_PTR(_ENOMEM);
    }
    fd->ops = &fakefs_fdops;
    fd->file_caps_storage = !is_under_bind_mount(path);
    return fd;
}

// WARNING: giant hack, just for file providerws
struct fd *fakefs_open_inode(struct mount *mount, ino_t inode) {
    struct fakefs_db *fs = &mount->fakefs;
    db_begin_read(fs);
    sqlite3_stmt *stmt = fs->stmt.path_from_inode;
    sqlite3_bind_int64(stmt, 1, inode);
step:
    if (!db_exec(fs, stmt)) {
        db_reset(fs, stmt);
        db_rollback(fs);
        return ERR_PTR(_ENOENT);
    }
    const char *path = (const char *) sqlite3_column_text(stmt, 0);
    struct fd *fd = realfs.open(mount, path, O_RDWR_, 0);
    if (PTR_ERR(fd) == _EISDIR)
        fd = realfs.open(mount, path, O_RDONLY_, 0);
    if (PTR_ERR(fd) == _ENOENT)
        goto step;
    if (IS_ERR(fd)) { db_reset(fs, stmt); db_commit(fs); return fd; }
    fd->file_caps_storage = !is_under_bind_mount(path);
    db_reset(fs, stmt);
    db_commit(fs);
    fd->fake_inode = inode;
    fd->ops = &fakefs_fdops;
    return fd;
}

static int fakefs_link(struct mount *mount, const char *src, const char *dst) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(dst))
        return _EROFS;
    db_begin_write(fs);
    int err = realfs.link(mount, src, dst);
    if (err == _EEXIST && remove_unrecorded(mount, dst))
        err = realfs.link(mount, src, dst);
    if (err < 0) {
        db_rollback(fs);
        return err;
    }
    path_link(fs, src, dst);
    db_commit(fs);
    return 0;
}

static int fakefs_unlink(struct mount *mount, const char *path) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(path))
        return _EROFS;
    /* Auto-create entry if under bind mount so path_unlink won't die */
    if (is_under_bind_mount(path))
        bind_mount_ensure_inode(fs, mount, path);
    db_begin_write(fs);
    int err = realfs.unlink(mount, path);
    if (err < 0) {
        db_rollback(fs);
        return err;
    }
    ino_t ino = path_unlink(fs, path);
    db_commit(fs);
    inode_check_orphaned(mount, ino);
    return 0;
}

static int fakefs_rmdir(struct mount *mount, const char *path) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(path))
        return _EROFS;
    /* Auto-create entry if under bind mount so path_unlink won't die */
    if (is_under_bind_mount(path))
        bind_mount_ensure_inode(fs, mount, path);
    db_begin_write(fs);
    int err = realfs.rmdir(mount, path);
    if (err == _ENOTEMPTY && remove_unrecorded_children(mount, path))
        err = realfs.rmdir(mount, path);
    if (err < 0) {
        db_rollback(fs);
        return err;
    }
    ino_t ino = path_unlink(fs, path);
    db_commit(fs);
    inode_check_orphaned(mount, ino);
    return 0;
}

static int fakefs_rename(struct mount *mount, const char *src, const char *dst) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(src) || is_under_readonly_bind_mount(dst))
        return _EROFS;
    db_begin_write(fs);
    ino_t replaced = path_get_inode(fs, dst);
    path_rename(fs, src, dst);
    int err = realfs.rename(mount, src, dst);
    if (err < 0) {
        db_rollback(fs);
        return err;
    }
    db_commit(fs);
    if (replaced != 0)
        inode_check_orphaned(mount, replaced);
    return 0;
}

static int fakefs_symlink(struct mount *mount, const char *target, const char *link) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(link))
        return _EROFS;
    db_begin_write(fs);
    // create a file containing the target
    int fd = openat(mount->root_fd, fix_path(link), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0 && errno == EEXIST && remove_unrecorded(mount, link))
        fd = openat(mount->root_fd, fix_path(link), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        db_rollback(fs);
        return errno_map();
    }
    ssize_t res = write(fd, target, strlen(target));
    close(fd);
    if (res < 0) {
        int saved_errno = errno;
        unlinkat(mount->root_fd, fix_path(link), 0);
        db_rollback(fs);
        errno = saved_errno;
        return errno_map();
    }

    // customize the stat info so it looks like a link
    struct ish_stat ishstat;
    ishstat.mode = S_IFLNK | 0777; // symlinks always have full permissions
    ishstat.uid = current->euid;
    ishstat.gid = current->egid;
    ishstat.rdev = 0;
    path_create(fs, link, &ishstat);
    db_commit(fs);
    return 0;
}

static int fakefs_mknod(struct mount *mount, const char *path, mode_t_ mode, dev_t_ dev) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(path))
        return _EROFS;
    mode_t_ real_mode = 0666;
    if (S_ISBLK(mode) || S_ISCHR(mode) || S_ISSOCK(mode))
        real_mode |= S_IFREG;
    else
        real_mode |= mode & S_IFMT;
    db_begin_write(fs);
    int err = realfs.mknod(mount, path, real_mode, 0);
    if (err == _EEXIST && remove_unrecorded(mount, path))
        err = realfs.mknod(mount, path, real_mode, 0);
    if (err < 0 && err != _EEXIST) {
        db_rollback(fs);
        return err;
    }
    struct ish_stat stat;
    stat.mode = mode;
    stat.uid = current->euid;
    stat.gid = current->egid;
    stat.rdev = 0;
    if (S_ISBLK(mode) || S_ISCHR(mode))
        stat.rdev = dev;
    ino_t inode = path_get_inode(fs, path);
    if (inode == 0) {
        path_create(fs, path, &stat);
    } else {
        inode_write_stat(fs, inode, &stat);
    }
    db_commit(fs);
    return 0;
}

static int fakefs_stat(struct mount *mount, const char *path, struct statbuf *fake_stat) {
    struct fakefs_db *fs = &mount->fakefs;
    db_begin_read(fs);
    struct ish_stat ishstat;
    ino_t inode;
    if (!path_read_stat(fs, path, &ishstat, &inode)) {
        db_rollback(fs);
        /* Auto-create for bind-mounted paths */
        if (is_under_bind_mount(path)) {
            inode = bind_mount_ensure_inode(fs, mount, path);
            if (inode != 0) {
                db_begin_read(fs);
                path_read_stat(fs, path, &ishstat, &inode);
                db_commit(fs);
                int err = realfs.stat(mount, path, fake_stat);
                if (err < 0)
                    return err;
                fake_stat->inode = inode;
                fake_stat->mode = ishstat.mode;
                fake_stat->uid = ishstat.uid;
                fake_stat->gid = ishstat.gid;
                fake_stat->rdev = ishstat.rdev;
                return 0;
            }
        }
        return _ENOENT;
    }
    int err;
    char host_stat_path[PATH_MAX];
    if (bind_mount_translate_path(path, host_stat_path, sizeof(host_stat_path))) {
        /* For bind-mounted paths, stat the host path directly to avoid
         * AT_SYMLINK_NOFOLLOW returning symlink stats instead of dir stats. */
        struct stat real_stat;
        if (stat(host_stat_path, &real_stat) < 0) {
            db_commit(fs);
            return errno_map();
        }
        /* Match fstat's host identity and block metadata (OpenMinis 359a268d).
         * Guest ownership/mode/inode are overlaid from fakefs below. */
        memset(fake_stat, 0, sizeof(*fake_stat));
        fake_stat->dev = dev_fake_from_real(real_stat.st_dev);
        fake_stat->blksize = real_stat.st_blksize;
        fake_stat->blocks = real_stat.st_blocks;
        fake_stat->size = real_stat.st_size;
        fake_stat->nlink = real_stat.st_nlink;
        fake_stat->atime = platform_stat_atime_sec(&real_stat);
        fake_stat->mtime = platform_stat_mtime_sec(&real_stat);
        fake_stat->ctime = platform_stat_ctime_sec(&real_stat);
        err = 0;
    } else {
        err = realfs.stat(mount, path, fake_stat);
    }
    db_commit(fs);
    if (err < 0)
        return err;
    fake_stat->inode = inode;
    fake_stat->mode = ishstat.mode;
    fake_stat->uid = ishstat.uid;
    fake_stat->gid = ishstat.gid;
    fake_stat->rdev = ishstat.rdev;
    return 0;
}

static int fakefs_fstat(struct fd *fd, struct statbuf *fake_stat) {
    struct fakefs_db *fs = &fd->mount->fakefs;
    int err = realfs.fstat(fd, fake_stat);
    if (err < 0)
        return err;
    db_begin_read(fs);
    struct ish_stat ishstat;
    if (!inode_read_stat_if_exist(fs, fd->fake_inode, &ishstat)) {
        db_rollback(fs);
        return _ENOENT;
    }
    db_commit(fs);
    fake_stat->inode = fd->fake_inode;
    fake_stat->mode = ishstat.mode;
    fake_stat->uid = ishstat.uid;
    fake_stat->gid = ishstat.gid;
    fake_stat->rdev = ishstat.rdev;
    return 0;
}

static void fake_stat_setattr(struct ish_stat *ishstat, struct attr attr) {
    switch (attr.type) {
        case attr_uid:
            ishstat->uid = attr.uid;
            break;
        case attr_gid:
            ishstat->gid = attr.gid;
            break;
        case attr_mode:
            ishstat->mode = (ishstat->mode & S_IFMT) | (attr.mode & ~S_IFMT);
            break;
        case attr_size:
            die("attr_size should be handled by realfs");
    }
}

static int fakefs_setattr(struct mount *mount, const char *path, struct attr attr) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(path))
        return _EROFS;
    if (attr.type == attr_size)
        return realfs.setattr(mount, path, attr);
    if (attr.type == attr_uid || attr.type == attr_gid) {
        int err = fakefs_strip_caps_path(mount, path); if (err) return err;
    }
    db_begin_read(fs);
    struct ish_stat ishstat;
    ino_t inode;
    if (!path_read_stat(fs, path, &ishstat, &inode)) {
        db_rollback(fs);
        /* Auto-create for bind-mounted paths */
        if (is_under_bind_mount(path)) {
            inode = bind_mount_ensure_inode(fs, mount, path);
            if (inode != 0) {
                db_begin_read(fs);
                path_read_stat(fs, path, &ishstat, &inode);
                fake_stat_setattr(&ishstat, attr);
                inode_write_stat(fs, inode, &ishstat);
                db_commit(fs);
                return 0;
            }
        }
        return _ENOENT;
    }
    fake_stat_setattr(&ishstat, attr);
    inode_write_stat(fs, inode, &ishstat);
    db_commit(fs);
    return 0;
}

static int fakefs_fsetattr(struct fd *fd, struct attr attr) {
    struct fakefs_db *fs = &fd->mount->fakefs;
    if (attr.type == attr_size)
        return realfs.fsetattr(fd, attr);
    if (attr.type == attr_uid || attr.type == attr_gid) {
        int err = file_caps_strip(fd); if (err) return err;
    }
    db_begin_write(fs);
    struct ish_stat ishstat;
    inode_read_stat_or_die(fs, fd->fake_inode, &ishstat);
    fake_stat_setattr(&ishstat, attr);
    inode_write_stat(fs, fd->fake_inode, &ishstat);
    db_commit(fs);
    return 0;
}

static int fakefs_mkdir(struct mount *mount, const char *path, mode_t_ mode) {
    struct fakefs_db *fs = &mount->fakefs;
    if (is_under_readonly_bind_mount(path))
        return _EROFS;
    db_begin_write(fs);
    int err = realfs.mkdir(mount, path, 0777);
    if (err == _EEXIST && remove_unrecorded(mount, path))
        err = realfs.mkdir(mount, path, 0777);
    if (err < 0) {
        db_rollback(fs);
        return err;
    }
    struct ish_stat ishstat;
    ishstat.mode = mode | S_IFDIR;
    ishstat.uid = current->euid;
    ishstat.gid = current->egid;
    ishstat.rdev = 0;
    path_create(fs, path, &ishstat);
    db_commit(fs);
    return 0;
}

static ssize_t file_readlink(struct mount *mount, const char *path, char *buf, size_t bufsize) {
    // broken symlinks can't be included in an iOS app or else Xcode craps out
    int fd = openat(mount->root_fd, fix_path(path), O_RDONLY);
    if (fd < 0)
        return errno_map();
    int err = read(fd, buf, bufsize);
    close(fd);
    if (err < 0)
        return errno_map();
    return err;
}

static ssize_t fakefs_readlink(struct mount *mount, const char *path, char *buf, size_t bufsize) {
    struct fakefs_db *fs = &mount->fakefs;
    db_begin_read(fs);
    struct ish_stat ishstat;
    if (!path_read_stat(fs, path, &ishstat, NULL)) {
        db_rollback(fs);
        return _ENOENT;
    }
    if (!S_ISLNK(ishstat.mode)) {
        db_rollback(fs);
        return _EINVAL;
    }
    ssize_t err = realfs.readlink(mount, path, buf, bufsize);
    if (err == _EINVAL)
        err = file_readlink(mount, path, buf, bufsize);
    db_commit(fs);
    return err;
}

static int fakefs_readdir(struct fd *fd, struct dir_entry *entry) {
    assert(fd->ops == &fakefs_fdops);
    int res;
retry:
    res = realfs_fdops.readdir(fd, entry);
    if (res <= 0)
        return res;

    // this is annoying
    char entry_path[MAX_PATH + 1];
    realfs_getpath(fd, entry_path);

    /* Debug: log readdir for bind-mounted paths */
    if (strstr(entry_path, "minis") != NULL || strstr(entry_path, "Library/MinisChat") != NULL)
        fprintf(stderr, "fakefs_readdir: getpath=\"%s\" entry=\"%s\"\n", entry_path, entry->name);

    if (strcmp(entry->name, "..") == 0) {
        if (strcmp(entry_path, "") != 0) {
            *strrchr(entry_path, '/') = '\0';
        }
    } else if (strcmp(entry->name, ".") != 0) {
        // god I don't know what to do if this would overflow
        strcat(entry_path, "/");
        strcat(entry_path, entry->name);
    }

    struct fakefs_db *fs = &fd->mount->fakefs;
    db_begin_read(fs);
    struct ish_stat entry_stat;
    if (path_read_stat(fs, entry_path, &entry_stat, &entry->inode)) {
        // Host symlinks are regular payload files in fakefs. d_type must
        // describe the guest inode, consistently with lstat.
        entry->type = (entry_stat.mode >> 12) & 15;
    } else { entry->inode = 0; entry->type = DT_UNKNOWN; }
    db_commit(fs);

    if (entry->inode == 0) {
        /* Auto-create for bind-mounted paths */
        if (is_under_bind_mount(entry_path)) {
            entry->inode = bind_mount_ensure_inode(fs, fd->mount, entry_path);
        }
        /* Still no inode? Skip this entry to avoid crashes */
        if (entry->inode == 0)
            goto retry;
    }
    return res;
}

static struct fd_ops fakefs_fdops;
static void __attribute__((constructor)) init_fake_fdops() {
    fakefs_fdops = realfs_fdops;
    fakefs_fdops.readdir = fakefs_readdir;
}

/* ===== Public Bind Mount API ===== */

/* Create a relative symlink at root_fd/host_link -> host_path.
 * Computes a relative target so openat() can follow the symlink
 * without escaping the sandbox (absolute symlinks fail on iOS). */
static int create_relative_symlink(int root_fd, const char *host_link,
                                    const char *host_path) {
    /* Get the absolute path of root_fd via the host FD-path ABI
     * (F_GETPATH on Apple platforms, /proc/self/fd on Linux). */
    char root_abs[PATH_MAX];
    if (platform_fd_get_path(root_fd, root_abs, sizeof(root_abs)) < 0) {
        fprintf(stderr, "create_relative_symlink: root fd path lookup failed\n");
        /* Fall back to absolute symlink */
        return symlinkat(host_path, root_fd, host_link);
    }

    /* Resolve host_path too, so both paths use the same prefix
     * (e.g. both /private/var/... instead of mixing /var/... and /private/var/...) */
    char host_real[PATH_MAX];
    if (realpath(host_path, host_real) == NULL) {
        fprintf(stderr, "create_relative_symlink: realpath(%s) failed, falling back\n", host_path);
        return symlinkat(host_path, root_fd, host_link);
    }

    /* Build the absolute path of the symlink's parent directory */
    char link_abs[PATH_MAX];
    snprintf(link_abs, sizeof(link_abs), "%s/%s", root_abs, host_link);
    /* Strip the last component to get the parent dir */
    char *last_slash = strrchr(link_abs, '/');
    if (last_slash) *last_slash = '\0';

    /* Compute relative path from link parent dir to host_path */
    char rel_target[PATH_MAX];
    compute_relative_path(link_abs, host_real, rel_target, sizeof(rel_target));

    fprintf(stderr, "create_relative_symlink: \"%s\" -> \"%s\" (relative: \"%s\")\n",
            host_link, host_path, rel_target);

    return symlinkat(rel_target, root_fd, host_link);
}

/* Recursively remove a directory tree relative to dir_fd.
 * Handles non-empty directories that unlinkat(AT_REMOVEDIR) can't delete. */
static void remove_tree_at(int dir_fd, const char *path) {
    int fd = openat(dir_fd, path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (fd < 0) {
        /* Not a directory or doesn't exist — try plain unlink */
        unlinkat(dir_fd, path, 0);
        return;
    }
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        unlinkat(dir_fd, path, 0);
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;
        if (ent->d_type == DT_DIR) {
            remove_tree_at(dirfd(dir), ent->d_name);
        } else {
            unlinkat(dirfd(dir), ent->d_name, 0);
        }
    }
    closedir(dir); /* also closes fd */
    unlinkat(dir_fd, path, AT_REMOVEDIR);
}

int fakefs_bind_mount(const char *linux_path, const char *host_path, bool read_only) {
    fprintf(stderr, "fakefs_bind_mount: ENTER linux_path=\"%s\" (len=%zu) host_path=\"%s\" (len=%zu) read_only=%d\n",
            linux_path, strlen(linux_path), host_path, strlen(host_path), read_only ? 1 : 0);

    if (g_fakefs_mount == NULL) {
        fprintf(stderr, "fakefs_bind_mount: FAIL g_fakefs_mount is NULL\n");
        return _ENODEV;
    }

    const char *fixed = fix_path(linux_path);
    fprintf(stderr, "fakefs_bind_mount: fix_path(\"%s\") => \"%s\" (len=%zu)\n",
            linux_path, fixed, strlen(fixed));

    /* Log root_fd info for context */
    {
        char fd_path[PATH_MAX];
        if (platform_fd_get_path(g_fakefs_mount->root_fd, fd_path, sizeof(fd_path)) == 0) {
            fprintf(stderr, "fakefs_bind_mount: root_fd=%d path=\"%s\"\n",
                    g_fakefs_mount->root_fd, fd_path);
        } else {
            fprintf(stderr, "fakefs_bind_mount: root_fd=%d (fd path lookup failed)\n",
                    g_fakefs_mount->root_fd);
        }
    }

    /* Verify host path exists (directory or regular file) */
    struct stat st;
    if (stat(host_path, &st) < 0) {
        fprintf(stderr, "fakefs_bind_mount: FAIL host_path does not exist\n");
        return _ENOENT;
    }
    bool is_file_mount = S_ISREG(st.st_mode);
    if (!S_ISDIR(st.st_mode) && !is_file_mount) {
        fprintf(stderr, "fakefs_bind_mount: FAIL host_path is neither a dir nor a regular file\n");
        return _ENOENT;
    }

    /* Resolve symlinks in host_path so it matches what F_GETPATH returns.
     * e.g. ~/Library/GroupContainersAlias/... -> ~/Library/Group Containers/... */
    char resolved_host[PATH_MAX];
    if (realpath(host_path, resolved_host) != NULL)
        host_path = resolved_host;

    /* Compute the meta.db mode for the top-level mount point based on whether
     * the mount is read-only and whether it's a file or directory. */
    uint32_t dir_mode = read_only ? 0555 : 0755;
    uint32_t file_mode = read_only ? 0444 : 0644;
    uint32_t top_mode = is_file_mount ? (S_IFREG | file_mode) : (S_IFDIR | dir_mode);

    /* Check if already mounted at this path — update if host_path or mode changed */
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (g_bind_mounts[i].active &&
            strcmp(g_bind_mounts[i].path, linux_path) == 0) {
            bool host_changed = strcmp(g_bind_mounts[i].host_path, host_path) != 0;
            /* Always refresh the read-only flag — the user may have flipped
             * writability in Settings without changing anything else. */
            g_bind_mounts[i].read_only = read_only;

            /* Always refresh the meta.db mode — the read-only flag may have
             * flipped even if host_path is unchanged (e.g. user toggled
             * writability in Settings). */
            {
                struct fakefs_db *fs = &g_fakefs_mount->fakefs;
                db_begin_write(fs);
                inode_t existing = path_get_inode(fs, linux_path);
                if (existing != 0) {
                    struct ish_stat prev;
                    if (inode_read_stat_if_exist(fs, existing, &prev)) {
                        prev.mode = top_mode;
                        inode_write_stat(fs, existing, &prev);
                        fprintf(stderr, "fakefs_bind_mount: slot[%d] updated meta.db mode to 0%o\n",
                                i, top_mode & 07777);
                    }
                } else {
                    struct ish_stat ishstat = {
                        .mode = top_mode, .uid = 0, .gid = 0, .rdev = 0
                    };
                    path_create(fs, linux_path, &ishstat);
                    fprintf(stderr, "fakefs_bind_mount: slot[%d] created meta.db entry with mode 0%o\n",
                            i, top_mode & 07777);
                }
                db_commit(fs);
            }

            if (!host_changed) {
                fprintf(stderr, "fakefs_bind_mount: slot[%d] already mounted with same host_path, mode refreshed\n", i);
                return 0;
            }
            /* host_path changed (e.g. session switch) — update slot and symlink */
            fprintf(stderr, "fakefs_bind_mount: slot[%d] host_path changed from \"%s\" to \"%s\"\n",
                    i, g_bind_mounts[i].host_path, host_path);
            strlcpy(g_bind_mounts[i].host_path, host_path,
                    sizeof(g_bind_mounts[i].host_path));
            g_bind_mounts[i].host_path_len = strlen(host_path);

            char host_link[PATH_MAX];
            snprintf(host_link, sizeof(host_link), "%s", fix_path(linux_path));
            fprintf(stderr, "fakefs_bind_mount: slot[%d] UPDATE symlink: host_link=\"%s\" -> host_path=\"%s\" (root_fd=%d)\n",
                    i, host_link, host_path, g_fakefs_mount->root_fd);
            /* Remove whatever is at the path (file, symlink, or directory tree) */
            remove_tree_at(g_fakefs_mount->root_fd, host_link);
            int err = create_relative_symlink(g_fakefs_mount->root_fd, host_link, host_path);
            fprintf(stderr, "fakefs_bind_mount: slot[%d] symlinkat returned %d (errno=%d)\n", i, err, err < 0 ? errno : 0);
            if (err < 0) {
                g_bind_mounts[i].active = false;
                return _EINVAL;
            }
            return 0;
        }
    }

    /* Find a free slot */
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active) {
            fprintf(stderr, "fakefs_bind_mount: using free slot[%d]\n", i);
            strlcpy(g_bind_mounts[i].path, linux_path,
                    sizeof(g_bind_mounts[i].path));
            g_bind_mounts[i].path_len = strlen(linux_path);
            strlcpy(g_bind_mounts[i].host_path, host_path,
                    sizeof(g_bind_mounts[i].host_path));
            g_bind_mounts[i].host_path_len = strlen(host_path);
            g_bind_mounts[i].active = true;
            g_bind_mounts[i].read_only = read_only;
            g_bind_mounts[i].has_owner = false;

            /* Create symlink on host: data/<linux_path> -> <host_path>
             * First remove any existing file/dir at the path (may be non-empty) */
            char host_link[PATH_MAX];
            snprintf(host_link, sizeof(host_link), "%s", fix_path(linux_path));

            fprintf(stderr, "fakefs_bind_mount: slot[%d] NEW symlink: host_link=\"%s\" -> host_path=\"%s\" (root_fd=%d)\n",
                    i, host_link, host_path, g_fakefs_mount->root_fd);

            /* Remove whatever is at the path (file, symlink, or directory tree) */
            remove_tree_at(g_fakefs_mount->root_fd, host_link);

            /* Create the symlink (relative path to avoid iOS sandbox issues) */
            int err = create_relative_symlink(g_fakefs_mount->root_fd, host_link, host_path);
            fprintf(stderr, "fakefs_bind_mount: slot[%d] symlinkat returned %d (errno=%d)\n", i, err, err < 0 ? errno : 0);
            if (err < 0) {
                g_bind_mounts[i].active = false;
                return _EINVAL;
            }

            /* Verify the symlink was created correctly */
            char readbuf[PATH_MAX];
            ssize_t rlen = readlinkat(g_fakefs_mount->root_fd, host_link, readbuf, sizeof(readbuf) - 1);
            if (rlen > 0) {
                readbuf[rlen] = '\0';
                fprintf(stderr, "fakefs_bind_mount: slot[%d] VERIFY readlinkat(\"%s\") => \"%s\"\n", i, host_link, readbuf);
            } else {
                fprintf(stderr, "fakefs_bind_mount: slot[%d] VERIFY readlinkat(\"%s\") FAILED (errno=%d)\n", i, host_link, errno);
            }

            /* Ensure the mount point exists in meta.db (dir or file), with the
             * correct mode based on the read_only flag. If an entry already
             * exists from a previous run we rewrite the mode so the read-only
             * state always matches what Settings says. */
            struct fakefs_db *fs = &g_fakefs_mount->fakefs;
            db_begin_write(fs);
            inode_t ino = path_get_inode(fs, linux_path);
            if (ino == 0) {
                struct ish_stat ishstat = {
                    .mode = top_mode, .uid = 0, .gid = 0, .rdev = 0
                };
                path_create(fs, linux_path, &ishstat);
                fprintf(stderr, "fakefs_bind_mount: slot[%d] created meta.db entry for \"%s\" mode=0%o\n",
                        i, linux_path, top_mode & 07777);
            } else {
                struct ish_stat prev;
                if (inode_read_stat_if_exist(fs, ino, &prev)) {
                    prev.mode = top_mode;
                    inode_write_stat(fs, ino, &prev);
                }
                fprintf(stderr, "fakefs_bind_mount: slot[%d] meta.db entry refreshed for \"%s\" (inode=%lld) mode=0%o\n",
                        i, linux_path, (long long)ino, top_mode & 07777);
            }
            db_commit(fs);

            return 0;
        }
    }

    fprintf(stderr, "fakefs_bind_mount: FAIL no free slots (max=%d)\n", FAKEFS_MAX_BIND_MOUNTS);
    return _ENOMEM; /* no free slots */
}

/* Give a mounted folder an owner: the mount point and host files first seen
 * after this call belong to uid:gid. Metadata that already exists (including
 * ownership changed by the guest) is left as it is. */
int fakefs_bind_mount_set_owner(const char *linux_path, uint32_t uid, uint32_t gid) {
    if (g_fakefs_mount == NULL)
        return _ENODEV;
    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (!g_bind_mounts[i].active || strcmp(g_bind_mounts[i].path, linux_path) != 0)
            continue;
        g_bind_mounts[i].has_owner = true;
        g_bind_mounts[i].owner_uid = uid;
        g_bind_mounts[i].owner_gid = gid;
        struct fakefs_db *fs = &g_fakefs_mount->fakefs;
        db_begin_write(fs);
        inode_t existing = path_get_inode(fs, linux_path);
        struct ish_stat top;
        if (existing != 0 && inode_read_stat_if_exist(fs, existing, &top)) {
            top.uid = uid;
            top.gid = gid;
            inode_write_stat(fs, existing, &top);
        }
        db_commit(fs);
        return 0;
    }
    return _ENOENT;
}

int fakefs_bind_unmount(const char *linux_path) {
    if (g_fakefs_mount == NULL)
        return _ENODEV;

    for (int i = 0; i < FAKEFS_MAX_BIND_MOUNTS; i++) {
        if (g_bind_mounts[i].active &&
            strcmp(g_bind_mounts[i].path, linux_path) == 0) {
            g_bind_mounts[i].active = false;

            /* Remove the symlink */
            char host_link[PATH_MAX];
            snprintf(host_link, sizeof(host_link), "%s", fix_path(linux_path));
            unlinkat(g_fakefs_mount->root_fd, host_link, 0);

            return 0;
        }
    }

    return _ENOENT;
}

static int fakefs_mount(struct mount *mount) {
    char db_path[PATH_MAX];
    strcpy(db_path, mount->source);
    char *basename = strrchr(db_path, '/') + 1;
    assert(strcmp(basename, "data") == 0);
    strcpy(basename, "meta.db");

    // do this now so rebuilding can use root_fd
    int err = realfs.mount(mount);
    if (err < 0)
        return err;

    err = fake_db_init(&mount->fakefs, db_path, mount->root_fd);
    if (err < 0)
        return err;

    /* Store global reference for bind mount API */
    g_fakefs_mount = mount;
    memset(g_bind_mounts, 0, sizeof(g_bind_mounts));

    return 0;
}

static int fakefs_umount(struct mount *mount) {
    int err = fake_db_deinit(&mount->fakefs);
    if (err != SQLITE_OK) {
        printk("sqlite failed to close: %d\n", err);
    }
    /* return realfs.umount(mount); */
    return 0;
}

static void fakefs_inode_orphaned(struct mount *mount, ino_t inode) {
    struct fakefs_db *fs = &mount->fakefs;
    db_begin_write(fs);
    sqlite3_bind_int64(fs->stmt.try_cleanup_inode, 1, inode);
    db_exec_reset(fs, fs->stmt.try_cleanup_inode);
    db_commit(fs);
}

const struct fs_ops fakefs = {
    .get_file_caps = fakefs_get_file_caps,
    .set_file_caps = fakefs_set_file_caps,
    .remove_file_caps = fakefs_remove_file_caps,
    .name = "fake", .magic = 0x66616b65,
    .mount = fakefs_mount,
    .umount = fakefs_umount,
    .statfs = realfs_statfs,
    .open = fakefs_open,
    .readlink = fakefs_readlink,
    .link = fakefs_link,
    .unlink = fakefs_unlink,
    .rename = fakefs_rename,
    .symlink = fakefs_symlink,
    .mknod = fakefs_mknod,

    .close = realfs_close,
    .stat = fakefs_stat,
    .fstat = fakefs_fstat,
    .flock = realfs_flock,
    .setattr = fakefs_setattr,
    .fsetattr = fakefs_fsetattr,
    .getpath = realfs_getpath,
    .utime = realfs_utime,
    .futime = realfs_futime,

    .mkdir = fakefs_mkdir,
    .rmdir = fakefs_rmdir,

    .inode_orphaned = fakefs_inode_orphaned,
};

bool fakefs_bind_mount_translate_path(const char *path, char *out_path, size_t out_size) {
    return bind_mount_translate_path(path, out_path, out_size);
}
