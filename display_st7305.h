#ifndef DISPLAY_ST7305_H
#define DISPLAY_ST7305_H

#include "config.h"
#include "ST7305_U8g2.h"

// Screen Bounds
#define LCD_WIDTH            300
#define LCD_HEIGHT           400

#define COLOR_BLACK  0
#define COLOR_WHITE  1

class ST7305Display {
private:
    ST7305_U8g2 lcdDriver;
    U8G2 *u8g2;

public:
    ST7305Display();
    void begin();
    void clear(uint8_t color = COLOR_BLACK);
    void display();

    // Drawing functions clipped to Right Half (X >= 150 && X < 300, Y < 400)
    void drawPixel(int16_t x, int16_t y, uint8_t color);
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
    void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint8_t color);
    void drawChar(int16_t x, int16_t y, char c, uint8_t color, uint8_t size = 1);
    void drawString(int16_t x, int16_t y, const char* str, uint8_t color, uint8_t size = 1);
    void drawStringClipped(int16_t x, int16_t y, int16_t clipX0, int16_t clipX1, const char* str, uint8_t color, uint8_t size = 1);
    int16_t getStringWidth(const char* str, uint8_t size = 1);
    void drawStringCenterRightHalf(int16_t y, const char* str, uint8_t color, uint8_t size = 1);
    void drawBitmap(int16_t x, int16_t y, const uint8_t* bm, int16_t w, int16_t h, uint8_t color);
};

extern ST7305Display Screen;

#endif // DISPLAY_ST7305_H
