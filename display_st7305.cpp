#include "display_st7305.h"

ST7305Display Screen;

ST7305Display::ST7305Display() : lcdDriver(PIN_LCD_SCLK, PIN_LCD_MOSI, PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_RST, PIN_LCD_TE) {
    u8g2 = nullptr;
}

void ST7305Display::begin() {
    Serial.println("[LCD] Initializing ST7305 U8g2 Driver (180-Degree Flipped Landscape + TE V-Sync)...");
#if BROKEN_SCREEN_MODE == 1
    lcdDriver.begin(0, U8G2_R2); // 180-degree flipped Portrait Mode
#else
    lcdDriver.begin(0, U8G2_R1); // 180-degree flipped Landscape 400x300 Mode!
#endif
    u8g2 = lcdDriver.getU8g2();

    if (u8g2) {
        u8g2->setFont(u8g2_font_6x12_te);
        u8g2->setFontMode(1);
    }
    clear(COLOR_BG);
    display();
    Serial.printf("[LCD] ST7305 Ready! (TE Pin GPIO %d pulses: %lu)\n",
                  PIN_LCD_TE, (unsigned long)lcdDriver.getTePulseCount());
}

void ST7305Display::clear(uint8_t color) {
    if (!u8g2) return;
    u8g2->clearBuffer();
    if (color == COLOR_WHITE) {
        u8g2->setDrawColor(1);
        u8g2->drawBox(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    }
}

void ST7305Display::display() {
    if (!u8g2) return;
    lcdDriver.flushVSync(25);
}

void ST7305Display::drawPixel(int16_t x, int16_t y, uint8_t color) {
    if (!u8g2 || x < ACTIVE_X_OFFSET || x >= (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH) || y < 0 || y >= ACTIVE_Y_HEIGHT) return;
    u8g2->setDrawColor(color);
    u8g2->drawPixel(x, y);
}

void ST7305Display::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color) {
    if (!u8g2) return;
    u8g2->setDrawColor(color);
    u8g2->drawLine(x0, y0, x1, y1);
}

void ST7305Display::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    if (!u8g2 || y >= ACTIVE_Y_HEIGHT) return;
    if (x < ACTIVE_X_OFFSET) { w -= (ACTIVE_X_OFFSET - x); x = ACTIVE_X_OFFSET; }
    if (x + w > (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH)) w = (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH) - x;
    if (w <= 0) return;
    if (y + h > ACTIVE_Y_HEIGHT) h = ACTIVE_Y_HEIGHT - y;
    u8g2->setDrawColor(color);
    u8g2->drawFrame(x, y, w, h);
}

void ST7305Display::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    if (!u8g2 || y >= ACTIVE_Y_HEIGHT) return;
    if (x < ACTIVE_X_OFFSET) { w -= (ACTIVE_X_OFFSET - x); x = ACTIVE_X_OFFSET; }
    if (x + w > (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH)) w = (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH) - x;
    if (w <= 0) return;
    if (y + h > ACTIVE_Y_HEIGHT) h = ACTIVE_Y_HEIGHT - y;
    u8g2->setDrawColor(color);
    u8g2->drawBox(x, y, w, h);
}

void ST7305Display::drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint8_t color) {
    if (!u8g2 || y >= ACTIVE_Y_HEIGHT) return;
    if (x < ACTIVE_X_OFFSET) { w -= (ACTIVE_X_OFFSET - x); x = ACTIVE_X_OFFSET; }
    if (x + w > (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH)) w = (ACTIVE_X_OFFSET + ACTIVE_X_WIDTH) - x;
    if (w <= 0) return;
    if (y + h > ACTIVE_Y_HEIGHT) h = ACTIVE_Y_HEIGHT - y;
    u8g2->setDrawColor(color);
    u8g2->drawRFrame(x, y, w, h, r);
}

void ST7305Display::drawChar(int16_t x, int16_t y, char c, uint8_t color, uint8_t size) {
    char str[2] = {c, '\0'};
    drawString(x, y, str, color, size);
}

void ST7305Display::drawString(int16_t x, int16_t y, const char* str, uint8_t color, uint8_t size) {
    if (!u8g2 || y < 0 || y >= ACTIVE_Y_HEIGHT) return;
    
    u8g2->setDrawColor(color);
    if (size == 1) {
        u8g2->setFont(u8g2_font_6x12_te);
        u8g2->drawUTF8(x, y + 10, str);
    } else {
        u8g2->setFont(u8g2_font_8x13_te);
        u8g2->drawUTF8(x, y + 12, str);
    }
}

void ST7305Display::drawStringClipped(int16_t x, int16_t y, int16_t clipX0, int16_t clipX1, const char* str, uint8_t color, uint8_t size) {
    if (!u8g2 || y < 0 || y >= ACTIVE_Y_HEIGHT || clipX1 <= clipX0) return;
    if (clipX0 < 0) clipX0 = 0;
    if (clipX1 > SCREEN_WIDTH - 1) clipX1 = SCREEN_WIDTH - 1;
    int16_t clipY1 = y + (size == 1 ? 14 : 16);
    if (clipY1 > SCREEN_HEIGHT - 1) clipY1 = SCREEN_HEIGHT - 1;

    u8g2->setClipWindow(clipX0, y, clipX1, clipY1);
    u8g2->setDrawColor(color);
    if (size == 1) {
        u8g2->setFont(u8g2_font_6x12_te);
        u8g2->drawUTF8(x, y + 10, str);
    } else {
        u8g2->setFont(u8g2_font_8x13_te);
        u8g2->drawUTF8(x, y + 12, str);
    }
    u8g2->setMaxClipWindow();
}

int16_t ST7305Display::getStringWidth(const char* str, uint8_t size) {
    if (!u8g2 || !str) return 0;
    if (size == 1) {
        u8g2->setFont(u8g2_font_6x12_te);
    } else {
        u8g2->setFont(u8g2_font_8x13_te);
    }
    return u8g2->getUTF8Width(str);
}

void ST7305Display::drawStringCenterRightHalf(int16_t y, const char* str, uint8_t color, uint8_t size) {
    if (!u8g2) return;
    int16_t strW = getStringWidth(str, size);
    int16_t x = ACTIVE_X_OFFSET + (ACTIVE_X_WIDTH - strW) / 2;
    if (x < ACTIVE_X_OFFSET) x = ACTIVE_X_OFFSET;
    drawString(x, y, str, color, size);
}

void ST7305Display::drawBitmap(int16_t x, int16_t y, const uint8_t* bm, int16_t w, int16_t h, uint8_t color) {
    if (!u8g2 || y >= ACTIVE_Y_HEIGHT) return;
    u8g2->setDrawColor(color);
    u8g2->drawBitmap(x, y, (w + 7) / 8, h, bm);
}
