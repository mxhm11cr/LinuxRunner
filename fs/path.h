#ifndef PATH_H
#define PATH_H

#define AT_PWD (struct fd *) -2

#define N_SYMLINK_FOLLOW 1
#define N_SYMLINK_NOFOLLOW 2
#define N_PARENT_DIR_WRITE 4
// stat follows a magic link to the held inode, including unlinked files.
#define N_STAT_TARGET 8
#define N_RESOLVE_NO_XDEV 16
#define N_RESOLVE_NO_MAGICLINKS 32
#define N_RESOLVE_NO_SYMLINKS 64
#define N_RESOLVE_BENEATH 128
#define N_RESOLVE_IN_ROOT 256

// Normalizes the path specified and writes the result into the out buffer.
//
// Normalization means:
//  - prepending the current or root directory
//  - converting multiple slashes into one
//  - resolving . and ..
//  - resolving symlinks, skipping the last path component if the follow_links
//    argument is true
// The result will always begin with a slash or be empty.
//
// If the normalized path plus the null terminator would be longer than
// MAX_PATH, _ENAMETOOLONG is returned. The out buffer is expected to be at
// least MAX_PATH in size.
//
// at is the file descriptor to use as a base to interpret relative paths. If
// at is AT_PWD, uses current->pwd (with appropriate locking).
int path_normalize(struct fd *at, const char *path, char *out, int flags);
int path_normalize_target(struct fd *at, const char *path, char *out, int flags, struct fd **target);
// Explicit retained filesystem snapshot, including root-aware symlinks/.. .
struct fs_info;
int path_normalize_in_fs(struct fs_info *fs, struct fd *at,
        const char *path, char *out, int flags);
bool path_is_normalized(const char *path);

// Helper function for iterating through a normalized path.
//
// The *path pointer is advanced to point to the next /, and the next path
// component is copied to component. component must point to a buffer large
// enough to hold a string of MAX_NAME characters.
//
// If the next path component was successfully copied, returns true; otherwise
// returns false. If an error occurred, *err is set to the error code.
// Otherwise, the end of the path has been reached.
bool path_next_component(const char **path, char *component, int *err);

#endif
