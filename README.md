# Waveshare ESP32-S3-RLCD-4.2 High-Performance MP3 Player

A fast, feature-rich MP3 player for the **Waveshare ESP32-S3-RLCD-4.2** board (4.2" 400x300 ST7305 Reflective LCD + ES8311 I2S Audio Codec + SDMMC SD Card), featuring an interactive startup menu, persistent SD settings, `.m3u` playlist support, bilingual **English / Turkish** UI, sleep timer with automatic volume fade, and three retro arcade visualizers (**Chrome Dino Run**, **Galaga**, and **Pac-Man**).

> **AI Engineering Credit:** Designed, engineered, coded, and documented by **Google DeepMind Antigravity & Gemini** in pair-programming collaboration with Mete Gökhan ([@metegokhan](https://github.com/metegokhan)).

---

## 📸 Screenshots

| Start Menu | Settings (Saved to SD) |
|---|---|
| ![Start Menu](docs/screenshots/start_menu.png) | ![Settings Menu](docs/screenshots/settings_menu.png) |

| Player + Live Playlist + Chrome Dino Run | Galaga Arcade Visualizer | Pac-Man Maze Visualizer |
|---|---|---|
| ![Chrome Dino Run](docs/screenshots/player_dino_playlist.png) | ![Galaga Arcade](docs/screenshots/player_galaga.png) | ![Pac-Man Maze](docs/screenshots/player_pacman.png) |

---

## 🌟 Key Features

### ⚡ Fast Boot, Zero-Tearing Display & Instant Playback
- **Hardware TE (GPIO 6) V-Sync + Single-Burst SPI Flush:** Packs the full 400x300 framebuffer before V-Blank, syncs to the ST7305 `TE` pin rising edge via an `IRAM_ATTR` interrupt, and flushes all 15 KB in a single ~5 ms SPI burst for tear-free 25 FPS animations.
- **POSIX High-Speed SDMMC Scanning:** Mounts SDMMC at up to 40 MHz (1-bit mode) and scans directories via `opendir()` / `readdir()` without opening individual files — discovering 100+ MP3s in ~20 ms.
- **16 KB Burst Buffer & Instant MP3 Sync Skip:** Powered by `minimp3` on a dedicated Core 1 FreeRTOS task (`16 KB` stack). Automatically skips stacked ID3v2 headers, embedded album art, and padding bytes at full speed for snappy track transitions.
- **Dynamic Pitch, Speed & Mono Audiobook Support:** Automatically matches I2S clock sample rates (`16 kHz`–`48 kHz`) per track and expands mono (`1-channel`, e.g., 64 kbps audiobooks) MP3 frames to stereo in-place so mono and stereo files both play at exact **1.0x** speed.
- **Auto-Resume Playback (`/resume.cfg`):** Automatically saves the active playlist (`.m3u` or folder), track, and playback position every **10 seconds** (as well as on track change, pause, and sleep). Unless a specific playlist is chosen in the Start Menu, `Continue` / timeout resumes right where you left off — while volume always starts at your configured **Default Volume**.

### 📋 Startup Menu & M3U Playlist Support
- **Interactive Startup Menu:** Appears on boot with a configurable countdown (`1s`, `3s`, or `5s`). If untouched, automatically resumes the last session.
- **Direct `.m3u` / `.m3u8` Access:** Discovers `.m3u` and `.m3u8` playlists in `/`, `/playlists`, `/mp3`, `/music`, and `/audio` and lists them directly on the Startup Menu as well as in the `Playlist` menu.
- **Extended M3U (`#EXTINF`) Support:** Parses track durations and titles from `#EXTINF`, normalizes Windows/Unix paths, and falls back smoothly across common folders.
- **Live Scrolling Playlist Panel:** Displays track number, horizontally scrolling long song titles, and `MM:SS` duration. Choose between 3 layouts:
  - **Top (Right):** Song title & progress on the left, live 6-row playlist on the right, and game visualizer below.
  - **Replace Game:** Full-height 12-row playlist in place of the game visualizer.
  - **Off:** Classic full-width track header + full-size game visualizer.

### ⚙️ Persistent Settings (`/settings.cfg` on SD Card)
All settings are saved automatically to `/settings.cfg` on the SD card and restored on every boot:

| Setting | Options | Default |
|---|---|---|
| **Language / Dil** | `English`, `Türkçe` | `English` |
| **Repeat Mode** | `All (ALL)`, `Track (ONE)`, `None (OFF)` | `All (ALL)` |
| **Game Visualizer** | `Off`, `Auto (Cycle)`, `Dino Run`, `Galaga`, `Pac-Man` | `Auto (Cycle)` |
| **Playlist View** | `Off`, `Top (Right)`, `Replace Game` | `Top (Right)` |
| **Default Volume** | `10%` – `100%` (10% steps; always applied on boot) | `60%` |
| **Auto-Off Timer** | `Off`, `15`, `30`, `45`, `60`, `90` min (saves position, powers down codec/amp & enters deep sleep) | `30 min` |
| **Auto Volume Fade** | `On (-3%/min in last 30 min)`, `Off` | `On` |
| **MP3 Scan Folder** | `/mp3`, `/audio`, `/music`, `SD Root`, `All` | `All` |
| **Start Menu Timeout** | `1`, `3`, `5` sec | `5 sec` |

### 🕹️ 3 Retro Arcade Game Visualizers (25 FPS)
When set to **Auto (Cycle)**, the active arcade simulation switches automatically with every track:
1. **Chrome Dino Run:** 2x-scaled authentic Chrome T-Rex with running, jumping, and ducking animations, cacti clusters, flapping Pterodactyls (auto-ducks under mid-altitude birds!), parallax clouds, and desert horizon.
2. **Galaga Arcade:** Boss Galaga, Butterfly, and Bee formations, sinusoidal diving attackers, enemy plasma bolts, smart dodging/firing fighter AI, pixel starburst explosions, and twinkling starfield.
3. **Pac-Man Maze:** 24x10 symmetric wrap-around arcade maze with directional chomping Pac-Man, 3 ghosts, blinking power pellets, frightened ghost chase mode, and level progression.

---

## 🔘 Button Controls

*All controls use the physical **KEY (GPIO 18 — Left)** and **BOOT (GPIO 0 — Right)** buttons (180° flipped landscape orientation).*

### In Menus (Start Menu / Settings / Playlist) — Instant Zero-Lag Response
| Action | Button |
|---|---|
| **Move Up** | Left Button (`KEY` / GPIO 18) — Single Click |
| **Move Down** | Right Button (`BOOT` / GPIO 0) — Single Click |
| **Select / Toggle Setting / Play** | Either Button — **Long Press (>0.4s)** |

### During Playback
| Gesture | Left Button (`KEY` / GPIO 18) | Right Button (`BOOT` / GPIO 0) |
|---|---|---|
| **Single Click (1x)** | Previous Track ⬅️ *(wraps to last track from #1)* | Next Track ➡️ |
| **Double Click (2x)** | Volume Down (`-10%`) 🔉 | Volume Up (`+10%`) 🔊 |
| **Triple Click (3x)** | Cycle Repeat Mode (`ALL` / `ONE` / `OFF`) 🔁 | Cycle Repeat Mode (`ALL` / `ONE` / `OFF`) 🔁 |
| **Long Press (>0.4s)** | **Play / Pause Toggle** ⏯️ | **Play / Pause Toggle** ⏯️ |

*(When the Auto-Off timer puts the device into deep sleep, press **either** button — `KEY` / GPIO 18 or `BOOT` / GPIO 0 — to wake it up and resume right where you left off.)*

---

## 🛠️ How to Build & Upload

### Prerequisites
- [Arduino IDE](https://www.arduino.cc/en/software) or `arduino-cli`
- ESP32 Board Package v3.0+
- `U8g2` Library

### Board Settings
- **Board:** ESP32S3 Dev Module
- **Flash Size:** 16MB (16MB Flash, 8MB OPI PSRAM)
- **Partition Scheme:** 16MB Flash (3MB APP / 9MB FATFS)
- **PSRAM:** OPI PSRAM Enabled
- **USB CDC On Boot:** Enabled

### Arduino CLI Compile & Upload Commands
```bash
arduino-cli compile \
  --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi \
  --output-dir build .

arduino-cli upload -p /dev/ttyACM3 \
  --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi \
  --input-dir build
```

---

## 👨‍💻 Credits & Authors
- **AI Systems Architecture & Coding:** Google DeepMind Antigravity & Gemini
- **Project Lead & Hardware Testing:** Mete Gökhan ([@metegokhan](https://github.com/metegokhan))

## 📄 License
MIT License - Open for community use and contributions!
