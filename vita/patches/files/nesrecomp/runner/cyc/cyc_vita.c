/*
 * cyc_vita.c - PlayStation Vita platform integration for the NESRecomp cycle host.
 */
#ifdef __vita__

#include "cyc_vita.h"
#include "cyc_recomp.h"
#include "cyc_overlay.h"
#include "../../common/nes_cart.h"

#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Generous Vita user heap (192 MiB) and main thread stack (4 MiB) for
 * recompiled code, widescreen compositor, ImGui UI, and save-state buffers. */
unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;
char g_vita_perf_line[128] = "";

static bool s_vita_initialized = false;

/* ---- 3-core worker pool (Core 0 = main, Core 1 = worker 0, Core 2 = worker 1) ---- */
typedef struct {
    SceUID thid;
    SceUID wake_sema;
    SceUID done_sema;
    CycVitaJobFn fn;
    void *ctx;
    bool busy;
    bool ready;
} VitaWorker;

static VitaWorker s_workers[2];
static bool s_workers_ready = false;

static int vita_worker_entry(SceSize args, void *argp)
{
    (void)args;
    int id = *(int *)argp;
    VitaWorker *w = &s_workers[id];
    for (;;) {
        if (sceKernelWaitSema(w->wake_sema, 1, NULL) < 0) break;
        __sync_synchronize();
        CycVitaJobFn fn = w->fn;
        void *ctx = w->ctx;
        if (fn) fn(ctx);
        __sync_synchronize();
        sceKernelSignalSema(w->done_sema, 1);
    }
    return 0;
}

static void vita_workers_init(void)
{
    if (s_workers_ready) return;
    /* Keep the main emulation thread pinned to Core 0 so L1 caches stay warm. */
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0);
    static const int masks[2] = { SCE_KERNEL_CPU_MASK_USER_1, SCE_KERNEL_CPU_MASK_USER_2 };
    static const char *names[2] = { "mm3_core1", "mm3_core2" };
    static const char *wsem[2] = { "mm3_w1", "mm3_w2" };
    static const char *dsem[2] = { "mm3_d1", "mm3_d2" };
    int ok = 0;
    for (int i = 0; i < 2; ++i) {
        VitaWorker *w = &s_workers[i];
        memset(w, 0, sizeof(*w));
        w->wake_sema = sceKernelCreateSema(wsem[i], 0, 0, 1, NULL);
        w->done_sema = sceKernelCreateSema(dsem[i], 0, 0, 1, NULL);
        if (w->wake_sema < 0 || w->done_sema < 0) continue;
        w->thid = sceKernelCreateThread(names[i], vita_worker_entry, 0x10000100, 0x20000, 0, masks[i], NULL);
        if (w->thid < 0) continue;
        int id = i;
        if (sceKernelStartThread(w->thid, sizeof(id), &id) >= 0) {
            w->ready = true;
            ++ok;
        }
    }
    s_workers_ready = (ok == 2);
}

bool cyc_vita_workers_ready(void) { return s_workers_ready; }

void cyc_vita_worker_submit(int worker, CycVitaJobFn fn, void *ctx)
{
    if (!fn) return;
    if (!s_workers_ready || (unsigned)worker >= 2u || !s_workers[worker].ready) {
        fn(ctx);
        return;
    }
    VitaWorker *w = &s_workers[worker];
    if (w->busy) cyc_vita_worker_wait(worker);
    w->fn = fn;
    w->ctx = ctx;
    w->busy = true;
    __sync_synchronize();
    sceKernelSignalSema(w->wake_sema, 1);
}

void cyc_vita_worker_wait(int worker)
{
    if ((unsigned)worker >= 2u) return;
    VitaWorker *w = &s_workers[worker];
    if (!w->busy) return;
    sceKernelWaitSema(w->done_sema, 1, NULL);
    __sync_synchronize();
    w->busy = false;
}

typedef struct {
    CycVitaRangeFn fn;
    void *ctx;
    int start, end;
} VitaRangeJob;

static void vita_range_trampoline(void *arg)
{
    VitaRangeJob *j = (VitaRangeJob *)arg;
    j->fn(j->start, j->end, j->ctx);
}

