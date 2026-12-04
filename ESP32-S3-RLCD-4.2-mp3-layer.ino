/*
 * Waveshare ESP32-S3-RLCD-4.2 MP3 Player - Full Edition
 *
 * Target Board: Waveshare ESP32-S3-RLCD-4.2 (16MB Flash, 8MB OPI PSRAM)
 * Display: 4.2" RLCD 400x300 (ST7305 Controller - 180° Flipped)
 *
 * FEATURES:
 * - Startup Menu with configurable auto-continue timeout (1/3/5s), Settings, and M3U Playlists
 * - Instant zero-lag menu navigation (Left=Up, Right=Down, Long Press=Select)
 * - Bilingual UI: English (Default) & Turkish (Türkçe)
 * - Persistent SD Card Settings (/settings.cfg)
 * - M3U / M3U8 Playlist Support + Multi-Folder MP3 Scanning
 * - 3 Playlist Layouts: Off, Top-Right (Song Info Left / Playlist Right), Replace Game
 * - Scrolling long track names with track number & MM:SS duration
 * - Auto-Off Sleep Timer (15/30/45/60/90 min) with optional Auto Volume Fade (-3%/min in last 30 min)
 * - 3 High-Detail Retro Game Visualizers: Chrome Dino Run, Galaga, Pac-Man
 */

#include "config.h"
#include "settings.h"
#include "display_st7305.h"
#include "buttons.h"
#include "audio_player.h"
#include "game_anim.h"
#include "esp_sleep.h"
#include "driver/rtc_io.h"

enum UiScreen : uint8_t {
    UI_START_MENU = 0,
    UI_SETTINGS,
    UI_PLAYLIST_MENU,
    UI_PLAYER
};

UiScreen currentScreen = UI_START_MENU;

unsigned long lastRenderTime = 0;
const unsigned long RENDER_INTERVAL_MS = 40; // 25 FPS

// Menu navigation & timeout state
int16_t startMenuCursor = 0;
int16_t settingsCursor = 0;
int16_t playlistMenuCursor = 0;
unsigned long startMenuLastActivity = 0;

// Scrolling text states
int16_t titleScrollOffset = 0;
int16_t listScrollOffset = 0;
int16_t lastScrolledTrackIdx = -1;
unsigned long lastScrollTick = 0;

// Auto-Off Sleep Timer & Auto-Fade state
uint32_t sleepRemainingSec = 0;
bool sleepTimerActive = false;
unsigned long lastSleepTickMs = 0;
uint8_t fadeSecondCounter = 0;

// Periodic 10-second resume save timer
unsigned long lastResumeSaveMs = 0;
const unsigned long RESUME_SAVE_INTERVAL_MS = 10000;

// Fullscreen Visualizer inactivity timer
unsigned long lastPlayerActivityMs = 0;
bool isFullscreenActive = false;

// Tiny bilingual helper
static inline const char* tr(const char* en, const char* turkish) {
    return Settings.isTurkish() ? turkish : en;
}

// ============================================================================
// HELPER: APPLY SETTINGS & START PLAYBACK
// ============================================================================

void resetSleepTimer() {
    if (Settings.data.autoOffMinutes > 0) {
        sleepRemainingSec = (uint32_t)Settings.data.autoOffMinutes * 60UL;
        sleepTimerActive = true;
    } else {
        sleepRemainingSec = 0;
        sleepTimerActive = false;
    }
    lastSleepTickMs = millis();
    fadeSecondCounter = 0;
}

void applySettingsToPlayer() {
    Player.setRepeatMode((RepeatMode)Settings.data.repeatMode);
    // Volume always starts from Settings.defaultVolume (never restored from resume.cfg)
    Player.setVolume(Settings.data.defaultVolume);
    resetSleepTimer();
}

void enterPlayerResume() {
    applySettingsToPlayer();
    if (Settings.data.autoResume) {
        Player.resumeLastSession(Settings.data.scanFolder);
    } else if (Player.loadFolderTracks(Settings.data.scanFolder)) {
        Player.playTrack(0, 0);
    }
    GameAnim.syncTrack(Player.getCurrentTrackIndex(), Settings.data.gameMode);
    currentScreen = UI_PLAYER;
    Buttons.resetState();
    lastResumeSaveMs = millis();
    lastPlayerActivityMs = millis();
    isFullscreenActive = false;
    titleScrollOffset = 0;
    listScrollOffset = 0;
}

void enterPlayerFromFolder(uint8_t folderMode) {
    applySettingsToPlayer();
    if (Player.loadFolderTracks(folderMode)) {
        Player.playTrack(0, 0);
        if (Settings.data.autoResume) Player.saveResumeState();
    }
    GameAnim.syncTrack(Player.getCurrentTrackIndex(), Settings.data.gameMode);
    currentScreen = UI_PLAYER;
    Buttons.resetState();
    lastResumeSaveMs = millis();
    lastPlayerActivityMs = millis();
    isFullscreenActive = false;
    titleScrollOffset = 0;
    listScrollOffset = 0;
}

