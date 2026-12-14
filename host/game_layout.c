/* The game folder's two folders of what the game makes as it runs (game_layout.h):
   - cache/: the shader and pipeline caches (the program cache, the pipeline notes and lists, the Vulkan pipeline cache and its
     play files, the prepare's record, the driver's faults) and the button prompts made from the player's controls (cache/prompts,
     host/prompts.c). Made for this build and this GPU, several GB: its name says it can be deleted, and the next start makes it
     again;
   - logs/: longshot_log.txt and the runs before it, and the other logs and traces a run writes.
   Both are made at the start, before anything writes there; the renderer finds them by gpu/vk/vk_paths.h's cache_path and
   log_path. What a build from before left loose beside the game is moved into them once: renames in the same folder, never over
   a file already there (one that cannot move stays, and the log says so). The Vulkan pipeline cache is renamed on the way, from
   mkw-recomp's mkw_vk_pipelines*.bin to longshot_vk_pipelines*.bin, and what a write of it cut short left (a .tmp) is deleted;
   the button prompts an older build made in prompts/ are deleted, as they are made again in cache/prompts. The build's own files
   stay where the build put them (image.bin, romfs, longshot_shaders.bin, the shipped pipeline list, prompts/<face>/, texts/, language.txt),
   and so do the settings (longshot_options.ini; in the user folder when --user names one: host/options_path.c),
   longshot_env.txt and the saves (user/). */
#include "hos_paths.h"   /* (first: windows.h, host/posix's on Linux) */
#include <stdio.h>
#include <string.h>
#include "game_layout.h"

#ifdef _WIN32
#define SEP_S "\\"
#else
#define SEP_S "/"
#endif

void hos_log(const char *fmt, ...);   /* (hos.h; declared here so tests/test_game_layout.py builds this file alone) */

/* The logs into logs/, the caches into cache/ */
static const char *const to_logs[] = {
    "longshot_log.txt", "longshot_log.1.txt", "longshot_log.2.txt", "longshot_log.3.txt", "longshot_log.4.txt",
    "longshot_startup.log", "longshot_frames.csv",
};
static const char *const to_cache[] = {
    "longshot_programs.bin", "longshot_programs.idx", "longshot_programs.zst.bin", "longshot_programs.zst.idx",
    "longshot_module_ids.bin", "longshot_pipelines.bin", "longshot_pipelines.bin.predicted",
    "longshot_pipelines.bin.predicted_keys", "longshot_pipelines.bin.built", "longshot_pipelines.bin.running",
    "longshot_pipelines.bin.predicting", "longshot_pipelines.bin.built.warming", "longshot_computes.bin",
    "longshot_compute_variants.bin", "longshot_pipeline_states.bin", "longshot_pipeline_states_v1.bin", "longshot_prepared.bin",
    "longshot_prepared.bin.warming", "longshot_prepare_skipped", "longshot_driver_faults.txt", "longshot_load_start.txt",
    "longshot_load_start.txt.waited",
};
/* The Vulkan pipeline cache, mkw_vk_pipelines.bin, its stamp and its play files mkw_vk_pipelines_play_<n>.bin (mkw-recomp's
   names), renamed longshot_vk_pipelines* as they move into cache/ (gpu/vk/vk_draw.cpp, pcache_stamp.h) */
static const char old_pcache[] = "mkw_vk_pipelines", new_pcache[] = "longshot_vk_pipelines";
/* The program cache's lock files beside it (gpu/vk/vk_progcache.cpp): the game locks cache/'s now, and nothing holds these: deleted */
static const char *const old_locks[] = {"longshot_programs.bin.lock", "longshot_programs.zst.bin.lock"};
/* Made from the player's choices and made again when missing (host/prompts.c): deleted from the game folder */
static const char *const made_again[] = {
    "prompts" SEP_S "Common.bntx.zs", "prompts" SEP_S "Common.blarc.zs", "prompts" SEP_S "Common.key",
    "prompts" SEP_S "Common.blarc.key", "prompts" SEP_S "External.bfotf.zs", "prompts" SEP_S "rsizetable.mod.zs",
};

static int done, moved, kept;
static char kept_first[MAX_PATH];

#ifdef __PROSPERO__
/* The small files of <game folder>/cache-seed/ are copied once into the data folder's cache/ (~190 MB): the Vulkan pipeline
   cache, programs translated after the seed was made, and the prepared/built markers. The large ones (program cache, pipeline
   notes, pipeline pack) are read in place by the renderer. The renderer checks every file as usual and rebuilds what doesn't
   match. Files are written as <name>.part and renamed when complete; longshot_seed_installed.bin, written last, holds the seed's
   longshot_prepared.bin, so an interrupted copy or a different seed is copied again. */
