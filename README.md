# Waveshare ESP32-S3-RLCD-4.2 High-Performance MP3 Player

A robust, crash-free MP3 player application for the **Waveshare ESP32-S3-RLCD-4.2** board (ST7305 RLCD Display + ES8311 I2S Audio Codec + SDMMC SD Card).

---

## 🌟 Key Features

- **Real-Time Hardware MP3 Decoding:** Uses lightweight `minimp3` C decoder for 100% crash-free MP3 playback directly from SD card.
- **Dynamic Pitch & Speed Fix:** Automatically detects and updates I2S sample rates (`44.1kHz`, `48kHz`, `32kHz`, `22.05kHz`, etc.) per song to ensure **100% natural playback speed and pitch**.
- **Dual-Core FreeRTOS Architecture:**
  - **Core 0:** RLCD UI rendering (25 FPS), button handling, and retro game simulation.
  - **Core 1:** High-priority FreeRTOS Audio Task with dedicated 16KB stack for MP3 decoding and I2S DMA streaming.
- **ID3 Tag Parser & Skipper:** Automatically parses and skips embedded ID3 metadata / album artwork tags to prevent audio clicking.
- **Support for Both Full-Screen & Damaged Screen Modes:** Easily switchable via `config.h`!
  - `BROKEN_SCREEN_MODE = 0`: Full-screen 400x300 Landscape mode for undamaged screens.
  - `BROKEN_SCREEN_MODE = 1`: Right-half 150x400 Portrait mode for boards with damaged left screen area.

---

## 🔘 Hardware Pinout & Button Controls

| Control / Function | Board Pin / GPIO | Action |
|---|---|---|
| **BOOT Button** | GPIO 0 | Previous Track (`BTN_PREV`) |
| **POWER Button** | GPIO 1 | Play / Pause Toggle (`BTN_PAUSE`) |
| **KEY Button** | GPIO 18 | Next Track (`BTN_NEXT`) |
| **Speaker PA Enable** | GPIO 46 | Speaker Power Amplifier Control |
| **ES8311 I2C** | SDA: 13, SCL: 14 | Codec Registers (`0x18`) |
| **ES8311 I2S Audio** | MCLK: 16, BCLK: 9, LRCK: 45, DOUT: 8 | High-Quality I2S DAC Audio |
| **SD Card MMC 1-Bit** | CLK: 38, CMD: 21, D0: 39 | High-speed SDMMC file reading |
| **ST7305 RLCD SPI** | SCK: 11, MOSI: 12, DC: 5, CS: 40, RST: 41 | 4.2" Reflective LCD |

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

## 📄 License
MIT License - Open for community use and contributions!
