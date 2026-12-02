#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/sqlutil.h"
#include "fs/fake-db.h"
#include "kernel/errno.h"
#include "util/list.h"
#include "debug.h"

// rebuild process in pseudocode:
//
// table = {}
// for each path, inode:
//     real_inode = stat(path).st_ino
//     if inode in table:
//         unlink(path)
//         link(table[inode], path)
//     else:
//         table[inode] = path
//     stat = db['stat ' + inode]
//     new_db['inode ' + path] = real_inode
//     new_db['stat ' + real_inode] = stat

// ad hoc hashtable
struct entry {
    ino_t inode;
    char *path;
    char *host_path;
    struct list chain;
};

struct rebuild_alias {
    char *guest;
    size_t guest_len;
    char *host;
    size_t host_len;
};

static void rebuild_alias_to_host(const struct rebuild_alias *aliases, size_t count,
        const char *guest_path, char *host_out, size_t cap) {
    size_t guest_len = strlen(guest_path);
    const struct rebuild_alias *best = NULL;
    for (size_t i = 0; i < count; i++) {
        const struct rebuild_alias *a = &aliases[i];
        if (a->guest_len == 0 || a->guest_len > guest_len)
            continue;
        if (memcmp(guest_path, a->guest, a->guest_len) != 0)
            continue;
        if (guest_path[a->guest_len] != '\0' && guest_path[a->guest_len] != '/')
            continue;
        if (!best || a->guest_len > best->guest_len)
            best = a;
    }
    if (best) {
        size_t tail_len = guest_len - best->guest_len;
        if (best->host_len + tail_len + 1 <= cap) {
            memcpy(host_out, best->host, best->host_len);
            memcpy(host_out + best->host_len, guest_path + best->guest_len, tail_len + 1);
            return;
        }
    }
    snprintf(host_out, cap, "%s", guest_path);
}

int fakefs_rebuild(struct fakefs_db *fs, int root_fd) {
    sqlite3 *db = fs->db;
    int err;

    EXEC("begin");
    EXEC("create table if not exists case_aliases (guest_path blob primary key, host_path blob unique)");
    EXEC("create table paths_old (path blob primary key, inode integer)");
    EXEC("create table stats_old (inode integer primary key, stat blob)");

    struct rebuild_alias *aliases = NULL;
    size_t alias_count = 0, alias_cap = 0;
    if (fs->case_insensitive) {
        sqlite3_stmt *get_aliases = PREPARE("select guest_path, host_path from case_aliases");
        while (STEP(get_aliases)) {
            if (alias_count == alias_cap) {
                alias_cap = alias_cap ? alias_cap * 2 : 16;
                aliases = realloc(aliases, alias_cap * sizeof(*aliases));
            }
            const void *g = sqlite3_column_blob(get_aliases, 0);
            int gl = sqlite3_column_bytes(get_aliases, 0);
            const void *h = sqlite3_column_blob(get_aliases, 1);
            int hl = sqlite3_column_bytes(get_aliases, 1);
            aliases[alias_count].guest = malloc((size_t) gl + 1);
            aliases[alias_count].host = malloc((size_t) hl + 1);
            if (gl > 0 && g) memcpy(aliases[alias_count].guest, g, (size_t) gl);
            aliases[alias_count].guest[gl] = '\0';
            aliases[alias_count].guest_len = (size_t) gl;
            if (hl > 0 && h) memcpy(aliases[alias_count].host, h, (size_t) hl);
            aliases[alias_count].host[hl] = '\0';
            aliases[alias_count].host_len = (size_t) hl;
            alias_count++;
        }
        FINALIZE(get_aliases);
    }
    EXEC("insert into paths_old select * from paths");
    EXEC("insert into stats_old select * from stats");
    EXEC("delete from paths");
    EXEC("delete from stats");
    sqlite3_stmt *get_paths = PREPARE("select path, inode from paths_old");
    sqlite3_stmt *read_stat = PREPARE("select stat from stats_old where inode = ?");
    sqlite3_stmt *write_path = PREPARE("insert into paths (path, inode) values (?, ?)");
    sqlite3_stmt *write_stat = PREPARE("replace into stats (inode, stat) values (?, ?)");

    struct list hashtable[2000];
#define HASH_SIZE (sizeof(hashtable)/sizeof(hashtable[0]))
    for (unsigned i = 0; i < HASH_SIZE; i++)
        list_init(&hashtable[i]);

    while (STEP(get_paths)) {
        const char *path = (const char *) sqlite3_column_text(get_paths, 0);
        ino_t inode = sqlite3_column_int64(get_paths, 1);
        char host_path[PATH_MAX];
        if (fs->case_insensitive && alias_count > 0)
            rebuild_alias_to_host(aliases, alias_count, path, host_path, sizeof(host_path));
        else
            snprintf(host_path, sizeof(host_path), "%s", path);

        // grab real inode
        struct stat stat;
        int err = fstatat(root_fd, fix_path(host_path), &stat, AT_SYMLINK_NOFOLLOW);
        if (err < 0)
            continue;
        ino_t real_inode = stat.st_ino;

        // restore hardlinks
        struct list *bucket = &hashtable[inode % HASH_SIZE];
        struct entry *entry;
        bool found = false;
        list_for_each_entry(bucket, entry, chain) {
            if (entry->inode == inode) {
                unlinkat(root_fd, fix_path(host_path), 0);
                linkat(root_fd, fix_path(entry->host_path), root_fd, fix_path(host_path), 0);
                found = true;
                break;
            }
        }
        if (!found) {
            entry = malloc(sizeof(struct entry));
            entry->inode = inode;
            entry->path = strdup(path);
            entry->host_path = strdup(host_path);
            list_add(bucket, &entry->chain);
        }

        // extract the stat so we can copy it
        err = sqlite3_bind_int64(read_stat, 1, inode); CHECK_ERR();
        if (STEP(read_stat) == false) {
            RESET(read_stat);
            continue;
        }
        const void *stat_data = sqlite3_column_blob(read_stat, 0);
        size_t stat_data_size = sqlite3_column_bytes(read_stat, 0);

        // store all the information in the new database
        err = sqlite3_bind_int64(write_stat, 1, real_inode); CHECK_ERR();
        err = sqlite3_bind_blob(write_stat, 2, stat_data, stat_data_size, SQLITE_TRANSIENT); CHECK_ERR();
        STEP(write_stat);
        RESET(write_stat);
        err = sqlite3_bind_blob(write_path, 1, path, strlen(path), SQLITE_TRANSIENT); CHECK_ERR();
        err = sqlite3_bind_int64(write_path, 2, real_inode); CHECK_ERR();
        STEP(write_path);
        RESET(write_path);

        RESET(read_stat);
    }

    for (unsigned i = 0; i < HASH_SIZE; i++) {
        struct entry *entry, *tmp;
        list_for_each_entry_safe(&hashtable[i], entry, tmp, chain) {
            list_remove(&entry->chain);
            free(entry->path);
            free(entry->host_path);
            free(entry);
        }
    }

    EXEC("drop table paths_old");
    EXEC("drop table stats_old");
    EXEC("commit");
    FINALIZE(get_paths);
    FINALIZE(read_stat);
    FINALIZE(write_path);
    FINALIZE(write_stat);
    for (size_t i = 0; i < alias_count; i++) {
        free(aliases[i].guest);
        free(aliases[i].host);
    }
    free(aliases);
    return 0;
}
