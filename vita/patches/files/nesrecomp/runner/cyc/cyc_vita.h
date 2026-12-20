/*
 * cyc_vita.h - PlayStation Vita platform integration for the NESRecomp cycle host.
 *
 * Manages Vita-specific runtime directories (ux0:/data/<title>/ for writable
 * config, saves, mods, diagnostics, screenshots; app0:/ for read-only bundled
 * assets), clock frequencies, touch/rear-touch sampling, ROM auto-discovery,
 * and the missing-ROM guidance screen.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __vita__

#ifndef CYC_VITA_DATA_DIR
#define CYC_VITA_DATA_DIR "ux0:/data/MegaMan3Recomp"
#endif

/* Initialize Vita clocks, input/touch sampling, writable data directories,
 * and sync any bundled app0:/mods/packages into the writable mods folder. */
void cyc_vita_init(void);

/* Writable data root (e.g. "ux0:/data/MegaMan3Recomp", no trailing slash). */
const char *cyc_vita_data_dir(void);

/* Build "<vita_data_dir>/<rel>" into `out` and return `out`. */
const char *cyc_vita_data_path(char *out, size_t cap, const char *rel);

/* Safe rename on ux0: where sceIoRename fails if dst already exists. */
int cyc_vita_rename(const char *src, const char *dst);

/* Auto-discover a compatible .nes ROM in ux0:/data/<title>/,
 * ux0:/data/<title>/roms/, or app0:/. Verifies cartridge PRG hash against the
 * compiled program when possible. Returns true and fills `out` if found. */
bool cyc_vita_find_rom(char *out, size_t cap);

/* Show an on-screen SDL2 message explaining where to copy the ROM when no
 * matching .nes file is found. Returns true if the player pressed Cross to
 * rescan, false if they chose to exit. */
bool cyc_vita_missing_rom_screen(const char *game_title, const char *detail);

/* Rear touchpad state (normalized left/right half active flags). */
typedef struct CycVitaTouchState {
    bool rear_left;
    bool rear_right;
    bool front_top_right;
} CycVitaTouchState;

void cyc_vita_poll_touch(CycVitaTouchState *out);

/* 3-core worker pool pinned to Vita user cores 1 and 2 (main thread on core 0). */
typedef void (*CycVitaJobFn)(void *ctx);
typedef void (*CycVitaRangeFn)(int start, int end, void *ctx);

bool cyc_vita_workers_ready(void);
void cyc_vita_worker_submit(int worker, CycVitaJobFn fn, void *ctx);
void cyc_vita_worker_wait(int worker);
void cyc_vita_parallel_for(int count, CycVitaRangeFn fn, void *ctx);

/* Wait for any in-flight async PPU scanline rasterization to finish. */
void cyc_vita_ppu_flush(void);

#endif /* __vita__ */

#ifdef __cplusplus
}
#endif
