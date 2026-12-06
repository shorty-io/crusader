# Crusader

**Crusader** is a *Warlords*-style castle defense game for the Commodore Amiga.

Originally written by Shorty in 1986/87 on a humble Amiga 1000, overhauled and polished during 2020–2026. 
Crusader brings fast-paced four-castle arcade action to classic Amiga hardware — from a stock 7 MHz 68000 Amiga 500 
with 512Kb chip- and 512Kb slow-/fastram up to accelerated 68060 machines.

![Crusader In-Game Screenshot](screenshot.png)

---

## Features

- **Classic Four-Castle Defense**: Defend your castle's inner sanctum while deflecting fireballs to breach and destroy the other three castles.
- **Catch, Throw & Bomb Mechanics**:
  - Hold fire to catch an incoming fireball and release it for a double-speed cyclone throw — but don't hold on too long, or the fireball will start eating away at your own castle walls!
  - Launch limited **bombs** to blast through enemy stonework.
  - Survive into Round 3 and beyond for chaotic **two-ball** gameplay.
- **Amiga-Native Graphics**:
  - 32-color (5-bitplane interleaved) OCS/ECS display with true double buffering and Copper-assisted effects.
  - 4 themed battleground landscapes (*Canyon*, *Desert*, *Mountain*, *Volcanic*).
  - Animated title screen featuring storm lightning and a smooth, sub-pixel anti-aliased Gothic scroller.
  - Automatic **PAL (320×256)** and **NTSC (320×200)** support.
- **Adaptive Performance**:
  - Automatically detects CPU model, clock speed, and Chip/Fast RAM.
  - Engages a locked 25 FPS (2× physics sub-step) mode on stock 7 MHz 68000/68010 systems so gameplay speed stays consistent without collision tunneling, while running at full 50/60 FPS on faster CPUs.
- **Sound & Music**:
  - ProTracker MOD soundtrack powered by Frank Wille's `ptplayer` (title, victory, game over, and up to 25 gameplay MOD tracks on hard-disk installations).
  - Sampled sound effects for deflections, stone impacts, fast throws, bells, thunder, and explosions.
- **Configurable Options & Extras**:
  - Selectable **Bounding Box** or **Pixel Perfect** collision detection.
  - Toggleable in-game music, persistent high scores (`Scores`), on-screen FPS counter (`F10`), and an automatic attract/demo mode.
- **Floppy & Hard-Disk Ready**:
  - Includes a Python packager (`build_adf.py`) that creates a bootable 880 KB AmigaDOS floppy image (`Crusader.adf`) or a packed hard-disk folder (`Crusader_HD/`) complete with a Workbench `.info` icon and transparent on-the-fly `CRLZ` (LZSS + delta) asset compression.

---

## Controls

### Title & Options Screen
- **Joystick (Port 2)**, **Keyboard** (Arrow keys + `Space`), or **Mouse (Port 1 + Left Click)** to navigate options and start the game.
- **`Esc`** exits the game back to AmigaDOS / Workbench (works from the title screen and during gameplay).

### In-Game Controls

| Player / Action | Input | Controls |
| :--- | :--- | :--- |
| **Player 1** *(Lower-Left)* | **Joystick (Port 2)** | `Left` / `Right` to move shield • Hold `Fire` to catch, release to fast-throw • `Up` during throw to launch a bomb |
| **Player 1** *(Lower-Left)* | **Keyboard** | `←` / `→` to move shield • Hold `Space` to catch, release to fast-throw • `↑` during throw to launch a bomb |
| **Player 1** *(Lower-Left, 1P mode)* | **Mouse (Port 1)** | Move horizontally to steer • Hold `LMB` to catch • `RMB` to release as a bomb *(available when Port 1 is not used by Player 2's joystick)* |
| **Player 2** *(Lower-Right)* | **Joystick (Port 1)** | `Left` / `Right` to move shield • Hold `Fire` to catch, release to fast-throw • `Up` during throw to launch a bomb |
| **General** | **Keyboard** | `F10` toggles the FPS counter • `Esc` exits back to AmigaDOS / Workbench |

### Missing / Planned: Paddle Support

> [!NOTE]
> **Paddle support is still missing.** Although the options screen already lists Paddles (intended for up to 4 simultaneous human players), full paddle support has not been completed or tested yet — I first need to build some Commodore-compatible paddles!

---

## System Requirements

- **Hardware**: Any Classic Amiga (OCS, ECS, or AGA; 68000–68060)
- **Memory**: 512 KB Chip RAM + 512 KB Slow/Fast RAM (minimum)
- **Video**: PAL or NTSC
- **OS**: Kickstart 1.3 or higher (OFS floppy for Kickstart 1.3+, FFS floppy for Kickstart 2.0+, or launched from Workbench / CLI on hard disk)

---

## Building & Packaging

### Prerequisites
- Amiga GCC cross-compiler (`m68k-amigaos-gcc`, e.g. Bebbo's `amiga-gcc` toolchain in `/opt/amiga/bin`)
- `vasmm68k_mot` assembler (for `ptplayer.asm`)
- SDI header files located at `../SDI/includes`
- Python 3 (for generating bootable `.adf` images and packed hard-disk installs)

### Make Targets

```sh
# Compile the Crusader Amiga executable
make

# Build a bootable 880 KB DD OFS floppy image (Crusader.adf, Kickstart 1.3+)
make adf

# Build a bootable 880 KB DD FFS floppy image (Crusader.adf, Kickstart 2.0+)
make adf-ffs

# Build Crusader.adf, export a packed hard-disk install to Crusader_HD/,
# and package it as an Amiga-compatible LHA archive (Crusader_HD.lha)
# (includes Crusader.info and all 25 gameplay MOD tracks)
make hd

# Clean build artifacts
make clean
```

### Debug Mode
Running `Crusader --debug` from the Amiga CLI enables additional debug hotkeys (`F1` round won, `F2` game over, `F3`–`F6` destroy individual castles, `F9` toggle 25/50 FPS pacing).

---

## Credits

- **Game Design & Programming**: Shorty (1986/87, reworked 2020–2026)
- **Amiga GCC Port**: Stefan Franke
- **ProTracker MOD Player (`ptplayer`)**: Frank Wille

---

## License

Crusader is free software licensed under the **Apache License 2.0**. See [LICENSE](LICENSE) for details.
