# ZZTris for ModRetro Chromatic (`zztris-chromatic.gbc`)

A self-contained, hardware-ready **Game Boy Color (`.gbc`)** cartridge port of `zztris` built for the **ModRetro Chromatic** (and any GBC / Analogue Pocket / EverDrive / emulator).

- **ROM File:** [`zztris-chromatic.gbc`](./zztris-chromatic.gbc)
- **Cartridge Spec:** `64 KB` ROM · `MBC5 + RAM + BATTERY (0x1B)` · `8 KB` Battery SRAM · `CGB Double-Speed (8.38 MHz)` · Hardware OAM Sprites (`OBJ 0–7`)

## Features (100% On-Cartridge)
- **6 Game Modes:** `MARATHON`, `SPRINT 40L`, `ULTRA 2MIN`, `CHEESE 18` (garbage digger), `ZEN 0G`, and `PC TRAINER`
- **4-Page On-Cartridge `OPTIONS` Menu** (saved to Battery SRAM):
  - **1/4 Handling:** `DAS` (3–15F), `ARR` (`0F` instant wall-slam to `6F`), `Soft Drop` (`INST` to `6F`), `DCD`, `Lock Delay`, `Lock Resets`
  - **2/4 Ruleset:** `ROT SYS` (`SRS+` / `SRS` / `CLSC`), `SPIN DET` (`ALL` / `TSPN` / `OFF`), `180°`, `Hold`, `Next Count` (0–3), `Bag RNG` (`7BAG` / `14BG` / `PURE`), `Start Level` (1–15)
  - **3/4 Display & Audio:** `Ghost`, `Grid`, `Callout Speed` (`FAST`/`NORM`/`LONG`/`OFF`), `Palette` (`CHRM`/`NEON`/`PSTL`/`DMG`), `SFX`, `Music` (hardware APU Korobeiniki)
  - **4/4 Presets:** `JSTRIS DEFAULT`, `0-ARR SPEED`, `TETR.IO STYLE`, `GUIDELINE SRS`, `RETRO GAME BOY`, `CLEAR SAVED PBS`
- **TETR.IO Tables & Callouts:** B2B chains & Surge, Combo attack table + ascending APU combo scale, Perfect Clear table (`ALL CLR!`), T-Spins (`TSM/TSS/TSD/TST`), and All-Spins (`I/S/Z/J/L`)
- **Native 8-Step On-Cartridge Undo:** Pause → `UNDO` or `SELECT + B` chord

## Chromatic Controls
| Button | In-Game | Menus |
|---|---|---|
| D-Pad `←` / `→` | Move Left / Right | Adjust Option |
| D-Pad `↓` | Soft Drop | Cursor Down |
| D-Pad `↑` | Hard Drop | Cursor Up |
| `A` | Rotate CW | Confirm / Toggle |
| `B` | Rotate CCW | Back / Save |
| `A + B` | Rotate 180° | — |
| `SELECT` | Hold Piece | Next Options Page |
| `SELECT + B` | Undo Piece | — |
| `START` | Pause / Options | Confirm / Save |

## Flashing to a ModRetro Chromatic
- **SD Flash Cart (EverDrive-GB X7 / EZ-Flash Jr):** Copy `zztris-chromatic.gbc` onto your microSD card and launch.
- **USB Flash Cart (ModRetro Cart / Codex Cart / insideGadgets MBC5):** Flash `zztris-chromatic.gbc` using **FlashGBX** + a **GBxCart RW** / **Joey Jr**, or over USB-C via Chromatic Developer Mode / `chromatic-flashgbx-fpga`.

## Building from Source
Requires [GBDK-2020](https://github.com/gbdk-2020/gbdk-2020):
```bash
make
```
