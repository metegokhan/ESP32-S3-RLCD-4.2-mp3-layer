#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#include "audio_player.h"
#include <Wire.h>
#include <math.h>
#include <dirent.h>
#include <sys/stat.h>
#include <strings.h>
#include <stdio.h>
#include "driver/i2s.h"
#include "freertos/semphr.h"

AudioPlayer Player;

// MP3 Decoder Data in BSS (Static Heap)
static const int           MP3_BUF_SIZE = 16384;
static const int           MP3_REFILL_THRESH = 4096;
static mp3dec_t            mp3dec;
static mp3dec_frame_info_t mp3FrameInfo;
static uint8_t             mp3InputBuf[MP3_BUF_SIZE];
static int16_t             pcmBuf[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int                 mp3BufPos = 0;
static int                 mp3BufLen = 0;
static uint32_t            currentSampleRate = 44100;
static uint32_t            detectedBitrateKbps = 128;

// FreeRTOS Task Handle & Mutex
static TaskHandle_t audioTaskHandle = NULL;
static SemaphoreHandle_t audioMutex = NULL;

static void writeES8311Reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(ES8311_I2C_ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
}

static bool hasExtension(const char* name, const char* ext) {
    if (!name || name[0] == '.') return false;
    size_t nlen = strlen(name);
    size_t elen = strlen(ext);
    if (nlen <= elen) return false;
    return (strcasecmp(name + nlen - elen, ext) == 0);
}

static void stripExtensionAndPath(const char* inPath, char* outName, size_t outSize) {
    const char* base = strrchr(inPath, '/');
    base = base ? (base + 1) : inPath;
    strncpy(outName, base, outSize - 1);
    outName[outSize - 1] = '\0';
    char* dot = strrchr(outName, '.');
    if (dot && dot != outName) {
        *dot = '\0';
    }
}

static int findNextMp3Sync(const uint8_t* buf, int start, int len) {
    for (int i = start; i < len - 1; i++) {
        if (buf[i] == 0xFF && (buf[i + 1] & 0xE0) == 0xE0) {
            return i;
        }
    }
    return -1;
}

static bool sdFileExists(const char* relPath) {
    char full[MAX_PATH_LEN + 16];
    snprintf(full, sizeof(full), "/sdcard%s", relPath);
    struct stat st;
    return (stat(full, &st) == 0 && !S_ISDIR(st.st_mode));
}

// Background FreeRTOS Audio Task on Core 1
static void audioTaskRunner(void *param) {
    (void)param;
    while (true) {
        if (Player.isPlaying()) {
            Player.processAudioTask();
            taskYIELD();
        } else {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

AudioPlayer::AudioPlayer() {
    totalTracks = 0;
    currentTrackIdx = -1;
    totalPlaylists = 0;
    strncpy(activeSourceName, "SD Kart", sizeof(activeSourceName));
    state = STATE_STOPPED;
    repeatMode = REPEAT_ALL;
    trackDurationSec = 180;
    currentPositionSec = 0;
    currentFilePos = 0;
    currentFileSize = 0;
    lastProgressUpdate = 0;
    isSdAvailable = false;
    audioTaskStarted = false;
    volumePercent = DEFAULT_VOLUME;
}

void AudioPlayer::initES8311Codec() {
    Serial.println("[AUDIO] Initializing ES8311 Codec over I2C (SDA:13, SCL:14)...");
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);

    pinMode(PIN_PA_CTRL, OUTPUT);
    digitalWrite(PIN_PA_CTRL, HIGH);

    writeES8311Reg(0x00, 0x1F); // Soft reset
    delay(15);
    writeES8311Reg(0x44, 0x08);
    writeES8311Reg(0x44, 0x08);

    writeES8311Reg(0x01, 0x30);
    writeES8311Reg(0x02, 0x00);
    writeES8311Reg(0x03, 0x10);
    writeES8311Reg(0x16, 0x24);
    writeES8311Reg(0x04, 0x10);
    writeES8311Reg(0x05, 0x00);
    writeES8311Reg(0x0B, 0x00);
    writeES8311Reg(0x0C, 0x00);
    writeES8311Reg(0x10, 0x1F);
    writeES8311Reg(0x11, 0x7F);
    writeES8311Reg(0x00, 0x80);

    writeES8311Reg(0x01, 0x3F);
    writeES8311Reg(0x13, 0x10);
    writeES8311Reg(0x1B, 0x0A);
    writeES8311Reg(0x1C, 0x6A);
    writeES8311Reg(0x44, 0x58);

    writeES8311Reg(0x09, 0x0C);
    writeES8311Reg(0x0A, 0x0C);
    writeES8311Reg(0x17, 0xBF);
    writeES8311Reg(0x0E, 0x02);
    writeES8311Reg(0x12, 0x00);
    writeES8311Reg(0x14, 0x1A);
    writeES8311Reg(0x0D, 0x01);
    writeES8311Reg(0x15, 0x40);
    writeES8311Reg(0x37, 0x08);
    writeES8311Reg(0x45, 0x00);

    writeES8311Reg(0x31, 0x00); // Unmute DAC
    setVolume(volumePercent);

    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 44100,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 6,
        .dma_buf_len = 512,
        .use_apll = true,
        .tx_desc_auto_clear = true
    };

    i2s_pin_config_t pin_config = {
        .mck_io_num = PIN_I2S_MCLK,
        .bck_io_num = PIN_I2S_BCLK,
        .ws_io_num = PIN_I2S_LRCK,
        .data_out_num = PIN_I2S_DOUT,
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    i2s_set_pin(I2S_NUM_0, &pin_config);

    Serial.println("[AUDIO] ES8311 Codec & MCLK (GPIO 16) Initialized!");
}

bool AudioPlayer::mountSD() {
    isSdAvailable = false;
    Serial.println("[SD] Mounting SD_MMC 1-Bit Mode (CLK:38, CMD:21, D0:39)...");
    SD_MMC.setPins(PIN_SDMMC_CLK, PIN_SDMMC_CMD, PIN_SDMMC_D0);

    if (!SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_HIGHSPEED)) {
        if (!SD_MMC.begin("/sdcard", true)) {
            Serial.println("[SD] SDMMC Mount Failed or Card not inserted.");
            return false;
        }
    }
    isSdAvailable = true;
    return true;
}

void AudioPlayer::beginHardware() {
    mp3dec_init(&mp3dec);
    if (!audioMutex) {
        audioMutex = xSemaphoreCreateMutex();
    }
    initES8311Codec();
    startAudioTaskIfNeeded();
}

void AudioPlayer::startAudioTaskIfNeeded() {
    if (!audioTaskStarted) {
        audioTaskStarted = true;
        xTaskCreatePinnedToCore(
            audioTaskRunner,
            "AudioTask",
            16384,
            NULL,
            4,
            &audioTaskHandle,
            1
        );
    }
}

void AudioPlayer::setVolume(uint8_t vol) {
    if (vol > 100) vol = 100;
    volumePercent = vol;
    uint8_t regVal = (uint8_t)((vol * 0xBF) / 100);
    writeES8311Reg(0x32, regVal);
}

void AudioPlayer::volumeUp() {
    if (volumePercent <= 90) setVolume(volumePercent + 10);
    else setVolume(100);
}

void AudioPlayer::volumeDown() {
    if (volumePercent >= 10) setVolume(volumePercent - 10);
    else setVolume(0);
}

void AudioPlayer::setRepeatMode(RepeatMode mode) {
    repeatMode = mode;
}

void AudioPlayer::toggleRepeatMode() {
    if (repeatMode == REPEAT_ALL) repeatMode = REPEAT_ONE;
    else if (repeatMode == REPEAT_ONE) repeatMode = REPEAT_OFF;
    else repeatMode = REPEAT_ALL;
    Serial.printf("[PLAYER] Repeat Mode Changed -> %s\n", getRepeatModeStr());
}

const char* AudioPlayer::getRepeatModeStr() const {
    switch (repeatMode) {
        case REPEAT_ONE: return "ONE";
        case REPEAT_OFF: return "OFF";
        default:         return "ALL";
    }
}

void AudioPlayer::scanM3UInDir(const char* relDir) {
    if (!isSdAvailable || totalPlaylists >= MAX_PLAYLISTS) return;

    char fullDir[MAX_PATH_LEN + 16];
    if (relDir[0] == '\0' || strcmp(relDir, "/") == 0) {
        snprintf(fullDir, sizeof(fullDir), "/sdcard");
    } else {
        snprintf(fullDir, sizeof(fullDir), "/sdcard%s", relDir);
    }

    DIR* dir = opendir(fullDir);
    if (!dir) return;

    struct dirent* ent;
    while ((ent = readdir(dir)) != NULL && totalPlaylists < MAX_PLAYLISTS) {
        if (ent->d_type == DT_DIR) continue;
        if (hasExtension(ent->d_name, ".m3u") || hasExtension(ent->d_name, ".m3u8")) {
            char relPath[MAX_PATH_LEN];
            if (relDir[0] == '\0' || strcmp(relDir, "/") == 0) {
                snprintf(relPath, sizeof(relPath), "/%s", ent->d_name);
            } else {
                snprintf(relPath, sizeof(relPath), "%s/%s", relDir, ent->d_name);
            }

            // Avoid duplicates
            bool dup = false;
            for (uint16_t i = 0; i < totalPlaylists; i++) {
                if (strcasecmp(playlistPath[i], relPath) == 0) { dup = true; break; }
            }
            if (!dup) {
                strncpy(playlistPath[totalPlaylists], relPath, MAX_PATH_LEN - 1);
                playlistPath[totalPlaylists][MAX_PATH_LEN - 1] = '\0';
                strncpy(playlistName[totalPlaylists], ent->d_name, MAX_NAME_LEN - 1);
                playlistName[totalPlaylists][MAX_NAME_LEN - 1] = '\0';
                totalPlaylists++;
            }
        }
    }
    closedir(dir);
}

void AudioPlayer::scanM3UPlaylists() {
    totalPlaylists = 0;
    if (!isSdAvailable) return;
    scanM3UInDir("/");
    scanM3UInDir("/playlists");
    scanM3UInDir("/mp3");
    scanM3UInDir("/music");
    scanM3UInDir("/audio");
    Serial.printf("[SD] Found %u M3U playlists.\n", totalPlaylists);
}

void AudioPlayer::addTrack(const char* relPath, const char* displayTitle, uint16_t durSec) {
    if (totalTracks >= MAX_TRACKS) return;
    strncpy(trackPath[totalTracks], relPath, MAX_PATH_LEN - 1);
    trackPath[totalTracks][MAX_PATH_LEN - 1] = '\0';

    if (displayTitle && displayTitle[0] != '\0') {
        strncpy(trackName[totalTracks], displayTitle, MAX_NAME_LEN - 1);
        trackName[totalTracks][MAX_NAME_LEN - 1] = '\0';
    } else {
        stripExtensionAndPath(relPath, trackName[totalTracks], MAX_NAME_LEN);
    }

    trackDuration[totalTracks] = durSec;
    totalTracks++;
}

void AudioPlayer::scanFolderDir(const char* relDir) {
    if (!isSdAvailable || totalTracks >= MAX_TRACKS) return;

    char fullDir[MAX_PATH_LEN + 16];
    if (relDir[0] == '\0' || strcmp(relDir, "/") == 0) {
        snprintf(fullDir, sizeof(fullDir), "/sdcard");
    } else {
        snprintf(fullDir, sizeof(fullDir), "/sdcard%s", relDir);
    }

    DIR* dir = opendir(fullDir);
    if (!dir) return;

    struct dirent* ent;
    while ((ent = readdir(dir)) != NULL && totalTracks < MAX_TRACKS) {
        if (ent->d_type == DT_DIR) continue;
        if (hasExtension(ent->d_name, ".mp3")) {
            char relPath[MAX_PATH_LEN];
            if (relDir[0] == '\0' || strcmp(relDir, "/") == 0) {
                snprintf(relPath, sizeof(relPath), "/%s", ent->d_name);
            } else {
                snprintf(relPath, sizeof(relPath), "%s/%s", relDir, ent->d_name);
            }
            addTrack(relPath, nullptr, 0);
        }
    }
    closedir(dir);
}

bool AudioPlayer::loadFolderTracks(uint8_t scanFolderMode) {
    stopPlayback();
    totalTracks = 0;
    currentTrackIdx = -1;

    if (!isSdAvailable) return false;

    switch (scanFolderMode) {
        case SCAN_MP3:
            strncpy(activeSourceName, "/mp3", sizeof(activeSourceName));
            scanFolderDir("/mp3");
            break;
        case SCAN_AUDIO:
            strncpy(activeSourceName, "/audio", sizeof(activeSourceName));
            scanFolderDir("/audio");
            break;
        case SCAN_MUSIC:
            strncpy(activeSourceName, "/music", sizeof(activeSourceName));
            scanFolderDir("/music");
            break;
        case SCAN_ROOT:
            strncpy(activeSourceName, "SD Root", sizeof(activeSourceName));
            scanFolderDir("/");
            break;
        case SCAN_ALL:
        default:
            strncpy(activeSourceName, "Tüm MP3", sizeof(activeSourceName));
            scanFolderDir("/");
            scanFolderDir("/mp3");
            scanFolderDir("/music");
            scanFolderDir("/audio");
            break;
    }

    // Fallback: if chosen subfolder had 0 tracks, scan root+common folders so user isn't stuck in silence
    if (totalTracks == 0 && scanFolderMode != SCAN_ALL) {
        scanFolderDir("/");
        scanFolderDir("/mp3");
        scanFolderDir("/music");
        scanFolderDir("/audio");
    }

    Serial.printf("[SD] Loaded %u tracks (%s).\n", totalTracks, activeSourceName);
    return (totalTracks > 0);
}

bool AudioPlayer::loadM3UPlaylist(int16_t playlistIdx) {
    if (!isSdAvailable || playlistIdx < 0 || playlistIdx >= totalPlaylists) return false;

    stopPlayback();
    totalTracks = 0;
    currentTrackIdx = -1;

    char fullM3uPath[MAX_PATH_LEN + 16];
    snprintf(fullM3uPath, sizeof(fullM3uPath), "/sdcard%s", playlistPath[playlistIdx]);

    FILE* f = fopen(fullM3uPath, "r");
    if (!f) {
        Serial.printf("[M3U] Failed to open %s\n", fullM3uPath);
        return false;
    }

    // Extract base directory of the .m3u file
    char baseDir[MAX_PATH_LEN];
    strncpy(baseDir, playlistPath[playlistIdx], sizeof(baseDir) - 1);
    baseDir[sizeof(baseDir) - 1] = '\0';
    char* lastSlash = strrchr(baseDir, '/');
    if (lastSlash && lastSlash != baseDir) {
        *lastSlash = '\0';
    } else {
        baseDir[0] = '\0';
    }

    strncpy(activeSourceName, playlistName[playlistIdx], sizeof(activeSourceName) - 1);
    activeSourceName[sizeof(activeSourceName) - 1] = '\0';

    char line[256];
    char pendingTitle[MAX_NAME_LEN] = {0};
    uint16_t pendingDur = 0;

    while (fgets(line, sizeof(line), f) && totalTracks < MAX_TRACKS) {
        // Strip UTF-8 BOM if present on first line
        char* p = line;
        if ((uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) {
            p += 3;
        }
        // Trim leading/trailing whitespace & CR/LF
        while (*p == ' ' || *p == '\t') p++;
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == '\n' || p[len - 1] == ' ' || p[len - 1] == '\t')) {
            p[--len] = '\0';
        }
        if (len == 0) continue;

        if (p[0] == '#') {
            if (strncmp(p, "#EXTINF:", 8) == 0) {
                int sec = atoi(p + 8);
                pendingDur = (sec > 0 && sec < 65000) ? (uint16_t)sec : 0;
                char* comma = strchr(p + 8, ',');
                if (comma && *(comma + 1) != '\0') {
                    strncpy(pendingTitle, comma + 1, sizeof(pendingTitle) - 1);
                    pendingTitle[sizeof(pendingTitle) - 1] = '\0';
                } else {
                    pendingTitle[0] = '\0';
                }
            }
            continue;
        }

        // Normalize Windows backslashes to forward slashes
        for (size_t i = 0; i < len; i++) {
            if (p[i] == '\\') p[i] = '/';
        }

        // Build candidate relative path
        char resolved[MAX_PATH_LEN];
        if (p[0] == '/') {
            strncpy(resolved, p, sizeof(resolved) - 1);
            resolved[sizeof(resolved) - 1] = '\0';
        } else if (baseDir[0] != '\0') {
            snprintf(resolved, sizeof(resolved), "%s/%s", baseDir, p);
        } else {
            snprintf(resolved, sizeof(resolved), "/%s", p);
        }

        // Verify existence; if not found, try common folders
        if (!sdFileExists(resolved)) {
            const char* baseOnly = strrchr(p, '/');
            baseOnly = baseOnly ? (baseOnly + 1) : p;
            const char* prefixes[4] = { "", "/mp3", "/music", "/audio" };
            bool found = false;
            for (int k = 0; k < 4; k++) {
                char alt[MAX_PATH_LEN];
                snprintf(alt, sizeof(alt), "%s/%s", prefixes[k], baseOnly);
                if (sdFileExists(alt)) {
                    strncpy(resolved, alt, sizeof(resolved) - 1);
                    resolved[sizeof(resolved) - 1] = '\0';
                    found = true;
                    break;
                }
            }
            if (!found) {
                pendingTitle[0] = '\0';
                pendingDur = 0;
                continue;
            }
        }

        addTrack(resolved, pendingTitle[0] ? pendingTitle : nullptr, pendingDur);
        pendingTitle[0] = '\0';
        pendingDur = 0;
    }

    fclose(f);
    Serial.printf("[M3U] Loaded %u tracks from %s\n", totalTracks, activeSourceName);
    return (totalTracks > 0);
}

void AudioPlayer::stopPlayback() {
    state = STATE_STOPPED;
    if (audioMutex) xSemaphoreTake(audioMutex, portMAX_DELAY);
    i2s_zero_dma_buffer(I2S_NUM_0);
    if (currentMp3File) {
        currentMp3File.close();
    }
    currentFilePos = 0;
    currentFileSize = 0;
    if (audioMutex) xSemaphoreGive(audioMutex);
}

void AudioPlayer::stopAndSleep() {
    stopPlayback();
    writeES8311Reg(0x31, 0x60); // Mute DAC
    writeES8311Reg(0x32, 0x00); // Volume 0
    digitalWrite(PIN_PA_CTRL, LOW); // Power off speaker amplifier
}

void AudioPlayer::playTrack(int16_t index) {
    if (totalTracks == 0) return;

    if (index < 0) index = totalTracks - 1;
    if (index >= totalTracks) index = 0;

    state = STATE_STOPPED;
    if (audioMutex) xSemaphoreTake(audioMutex, portMAX_DELAY);

    i2s_zero_dma_buffer(I2S_NUM_0);

    if (currentMp3File) {
        currentMp3File.close();
    }

    currentTrackIdx = index;
    currentPositionSec = 0;
    currentFilePos = 0;
    currentFileSize = 0;
    lastProgressUpdate = millis();

    mp3dec_init(&mp3dec);
    mp3BufPos = 0;
    mp3BufLen = 0;
    detectedBitrateKbps = 0;

    if (isSdAvailable) {
        const char* path = trackPath[currentTrackIdx];
        Serial.printf("[PLAYER] Opening SD MP3 file: %s\n", path);
        currentMp3File = SD_MMC.open(path, "r");
        if (currentMp3File) {
            uint32_t fsize = currentMp3File.size();
            currentFileSize = fsize;

            uint32_t offset = 0;
            uint8_t id3Header[10];
            for (int tries = 0; tries < 3; tries++) {
                if (currentMp3File.read(id3Header, 10) == 10 &&
                    id3Header[0] == 'I' && id3Header[1] == 'D' && id3Header[2] == '3') {
                    uint32_t tagSize = ((uint32_t)(id3Header[6] & 0x7F) << 21) |
                                       ((uint32_t)(id3Header[7] & 0x7F) << 14) |
                                       ((uint32_t)(id3Header[8] & 0x7F) << 7)  |
                                        (uint32_t)(id3Header[9] & 0x7F);
                    uint32_t footer = (id3Header[5] & 0x10) ? 10 : 0;
                    offset += 10 + tagSize + footer;
                    if (offset >= fsize) {
                        offset = 0;
                        break;
                    }
                    currentMp3File.seek(offset);
                } else {
                    currentMp3File.seek(offset);
                    break;
                }
            }
            currentFilePos = offset;

            if (trackDuration[currentTrackIdx] > 0) {
                trackDurationSec = trackDuration[currentTrackIdx];
            } else if (fsize > 0) {
                trackDurationSec = (fsize * 8ULL) / (128 * 1000ULL);
                if (trackDurationSec < 5) trackDurationSec = 180;
                trackDuration[currentTrackIdx] = (uint16_t)trackDurationSec;
            }
        } else {
            Serial.printf("[PLAYER] Failed to open file: %s\n", path);
        }
    }

    state = STATE_PLAYING;
    if (audioMutex) xSemaphoreGive(audioMutex);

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
        i2s_zero_dma_buffer(I2S_NUM_0);
        Serial.println("[PLAYER] Paused.");
    } else if (state == STATE_PAUSED || state == STATE_STOPPED) {
        if (currentTrackIdx < 0 && totalTracks > 0) {
            playTrack(0);
        } else {
            state = STATE_PLAYING;
            Serial.println("[PLAYER] Resumed.");
        }
    }
}

