#include "display_st7305.h"

ST7305Display Screen;

ST7305Display::ST7305Display() : lcdDriver(PIN_LCD_SCLK, PIN_LCD_MOSI, PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_RST) {
    u8g2 = nullptr;
}

void ST7305Display::begin() {
    Serial.println("[LCD] Initializing ST7305 U8g2 Driver (180-Degree Flipped Landscape)...");
#if BROKEN_SCREEN_MODE == 1
    lcdDriver.begin(0, U8G2_R2); // 180-degree flipped Portrait Mode
#else
    lcdDriver.begin(0, U8G2_R1); // 180-degree flipped Landscape 400x300 Mode!
#endif
    u8g2 = lcdDriver.getU8g2();

    if (u8g2) {
        u8g2->setFont(u8g2_font_6x12_tr);
        u8g2->setFontMode(1);
    }
    clear(COLOR_BG);
    display();
    Serial.println("[LCD] ST7305 U8g2 Ready!");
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
    u8g2->sendBuffer();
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
        u8g2->setFont(u8g2_font_6x12_tr);
        u8g2->drawStr(x, y + 10, str);
    } else {
        u8g2->setFont(u8g2_font_profont17_tr);
        u8g2->drawStr(x, y + 14, str);
    }
}

void ST7305Display::drawStringCenterRightHalf(int16_t y, const char* str, uint8_t color, uint8_t size) {
    if (!u8g2) return;
    if (size == 1) {
        u8g2->setFont(u8g2_font_6x12_tr);
    } else {
        u8g2->setFont(u8g2_font_profont17_tr);
    }
    int16_t strW = u8g2->getStrWidth(str);
    int16_t x = ACTIVE_X_OFFSET + (ACTIVE_X_WIDTH - strW) / 2;
    if (x < ACTIVE_X_OFFSET) x = ACTIVE_X_OFFSET;
    drawString(x, y, str, color, size);
}

void ST7305Display::drawBitmap(int16_t x, int16_t y, const uint8_t* bm, int16_t w, int16_t h, uint8_t color) {
    if (!u8g2 || y >= ACTIVE_Y_HEIGHT) return;
    u8g2->setDrawColor(color);
    u8g2->drawBitmap(x, y, (w + 7) / 8, h, bm);
}
