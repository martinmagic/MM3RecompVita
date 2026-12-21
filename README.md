# MM3RecompVita

> _Based on the [nesrecomp](https://github.com/mstan/nesrecomp) static recompilation framework._

Native **PlayStation Vita** static recompilation port (Title ID `MM3R00001`) running at **60 FPS** with 3-core parallelization (Core 0: 6502 CPU, Cores 1 & 2: async PPU tile fetching/rasterization, widescreen compositing, NEON RGB565 texture upload, and audio mixing/resampling).

## Building & Installing on PS Vita

This repository is **source-only** (no prebuilt VPK releases, ROMs, or copyrighted game assets are distributed). Build your own `.vpk` locally using your legally obtained North American `.nes` ROM (CRC32 `603AAA57`, Mapper 4).

### Prerequisites
- [VitaSDK](https://vitasdk.org/) installed (default `/usr/local/vitasdk`, or set `VITASDK=/path/to/vitasdk`)
- `git`, CMake 3.20+, a host C/C++ compiler (`gcc`/`clang`), and Python 3.11+ with Pillow (`python3-pillow` or `pip install pillow`)

### Build the VPK

**Option A — Clone from Git (recommended):**
```sh
git clone --recursive https://github.com/martinmagic/MM3RecompVita.git
cd MM3RecompVita
./tools/build-vita.sh "/path/to/rom.nes"
```

**Option B — From a GitHub Release source archive (`.zip` / `.tar.gz`):**
```sh
cd MM3RecompVita-1.0.0
bash ./tools/build-vita.sh "/path/to/rom.nes"
```

> **Note:** GitHub Release source archives do not include git submodules (`nesrecomp` and `recomp-ui`). `tools/build-vita.sh` automatically runs `tools/fetch_submodules.py` to fetch the exact pinned submodules via `git` before applying the Vita patches.

### Build Options
- `--bundle-rom` — embeds your ROM as `app0:/rom.nes` inside the VPK (personal builds only)
- `--quick` — faster build with lighter optimization
- `--debug` — debug build
- `--build-dir DIR` — custom output directory (default: `build-vita`)

### What `tools/build-vita.sh` Does
1. Fetches missing submodules if needed and applies the PS Vita patches in `vita/patches/`.
2. Builds the host `NESRecomp` code generator (`build-vita-host/`), translates the 6502 ROM into C, generates original open-source LiveArea artwork, cross-compiles for ARM Cortex-A9 via VitaSDK, and packages **`build-vita/MM3RecompVita.vpk`** (with **no ROM bundled inside** by default).

### Installing on PS Vita
1. Copy `build-vita/MM3RecompVita.vpk` to your PS Vita and install it via **VitaShell**.
2. Unless you built with `--bundle-rom`, copy your `.nes` ROM (any filename ending in `.nes`) to `ux0:/data/MM3RecompVita/` (or `ux0:/data/MM3RecompVita/roms/`).
3. Launch **MM3 Recomp** from the LiveArea.

## Default Vita Controls

| Input | Action |
|---|---|
| **D-Pad / Left Stick** | Move |
| **✕ (Cross)** | Jump (A) |
| **□ (Square)** | Shoot (B) |
| **L / R** | Quick weapon switch |
| **START / SELECT** | Pause / Inventory & Select |
| **SELECT + START** or **Top-Right Front Touch** | Open in-game menu (Graphics, Widescreen, Mods, Controls, Save States) |
| **Right Stick / Rear Touch** | Configurable in the in-game Controls menu |

## Features

- **16:9 Widescreen** (adaptive Fit), **Remove sprite flicker**, and **Reduce slowdown** enabled by default
- **Save States** (`ux0:/data/MM3RecompVita/saves/`) and **Rewind**
- **Quick weapon switching** (L / R) to cycle through acquired weapons and Rush helpers
- **Full Dear ImGui in-game menu** with PlayStation button glyphs and live input remapping
- **Optional Mods** (enabled in the in-game Mods menu):
  - **Proto Man** — Select character swap, airborne front shield, double incoming damage, two uncharged shots (or visual reskin option)
  - **Charged Mega Buster** — adds verified MM4 half/full charge shots and sound effects when you supply your own local Mega Man 4 (USA) ROM in the mod's resource setting
  - **Co-op** — optional local co-op mode (online netplay is disabled by default on Vita; pass `-DNESRECOMP_VITA_NETPLAY=ON` to enable experimentally)

## Architecture

This is a **static recompiler**, not an emulator. The original 6502 machine code is translated to C at build time, then cross-compiled to native ARM Cortex-A9 code for PlayStation Vita via VitaSDK. The NES PPU, APU, and MMC3 mapper are simulated by the runner library.

- **Mapper**: MMC3 (Mapper 4) with PRG/CHR bank switching and scanline IRQ
- **Framework**: [nesrecomp](https://github.com/mstan/nesrecomp) — shared cycle-accurate NES recompilation framework
- `game.toml` / `cyc_seeds.txt` — recompiler configuration and cycle coverage seeds
- `cycle_extras.c` and `mm3_*.c` — game-specific additions (widescreen, quick weapon switch, Proto Man, charge shot, co-op)
- `vita/patches/` — PS Vita platform integration, 3-core threading, and NEON RGB565 upload patches
- `nesrecomp/` & `recomp-ui/` — pinned framework and UI submodules

## License

For this project's code covered by the [PolyForm Noncommercial License](LICENSE),
[PERMISSIONS.md](PERMISSIONS.md) grants standing permission for voluntary
donations, sponsorships, and advertising revenue, including support for broader
development initiatives. Payment must not buy access to the software, games
built with it, or their updates, features, or game content, including early access.

Matthew Stanley has authority from the relevant copyright holders to grant
these permissions for the project's PolyForm-covered code. Third-party
components and code explicitly licensed under other terms retain those terms.

PolyForm Noncommercial 1.0.0 — see [`LICENSE`](LICENSE). Third-party
components retain their own licenses.

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp &amp; recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
