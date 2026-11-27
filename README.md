# ZZTris for ModRetro Chromatic (`zztris-chromatic.gbc`)

A 100% self-contained, hardware-ready **Game Boy Color (`.gbc`)** modern stacker cartridge engineered for the **ModRetro Chromatic** (and compatible with real Game Boy Color hardware, Analogue Pocket, EverDrive-GB X7, EZ-Flash Junior, and cycle-accurate GBC emulators).

Everything — all 6 game modes, 4-page on-cartridge `OPTIONS` menu, 3 rotation systems, TETR.IO-style B2B/Combo/Perfect Clear/All-Spin tables, 8-step native WRAM Undo, 4 hardware CGB color palettes, real Game Boy APU chiptune music, and Battery SRAM saves — lives directly inside the **`64 KB` `.gbc` ROM** with zero external dependencies.

---

## Quick Download & Cartridge Specs

- **Flash-ready ROM:** [`zztris-chromatic.gbc`](./zztris-chromatic.gbc)
- **SHA-256:** `662238f4434b50c40ed354d01f5e548c5e98786c8186341ed64d17cbdb57d484`

| Hardware Spec | Value |
|---|---|
| Target System | ModRetro Chromatic / Game Boy Color (`CGB_FLAG_SUPPORTED`) |
| CPU Mode | CGB Double-Speed (`8.38 MHz` via `cpu_fast()`) |
| Mapper / Cart Type | `MBC5 + RAM + BATTERY` (`0x1B`) |
| ROM Size | `64 KB` (4 banks) |
| Battery SRAM | `8 KB` (`0xA000–0xBFFF`, auto-saves all options + personal bests) |
| Active Piece Renderer | Hardware OAM Sprites (`OBJ 0–7`, zero BG VRAM writes on move/rotate) |
| Audio | Real Game Boy APU (`Ch1` SFX & ascending combo scale, `Ch2` Korobeiniki BGM, `Ch4` drop thud) |

---

## Flashing Guide (ModRetro Chromatic & Real Hardware)

Because `zztris-chromatic.gbc` uses the standard **`MBC5 + 8 KB Battery SRAM`** cartridge layout, it works natively on ModRetro's own flash cartridges as well as standard GBC flash carts.

### Method 1 — Multi-Game SD Flash Cart (Easiest)
Works with **EverDrive-GB X7**, **EverDrive-GB X5**, or **EZ-Flash Junior**:
1. Download [`zztris-chromatic.gbc`](./zztris-chromatic.gbc).
2. Copy it onto your microSD card (e.g., `/GBC/zztris-chromatic.gbc`).
3. Insert the cart into your **ModRetro Chromatic**, power on, and select `zztris-chromatic.gbc`.
4. Your 8 KB SRAM save file (`zztris-chromatic.sav`) is created automatically on the microSD card.

### Method 2 — ModRetro Chromatic USB-C (Codex Cartridge / Developer Mode)
If you own a **ModRetro Chromatic: Codex Edition** (blank rewritable Codex Cartridge) or have Chromatic Developer Mode enabled:
1. Insert your blank **Codex Cartridge** (or rewritable ModRetro cart) into the Chromatic.
   > **Warning:** All retail ModRetro cartridges are rewritable MBC5 flash carts. Flashing overwrites the existing game and save on that cartridge — always dump a backup first if reusing a retail cart.
2. Connect the Chromatic to your PC via **USB-C**.
3. Use ModRetro's Developer Mode / Codex flash tool to write `zztris-chromatic.gbc` directly to the cartridge.

### Method 3 — Dedicated USB Flasher (`GBxCart RW` / `Joey Jr` + `FlashGBX`)
Works with **insideGadgets MBC5 + SRAM/FRAM** blank carts or rewritable **ModRetro** carts:
1. Install **FlashGBX** (Windows/macOS binary or Linux via `pip install FlashGBX`).
2. Plug a **GBxCart RW** (or **Joey Jr**) into USB with your MBC5 flash cart inserted.
3. Open FlashGBX → verify cartridge is detected as `MBC5` → click **Write ROM** → select `zztris-chromatic.gbc`.
4. Once verification passes, pop the cartridge straight into your ModRetro Chromatic.