void enterPlayerFromM3U(int16_t m3uIndex) {
    applySettingsToPlayer();
    if (Player.loadM3UPlaylist(m3uIndex)) {
        Player.playTrack(0, 0);
        if (Settings.data.autoResume) Player.saveResumeState();
    } else {
        if (Player.loadFolderTracks(SCAN_ALL)) {
            Player.playTrack(0, 0);
            if (Settings.data.autoResume) Player.saveResumeState();
        }
    }
    GameAnim.syncTrack(Player.getCurrentTrackIndex(), Settings.data.gameMode);
    currentScreen = UI_PLAYER;
    Buttons.resetState();
    lastResumeSaveMs = millis();
    lastPlayerActivityMs = millis();
    isFullscreenActive = false;
    titleScrollOffset = 0;
    listScrollOffset = 0;
}

void enterSleepMode() {
    Serial.println("[SLEEP] Auto-off timer reached 0. Saving resume & entering deep sleep...");
    Player.stopAndSleep();

    Screen.clear(COLOR_BG);
    Screen.drawRect(30, 95, 340, 110, COLOR_FG);
    Screen.drawRect(33, 98, 334, 104, COLOR_FG);
    Screen.drawStringCenterRightHalf(125, tr("SLEEP MODE", "UYKU MODU"), COLOR_FG, 2);
    Screen.drawStringCenterRightHalf(155, tr("Auto power-off completed.", "Otomatik kapanma tamamlandı."), COLOR_FG, 1);
    Screen.drawStringCenterRightHalf(175, tr("Press any button to wake up.", "Uyandırmak için bir tuşa basın."), COLOR_FG, 1);
    Screen.display();

    // Ensure both buttons are released before arming wakeup
    unsigned long waitStart = millis();
    while ((digitalRead(PIN_BTN_PREV) == LOW || digitalRead(PIN_BTN_NEXT) == LOW) &&
           (millis() - waitStart < 1500)) {
        delay(20);
    }
    delay(150);

    // Enable RTC pull-ups and EXT1 ANY_LOW wakeup on BOTH GPIO 0 (Right/BOOT) and GPIO 18 (Left/KEY)
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_PREV);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_PREV);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_NEXT);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_NEXT);

    uint64_t wakeMask = (1ULL << PIN_BTN_PREV) | (1ULL << PIN_BTN_NEXT);
    esp_sleep_enable_ext1_wakeup(wakeMask, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

void updateSleepTimer() {
    if (currentScreen != UI_PLAYER || !sleepTimerActive) return;

    unsigned long now = millis();
    if (now - lastSleepTickMs >= 1000) {
        lastSleepTickMs += 1000;
        if (sleepRemainingSec > 0) {
            sleepRemainingSec--;

            // Auto Volume Fade: in the last 30 minutes (<= 1800s), reduce volume by 3% every minute
            if (Settings.data.autoFadeVolume && sleepRemainingSec <= 1800) {
                fadeSecondCounter++;
                if (fadeSecondCounter >= 60) {
                    fadeSecondCounter = 0;
                    uint8_t vol = Player.getVolume();
                    uint8_t nextVol = (vol > 3) ? (vol - 3) : 0;
                    Player.setVolume(nextVol);
                    Serial.printf("[SLEEP] Auto-fade volume -> %u%% (rem: %lu min)\n",
                                  nextVol, (unsigned long)(sleepRemainingSec / 60));
                }
            }
        }

        if (sleepRemainingSec == 0) {
            enterSleepMode();
        }
    }
}

// ============================================================================
// UI DRAWING HELPERS
// ============================================================================

void drawEqualizerBarsLandscape(int16_t x, int16_t y, bool isPlaying) {
    static uint8_t heights[8] = {4, 10, 16, 8, 14, 6, 12, 5};
    static unsigned long lastEqTime = 0;

    if (isPlaying && (millis() - lastEqTime > 90)) {
        lastEqTime = millis();
        for (int i = 0; i < 8; i++) {
            heights[i] = random(3, 16);
        }
    }

    for (int i = 0; i < 8; i++) {
        int16_t h = isPlaying ? heights[i] : 2;
        Screen.fillRect(x + (i * 4), y + (16 - h), 2, h, COLOR_BG);
    }
}

void drawHintFooter(const char* hint) {
    Screen.fillRect(0, 282, 400, 18, COLOR_FG);
    Screen.drawString(8, 285, hint, COLOR_BG, 1);
}

// Render live playlist inside any rectangle (bx, by, bw, bh)
// Format: "01  Song Name (scrolling if long)   03:45"
void drawLivePlaylistBox(int16_t bx, int16_t by, int16_t bw, int16_t bh, bool showBorder) {
    if (showBorder) {
        Screen.drawRect(bx, by, bw, bh, COLOR_FG);
        bx += 2; by += 2; bw -= 4; bh -= 4;
    }

    uint16_t total = Player.getTotalTracks();
    int16_t active = Player.getCurrentTrackIndex();

    if (total == 0) {
        Screen.drawString(bx + 6, by + 10, tr("Playlist empty", "Liste boş"), COLOR_FG, 1);
        return;
    }

    const int16_t rowH = 14;
    int16_t visibleRows = bh / rowH;
    if (visibleRows < 1) visibleRows = 1;

    int16_t startIdx = active - (visibleRows / 2);
    if (startIdx < 0) startIdx = 0;
    if (startIdx > (int16_t)total - visibleRows) {
        startIdx = (int16_t)total - visibleRows;
        if (startIdx < 0) startIdx = 0;
    }

    const int16_t numColW = 20;
    const int16_t durColW = 34;
    int16_t nameClipX0 = bx + numColW;
    int16_t nameClipX1 = bx + bw - durColW - 2;
    int16_t nameAreaW = nameClipX1 - nameClipX0;
    if (nameAreaW < 20) nameAreaW = 20;

    bool statDoneThisFrame = false;

    for (int16_t row = 0; row < visibleRows; row++) {
        int16_t idx = startIdx + row;
        if (idx >= (int16_t)total) break;

        int16_t ry = by + row * rowH;
        bool isActive = (idx == active);

        uint8_t fg = COLOR_FG;
        if (isActive) {
            Screen.fillRect(bx, ry, bw, rowH, COLOR_FG);
            fg = COLOR_BG;
        }

        char numStr[8];
        snprintf(numStr, sizeof(numStr), "%02d", idx + 1);
        Screen.drawString(bx + 2, ry + 1, numStr, fg, 1);

        const char* name = Player.getTrackNameAt(idx);
        int16_t nameW = Screen.getStringWidth(name, 1);
        int16_t drawX = nameClipX0;

        if (nameW > nameAreaW) {
            int16_t cycle = nameW + 30;
            int16_t shift = (listScrollOffset + row * 12) % cycle;
            drawX = nameClipX0 - shift;
            Screen.drawStringClipped(drawX, ry + 1, nameClipX0, nameClipX1, name, fg, 1);
            if (drawX + nameW + 30 < nameClipX1) {
                Screen.drawStringClipped(drawX + cycle, ry + 1, nameClipX0, nameClipX1, name, fg, 1);
            }
        } else {
            Screen.drawStringClipped(drawX, ry + 1, nameClipX0, nameClipX1, name, fg, 1);
        }

        uint16_t dur = 0;
        if (!statDoneThisFrame) {
            dur = Player.getTrackDurationAt(idx);
            statDoneThisFrame = true;
        } else {
            dur = (idx == active) ? (uint16_t)Player.getTrackDurationSec() : Player.getTrackDurationAt(idx);
        }
        char durStr[10];
        if (dur > 0) {
            snprintf(durStr, sizeof(durStr), "%02u:%02u", dur / 60, dur % 60);
        } else {
            snprintf(durStr, sizeof(durStr), "--:--");
        }
        Screen.drawString(bx + bw - durColW, ry + 1, durStr, fg, 1);
    }
}

// ============================================================================
// SCREEN 1: STARTUP MENU
// ============================================================================

void drawStartMenu() {
    Screen.clear(COLOR_BG);

    uint32_t elapsedMs = millis() - startMenuLastActivity;
    uint32_t timeoutMs = (uint32_t)Settings.data.startMenuTimeout * 1000UL;
    uint32_t remSec = (elapsedMs < timeoutMs) ? ((timeoutMs - elapsedMs + 999) / 1000) : 0;

    Screen.fillRect(0, 0, 400, 26, COLOR_FG);
    Screen.drawString(10, 6, tr("RLCD 4.2 MP3 PLAYER - START MENU", "RLCD 4.2 MP3 PLAYER - BAŞLANGIÇ MENÜSÜ"), COLOR_BG, 1);
    char tStr[12];
    snprintf(tStr, sizeof(tStr), "[%lus]", (unsigned long)remSec);
    Screen.drawString(362, 6, tStr, COLOR_BG, 1);

    uint16_t numPl = Player.getTotalPlaylists();
    int16_t totalItems = 3 + numPl;
    if (startMenuCursor >= totalItems) startMenuCursor = 0;

    int16_t y = 34;
    const int16_t rowH = 22;

    for (int16_t i = 0; i < 3; i++) {
        char label[48];
        if (i == 0) {
            snprintf(label, sizeof(label), "%s (%lu)", tr("Continue", "Devam"), (unsigned long)remSec);
        } else if (i == 1) {
            snprintf(label, sizeof(label), "%s", tr("Settings", "Ayarlar"));
        } else {
            snprintf(label, sizeof(label), "Playlist (%u)", numPl);
        }

        bool sel = (startMenuCursor == i);
        if (sel) {
            Screen.fillRect(10, y, 380, rowH - 2, COLOR_FG);
            Screen.drawString(18, y + 4, ">", COLOR_BG, 2);
            Screen.drawString(34, y + 4, label, COLOR_BG, 2);
        } else {
            Screen.drawString(34, y + 4, label, COLOR_FG, 2);
        }
        y += rowH;
    }

    // Visual separator line ("_______")
    Screen.drawLine(12, y + 4, 388, y + 4, COLOR_FG);
    Screen.drawLine(12, y + 6, 388, y + 6, COLOR_FG);
    y += 12;

    if (numPl == 0) {
        Screen.drawString(24, y + 8, tr("(No .m3u playlists found on SD card)", "(SD kartta .m3u playlist bulunamadı)"), COLOR_FG, 1);
        Screen.drawString(24, y + 26, tr("Select Continue to play MP3s from SD folders.", "Devam seçilince SD klasörlerindeki MP3'ler çalar."), COLOR_FG, 1);
    } else {
        const int16_t m3uRowH = 20;
        int16_t maxVisible = (276 - y) / m3uRowH;
        if (maxVisible < 1) maxVisible = 1;

        int16_t plStart = 0;
        if (startMenuCursor >= 3) {
            int16_t plCur = startMenuCursor - 3;
            if (plCur >= maxVisible) {
                plStart = plCur - maxVisible + 1;
            }
        }

        for (int16_t k = 0; k < maxVisible && (plStart + k) < (int16_t)numPl; k++) {
            int16_t plIdx = plStart + k;
            int16_t itemIdx = 3 + plIdx;
            bool sel = (startMenuCursor == itemIdx);
            int16_t ry = y + k * m3uRowH;

            if (sel) {
                Screen.fillRect(10, ry, 380, m3uRowH - 2, COLOR_FG);
                Screen.drawString(18, ry + 3, ">", COLOR_BG, 1);
                Screen.drawStringClipped(32, ry + 3, 32, 384, Player.getPlaylistNameAt(plIdx), COLOR_BG, 1);
            } else {
                Screen.drawStringClipped(32, ry + 3, 32, 384, Player.getPlaylistNameAt(plIdx), COLOR_FG, 1);
            }
        }
    }

    drawHintFooter(tr("LEFT:Up   RIGHT:Down   LONG PRESS:Select", "SOL:Yukarı   SAĞ:Aşağı   UZUN BAS:Seç"));
    Screen.display();
}

// ============================================================================
// SCREEN 2: SETTINGS MENU (SAVED TO SD CARD, SCROLLABLE 10 ITEMS)
// ============================================================================

static const int16_t SETTINGS_ITEM_COUNT = 12; // 11 settings + Save & Back

void drawSettingsMenu() {
    Screen.clear(COLOR_BG);

    Screen.fillRect(0, 0, 400, 26, COLOR_FG);
    Screen.drawString(10, 6, tr("SETTINGS  (Auto-Saved to SD Card)", "AYARLAR  (SD Karta Otomatik Kaydedilir)"), COLOR_BG, 1);

    const char* labelsEN[SETTINGS_ITEM_COUNT] = {
        "Language / Dil",
        "Repeat Mode",
        "Game / Visualizer",
        "Playlist View",
        "Default Volume",
        "Auto-Off Timer",
        "Auto Volume Fade",
        "Auto Resume",
        "Fullscreen Delay",
        "MP3 Scan Folder",
        "Start Menu Timeout",
        "<< Save & Back"
    };
    const char* labelsTR[SETTINGS_ITEM_COUNT] = {
        "Dil / Language",
        "Tekrar (Repeat)",
        "Oyun / Görsel",
        "Playlist Görünümü",
        "Varsayılan Ses",
        "Oto-Kapan Süresi",
        "Oto-Kapan Ses Kıs",
        "Oto Devam (Konum)",
        "Tam Ekran Süresi",
        "MP3 Tarama Klasörü",
        "Açılış Menü Süresi",
        "<< Kaydet ve Geri Dön"
    };

    char valBuf[32];
    const int16_t startY = 30;
    const int16_t rowH = 24;
    const int16_t maxVisible = 10; // Scrollable 10-row viewport

    int16_t firstIdx = 0;
    if (settingsCursor >= maxVisible) {
        firstIdx = settingsCursor - maxVisible + 1;
    }

    for (int16_t k = 0; k < maxVisible && (firstIdx + k) < SETTINGS_ITEM_COUNT; k++) {
        int16_t i = firstIdx + k;
        int16_t ry = startY + k * rowH;
        bool sel = (settingsCursor == i);

        valBuf[0] = '\0';
        switch (i) {
            case 0: snprintf(valBuf, sizeof(valBuf), "%s", Settings.getLanguageLabel()); break;
            case 1: snprintf(valBuf, sizeof(valBuf), "%s", Settings.getRepeatLabel()); break;
            case 2: snprintf(valBuf, sizeof(valBuf), "%s", Settings.getGameModeLabel()); break;
            case 3: snprintf(valBuf, sizeof(valBuf), "%s", Settings.getPlaylistViewLabel()); break;
            case 4: snprintf(valBuf, sizeof(valBuf), "%u%%", Settings.data.defaultVolume); break;
            case 5:
                if (Settings.data.autoOffMinutes == 0) snprintf(valBuf, sizeof(valBuf), "%s", tr("Off", "Kapalı"));
                else snprintf(valBuf, sizeof(valBuf), "%u %s", Settings.data.autoOffMinutes, tr("min", "dk"));
                break;
            case 6:
                snprintf(valBuf, sizeof(valBuf), "%s",
                         Settings.data.autoFadeVolume ? tr("On (-3%/min)", "Açık (-3%/dk)") : tr("Off", "Kapalı"));
                break;
            case 7:
                snprintf(valBuf, sizeof(valBuf), "%s",
                         Settings.data.autoResume ? tr("On", "Açık") : tr("Off", "Kapalı"));
                break;
            case 8:
                if (Settings.data.fullscreenSec == 0) snprintf(valBuf, sizeof(valBuf), "%s", tr("Off", "Kapalı"));
                else snprintf(valBuf, sizeof(valBuf), "%u %s", Settings.data.fullscreenSec, tr("sec", "sn"));
                break;
            case 9:  snprintf(valBuf, sizeof(valBuf), "%s", Settings.getScanFolderLabel()); break;
            case 10: snprintf(valBuf, sizeof(valBuf), "%u %s", Settings.data.startMenuTimeout, tr("sec", "sn")); break;
            case 11: valBuf[0] = '\0'; break;
        }

        uint8_t fg = COLOR_FG;
        if (sel) {
            Screen.fillRect(8, ry, 384, rowH - 2, COLOR_FG);
            fg = COLOR_BG;
            Screen.drawString(14, ry + 5, ">", fg, 1);
        }

        const char* lbl = Settings.isTurkish() ? labelsTR[i] : labelsEN[i];
        Screen.drawString(26, ry + 5, lbl, fg, 1);
        if (valBuf[0] != '\0') {
            int16_t vw = Screen.getStringWidth(valBuf, 1);
            Screen.drawString(384 - vw, ry + 5, valBuf, fg, 1);
        }
    }

    drawHintFooter(tr("LEFT:Up   RIGHT:Down   LONG PRESS:Change / Back", "SOL:Yukarı   SAĞ:Aşağı   UZUN BAS:Değiştir / Geri"));
    Screen.display();
}

// ============================================================================
// SCREEN 3: PLAYLIST MENU
// ============================================================================

void drawPlaylistMenu() {
    Screen.clear(COLOR_BG);

    Screen.fillRect(0, 0, 400, 26, COLOR_FG);
    Screen.drawString(10, 6, tr("SELECT PLAYLIST (.m3u)", "PLAYLIST SEÇİMİ (.m3u)"), COLOR_BG, 1);

    uint16_t numPl = Player.getTotalPlaylists();
    int16_t totalItems = 1 + numPl;
    if (playlistMenuCursor >= totalItems) playlistMenuCursor = 0;

    const int16_t startY = 34;
    const int16_t rowH = 22;
    int16_t maxVisible = (276 - startY) / rowH;

    int16_t startIdx = 0;
    if (playlistMenuCursor >= maxVisible) {
        startIdx = playlistMenuCursor - maxVisible + 1;
    }

    for (int16_t k = 0; k < maxVisible && (startIdx + k) < totalItems; k++) {
        int16_t idx = startIdx + k;
        int16_t ry = startY + k * rowH;
        bool sel = (playlistMenuCursor == idx);
        uint8_t fg = COLOR_FG;

        if (sel) {
            Screen.fillRect(10, ry, 380, rowH - 2, COLOR_FG);
            fg = COLOR_BG;
            Screen.drawString(16, ry + 4, ">", fg, 1);
        }

        if (idx == 0) {
            Screen.drawString(30, ry + 4,
                              tr("Cancel (Play all SD root/mp3/music)", "Vazgeç (SD root/mp3/music tüm şarkılar)"),
                              fg, 1);
        } else {
            Screen.drawStringClipped(30, ry + 4, 30, 384, Player.getPlaylistNameAt(idx - 1), fg, 1);
        }
    }

    if (numPl == 0) {
        Screen.drawString(24, 72, tr("No .m3u playlist files found on SD card.", "SD kartta .m3u playlist dosyası bulunamadı."), COLOR_FG, 1);
        Screen.drawString(24, 92, tr("Select Cancel to play all MP3 files.", "Vazgeç seçerek tüm MP3 dosyalarını çalabilirsiniz."), COLOR_FG, 1);
    }

    drawHintFooter(tr("LEFT:Up   RIGHT:Down   LONG PRESS:Play", "SOL:Yukarı   SAĞ:Aşağı   UZUN BAS:Çal"));
    Screen.display();
}

// ============================================================================
// SCREEN 4: PLAYER UI (SUPPORTS ALL 3 PLAYLIST VIEW MODES)
// ============================================================================

void drawPlayerUI() {
    Screen.clear(COLOR_BG);

    // FULLSCREEN VISUALIZER MODE (400x300) after configured inactivity delay
    if (isFullscreenActive &&
        Settings.data.gameMode != GAME_SET_OFF &&
        Settings.data.playlistView != PL_VIEW_REPLACE_GAME) {
        GameAnim.setViewport(4, 292);
        GameAnim.render(Player.isPlaying());
        Screen.display();
        return;
    }

    // 1. HEADER BAR (Y: 0..24)
    Screen.fillRect(0, 0, 400, 24, COLOR_FG);

    Screen.drawString(6, 6, Player.isPlaying() ? "[PLAY]" : "[PAUSE]", COLOR_BG, 1);
    drawEqualizerBarsLandscape(58, 4, Player.isPlaying());

    char rptStr[12];
    snprintf(rptStr, sizeof(rptStr), "RPT:%s", Player.getRepeatModeStr());
    Screen.drawString(104, 6, rptStr, COLOR_BG, 1);

    char volStr[12];
    snprintf(volStr, sizeof(volStr), "VOL:%u%%", Player.getVolume());
    Screen.drawString(164, 6, volStr, COLOR_BG, 1);

    if (sleepTimerActive) {
        char slpStr[14];
        snprintf(slpStr, sizeof(slpStr), "SLP:%lum", (unsigned long)((sleepRemainingSec + 59) / 60));
        Screen.drawString(230, 6, slpStr, COLOR_BG, 1);
    }

    char trkStr[16];
    snprintf(trkStr, sizeof(trkStr), "%02d/%02d",
             Player.getCurrentTrackIndex() + 1,
             Player.getTotalTracks());
    Screen.drawString(344, 6, trkStr, COLOR_BG, 1);
    Screen.drawLine(0, 24, 400, 24, COLOR_FG);

    // Update scrolling offsets smoothly
    if (Player.getCurrentTrackIndex() != lastScrolledTrackIdx) {
        lastScrolledTrackIdx = Player.getCurrentTrackIndex();
        titleScrollOffset = 0;
        listScrollOffset = 0;
    }
    if (millis() - lastScrollTick >= 60) {
        lastScrollTick = millis();
        titleScrollOffset += 2;
        listScrollOffset += 1;
    }

    const char* trackName = Player.getCurrentTrackName();
    uint32_t posSec = Player.getCurrentPositionSec();
    uint32_t durSec = Player.getTrackDurationSec();
    uint8_t pct = Player.getProgressPercent();

    char timeStr[24];
    snprintf(timeStr, sizeof(timeStr), "%02lu:%02lu / %02lu:%02lu",
             (unsigned long)(posSec / 60), (unsigned long)(posSec % 60),
             (unsigned long)(durSec / 60), (unsigned long)(durSec % 60));

    uint8_t plView = Settings.data.playlistView;
    uint8_t gMode = Settings.data.gameMode;

    if (plView == PL_VIEW_TOP) {
        // LAYOUT A: SONG INFO + PROGRESS ON LEFT, LIVE PLAYLIST ON RIGHT
        int16_t leftClip0 = 6;
        int16_t leftClip1 = 186;
        int16_t leftW = leftClip1 - leftClip0;
        int16_t titleW = Screen.getStringWidth(trackName, 2);

        if (titleW > leftW) {
            int16_t cycle = titleW + 36;
            int16_t shift = titleScrollOffset % cycle;
            int16_t tx = leftClip0 - shift;
            Screen.drawStringClipped(tx, 30, leftClip0, leftClip1, trackName, COLOR_FG, 2);
            if (tx + cycle < leftClip1) {
                Screen.drawStringClipped(tx + cycle, 30, leftClip0, leftClip1, trackName, COLOR_FG, 2);
            }
        } else {
            Screen.drawStringClipped(leftClip0, 30, leftClip0, leftClip1, trackName, COLOR_FG, 2);
        }

        Screen.drawStringClipped(6, 52, 6, 186, Player.getActiveSourceName(), COLOR_FG, 1);
        Screen.drawString(6, 70, timeStr, COLOR_FG, 1);

        int16_t barX = 6, barY = 88, barW = 178, barH = 10;
        Screen.drawRect(barX, barY, barW, barH, COLOR_FG);
        int16_t fillW = (pct * (barW - 4)) / 100;
        if (fillW > barW - 4) fillW = barW - 4;
        if (fillW > 0) Screen.fillRect(barX + 2, barY + 2, fillW, barH - 4, COLOR_FG);

        Screen.drawLine(190, 24, 190, 112, COLOR_FG);
        drawLivePlaylistBox(193, 26, 204, 84, false);
        Screen.drawLine(0, 112, 400, 112, COLOR_FG);

        if (gMode != GAME_SET_OFF) {
            GameAnim.setViewport(114, 182);
            GameAnim.render(Player.isPlaying());
        } else {
            Screen.drawRect(4, 116, 392, 178, COLOR_FG);
            Screen.drawStringCenterRightHalf(185, tr("Game Visualizer Off", "Oyun Simülasyonu Kapalı"), COLOR_FG, 2);
            Screen.drawStringCenterRightHalf(210, tr("Enable it from the Settings menu.", "Ayarlar menüsünden açabilirsiniz."), COLOR_FG, 1);
        }
    } else if (plView == PL_VIEW_REPLACE_GAME) {
        // LAYOUT B: SONG INFO TOP, FULL-HEIGHT PLAYLIST IN PLACE OF GAME
        int16_t topClip0 = 8, topClip1 = 392;
        int16_t topW = topClip1 - topClip0;
        int16_t titleW = Screen.getStringWidth(trackName, 2);

        if (titleW > topW) {
            int16_t cycle = titleW + 40;
            int16_t shift = titleScrollOffset % cycle;
            int16_t tx = topClip0 - shift;
            Screen.drawStringClipped(tx, 32, topClip0, topClip1, trackName, COLOR_FG, 2);
            if (tx + cycle < topClip1) {
                Screen.drawStringClipped(tx + cycle, 32, topClip0, topClip1, trackName, COLOR_FG, 2);
            }
        } else {
            Screen.drawStringCenterRightHalf(32, trackName, COLOR_FG, 2);
        }

        Screen.drawString(10, 62, timeStr, COLOR_FG, 1);
        int16_t barX = 120, barY = 64, barW = 268, barH = 10;
        Screen.drawRect(barX, barY, barW, barH, COLOR_FG);
        int16_t fillW = (pct * (barW - 4)) / 100;
        if (fillW > barW - 4) fillW = barW - 4;
        if (fillW > 0) Screen.fillRect(barX + 2, barY + 2, fillW, barH - 4, COLOR_FG);

        Screen.drawLine(0, 84, 400, 84, COLOR_FG);

        Screen.drawRect(4, 88, 392, 206, COLOR_FG);
        Screen.drawString(10, 91, tr("PLAYLIST:", "ÇALMA LİSTESİ:"), COLOR_FG, 1);
        Screen.drawStringClipped(104, 91, 104, 388, Player.getActiveSourceName(), COLOR_FG, 1);
        Screen.drawLine(4, 104, 395, 104, COLOR_FG);
        drawLivePlaylistBox(6, 106, 388, 186, false);
    } else {
        // LAYOUT C: PLAYLIST OFF (FULL-WIDTH TOP + FULL GAME BELOW)
        int16_t topClip0 = 8, topClip1 = 392;
        int16_t topW = topClip1 - topClip0;
        int16_t titleW = Screen.getStringWidth(trackName, 2);

        if (titleW > topW) {
            int16_t cycle = titleW + 40;
            int16_t shift = titleScrollOffset % cycle;
            int16_t tx = topClip0 - shift;
            Screen.drawStringClipped(tx, 32, topClip0, topClip1, trackName, COLOR_FG, 2);
            if (tx + cycle < topClip1) {
                Screen.drawStringClipped(tx + cycle, 32, topClip0, topClip1, trackName, COLOR_FG, 2);
            }
        } else {
            Screen.drawStringCenterRightHalf(32, trackName, COLOR_FG, 2);
        }

        Screen.drawString(10, 64, timeStr, COLOR_FG, 1);
        int16_t barX = 120, barY = 66, barW = 268, barH = 10;
        Screen.drawRect(barX, barY, barW, barH, COLOR_FG);
        int16_t fillW = (pct * (barW - 4)) / 100;
        if (fillW > barW - 4) fillW = barW - 4;
        if (fillW > 0) Screen.fillRect(barX + 2, barY + 2, fillW, barH - 4, COLOR_FG);

        Screen.drawLine(0, 92, 400, 92, COLOR_FG);

        if (gMode != GAME_SET_OFF) {
            GameAnim.setViewport(98, 196);
            GameAnim.render(Player.isPlaying());
        } else {
            Screen.drawRect(4, 98, 392, 196, COLOR_FG);
            Screen.drawStringCenterRightHalf(180, trackName, COLOR_FG, 2);
            Screen.drawStringCenterRightHalf(206, Player.getActiveSourceName(), COLOR_FG, 1);
        }
    }

    Screen.display();
}

// ============================================================================
// BUTTON HANDLERS PER SCREEN (INSTANT REDRAW IN MENUS)
// ============================================================================

void handleStartMenuButton(ButtonEvent event) {
    if (event == BTN_NONE) return;
    startMenuLastActivity = millis();

    int16_t totalItems = 3 + Player.getTotalPlaylists();

    switch (event) {
        case BTN_NEXT_CLICK: // Left Button -> Up
            startMenuCursor--;
            if (startMenuCursor < 0) startMenuCursor = totalItems - 1;
            drawStartMenu();
            break;

        case BTN_PREV_CLICK: // Right Button -> Down
            startMenuCursor++;
            if (startMenuCursor >= totalItems) startMenuCursor = 0;
            drawStartMenu();
            break;

        case BTN_PAUSE_CLICK: // Long Press -> Select
            if (startMenuCursor == 0) {
                enterPlayerResume();
            } else if (startMenuCursor == 1) {
                settingsCursor = 0;
                currentScreen = UI_SETTINGS;
                drawSettingsMenu();
            } else if (startMenuCursor == 2) {
                playlistMenuCursor = 0;
                currentScreen = UI_PLAYLIST_MENU;
                drawPlaylistMenu();
            } else {
                enterPlayerFromM3U(startMenuCursor - 3);
            }
            break;

        default:
            break;
    }
}

void handleSettingsButton(ButtonEvent event) {
    if (event == BTN_NONE) return;

    switch (event) {
        case BTN_NEXT_CLICK: // Left -> Up
            settingsCursor--;
            if (settingsCursor < 0) settingsCursor = SETTINGS_ITEM_COUNT - 1;
            drawSettingsMenu();
            break;

        case BTN_PREV_CLICK: // Right -> Down
            settingsCursor++;
            if (settingsCursor >= SETTINGS_ITEM_COUNT) settingsCursor = 0;
            drawSettingsMenu();
            break;

        case BTN_PAUSE_CLICK: // Long Press -> Change value or Save & Back
            switch (settingsCursor) {
                case 0:  Settings.cycleLanguage(); break;
                case 1:  Settings.cycleRepeat(); break;
                case 2:  Settings.cycleGameMode(); break;
                case 3:  Settings.cyclePlaylistView(); break;
                case 4:  Settings.cycleDefaultVolume(); break;
                case 5:  Settings.cycleAutoOff(); break;
                case 6:  Settings.cycleAutoFade(); break;
                case 7:  Settings.cycleAutoResume(); break;
                case 8:  Settings.cycleFullscreenSec(); break;
                case 9:  Settings.cycleScanFolder(); break;
                case 10: Settings.cycleMenuTimeout(); break;
                case 11:
                    Settings.save();
                    startMenuLastActivity = millis();
                    currentScreen = UI_START_MENU;
                    drawStartMenu();
                    return;
            }
            Settings.save();
            drawSettingsMenu();
            break;

        default:
            break;
    }
}

void handlePlaylistMenuButton(ButtonEvent event) {
    if (event == BTN_NONE) return;

    int16_t totalItems = 1 + Player.getTotalPlaylists();

    switch (event) {
        case BTN_NEXT_CLICK: // Left -> Up
            playlistMenuCursor--;
            if (playlistMenuCursor < 0) playlistMenuCursor = totalItems - 1;
            drawPlaylistMenu();
            break;

        case BTN_PREV_CLICK: // Right -> Down
            playlistMenuCursor++;
            if (playlistMenuCursor >= totalItems) playlistMenuCursor = 0;
            drawPlaylistMenu();
            break;

        case BTN_PAUSE_CLICK: // Long Press -> Play selected
            if (playlistMenuCursor == 0) {
                enterPlayerFromFolder(SCAN_ALL);
            } else {
                enterPlayerFromM3U(playlistMenuCursor - 1);
            }
            break;

        default:
            break;
    }
}

void handlePlayerButton(ButtonEvent event) {
    if (event != BTN_NONE) {
        lastPlayerActivityMs = millis();
        if (isFullscreenActive) {
            isFullscreenActive = false;
        }
    }

    switch (event) {
        case BTN_NEXT_CLICK:
            Serial.println("[BTN] Left Single -> Previous Track");
            Player.prevTrack();
            if (Settings.data.autoResume) Player.saveResumeState();
            lastResumeSaveMs = millis();
            break;

        case BTN_NEXT_DOUBLE_CLICK:
            Serial.println("[BTN] Left Double -> Volume Down");
            Player.volumeDown();
            break;

        case BTN_NEXT_TRIPLE_CLICK:
            Serial.println("[BTN] Left Triple -> Toggle Repeat Mode");
            Player.toggleRepeatMode();
            break;

        case BTN_PREV_CLICK:
            Serial.println("[BTN] Right Single -> Next Track");
            Player.nextTrack();
            if (Settings.data.autoResume) Player.saveResumeState();
            lastResumeSaveMs = millis();
            break;

        case BTN_PREV_DOUBLE_CLICK:
            Serial.println("[BTN] Right Double -> Volume Up");
            Player.volumeUp();
            break;

        case BTN_PREV_TRIPLE_CLICK:
            Serial.println("[BTN] Right Triple -> Toggle Repeat Mode");
            Player.toggleRepeatMode();
            break;

        case BTN_PAUSE_CLICK:
            Serial.println("[BTN] Long Press -> Play/Pause");
            Player.togglePlayPause();
            if (Settings.data.autoResume) Player.saveResumeState();
            lastResumeSaveMs = millis();
            break;

        default:
            break;
    }
}

// ============================================================================
// SETUP & MAIN LOOP
// ============================================================================

void setup() {
    Serial.begin(115200);

    Serial.println("\n=========================================");
    Serial.println("  Waveshare ESP32-S3-RLCD-4.2 MP3 Player ");
    Serial.println("   Bilingual Menu + Settings + M3U Ed.   ");
    Serial.println("=========================================");

    Screen.begin();
    Buttons.begin();

    if (Player.mountSD()) {
        Settings.load();
        Player.scanM3UPlaylists();
    } else {
        Settings.setDefaults();
    }

    Player.beginHardware();
    applySettingsToPlayer();
    GameAnim.begin();

    currentScreen = UI_START_MENU;
    startMenuCursor = 0;
    startMenuLastActivity = millis();
    Buttons.resetState();
    drawStartMenu();

    Serial.println("[SYSTEM] Setup complete! Showing Startup Menu.");
}

void loop() {
    bool inMenu = (currentScreen != UI_PLAYER);
    ButtonEvent event = Buttons.checkEvents(inMenu);

    switch (currentScreen) {
        case UI_START_MENU:
            handleStartMenuButton(event);
            if (currentScreen == UI_START_MENU &&
                (millis() - startMenuLastActivity >= (uint32_t)Settings.data.startMenuTimeout * 1000UL)) {
                Serial.println("[MENU] Start menu timeout -> Auto-resuming last session.");
                enterPlayerResume();
            }
            break;

        case UI_SETTINGS:
            handleSettingsButton(event);
            break;

        case UI_PLAYLIST_MENU:
            handlePlaylistMenuButton(event);
            break;

        case UI_PLAYER:
            handlePlayerButton(event);
            updateSleepTimer();
            if (Settings.data.autoResume && Player.isPlaying() &&
                (millis() - lastResumeSaveMs >= RESUME_SAVE_INTERVAL_MS)) {
                lastResumeSaveMs = millis();
                Player.saveResumeState();
            }
            // Auto-enter Fullscreen Visualizer after configured idle seconds
            if (Settings.data.fullscreenSec > 0 &&
                Settings.data.gameMode != GAME_SET_OFF &&
                Settings.data.playlistView != PL_VIEW_REPLACE_GAME &&
                Player.isPlaying()) {
                if (!isFullscreenActive &&
                    (millis() - lastPlayerActivityMs >= (uint32_t)Settings.data.fullscreenSec * 1000UL)) {
                    isFullscreenActive = true;
                }
            } else {
                isFullscreenActive = false;
            }
            break;
    }

    // Periodic UI refresh: 25 FPS in Player, 4 FPS in Start Menu (for countdown), event-driven in submenus
    unsigned long interval = (currentScreen == UI_PLAYER) ? RENDER_INTERVAL_MS : 250;
    if (millis() - lastRenderTime >= interval) {
        lastRenderTime = millis();

        switch (currentScreen) {
            case UI_START_MENU:
                drawStartMenu();
                break;
            case UI_SETTINGS:
                // Settings only needs redraw on button press (zero SPI blocking while polling buttons!)
                break;
            case UI_PLAYLIST_MENU:
                // Playlist menu only needs redraw on button press (zero SPI blocking!)
                break;
            case UI_PLAYER:
                if (Settings.data.gameMode != GAME_SET_OFF &&
                    Settings.data.playlistView != PL_VIEW_REPLACE_GAME) {
                    GameAnim.syncTrack(Player.getCurrentTrackIndex(), Settings.data.gameMode);
                    GameAnim.update(Player.isPlaying());
                }
                drawPlayerUI();
                break;
        }
    }

    delay(1);
}
