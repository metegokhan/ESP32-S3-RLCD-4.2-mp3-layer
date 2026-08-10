#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#include "audio_player.h"
#include <Wire.h>
#include <math.h>
#include "driver/i2s.h"

AudioPlayer Player;

// MP3 Decoder Data in BSS (Static Heap)
static mp3dec_t            mp3dec;
static mp3dec_frame_info_t mp3FrameInfo;
static uint8_t             mp3InputBuf[4096];
static int16_t             pcmBuf[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int                 mp3BufPos = 0;
static int                 mp3BufLen = 0;
static uint32_t            currentSampleRate = 44100;
static uint32_t            detectedBitrateKbps = 128;

// FreeRTOS Task Handle
static TaskHandle_t audioTaskHandle = NULL;

// Gentle Sine Synth Fallback
static int16_t sineLUT[256];
static bool lutInited = false;

static void initSineLUT() {
    if (lutInited) return;
    for (int i = 0; i < 256; i++) {
        sineLUT[i] = (int16_t)(sin(i * 2.0 * M_PI / 256.0) * 8000.0);
    }
    lutInited = true;
}

// Write single ES8311 register over I2C
static void writeES8311Reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(ES8311_I2C_ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
}

// Background FreeRTOS Audio Task on Core 1
static void audioTaskRunner(void *param) {
    (void)param;
    while (true) {
        Player.processAudioTask();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

AudioPlayer::AudioPlayer() {
    totalTracks = 0;
    currentTrackIdx = -1;
    state = STATE_STOPPED;
    trackDurationSec = 210;
    currentPositionSec = 0;
    lastProgressUpdate = 0;
    isSdAvailable = false;
    volumePercent = DEFAULT_VOLUME;
    initSineLUT();
}

void AudioPlayer::initES8311Codec() {
    Serial.println("[AUDIO] Initializing ES8311 Codec over I2C (SDA:13, SCL:14)...");
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);

    // Speaker Power Amplifier Enable Pin (GPIO 46)
    pinMode(PIN_PA_CTRL, OUTPUT);
    digitalWrite(PIN_PA_CTRL, HIGH); // Enable speaker amplifier

    // ES8311 Register Init (official Waveshare driver sequence)
    writeES8311Reg(0x00, 0x1F); // Soft reset
    delay(20);
    writeES8311Reg(0x44, 0x08);
    writeES8311Reg(0x44, 0x08);
    
    writeES8311Reg(0x01, 0x30); // Clock Manager
    writeES8311Reg(0x02, 0x00);
    writeES8311Reg(0x03, 0x10);
    writeES8311Reg(0x16, 0x24);
    writeES8311Reg(0x04, 0x10);
    writeES8311Reg(0x05, 0x00);
    writeES8311Reg(0x0B, 0x00);
    writeES8311Reg(0x0C, 0x00);
    writeES8311Reg(0x10, 0x1F);
    writeES8311Reg(0x11, 0x7F);
    writeES8311Reg(0x00, 0x80); // Slave mode

    writeES8311Reg(0x01, 0x3F); // MCLK enabled
    writeES8311Reg(0x13, 0x10);
    writeES8311Reg(0x1B, 0x0A);
    writeES8311Reg(0x1C, 0x6A);
    writeES8311Reg(0x44, 0x58);

    // Configure I2S Format & Power up DAC
    writeES8311Reg(0x09, 0x0C); // 16-bit I2S
    writeES8311Reg(0x0A, 0x0C);
    writeES8311Reg(0x17, 0xBF);
    writeES8311Reg(0x0E, 0x02); // Analog power
    writeES8311Reg(0x12, 0x00);
    writeES8311Reg(0x14, 0x1A);
    writeES8311Reg(0x0D, 0x01); // Power up DAC
    writeES8311Reg(0x15, 0x40);
    writeES8311Reg(0x37, 0x08);
    writeES8311Reg(0x45, 0x00);
    
    writeES8311Reg(0x31, 0x00); // Unmute DAC
    setVolume(volumePercent);   // Set initial volume

    // Install I2S Driver on I2S_NUM_0
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 44100,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 512,
        .use_apll = true, // REQUIRED for MCLK pin generation
        .tx_desc_auto_clear = true
    };

    i2s_pin_config_t pin_config = {
        .mck_io_num = PIN_I2S_MCLK,   // GPIO 16 (MCLK TO CODEC)
        .bck_io_num = PIN_I2S_BCLK,   // GPIO 9
        .ws_io_num = PIN_I2S_LRCK,    // GPIO 45
        .data_out_num = PIN_I2S_DOUT, // GPIO 8
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    i2s_set_pin(I2S_NUM_0, &pin_config);

    Serial.println("[AUDIO] ES8311 Codec & MCLK (GPIO 16) Initialized!");
}

void AudioPlayer::setVolume(uint8_t vol) {
    if (vol > 100) vol = 100;
    volumePercent = vol;
    uint8_t regVal = (uint8_t)((vol * 0xBF) / 100);
    writeES8311Reg(0x32, regVal);
    Serial.printf("[AUDIO] Volume set to %d%% (ES8311 Reg 0x32 = 0x%02X)\n", volumePercent, regVal);
}

void AudioPlayer::volumeUp() {
    if (volumePercent <= 90) setVolume(volumePercent + 10);
    else setVolume(100);
}

void AudioPlayer::volumeDown() {
    if (volumePercent >= 10) setVolume(volumePercent - 10);
    else setVolume(0);
}

void AudioPlayer::scanSDCard() {
    totalTracks = 0;
    isSdAvailable = false;
    Serial.println("[SD] Mounting SD_MMC 1-Bit Mode (CLK:38, CMD:21, D0:39)...");

    SD_MMC.setPins(PIN_SDMMC_CLK, PIN_SDMMC_CMD, PIN_SDMMC_D0);

    if (!SD_MMC.begin("/sdcard", true)) { // 1-bit mode
        Serial.println("[SD] SDMMC Mount Failed or Card not inserted.");
        strncpy(trackList[0], "01. Demo Melody 1.mp3", MAX_FILENAME_LEN - 1);
        strncpy(trackList[1], "02. Demo Melody 2.mp3", MAX_FILENAME_LEN - 1);
        strncpy(trackList[2], "03. Demo Melody 3.mp3", MAX_FILENAME_LEN - 1);
        totalTracks = 3;
        return;
    }

    isSdAvailable = true;
    File root = SD_MMC.open("/");
    if (!root) {
        Serial.println("[SD] Failed to open root directory.");
        return;
    }

    File file = root.openNextFile();
    while (file && totalTracks < MAX_TRACKS) {
        if (!file.isDirectory()) {
            String fileName = String(file.name());
            String lowerName = fileName;
            lowerName.toLowerCase();

            if (lowerName.endsWith(".mp3")) {
                if (fileName.startsWith("/")) {
                    fileName = fileName.substring(1);
                }
                strncpy(trackList[totalTracks], fileName.c_str(), MAX_FILENAME_LEN - 1);
                trackList[totalTracks][MAX_FILENAME_LEN - 1] = '\0';
                Serial.printf("[SD] Found MP3 [%d]: %s\n", totalTracks + 1, trackList[totalTracks]);
                totalTracks++;
            }
        }
        file = root.openNextFile();
    }

    Serial.printf("[SD] Total MP3 files found: %d\n", totalTracks);
}

void AudioPlayer::begin() {
    mp3dec_init(&mp3dec);
    initES8311Codec();
    scanSDCard();

    // Create FreeRTOS audio background task on Core 1 with 16KB STACK
    xTaskCreatePinnedToCore(
        audioTaskRunner,
        "AudioTask",
        16384,
        NULL,
        4,
        &audioTaskHandle,
        1
    );

    if (totalTracks > 0) {
        playTrack(0);
    }
}

void AudioPlayer::playTrack(int16_t index) {
    if (totalTracks == 0) return;

    if (index < 0) index = totalTracks - 1;
    if (index >= totalTracks) index = 0;

    state = STATE_STOPPED;
    vTaskDelay(pdMS_TO_TICKS(10));

    if (currentMp3File) {
        currentMp3File.close();
    }

    currentTrackIdx = index;
    currentPositionSec = 0;
    lastProgressUpdate = millis();

    mp3BufPos = 0;
    mp3BufLen = 0;

    if (isSdAvailable) {
        String path = "/" + String(trackList[currentTrackIdx]);
        Serial.printf("[PLAYER] Opening SD MP3 file: %s\n", path.c_str());
        currentMp3File = SD_MMC.open(path.c_str(), "r");
        if (currentMp3File) {
            uint32_t fsize = currentMp3File.size();

            // Parse & Skip ID3 Header
            uint8_t id3Header[10];
            if (currentMp3File.read(id3Header, 10) == 10) {
                if (id3Header[0] == 'I' && id3Header[1] == 'D' && id3Header[2] == '3') {
                    uint32_t tagSize = ((id3Header[6] & 0x7F) << 21) |
                                       ((id3Header[7] & 0x7F) << 14) |
                                       ((id3Header[8] & 0x7F) << 7)  |
                                        (id3Header[9] & 0x7F);
                    currentMp3File.seek(10 + tagSize);
                    Serial.printf("[PLAYER] Skipped ID3 header (%lu bytes)\n", tagSize);
                } else {
                    currentMp3File.seek(0);
                }
            }

            // Estimate duration using default 128kbps (updated dynamically once bitrate is decoded)
            if (fsize > 0) {
                trackDurationSec = (fsize * 8) / (128 * 1000);
                if (trackDurationSec < 5) trackDurationSec = 180;
            }
        } else {
            Serial.printf("[PLAYER] Failed to open file: %s\n", path.c_str());
        }
    }

    state = STATE_PLAYING;
    Serial.printf("[PLAYER] Playing track [%d/%d]: %s\n", currentTrackIdx + 1, totalTracks, getCurrentTrackName());
}

void AudioPlayer::nextTrack() {
    if (totalTracks == 0) return;
    int16_t nextIdx = (currentTrackIdx + 1) % totalTracks;
    playTrack(nextIdx);
}

void AudioPlayer::prevTrack() {
    if (totalTracks == 0) return;
    int16_t prevIdx = currentTrackIdx - 1;
    if (prevIdx < 0) prevIdx = totalTracks - 1;
    playTrack(prevIdx);
}

void AudioPlayer::togglePlayPause() {
    if (state == STATE_PLAYING) {
        state = STATE_PAUSED;
        Serial.println("[PLAYER] Paused.");
    } else if (state == STATE_PAUSED || state == STATE_STOPPED) {
        state = STATE_PLAYING;
        Serial.println("[PLAYER] Resumed.");
    }
}

// Core 1 Background FreeRTOS Task Execution
void AudioPlayer::processAudioTask() {
    if (state != STATE_PLAYING) return;

    if (currentMp3File && currentMp3File.available()) {
        // Shift unconsumed bytes
        if (mp3BufPos > 0 && mp3BufPos < mp3BufLen) {
            memmove(mp3InputBuf, mp3InputBuf + mp3BufPos, mp3BufLen - mp3BufPos);
            mp3BufLen -= mp3BufPos;
            mp3BufPos = 0;
        } else if (mp3BufPos >= mp3BufLen) {
            mp3BufPos = 0;
            mp3BufLen = 0;
        }

        // Fill buffer up to 2048 bytes
        int bytesToRead = 2048 - mp3BufLen;
        if (bytesToRead > 0 && currentMp3File.available()) {
            int bytesRead = currentMp3File.read(mp3InputBuf + mp3BufLen, bytesToRead);
            if (bytesRead > 0) {
                mp3BufLen += bytesRead;
            }
        }

        // Decode MP3 frame
        if (mp3BufLen - mp3BufPos > 0) {
            int samples = mp3dec_decode_frame(&mp3dec, mp3InputBuf + mp3BufPos, mp3BufLen - mp3BufPos, pcmBuf, &mp3FrameInfo);

            if (mp3FrameInfo.frame_bytes > 0) {
                mp3BufPos += mp3FrameInfo.frame_bytes;

                if (samples > 0) {
                    // DYNAMIC SAMPLE RATE & EXACT DURATION FIX:
                    if (mp3FrameInfo.hz > 0 && (uint32_t)mp3FrameInfo.hz != currentSampleRate) {
                        currentSampleRate = mp3FrameInfo.hz;
                        i2s_set_sample_rates(I2S_NUM_0, currentSampleRate);
                    }

                    // Update exact track duration once actual MP3 bitrate is decoded
                    if (mp3FrameInfo.bitrate_kbps > 0 && mp3FrameInfo.bitrate_kbps != detectedBitrateKbps) {
                        detectedBitrateKbps = mp3FrameInfo.bitrate_kbps;
                        uint32_t fsize = currentMp3File.size();
                        if (fsize > 0) {
                            trackDurationSec = (fsize * 8) / (detectedBitrateKbps * 1000);
                        }
                    }

                    size_t pcmBytes = samples * mp3FrameInfo.channels * sizeof(int16_t);
                    size_t bytesWritten = 0;
                    i2s_write(I2S_NUM_0, pcmBuf, pcmBytes, &bytesWritten, 50);
                }
            } else {
                mp3BufPos++;
            }
        }

        // Check file end
        if (!currentMp3File.available() && (mp3BufLen - mp3BufPos <= 0)) {
            Serial.println("[PLAYER] MP3 File completed. Playing next track...");
            currentMp3File.close();
            nextTrack();
            return;
        }
    } else {
        // Fallback smooth synth note
        static int16_t audioBuf[128];
        static uint32_t phaseAcc = 0;
        static uint32_t lastNoteChange = 0;
        
        static const float melodyFreqs[8] = {523.25f, 392.00f, 440.00f, 329.63f, 349.23f, 261.63f, 349.23f, 392.00f};
        static uint8_t noteIdx = 0;

        if (millis() - lastNoteChange > 400) {
            lastNoteChange = millis();
            noteIdx = (noteIdx + 1) % 8;
        }

        float freq = melodyFreqs[noteIdx];
        uint32_t phaseStep = (uint32_t)((freq * 256.0f * 65536.0f) / 44100.0f);

        for (int i = 0; i < 128; i += 2) {
            uint8_t lutIdx = (phaseAcc >> 16) & 0xFF;
            int16_t sample = sineLUT[lutIdx];
            phaseAcc += phaseStep;

            audioBuf[i]     = sample;
            audioBuf[i + 1] = sample;
        }

        size_t bytesWritten = 0;
        i2s_write(I2S_NUM_0, audioBuf, sizeof(audioBuf), &bytesWritten, 10);
    }
}

uint8_t AudioPlayer::getProgressPercent() const {
    if (currentMp3File && currentMp3File.size() > 0) {
        uint32_t pos = currentMp3File.position();
        uint32_t total = currentMp3File.size();
        uint8_t pct = (uint8_t)((pos * 100ULL) / total);
        return (pct > 100) ? 100 : pct;
    }
    return 0;
}

uint32_t AudioPlayer::getCurrentPositionSec() const {
    if (currentMp3File && currentMp3File.size() > 0 && trackDurationSec > 0) {
        uint32_t pos = currentMp3File.position();
        uint32_t total = currentMp3File.size();
        return (uint32_t)((pos * (uint64_t)trackDurationSec) / total);
    }
    return 0;
}

uint32_t AudioPlayer::getTrackDurationSec() const {
    return trackDurationSec;
}

const char* AudioPlayer::getCurrentTrackName() const {
    if (currentTrackIdx >= 0 && currentTrackIdx < totalTracks) {
        return trackList[currentTrackIdx];
    }
    return "No MP3 Files Found";
}