### Method 4 — Using the Chromatic Itself as a FlashGBX Writer
If you don't own a GBxCart RW, the community FPGA gateware [`fredemmott/chromatic-flashgbx-fpga`](https://github.com/fredemmott/chromatic-flashgbx-fpga) lets the ModRetro Chromatic act as a USB-C FlashGBX cart writer to flash blank carts directly.

---

## Controls

### ModRetro Chromatic Hardware Buttons
| Chromatic Button | In-Game | Title / Pause / Options Menus |
|---|---|---|
| **D-Pad `←` / `→`** | Move Left / Right (with DAS/ARR) | Adjust Option Value |
| **D-Pad `↓`** | Soft Drop (default: Instant) | Cursor Down |
| **D-Pad `↑`** | Hard Drop | Cursor Up |
| **`A`** | Rotate Clockwise (CW) | Confirm / Toggle |
| **`B`** | Rotate Counter-Clockwise (CCW) | Back / Save & Exit |
| **`A + B`** *(chord)* | Rotate 180° *(when `180 ROT: ON`)* | — |
| **`SELECT`** | Hold Piece | Flip Options Page (`1/4` → `4/4`) |
| **`SELECT + B`** *(chord)* | **Native In-ROM Undo** (8-step WRAM) | — |
| **`START`** | Open Pause Menu (`RESUME` / `UNDO` / `RESTART` / `OPTIONS` / `TITLE`) | Confirm / Save & Exit |

### Recommended Desktop Emulator / Keyboard Mapping (Jstris / TETR.IO Layout)
If playing on a PC emulator or Chromatic simulator, bind your keyboard to the Chromatic's hardware buttons like this:
- **`←` / `→`** → D-Pad Left / Right
- **`↓`** → D-Pad Down *(Soft Drop)*
- **`Space`** *(or `W`)* → D-Pad Up *(Hard Drop / Menu Up)*
- **`↑`** *(or `X`)* → `A` *(Rotate CW)*
- **`Z`** → `B` *(Rotate CCW)*
- **`A`** → `A + B` *(180° Rotate)*
- **`Shift`** *(or `C`)* → `SELECT` *(Hold / Next Options Page)*
- **`T`** → `SELECT + B` *(Native In-ROM Undo)*
- **`Enter`** *(or `P` / `Esc`)* → `START` *(Pause / Confirm)*

---

## Game Modes (6 On-Cartridge Modes)

Select any mode from the Title Screen (personal bests for each mode are displayed on row 14 and persisted to Battery SRAM):

1. **`MARATHON`** — Classic progressive speed levels (`START LV` 1–15 up to level 20+) with full TETR.IO scoring, B2B chains, Combos, and Perfect Clears. Tracks **Best Score**.
2. **`SPRINT 40L`** — Clear 40 lines as fast as possible with a live tenths-of-a-second timer (`SS.D` / `M:SS`). Tracks **Best 40L Time**.
3. **`ULTRA 2MIN`** — 2:00 blitz score attack with a live countdown timer (turns red under 15 seconds). Tracks **Best Ultra Score**.
4. **`CHEESE 18`** — 18-line garbage digger race. Spawns 8 messy single-hole garbage rows and refills from the bottom as you dig down until all 18 garbage lines are cleared. Tracks **Best Dig Time**.
5. **`ZEN 0G`** — Zero-gravity endless sandbox with infinite lock time — built for practicing T-Spin/All-Spin setups, finesse, and PC openers alongside native 8-step **Undo**.
6. **`PC TRAINER`** — Zero-gravity Perfect Clear trainer that tracks your consecutive **PC Streak** and saves **Max PCs** to SRAM.

---

## On-Cartridge `OPTIONS` Menu Reference (4 Pages)

Open **`OPTIONS`** from the Title Screen or mid-game via **`START` → `OPTIONS`**.
Press **`SELECT`** (`Shift`) to switch pages, **`←`/`→`** to edit values, and **`B`** (`Z`) or **`START`** (`Enter`) to save to Battery SRAM and return.

