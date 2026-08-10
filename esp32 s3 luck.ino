/*
 * Waveshare ESP32-S3-RLCD-4.2 MP3 Player - Full-Screen 180° Flipped Edition
 * 
 * Target Board: Waveshare ESP32-S3-RLCD-4.2 (16MB Flash, 8MB OPI PSRAM)
 * Display: 4.2" RLCD 400x300 (ST7305 Controller - 180° Flipped)
 * 
 * AI ENGINEERING CREDIT:
 * Coded, engineered, and documented by Google DeepMind Antigravity & Gemini
 * Project Lead & Testing: Mete Gökhan (@metegokhan)
 * 
 * FEATURES & CONTROLS (180° ROTATED HARDWARE):
 * - POSITIVE THEME: Sharp black text & retro graphics on white reflective LCD background.
 * - REPEAT MODES: Single Track (ONE), All Tracks Loop (ALL), Repeat Off (OFF)
 * - 180° ROTATED DISPLAY & MULTI-GESTURE BUTTONS:
 *     Left Physical Button (GPIO 18 / KEY):
 *       • Single Click   : Önceki Şarkı (Prev Track) ⬅️
 *       • Double Click   : Ses Kıs (-10% Volume Down) 🔉
 *       • Triple Click   : Tekrar Modu Değiştir (ALL / ONE / OFF) 🔁
 *       • Long Press     : Oynat / Duraklat (Play / Pause Toggle) ⏯️
 * 
 *     Right Physical Button (GPIO 0 / BOOT):
 *       • Single Click   : Sonraki Şarkı (Next Track) ➡️
 *       • Double Click   : Ses Aç (+10% Volume Up) 🔊
 *       • Triple Click   : Tekrar Modu Değiştir (ALL / ONE / OFF) 🔁
 *       • Long Press     : Oynat / Duraklat (Play / Pause Toggle) ⏯️
 */

#include "config.h"
#include "display_st7305.h"
#include "buttons.h"
#include "audio_player.h"
#include "game_anim.h"

unsigned long lastRenderTime = 0;
const unsigned long RENDER_INTERVAL_MS = 40; // 25 FPS display update rate

int16_t scrollTextX = 390;
unsigned long lastScrollTime = 0;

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
        Screen.fillRect(x + (i * 5), y + (16 - h), 3, h, COLOR_FG);
    }
}

void drawLandscapeUI() {
    // POSITIVE THEME: Clear to White Background
    Screen.clear(COLOR_BG);

    // =========================================================================
    // 1. HEADER BAR (Y: 0..24)
    // =========================================================================
    Screen.fillRect(0, 0, 400, 24, COLOR_FG); // Dark Header Bar for contrast

    // Play/Pause Badge
    if (Player.isPlaying()) {
        Screen.drawString(8, 6, "[PLAYING]", COLOR_BG, 1);
    } else {
        Screen.drawString(8, 6, "[PAUSED]", COLOR_BG, 1);
    }

    // Dynamic Equalizer Icon
    drawEqualizerBarsLandscape(90, 4, Player.isPlaying());

    // Repeat Mode Badge (RPT: ALL / ONE / OFF)
    char rptStr[16];
    snprintf(rptStr, sizeof(rptStr), "RPT:%s", Player.getRepeatModeStr());
    Screen.drawString(185, 6, rptStr, COLOR_BG, 1);

    // Volume Badge (VOL: 85%)
    char volStr[16];
    snprintf(volStr, sizeof(volStr), "VOL:%d%%", Player.getVolume());
    Screen.drawString(255, 6, volStr, COLOR_BG, 1);

    // Track Counter (e.g. TRK 01/25)
    char trkStr[16];
    snprintf(trkStr, sizeof(trkStr), "%02d/%02d", 
             Player.getCurrentTrackIndex() + 1, 
             Player.getTotalTracks());
    Screen.drawString(340, 6, trkStr, COLOR_BG, 1);

    // Header dividing line
    Screen.drawLine(0, 24, 400, 24, COLOR_FG);

    // =========================================================================
    // 2. SONG TITLE DISPLAY (Y: 30..55)
    // =========================================================================
    const char* trackName = Player.getCurrentTrackName();
    int16_t nameLen = strlen(trackName);
    int16_t textWidth = nameLen * 12;

    if (textWidth > 380) {
        if (millis() - lastScrollTime > 45) {
            lastScrollTime = millis();
            scrollTextX -= 2;
            if (scrollTextX < -(textWidth + 20)) {
                scrollTextX = 390;
            }
        }
        Screen.drawString(scrollTextX, 32, trackName, COLOR_FG, 2);
    } else {
        scrollTextX = 0;
        Screen.drawStringCenterRightHalf(32, trackName, COLOR_FG, 2);
    }

    // =========================================================================
    // 3. PROGRESS & TIME BAR (Y: 60..90) - EXACT STREAM CALCULATION
    // =========================================================================
    uint32_t posSec = Player.getCurrentPositionSec();
    uint32_t durSec = Player.getTrackDurationSec();
    uint8_t pct = Player.getProgressPercent();

    char timeStr[32];
    snprintf(timeStr, sizeof(timeStr), "%02lu:%02lu / %02lu:%02lu", 
             (unsigned long)(posSec / 60), (unsigned long)(posSec % 60),
             (unsigned long)(durSec / 60), (unsigned long)(durSec % 60));
    
    Screen.drawString(10, 66, timeStr, COLOR_FG, 1);

    // Visual Progress Bar
    int16_t barX = 160;
    int16_t barY = 68;
    int16_t barW = 225;
    int16_t barH = 10;

    Screen.drawRect(barX, barY, barW, barH, COLOR_FG);

    // Calculate exact fill width from file byte stream percentage (0..100%)
    int16_t fillW = (pct * (barW - 4)) / 100;
    if (fillW > barW - 4) fillW = barW - 4;
    if (fillW > 0) {
        Screen.fillRect(barX + 2, barY + 2, fillW, barH - 4, COLOR_FG);
    }

    // Horizontal dividing line
    Screen.drawLine(0, 95, 400, 95, COLOR_FG);

    // =========================================================================
    // 4. RETRO GAME SIMULATION ANIMATION (Y: 100..296)
    // =========================================================================
    GameAnim.render(Player.isPlaying());

    // Flush frame buffer to Physical Display
    Screen.display();
}

