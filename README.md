# Cruis'n Exotica Recomp (v1.0.3)

A native PC static recompilation of **Cruis'n Exotica (USA, Nintendo 64)** built with [N64Recomp](https://github.com/N64Recomp/N64Recomp), SDL2, OpenGL 3.3 Core, and Mupen64Plus RSP-HLE (`N_Audio`).

> **Legal Notice:** This repository contains **zero copyrighted Nintendo 64 game data, ROMs, textures, audio samples, or generated game C code**. You must supply your own legally obtained **Cruis'n Exotica (USA)** `.z64`, `.v64`, or `.n64` ROM (16 MiB, Game ID `NXOE`, SHA-256 `d26ecb1b3a3dc965acc1063cc243ab573bf5ffca310e96aff2f6d2265a49f0b1`).

---

## Highlights (v1.0.3)

- **Native 4K UHD & 16:9 Widescreen OpenGL 3.3 Core Renderer** — Supports Cruis'n Exotica's 640×480 Expansion Pak Hi-Res mode and scales cleanly from 240p Classic to **4K UHD (3840×2160)** with **4× MSAA**, 4× directional HD super-resolution, authentic N64 split-TMEM `RGBA32` & `G_RM_XLU_SURF` alpha blending, and custom PNG HD texture packs (`textures/`).
- **Smooth 60 FPS GPU Motion Interpolation** — Silky 60 FPS motion while preserving authentic N64 gameplay speed, physics, and audio timing (or toggle classic 30 FPS).
- **Fullscreen by Default** — Launches directly into borderless fullscreen (`F11` or `Alt+Enter` toggles Windowed/Fullscreen; `F12` saves BMP screenshots).
- **Custom Cruis'n Exotica 3D Metallic 4K Menu** — Bespoke emerald-teal, obsidian, molten-gold & neon sunset metallic interface powered by resolution-independent GPU **SDF fonts** (crisp all the way to 4K UHD).
- **Playable Album Music Player (Jukebox)** — Listen to all **10 official N64 N_Audio soundtrack tracks** (including *Exotica*, *Speed Loop*, *Funky Sea*, *Booty Shaker*, *Fierce Rave*, and *Caribbean*) directly through the game's real `n_aspMain` audio engine in **Album Auto-Next** or **Repeat Track** mode (`P`: Play Album, `M`/`R`: Toggle Mode, `Left`/`Right`: Prev/Next) with a live track progress bar, "Up Next" readout, and an animated 24-band metallic equalizer.
- **v1.0.3 Fixes** — Fixed silent Jukebox playback while the ESC menu was open (unpausing the 2-slot AI DMA FIFO for live Jukebox playback while cleanly pausing the main game thread so the N_Audio thread + `func_80004540` stream full-volume 22,050 Hz stereo music) and upgraded the Jukebox into a continuous **Playable Album** with automatic track-to-track progression, live elapsed/total progress bar, and Album/Repeat mode toggle.
- **Save-Safe Unlockables Sub-Menu** — Temporarily toggle **All 12 Exotic Worlds (36 Track Segments)**, **All 28 Playable Vehicles (12 Starter + 16 Secret)**, and **Exotic Mode (Default / Wacky / Insane)** via native RAM flags without ever modifying your persistent career `cruisn_exotica.eep` save.
- **Illustrated "About the Game" Encyclopedia** — 4 tabs covering Exotic Tour history, Riptide Music / N_Audio soundtrack guide, Arcade (1999) vs. N64 (2000) vs. Recomp v1.02 comparison, and full Driving/Stunt/Control instructions with custom 16:9 artwork and auto-captured gameplay previews.
- **v1.0.2 Fixes** — Authentic N64 partial-screen clear framebuffer preservation (keeping all 4 available cars on top of Car Select permanently visible), non-repeating `G_TEXRECT` UV clamping + 3-pass transparent-RGB cleanup (removing wrap seams and faint boxes on Transmission Select `AUTO`/`MANUAL` and the driving speedometer/gear indicator), and a 2D NTSC CRT black-pedestal toe that unifies the 4-quadrant Automatic & Manual shifter circles into one seamless graphic.
- **v1.0.1 Fixes** — Hardware-accurate 2-slot N64 AI DMA FIFO timing (restoring exact 1.00× N64 music & SFX tempo at 22,050 Hz), Midway FontGen atlas grid-line stripping + sub-rect UV clamping (eliminating white/tinted boxes around menu and HUD characters), and accurate N64 1-cycle `G_FILLRECT` combiner behavior (removing the stray white square on Transmission Select).
- **Full Controller & Keyboard Support** — Plug-and-play Xbox / PlayStation / Nintendo / generic SDL2 gamepads plus responsive keyboard bindings and persistent 4Kbit EEPROM saves (`cruisn_exotica.eep`).

---

## Quick Start (Portable Releases)

1. Download the release archive for your platform (`cruisn-exotica-recomp-v1.0.3-windows-x64.zip` or `cruisn-exotica-recomp-v1.0.3-linux-x64.tar.gz`) from [Releases](https://github.com/Sjikkenjus1313/cruisn-exotica-recomp/releases).
2. Extract the archive and place your legal **Cruis'n Exotica (USA)** ROM (`.z64`, `.v64`, or `.n64`) in the `./rom/` subfolder or alongside `CruisnExotica.exe` / `CruisnExotica`.
3. Launch `CruisnExotica.exe` (Windows — portable, all 6 runtime DLLs bundled) or `./CruisnExotica` (Linux).
   - You can also specify a custom ROM path: `CruisnExotica --rom /path/to/rom.z64`

---

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Steer | `Arrows` / `WASD` | Left Stick / D-Pad |
| Gas / Wheelie & Stunt (`2×`) | `Up` / `Space` / `Z` | `A` / `RT` |
| Brake / Reverse | `Down` / `X` | `B` / `X` / `LT` |
| Nitro Boost (N2O) / Horn | `Q` / `E` | `LB` / `RB` |
| Change Camera | `Shift` | `Y` |
| In-Race Radio Station | `C` / `V` | `C-Up` / `C-Down` |
| Start / Pause | `Enter` | `Start` |
| Open Recomp 4K Menu | `F1` / `Esc` | `Back + Start` |
| Fullscreen / Screenshot | `F11` (`Alt+Enter`) / `F12` | — |

---

## Building from Source

### Prerequisites
- Your own legal **Cruis'n Exotica (USA)** ROM placed in the repository root or `./rom/`
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) binary (set `N64RECOMP_BIN=/path/to/N64Recomp` or place on `PATH`)
- Python 3.10+, GCC/G++ (C++17), SDL2 (`libsdl2-dev` on Linux; MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-SDL2` on Windows)

### Build Commands
```bash
# Linux x64
python3 build.py

# Windows x64 portable (via MSYS2 UCRT64)
python3 build.py --windows
```

---

## Credits & Licensing

- **Project License:** GNU General Public License v2.0 or later ([LICENSE](LICENSE)).
- **Third-Party Components:** See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) (Mupen64Plus RSP-HLE `N_Audio`, N64Recomp, SDL2).
- *Cruis'n Exotica* is © 1999–2000 Midway / Nintendo / Gratuitous Games Inc. This is an independent, non-commercial static recompilation engine requiring a user-supplied original ROM.