### Page `1/4 HANDLING`
| Option | Range | Default | Description |
|---|---|---|---|
| `DAS DELAY` | `3F` – `15F` | `7F` *(~110 ms)* | Delayed Auto-Shift frames before auto-repeat engages (`1F ≈ 16.7 ms` at 60 Hz) |
| `ARR RATE` | `INST` (`0F`) – `6F` | `1F` *(~16 ms)* | Auto-Repeat Rate. **`0F (INST)`** slams the piece straight to the wall in 1 frame |
| `SOFT DROP` | `INST` (`0F`) – `6F` | `INST` (`0F`) | Soft drop speed. **`INST`** drops straight to the stack without locking (Jstris `SD=4`) |
| `DCD CUT` | `0F` – `9F` | `0F` | DAS Cut Delay frames after a piece spawns |
| `LOCK DLY` | `INF`, `15F`, `20F`, `30F`, `45F`, `60F` | `30F` *(500 ms)* | Floor lock delay (`INF` disables automatic floor locking) |
| `LOCK RST` | `0` – `30` *(step 3)* | `15` | Maximum move/rotate lock-delay resets per piece |

### Page `2/4 RULESET`
| Option | Values | Default | Description |
|---|---|---|---|
| `ROT SYS` | `SRS+` · `SRS` · `CLSC` | `SRS+` | **`SRS+`**: TETR.IO/`zztris` symmetric I-kicks + 180° kicks · **`SRS`**: Official Guideline asymmetric I-kicks · **`CLSC`**: No wall kicks |
| `SPIN DET` | `ALL` · `TSPN` · `OFF` | `ALL` | **`ALL`**: All-Spins (immobile `I/S/Z/J/L` + T-Spins, HUD `ASPN`) · **`TSPN`**: T-Spins only (HUD `SRS+`/`SRS`) · **`OFF`**: Spin detection disabled |
| `180 ROT` | `ON` · `OFF` | `ON` | Enables 180° rotation (`A + B` chord) using SRS+ 180° kick tables |
| `HOLD QUE` | `ON` · `OFF` | `ON` | Enables Hold piece (`SELECT`) |
| `NEXT CNT` | `0` – `3` | `3` | Number of pieces shown in the Next queue |
| `BAG RNG` | `7BAG` · `14BG` · `PURE` | `7BAG` | **`7BAG`**: Modern 7-piece bag · **`14BG`**: Double 14-piece bag · **`PURE`**: Pure random |
| `START LV` | `1` – `15` | `1` | Starting level in `MARATHON` mode |

### Page `3/4 DISPLAY`
| Option | Values | Default | Description |
|---|---|---|---|
| `GHOST` | `ON` · `OFF` | `ON` | Hardware OAM sprite ghost piece preview |
| `GRID` | `DOTS` · `OFF` | `DOTS` | Subtle playfield alignment dots |
| `CALLOUT` | `FAST` · `NORM` · `LONG` · `OFF` | `FAST` | On-HUD callout display duration (`FAST` = 35f / ~0.58s, `NORM` = 60f / 1.0s, `LONG` = 95f / 1.6s) |
| `PALETTE` | `CHRM` · `NEON` · `PSTL` · `DMG` | `CHRM` | 4 built-in 8-palette CGB themes: **Chromatic IPS**, **Neon OLED**, **Pastel**, and **Classic DMG Olive** |
| `SFX` | `ON` · `OFF` | `ON` | Game Boy APU sound effects + ascending combo chime |
| `MUSIC` | `ON` · `OFF` | `ON` | Hardware APU Channel 2 Korobeiniki soundtrack (speeds up at Lv 6 & Lv 12) |

### Page `4/4 PRESETS`
1-click ruleset & handling presets (auto-saved to SRAM):
- **`JSTRIS DEFAULT`** — `DAS 7F`, `ARR 1F`, `SD INST`, `SRS+`, `ALL-SPIN`, `FAST` callouts, `CHRM` palette
- **`0-ARR SPEED`** — `DAS 6F`, `ARR 0F` *(instant wall slam)*, `SD INST`, `SRS+`, `ALL-SPIN`
- **`TETR.IO STYLE`** — `DAS 8F`, `ARR 1F`, `SD INST`, `SRS+`, `ALL-SPIN`, `NEON` palette
- **`GUIDELINE SRS`** — `DAS 8F`, `ARR 1F`, `SD 1F`, `SRS` *(official I-kicks)*, `T-SPIN` only, `180 OFF`
- **`RETRO GAME BOY`** — `DAS 10F`, `ARR 3F`, `SD 2F`, `CLSC` *(no kicks)*, `SPINS OFF`, `NO HOLD/GHOST`, `NEXT 1`, `PURE` RNG, `DMG` palette
- **`CLEAR SAVED PBS`** — Resets all stored high scores & personal best times in SRAM

