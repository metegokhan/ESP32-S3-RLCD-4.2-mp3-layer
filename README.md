# Waveshare ESP32-S3-RLCD-4.2 High-Performance MP3 Player

A robust, crash-free MP3 player application for the **Waveshare ESP32-S3-RLCD-4.2** board (ST7305 RLCD Display + ES8311 I2S Audio Codec + SDMMC SD Card).

> **AI Engineering Credit:** Designed, engineered, coded, and documented by **Google DeepMind Antigravity & Gemini** in pair-programming collaboration with Mete Gökhan.

---

## 🌟 Key Features

- **Real-Time Hardware MP3 Decoding:** Powered by ultra-lightweight `minimp3` C decoder for 100% crash-free MP3 playback directly from SD card.
- **Dynamic Pitch & Speed Correction:** Automatically detects and updates I2S clock sample rates (`44.1kHz`, `48kHz`, `32kHz`, `22.05kHz`, etc.) per track to guarantee **100% natural playback speed and pitch**.
- **Exact Progress & Duration Tracking:** Computes real-time playback percentage directly from the MP3 byte stream position (`file.position() / file.size()`), ensuring the progress bar fills from 0% to 100% at the exact millisecond the song finishes.
- **Repeat Modes:** Supports Single Track Repeat (`RPT:ONE`), All Tracks Loop (`RPT:ALL`), and Play-Once Stop (`RPT:OFF`).
- **Dual-Core FreeRTOS Architecture:**
  - **Core 0:** RLCD UI rendering (25 FPS), button gesture detection, and retro game simulation.
  - **Core 1:** High-priority FreeRTOS Audio Task with dedicated 16KB stack for MP3 decoding and I2S DMA streaming.
- **ID3 Tag Parser & Skipper:** Automatically parses and skips embedded ID3 metadata / album artwork tags to prevent audio popping.
- **Support for Both Full-Screen & Damaged Screen Modes:** Easily switchable via `config.h`!
  - `BROKEN_SCREEN_MODE = 0`: Full-screen 400x300 Landscape mode for undamaged screens (with 180° rotation option).
  - `BROKEN_SCREEN_MODE = 1`: Right-half 150x400 Portrait mode for boards with damaged left screen area.

---

## 🔘 Button Controls & Multi-Gesture Mapping

*Note: The physical board POWER button controls a hardware LDO/MOSFET power circuit. All player functions are intuitively controlled via the physical **BOOT (GPIO 0)** and **KEY (GPIO 18)** buttons:*

| Gesture | Left Physical Button (KEY / GPIO 18) | Right Physical Button (BOOT / GPIO 0) |
|---|---|---|
| **Single Click (1x)** | Önceki Şarkı (Previous Track) ⬅️ | Sonraki Şarkı (Next Track) ➡️ |
| **Double Click (2x)** | Ses Kıs (-10% Volume Down) 🔉 | Ses Aç (+10% Volume Up) 🔊 |
| **Triple Click (3x)** | Tekrar Modu Değiştir (`RPT: ALL` / `ONE` / `OFF`) 🔁 | Tekrar Modu Değiştir (`RPT: ALL` / `ONE` / `OFF`) 🔁 |
| **Long Press (>0.4s)** | **Oynat / Duraklat (Play / Pause Toggle)** ⏯️ | **Oynat / Duraklat (Play / Pause Toggle)** ⏯️ |

---

## 🛠️ How to Build & Upload

### Prerequisites
- [Arduino IDE](https://www.arduino.cc/en/software) or `arduino-cli`
- ESP32 Board Package v3.0+

### Board Settings
- **Board:** ESP32S3 Dev Module
- **Flash Size:** 16MB (16MB Flash, 8MB OPI PSRAM)
- **Partition Scheme:** 16MB Flash (3MB APP / 9MB FATFS)
- **PSRAM:** OPI PSRAM Enabled
- **USB CDC On Boot:** Enabled

### Arduino CLI Upload Command
```bash
arduino-cli compile --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi .
arduino-cli upload -p COM7 --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi .
```

---

## 👨‍💻 Credits & Authors
- **AI Systems Architecture & Coding:** Google DeepMind Antigravity & Gemini
- **Project Lead & Hardware Testing:** Mete Gökhan ([@metegokhan](https://github.com/metegokhan))

## 📄 License
MIT License - Open for community use and contributions!