void cyc_vita_parallel_for(int count, CycVitaRangeFn fn, void *ctx)
{
    if (!fn || count <= 0) return;
    if (!s_workers_ready || count < 6) {
        fn(0, count, ctx);
        return;
    }
    int s1 = count / 3;
    int s2 = (count * 2) / 3;
    VitaRangeJob j0 = { fn, ctx, 0, s1 };
    VitaRangeJob j1 = { fn, ctx, s1, s2 };
    cyc_vita_worker_submit(0, vita_range_trampoline, &j0);
    cyc_vita_worker_submit(1, vita_range_trampoline, &j1);
    fn(s2, count, ctx);
    cyc_vita_worker_wait(0);
    cyc_vita_worker_wait(1);
}

const char *cyc_vita_data_dir(void)
{
    return CYC_VITA_DATA_DIR;
}

const char *cyc_vita_data_path(char *out, size_t cap, const char *rel)
{
    if (!out || !cap) return "";
    if (!rel || !*rel) snprintf(out, cap, "%s", CYC_VITA_DATA_DIR);
    else snprintf(out, cap, "%s/%s", CYC_VITA_DATA_DIR, rel);
    return out;
}

static void mkdir_recursive(const char *path)
{
    if (!path || !*path) return;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = 0;

    char *p = strchr(tmp, ':');
    p = p ? p + 1 : tmp;
    if (*p == '/') ++p;
    for (; *p; ++p) {
        if (*p == '/') {
            *p = 0;
            sceIoMkdir(tmp, 0777);
            *p = '/';
        }
    }
    sceIoMkdir(tmp, 0777);
}

static bool copy_file_if_missing_or_different(const char *src, const char *dst)
{
    SceIoStat st_src, st_dst;
    if (sceIoGetstat(src, &st_src) < 0) return false;
    if (sceIoGetstat(dst, &st_dst) >= 0 && st_dst.st_size == st_src.st_size) {
        /* Keep user-modified files of same size? For manifests, compare bytes
         * only when small so bundled mod upgrades always propagate cleanly. */
        if (st_src.st_size <= 65536) {
            FILE *fa = fopen(src, "rb");
            FILE *fb = fopen(dst, "rb");
            bool same = false;
            if (fa && fb) {
                size_t sz = (size_t)st_src.st_size;
                uint8_t *ba = (uint8_t *)malloc(sz ? sz : 1);
                uint8_t *bb = (uint8_t *)malloc(sz ? sz : 1);
                if (ba && bb && fread(ba, 1, sz, fa) == sz && fread(bb, 1, sz, fb) == sz)
                    same = memcmp(ba, bb, sz) == 0;
                free(ba);
                free(bb);
            }
            if (fa) fclose(fa);
            if (fb) fclose(fb);
            if (same) return true;
        } else {
            return true;
        }
    }

    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    uint8_t buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static void sync_dir_tree(const char *src_dir, const char *dst_dir)
{
    SceUID dfd = sceIoDopen(src_dir);
    if (dfd < 0) return;
    mkdir_recursive(dst_dir);
    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    while (sceIoDread(dfd, &ent) > 0) {
        if (!strcmp(ent.d_name, ".") || !strcmp(ent.d_name, "..")) continue;
        char s[1024], d[1024];
        snprintf(s, sizeof(s), "%s/%s", src_dir, ent.d_name);
        snprintf(d, sizeof(d), "%s/%s", dst_dir, ent.d_name);
        if (SCE_S_ISDIR(ent.d_stat.st_mode)) {
            sync_dir_tree(s, d);
        } else {
            copy_file_if_missing_or_different(s, d);
        }
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(dfd);
}

void cyc_vita_init(void)
{
    if (s_vita_initialized) return;
    s_vita_initialized = true;

    /* Boost Vita clocks to native max for locked 60 FPS with widescreen & mods. */
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    /* Enable analog sticks + front and rear touch panels. */
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchEnableTouchForce(SCE_TOUCH_PORT_FRONT);
    sceTouchEnableTouchForce(SCE_TOUCH_PORT_BACK);

    /* Create writable directories under ux0:/data/<title>/. */
    char dir[1024];
    mkdir_recursive(CYC_VITA_DATA_DIR);
    mkdir_recursive(cyc_vita_data_path(dir, sizeof(dir), "saves"));
    mkdir_recursive(cyc_vita_data_path(dir, sizeof(dir), "mods"));
    mkdir_recursive(cyc_vita_data_path(dir, sizeof(dir), "mods/packages"));
    mkdir_recursive(cyc_vita_data_path(dir, sizeof(dir), "screenshots"));
    mkdir_recursive(cyc_vita_data_path(dir, sizeof(dir), "diagnostics"));

    /* Stage bundled read-only mod packages from app0:/mods/packages into the
     * writable ux0:/data/.../mods/packages so mod_runtime has a single writable
     * root for both packages and state.toml. */
    sync_dir_tree("app0:/mods/packages", cyc_vita_data_path(dir, sizeof(dir), "mods/packages"));

    /* Pin main emulation thread to Core 0 and spawn persistent workers on Cores 1 and 2. */
    vita_workers_init();
}

int cyc_vita_rename(const char *src, const char *dst)
{
    if (!src || !dst) return -1;
    if (rename(src, dst) == 0) return 0;
    /* Vita's sceIoRename refuses to overwrite an existing destination file. */
    remove(dst);
    return rename(src, dst);
}

static bool has_nes_extension(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    char ext[8];
    size_t i = 0;
    for (++dot; *dot && i + 1 < sizeof(ext); ++dot, ++i)
        ext[i] = (char)tolower((unsigned char)*dot);
    ext[i] = 0;
    return !strcmp(ext, "nes") || !strcmp(ext, "fds") || !strcmp(ext, "qd");
}

static uint32_t fnv1a_32(const uint8_t *data, size_t len)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; ++i) h = (h ^ data[i]) * 16777619u;
    return h;
}