#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
static int seed_copied;
static long long seed_bytes;
static char seed_result[160];
static int read_small(const char *path, unsigned char *buf, int cap) {
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    const ssize_t n = read(fd, buf, (size_t)cap);
    close(fd);
    return (int)n;
}
static int copy_file(const char *from, const char *to, unsigned char *buf, size_t cap, long long *bytes) {
    char part[MAX_PATH + 8];
    snprintf(part, sizeof part, "%s.part", to);
    const int in = open(from, O_RDONLY);
    if (in < 0) return 0;
    const int out = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) return close(in), 0;
    int ok = 1;
    for (;;) {
        const ssize_t n = read(in, buf, cap);
        if (n < 0) { ok = 0; break; }
        if (n == 0) break;
        for (ssize_t put = 0; put < n;) {
            const ssize_t w = write(out, buf + put, (size_t)(n - put));
            if (w <= 0) { ok = 0; break; }
            put += w;
        }
        if (!ok) break;
        *bytes += n;
    }
    close(in);
    ok = close(out) == 0 && ok;
    if (ok) chmod(part, 0666), ok = rename(part, to) == 0;
    if (!ok) unlink(part);
    return ok;
}
static void seed_install(const char *cache) {
    char game[MAX_PATH], dir[MAX_PATH], from[MAX_PATH], to[MAX_PATH], mark[MAX_PATH];
    DWORD n = hos_game_path_a(game, MAX_PATH);
    while (n && game[n - 1] != '/') n--;
    if (!n) return;
    game[n] = 0;
    const char *e = getenv("RX_VK_PROGRAM_SEED");   /* (=0: no seed, so nothing copied) */
    if (e && (!strcmp(e, "0") || !strcasecmp(e, "off") || !strcasecmp(e, "false"))) return;
    snprintf(dir, sizeof dir, "%scache-seed/", game);
    unsigned char want[64], have[64];
    snprintf(from, sizeof from, "%slongshot_prepared.bin", dir);
    const int wn = read_small(from, want, sizeof want);
    if (wn <= 0) return;   /* (no seed, or no pipeline files in it) */
    snprintf(mark, sizeof mark, "%slongshot_seed_installed.bin", cache);
    const int hn = read_small(mark, have, sizeof have);
    if (hn == wn && !memcmp(have, want, (size_t)wn)) return;   /* (already copied) */
    DIR *d = opendir(dir);
    if (!d) return;
    const size_t cap = 8u << 20;
    unsigned char *buf = (unsigned char *)malloc(cap);   /* (heap, not .bss: !READFIRST_LIMITS_REACHED.md) */
    int failed = 0;
    for (struct dirent *f; buf && (f = readdir(d)) != NULL;) {
        const char *name = f->d_name;
        if (name[0] == '.') continue;   /* (., .., and a Mac's ._ files) */
        if (!strcmp(name, "longshot_programs.bin") || !strcmp(name, "longshot_programs.idx") ||
            !strcmp(name, "longshot_fallback_records.txt") || !strcmp(name, "longshot_pipelines.bin") ||
            !strcmp(name, "longshot_vk_pipelines.pack") || !strcmp(name, "longshot_vk_pipelines.pack.idx"))
            continue;   /* (read in place) */
        const size_t len = strlen(name);
        if ((len > 5 && !strcmp(name + len - 5, ".lock")) || !strcmp(name, "longshot_swap.bin"))
            continue;   /* (made by each run) */
        snprintf(from, sizeof from, "%s%s", dir, name);
        struct stat st;
        if (stat(from, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        snprintf(to, sizeof to, "%s%s", cache, name);
        if (copy_file(from, to, buf, cap, &seed_bytes)) seed_copied++;
        else failed++;
    }
    closedir(d);
    free(buf);
    if (!buf || failed) {
        snprintf(seed_result, sizeof seed_result, "%d files could not be copied: the next start tries again", buf ? failed : -1);
        return;
    }
    const int fd = open(mark, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        if (write(fd, want, (size_t)wn) != wn) failed = 1;
        close(fd);
    }
    snprintf(seed_result, sizeof seed_result, "%s", failed ? "its record could not be written: the next start copies again" : "done");
}
#endif

static int exists(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static int is_dir(const char *p) {
    const DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

/* game's file name into dir (both with their separator) as as: never over one there, never a folder */
static void move_as(const char *game, const char *name, const char *dir, const char *as) {
    char from[MAX_PATH], to[MAX_PATH];
    if (snprintf(from, sizeof from, "%s%s", game, name) >= (int)sizeof from || !exists(from) || is_dir(from)) return;
    if (snprintf(to, sizeof to, "%s%s", dir, as) >= (int)sizeof to) return;
    if (!exists(to) && MoveFileExA(from, to, 0)) {
        moved++;
        return;
    }
    if (!kept++) snprintf(kept_first, sizeof kept_first, "%s", from);
}

/* the game folder's files whose names start with old_pcache and end with suffix: each renamed into cache (rename: 1) or deleted */
static void each_old_pcache(const char *game, const char *cache, const char *suffix, int rename) {
    char pattern[MAX_PATH];
    snprintf(pattern, sizeof pattern, "%s%s*%s", game, old_pcache, suffix);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strncmp(fd.cFileName, old_pcache, sizeof old_pcache - 1)) continue;
        if (rename) {
            char as[MAX_PATH];
            snprintf(as, sizeof as, "%s%s", new_pcache, fd.cFileName + sizeof old_pcache - 1);
            move_as(game, fd.cFileName, cache, as);
        } else {
            char path[MAX_PATH];
            snprintf(path, sizeof path, "%s%s", game, fd.cFileName);
            DeleteFileA(path);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

void hos_game_layout(void) {
    if (done) return;
    done = 1;
    char game[MAX_PATH], cache[MAX_PATH], logs[MAX_PATH], prompts[MAX_PATH];
    /* in the folder the game writes in: /data/PPSA93339 on the PS5 (nothing is moved there from the title folder), else the
       game folder */
    DWORD n = hos_data_path_a(game, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    while (n && game[n - 1] != '\\' && game[n - 1] != '/') n--;
    if (!n) return;
    game[n] = 0;   /* (the game folder, with its separator) */
    if (snprintf(cache, sizeof cache, "%scache" SEP_S, game) >= (int)sizeof cache ||
        snprintf(logs, sizeof logs, "%slogs" SEP_S, game) >= (int)sizeof logs ||
        snprintf(prompts, sizeof prompts, "%scache" SEP_S "prompts", game) >= (int)sizeof prompts)
        return;
    CreateDirectoryA(cache, NULL);
    CreateDirectoryA(logs, NULL);
    CreateDirectoryA(prompts, NULL);
    for (size_t i = 0; i < sizeof to_logs / sizeof *to_logs; i++) move_as(game, to_logs[i], logs, to_logs[i]);
    for (size_t i = 0; i < sizeof to_cache / sizeof *to_cache; i++) move_as(game, to_cache[i], cache, to_cache[i]);
    each_old_pcache(game, cache, ".bin", 1);
    move_as(game, "mkw_vk_pipelines.stamp", cache, "longshot_vk_pipelines.stamp");   /* (which translator made them) */
    each_old_pcache(game, cache, ".tmp", 0);     /* (a write cut short: never read) */
    each_old_pcache(game, cache, ".tmp-*", 0);   /* (one with its writer's own name, gpu/vk/pipeline_cache_file.h) */
    for (size_t i = 0; i < sizeof old_locks / sizeof *old_locks; i++) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s%s", game, old_locks[i]);
        DeleteFileA(path);
    }
    for (size_t i = 0; i < sizeof made_again / sizeof *made_again; i++) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s%s", game, made_again[i]);
        DeleteFileA(path);
    }
}

/* Copies the seed's small files (seed_install). Call after longshot_env.txt is read, before the renderer starts. Console only */
void hos_cache_seed_install(void) {
#ifdef __PROSPERO__
    char cache[MAX_PATH];
    DWORD n = hos_data_path_a(cache, MAX_PATH);
    while (n && cache[n - 1] != '/') n--;
    if (!n || n + 7 >= MAX_PATH) return;
    memcpy(cache + n, "cache/", 7);
    CreateDirectoryA(cache, NULL);
    seed_install(cache);
#endif
}

void hos_game_layout_log(void) {
#ifdef __PROSPERO__
    if (seed_result[0])
        hos_log("cache seed: the pipeline part of cache-seed/ copied into the data folder's cache: %d files, %lld MB, %s", seed_copied,
                seed_bytes >> 20, seed_result);
#endif
    if (moved) hos_log("game folder: %d logs and shader caches moved into its logs and cache folders", moved);
    if (kept) hos_log("game folder: %d files stayed where they were (one of that name was there already): %s, ...", kept, kept_first);
}