void AudioPlayer::processAudioTask() {
    if (state != STATE_PLAYING) return;

    if (audioMutex && xSemaphoreTake(audioMutex, pdMS_TO_TICKS(20)) != pdTRUE) {
        return;
    }

    if (state != STATE_PLAYING) {
        if (audioMutex) xSemaphoreGive(audioMutex);
        return;
    }

    bool reachedEof = false;

    if (currentMp3File) {
        int remaining = mp3BufLen - mp3BufPos;
        if (remaining < MP3_REFILL_THRESH && currentMp3File.available()) {
            if (mp3BufPos > 0 && remaining > 0) {
                memmove(mp3InputBuf, mp3InputBuf + mp3BufPos, remaining);
            }
            mp3BufLen = remaining;
            mp3BufPos = 0;

            int bytesToRead = MP3_BUF_SIZE - mp3BufLen;
            if (bytesToRead > 0) {
                int bytesRead = currentMp3File.read(mp3InputBuf + mp3BufLen, bytesToRead);
                if (bytesRead > 0) {
                    mp3BufLen += bytesRead;
                }
            }
            currentFilePos = currentMp3File.position();
        }

        remaining = mp3BufLen - mp3BufPos;
        if (remaining > 0) {
            int samples = mp3dec_decode_frame(&mp3dec, mp3InputBuf + mp3BufPos, remaining, pcmBuf, &mp3FrameInfo);

            if (mp3FrameInfo.frame_bytes > 0) {
                mp3BufPos += mp3FrameInfo.frame_bytes;

                if (samples > 0) {
                    if (mp3FrameInfo.hz > 0 && (uint32_t)mp3FrameInfo.hz != currentSampleRate) {
                        currentSampleRate = mp3FrameInfo.hz;
                        i2s_set_sample_rates(I2S_NUM_0, currentSampleRate);
                    }

                    if (mp3FrameInfo.bitrate_kbps > 0 && (uint32_t)mp3FrameInfo.bitrate_kbps != detectedBitrateKbps) {
                        detectedBitrateKbps = mp3FrameInfo.bitrate_kbps;
                        if (currentFileSize > 0) {
                            uint32_t d = (uint32_t)((currentFileSize * 8ULL) / (detectedBitrateKbps * 1000ULL));
                            if (d < 1) d = 1;
                            trackDurationSec = d;
                            if (currentTrackIdx >= 0 && currentTrackIdx < totalTracks) {
                                trackDuration[currentTrackIdx] = (uint16_t)(d < 65535 ? d : 65535);
                            }
                        }
                    }

                    if (mp3FrameInfo.channels == 1) {
                        // Expand MONO -> STEREO in-place (backwards) so I2S stereo DMA plays at exact 1.0x speed
                        for (int i = samples - 1; i >= 0; i--) {
                            int16_t s = pcmBuf[i];
                            pcmBuf[i * 2]     = s;
                            pcmBuf[i * 2 + 1] = s;
                        }
                    }

                    size_t pcmBytes = (size_t)samples * 2 * sizeof(int16_t);
                    size_t bytesWritten = 0;
                    if (audioMutex) xSemaphoreGive(audioMutex);
                    i2s_write(I2S_NUM_0, pcmBuf, pcmBytes, &bytesWritten, 50);
                    return;
                }
            } else {
                int nextSync = findNextMp3Sync(mp3InputBuf, mp3BufPos + 1, mp3BufLen);
                if (nextSync > mp3BufPos) {
                    mp3BufPos = nextSync;
                } else {
                    mp3BufPos = (mp3BufLen > 1) ? (mp3BufLen - 1) : mp3BufLen;
                    if (!currentMp3File.available()) {
                        reachedEof = true;
                    }
                }
            }
        } else {
            reachedEof = true;
        }
    } else {
        reachedEof = true;
    }

    if (audioMutex) xSemaphoreGive(audioMutex);

    if (reachedEof) {
        Serial.println("[PLAYER] Track finished. Handling automatic next track...");
        if (repeatMode == REPEAT_ONE) {
            playTrack(currentTrackIdx);
        } else if (repeatMode == REPEAT_ALL) {
            nextTrack();
        } else {
            if (currentTrackIdx < totalTracks - 1) {
                nextTrack();
            } else {
                state = STATE_STOPPED;
                i2s_zero_dma_buffer(I2S_NUM_0);
                Serial.println("[PLAYER] Playlist finished (Repeat OFF). Stopped.");
            }
        }
    }
}

