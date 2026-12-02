#ifndef FS_FAKEFS_API_H
#define FS_FAKEFS_API_H

#include <sqlite3.h>
#include "fs/fix_path.h"
#include "misc.h"

struct fakefs_case_alias;

struct fakefs_db {
    sqlite3 *db;
    struct {
        sqlite3_stmt *begin_deferred;
        sqlite3_stmt *begin_immediate;
        sqlite3_stmt *commit;
        sqlite3_stmt *rollback;
        sqlite3_stmt *path_get_inode;
        sqlite3_stmt *path_read_stat;
        sqlite3_stmt *path_create_stat;
        sqlite3_stmt *path_create_path;
        sqlite3_stmt *inode_read_stat;
        sqlite3_stmt *inode_write_stat;
        sqlite3_stmt *path_link;
        sqlite3_stmt *path_unlink;
        sqlite3_stmt *path_rename;
        sqlite3_stmt *path_from_inode;
        sqlite3_stmt *try_cleanup_inode;
        sqlite3_stmt *alias_load;
        sqlite3_stmt *alias_set;
        sqlite3_stmt *alias_del;
        sqlite3_stmt *alias_del_subtree;
        sqlite3_stmt *alias_rename;
    } stmt;
    sqlite3_mutex *lock;
    // Read transactions open lazily (only when a query misses the caches),
    // and metadata lookups are cached until any write statement runs.
    bool read_pending, in_txn;
    // Group commit (fake-db.c): write operations share one transaction,
    // each in its own savepoint, committed after FAKEFS_BATCH_OPS operations
    // or FAKEFS_BATCH_NS, by the flusher thread when idle, and on fsync,
    // syncfs, unmount and exit.
    bool batching, batch_open, op_write;
    unsigned batch_ops;
    uint64_t batch_start_ns;
    sqlite3_stmt *sp_begin, *sp_release, *sp_rollback;
    uint64_t generation;
    struct fakefs_path_cache_entry *path_cache;
    struct fakefs_inode_cache_entry *inode_cache;
    uint64_t cache_hits, cache_misses;
    // Case-collision aliases for case-insensitive host filesystems (macOS APFS / Simulator).
    bool case_insensitive;
    struct fakefs_case_alias *aliases;
    size_t alias_count;
    uint64_t alias_gen, alias_seq;
    // Other processes (the FileProvider extension) may write the same
    // database: any change of meta.db or its WAL invalidates the caches.
    char *db_path;
    int db_fd, wal_fd;
    struct { int64_t db_size, db_mtime, wal_size, wal_mtime; } file_token;
    // WAL-index (-shm) header, mapped read-only: its change counter, last
    // frame and salts move with every commit by any connection.
    const volatile uint32_t *shm_header;
    uint32_t shm_token[4];
};

int fake_db_init(struct fakefs_db *fs, const char *db_path, int root_fd);
int fake_db_deinit(struct fakefs_db *fs);

void db_begin_read(struct fakefs_db *fs);
void db_begin_write(struct fakefs_db *fs);
void db_commit(struct fakefs_db *fs);
void db_rollback(struct fakefs_db *fs);
// Commit pending grouped writes of every fakefs mount (fsync, syncfs, exit).
void fakefs_db_flush_all(void);

bool db_exec(struct fakefs_db *fs, sqlite3_stmt *stmt);
void db_reset(struct fakefs_db *fs, sqlite3_stmt *stmt);
void db_exec_reset(struct fakefs_db *fs, sqlite3_stmt *stmt);

struct ish_stat {
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t rdev;
};

typedef uint64_t inode_t;

inode_t path_get_inode(struct fakefs_db *fs, const char *path);
bool path_read_stat(struct fakefs_db *fs, const char *path, struct ish_stat *stat, uint64_t *inode);
inode_t path_create(struct fakefs_db *fs, const char *path, struct ish_stat *stat);

bool inode_read_stat_if_exist(struct fakefs_db *fs, inode_t inode, struct ish_stat *stat);
void inode_read_stat_or_die(struct fakefs_db *fs, inode_t inode, struct ish_stat *stat);
void inode_write_stat(struct fakefs_db *fs, inode_t inode, struct ish_stat *stat);

void path_link(struct fakefs_db *fs, const char *src, const char *dst);
inode_t path_unlink(struct fakefs_db *fs, const char *path);
void path_rename(struct fakefs_db *fs, const char *src, const char *dst);

bool fakefs_alias_to_host_locked(struct fakefs_db *fs, const char *guest_path, char *host_out, size_t cap);
bool fakefs_alias_from_host_locked(struct fakefs_db *fs, const char *host_path, char *guest_out, size_t cap);
void fakefs_alias_set_locked(struct fakefs_db *fs, const char *guest_path, const char *host_path);
void fakefs_alias_del_locked(struct fakefs_db *fs, const char *guest_path);
void fakefs_alias_rename_locked(struct fakefs_db *fs, const char *guest_src, const char *guest_dst,
        const char *host_src, const char *host_dst, bool dst_is_aliased);

#endif