static bool rom_matches_program(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz <= 16 || sz > 8 * 1024 * 1024) {
        fclose(f);
        return false;
    }
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return false;
    }
    bool read_ok = fread(buf, 1, (size_t)sz, f) == (size_t)sz;
    fclose(f);
    if (!read_ok) {
        free(buf);
        return false;
    }
    NesCartInfo info;
    bool match = false;
    if (nes_cart_image(buf, (size_t)sz, &info) && info.prg_size > 0 &&
        info.data_offset + info.prg_size <= (size_t)sz) {
        uint32_t prg_hash = fnv1a_32(buf + info.data_offset, info.prg_size);
        if (cyc_native_prg_hash == 0 || prg_hash == cyc_native_prg_hash) {
            match = true;
        }
#ifdef CYC_MULTI_PROGRAM
        if (!match && cyc_native_program_select(prg_hash)) match = true;
#endif
    }
    free(buf);
    return match;
}

static bool scan_dir_for_rom(const char *dir, char *out, size_t cap, char *fallback, size_t fallback_cap)
{
    SceUID dfd = sceIoDopen(dir);
    if (dfd < 0) return false;
    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    bool found = false;
    while (sceIoDread(dfd, &ent) > 0) {
        if (!SCE_S_ISDIR(ent.d_stat.st_mode) && has_nes_extension(ent.d_name)) {
            char cand[1024];
            snprintf(cand, sizeof(cand), "%s/%s", dir, ent.d_name);
            if (rom_matches_program(cand)) {
                snprintf(out, cap, "%s", cand);
                found = true;
                break;
            }
            if (fallback && !fallback[0]) snprintf(fallback, fallback_cap, "%s", cand);
        }
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(dfd);
    return found;
}

bool cyc_vita_find_rom(char *out, size_t cap)
{
    if (!out || !cap) return false;
    out[0] = 0;

    char fallback[1024] = "";
    char dir[1024];

    /* 1. User-provided ROM in ux0:/data/<title>/ (preferred). */
    if (scan_dir_for_rom(CYC_VITA_DATA_DIR, out, cap, fallback, sizeof(fallback))) return true;

    /* 2. Optional roms/ subfolder. */
    cyc_vita_data_path(dir, sizeof(dir), "roms");
    if (scan_dir_for_rom(dir, out, cap, fallback, sizeof(fallback))) return true;

    /* 3. Optional bundled ROM inside app0:/ for self-contained personal builds. */
    if (rom_matches_program("app0:/rom.nes")) {
        snprintf(out, cap, "app0:/rom.nes");
        return true;
    }
    if (scan_dir_for_rom("app0:", out, cap, fallback, sizeof(fallback))) return true;

    /* 4. If a .nes file exists with a different hash (e.g. wrong dump), return
     *    it so the standard verifier can show a specific mismatch error. */
    if (fallback[0]) {
        snprintf(out, cap, "%s", fallback);
        return true;
    }
    return false;
}

static void draw_pixel_text(SDL_Renderer *ren, int x, int y, int scale, const char *text)
{
    for (; *text; ++text) {
        char c = *text;
        if (c == '\n') continue;
        const uint8_t *g = cyc_overlay_glyph((char)toupper((unsigned char)c));
        if (g) {
            for (int r = 0; r < 5; ++r) {
                for (int col = 0; col < 3; ++col) {
                    if (g[r] & (4 >> col)) {
                        SDL_Rect px = { x + col * scale, y + r * scale, scale, scale };
                        SDL_RenderFillRect(ren, &px);
                    }
                }
            }
        }
        x += 4 * scale;
    }
}

bool cyc_vita_missing_rom_screen(const char *game_title, const char *detail)
{
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0)
        return false;

    SDL_Window *win = SDL_CreateWindow(game_title ? game_title : "Mega Man 3 Recomp",
                                       0, 0, 960, 544, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren) {
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }

    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            pad = SDL_GameControllerOpen(i);
            if (pad) break;
        }
    }

    bool rescan = false;
    bool running = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                    rescan = true;
                    running = false;
                } else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B ||
                           ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                    rescan = false;
                    running = false;
                }
            }
        }

        /* Dark blue Mega Man themed backdrop. */
        SDL_SetRenderDrawColor(ren, 12, 20, 38, 255);
        SDL_RenderClear(ren);

        SDL_Rect panel = { 48, 48, 864, 448 };
        SDL_SetRenderDrawColor(ren, 20, 34, 62, 255);
        SDL_RenderFillRect(ren, &panel);
        SDL_SetRenderDrawColor(ren, 88, 176, 255, 255);
        SDL_RenderDrawRect(ren, &panel);

        SDL_SetRenderDrawColor(ren, 110, 210, 255, 255);
        draw_pixel_text(ren, 84, 84, 4, game_title ? game_title : "MEGA MAN 3 RECOMP");

        SDL_SetRenderDrawColor(ren, 255, 200, 90, 255);
        draw_pixel_text(ren, 84, 146, 3, "ROM IMAGE NOT FOUND");

        SDL_SetRenderDrawColor(ren, 230, 236, 245, 255);
        draw_pixel_text(ren, 84, 204, 2, "COPY YOUR MEGA MAN 3 (USA) .NES ROM TO:");
        SDL_SetRenderDrawColor(ren, 120, 255, 170, 255);
        draw_pixel_text(ren, 84, 238, 3, CYC_VITA_DATA_DIR "/");

        SDL_SetRenderDrawColor(ren, 180, 198, 224, 255);
        draw_pixel_text(ren, 84, 294, 2, "ANY .NES FILENAME IS ACCEPTED (NORTH AMERICAN");
        draw_pixel_text(ren, 84, 318, 2, "MAPPER 4 DUMP, CRC32 603AAA57).");
        if (detail && *detail) {
            SDL_SetRenderDrawColor(ren, 255, 130, 120, 255);
            draw_pixel_text(ren, 84, 356, 2, detail);
        }

        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        draw_pixel_text(ren, 84, 434, 3, "[X] CROSS: RESCAN    [O] CIRCLE: EXIT");

        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }

    if (pad) SDL_GameControllerClose(pad);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return rescan;
}

void cyc_vita_poll_touch(CycVitaTouchState *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));

    SceTouchData back;
    memset(&back, 0, sizeof(back));
    if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &back, 1) > 0) {
        for (unsigned i = 0; i < back.reportNum; ++i) {
            /* Back touch panel range is roughly 0..1919 in X. */
            if (back.report[i].x < 960) out->rear_left = true;
            else out->rear_right = true;
        }
    }

    SceTouchData front;
    memset(&front, 0, sizeof(front));
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &front, 1) > 0) {
        for (unsigned i = 0; i < front.reportNum; ++i) {
            /* Top-right corner of the 1920x1088 front touch panel. */
            if (front.report[i].x >= 1640 && front.report[i].y <= 240)
                out->front_top_right = true;
        }
    }
}

#endif /* __vita__ */