---

## TETR.IO Scoring, B2B, Combo, Spin & Perfect Clear Tables

All scoring and attack values are computed natively inside the `.gbc` ROM (`src/data.h` & `src/main.c`):

| Clear / Trick | HUD Callout | Base Score (`× Level`) | Base Attack | B2B Difficult? |
|---|---|---|---|---|
| Single / Double / Triple | `DBL` / `TRPL` | `100` / `300` / `500` | `0` / `1` / `2` | No |
| **Tetris / Quad (4L)** | `TETR` ↔ `QUAD` | `800` | `4` | **Yes** |
| **T-Spin Zero / Mini** | `TS0` / `TSM0` / `TSM!` / `TSM2` | `400` / `100` / `200` / `400` | `0` / `0` / `0` / `1` | **Yes** *(w/ lines)* |
| **T-Spin Single / Double / Triple** | `TSS!` / `TSD!` / `TST!` | `800` / `1200` / `1600` | `2` / `4` / `6` | **Yes** |
| **All-Spins** (`I/S/Z/J/L` immobile) | `I-SP`/`S-SP`/`Z-SP`/`J-SP`/`L-SP` + `DBL!`/`TRPL`/`QUAD` | `100` / `400` / `800` / `1200` / `1600` | `0` / `1` / `2` / `4` / `5` | **Yes** *(w/ lines)* |
| **Perfect Clear (1L / 2L / 3L / 4L / B2B 4L)** | `ALL ` ↔ `CLR!` | `800` / `1200` / `1800` / `2000` / `3200` | `+10 ATK` | Stacks |

- **Back-to-Back Chains & Surge (`B2B1`..`B2B9`, `BX10+`):**
  - Consecutive difficult clears increment `b2b_chain`, grant a `1.5×` score bonus, and add logarithmic TETR.IO B2B tier attack (`+1` at ×1–2, `+2` at ×3–7, `+3` at ×8–23, `+4` at ×24+).
  - HUD badge escalates color: **Gold** (`B2B1`) → **Orange** (`B2B2–3`) → **Surge Red** (`B2B4+`).
  - Breaking a `B2B4+` chain on a non-difficult clear releases Surge attack bonus. 0-line locks **never** break B2B.
- **Combo Table (`1C!`..`9C!`):**
  - `+50 × combo × level` score, TETR.IO combo attack table (`0, 0, 1, 1, 1, 2, 2, 3, 3, 4, 4, 4, 5...`), and ascending musical notes on Game Boy APU Channel 1.
- **Attack Burst (`+NA!`):** Displayed on Right HUD Row 15 during callouts.

---

## Building From Source

Requires **[GBDK-2020](https://github.com/gbdk-2020/gbdk-2020)** (`v4.3+`, built & verified with `v4.6.0`).

```bash
# Default GBDK path is ~/.local/opt/gbdk (override with GBDK=/path/to/gbdk)
make

# Clean intermediate build artifacts
make clean
```

The build produces a `64 KB` CGB cartridge ROM at `./zztris-chromatic.gbc` with header flags:
```
lcc -Wm-yc -Wm-yt0x1B -Wm-ya1 -Wm-yo4 -Wm-yn"ZZTRIS" -o zztris-chromatic.gbc src/main.c
```

## Repository Layout
```
├── zztris-chromatic.gbc   # Ready-to-flash 64 KB Game Boy Color ROM (MBC5 + 8 KB SRAM)
├── src/
│   ├── main.c             # Self-contained GBC game engine, 6 modes, 4-page menus, SRAM, APU
│   └── data.h             # CGB palettes, 2bpp tiles/font, SRS+/SRS/Classic kicks, TETR.IO tables, BGM
├── Makefile               # GBDK-2020 build script
└── README.md              # Full documentation & Chromatic flashing guide
```