uint8_t AudioPlayer::getProgressPercent() const {
    uint32_t total = currentFileSize;
    uint32_t pos = currentFilePos;
    if (total > 0) {
        uint8_t pct = (uint8_t)((pos * 100ULL) / total);
        return (pct > 100) ? 100 : pct;
    }
    return 0;
}

uint32_t AudioPlayer::getCurrentPositionSec() const {
    uint32_t total = currentFileSize;
    uint32_t pos = currentFilePos;
    uint32_t dur = trackDurationSec;
    if (total > 0 && dur > 0) {
        return (uint32_t)((pos * (uint64_t)dur) / total);
    }
    return 0;
}

uint32_t AudioPlayer::getTrackDurationSec() const {
    return trackDurationSec;
}

const char* AudioPlayer::getCurrentTrackName() const {
    if (currentTrackIdx >= 0 && currentTrackIdx < totalTracks) {
        return trackName[currentTrackIdx];
    }
    return "MP3 Bulunamadı";
}

const char* AudioPlayer::getTrackNameAt(int16_t idx) const {
    if (idx >= 0 && idx < totalTracks) {
        return trackName[idx];
    }
    return "";
}

uint16_t AudioPlayer::getTrackDurationAt(int16_t idx) {
    if (idx < 0 || idx >= totalTracks) return 0;
    if (trackDuration[idx] == 0 && isSdAvailable) {
        // Fast lazy POSIX stat() estimation (no file open!)
        char full[MAX_PATH_LEN + 16];
        snprintf(full, sizeof(full), "/sdcard%s", trackPath[idx]);
        struct stat st;
        if (stat(full, &st) == 0 && st.st_size > 0) {
            uint32_t est = (uint32_t)(((uint64_t)st.st_size * 8ULL) / (128 * 1000ULL));
            if (est < 1) est = 1;
            if (est > 65000) est = 65000;
            trackDuration[idx] = (uint16_t)est;
        }
    }
    return trackDuration[idx];
}

const char* AudioPlayer::getPlaylistNameAt(int16_t idx) const {
    if (idx >= 0 && idx < totalPlaylists) {
        return playlistName[idx];
    }
    return "";
}