void setup() {
    Serial.begin(115200);

    // Give USB CDC time to connect on Windows
    unsigned long startWait = millis();
    while (!Serial && (millis() - startWait < 3000)) {
        delay(10);
    }

    Serial.println("\n=========================================");
    Serial.println("  Waveshare ESP32-S3-RLCD-4.2 MP3 Player ");
    Serial.println("   Coded by Antigravity & Gemini         ");
    Serial.println("=========================================");

    // Initialize Modules
    Screen.begin();
    Buttons.begin();
    Player.begin(); // Starts 16KB stack Core 1 AudioTask
    GameAnim.begin();

    Serial.println("[SYSTEM] Setup complete!");
}

void loop() {
    // 180° ROTATED PHYSICAL BUTTON MAPPING:
    // Left physical button (GPIO 18 / KEY): 1x=Prev, 2x=Vol-, 3x=Repeat, Long=Pause
    // Right physical button (GPIO 0 / BOOT): 1x=Next, 2x=Vol+, 3x=Repeat, Long=Pause
    ButtonEvent event = Buttons.checkEvents();
    switch (event) {
        // Left Physical Button (KEY / GPIO 18)
        case BTN_NEXT_CLICK:
            Serial.println("[BTN] Left Button Single Click -> Previous Track");
            Player.prevTrack();
            break;

        case BTN_NEXT_DOUBLE_CLICK:
            Serial.println("[BTN] Left Button Double Click -> Volume Down (-10%)");
            Player.volumeDown();
            break;

        case BTN_NEXT_TRIPLE_CLICK:
            Serial.println("[BTN] Left Button Triple Click -> Toggle Repeat Mode");
            Player.toggleRepeatMode();
            break;

        // Right Physical Button (BOOT / GPIO 0)
        case BTN_PREV_CLICK:
            Serial.println("[BTN] Right Button Single Click -> Next Track");
            Player.nextTrack();
            break;

        case BTN_PREV_DOUBLE_CLICK:
            Serial.println("[BTN] Right Button Double Click -> Volume Up (+10%)");
            Player.volumeUp();
            break;

        case BTN_PREV_TRIPLE_CLICK:
            Serial.println("[BTN] Right Button Triple Click -> Toggle Repeat Mode");
            Player.toggleRepeatMode();
            break;

        // Long Press on Either Button -> Play / Pause Toggle
        case BTN_PAUSE_CLICK:
            Serial.println("[BTN] Play/Pause Triggered (Long Press)");
            Player.togglePlayPause();
            break;

        default:
            break;
    }

    // Render Full-Screen UI & Update Game Physics at 25 FPS (40ms)
    if (millis() - lastRenderTime >= RENDER_INTERVAL_MS) {
        lastRenderTime = millis();
        GameAnim.update(Player.isPlaying());
        drawLandscapeUI();
    }

    delay(1);
}
