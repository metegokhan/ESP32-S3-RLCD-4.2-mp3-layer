#include "scenes_1bit.h"
#include "display_st7305.h"
#include "audio_player.h"
#include <math.h>
#include <stdlib.h>

// ============================================================================
// CRISP 1-BIT BAYER 4x4 DITHERING & PRIMITIVE DRAWING HELPERS
// ============================================================================

static const uint8_t BAYER4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

// Fill rectangle with ordered Bayer 4x4 dither (density: 0=white .. 16=solid black)
static void fillDitherRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t density,
                           int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    if (density == 0 || w <= 0 || h <= 0) return;
    int16_t x0 = (x < cx0) ? cx0 : x;
    int16_t y0 = (y < cy0) ? cy0 : y;
    int16_t x1 = (x + w > cx1) ? cx1 : (x + w);
    int16_t y1 = (y + h > cy1) ? cy1 : (y + h);
    if (x1 <= x0 || y1 <= y0) return;

    if (density >= 16) {
        Screen.fillRect(x0, y0, x1 - x0, y1 - y0, COLOR_FG);
        return;
    }
    for (int16_t py = y0; py < y1; py++) {
        const uint8_t* row = BAYER4[py & 3];
        for (int16_t px = x0; px < x1; px++) {
            if (row[px & 3] < density) {
                Screen.drawPixel(px, py, COLOR_FG);
            }
        }
    }
}

static void drawClippedPixel(int16_t x, int16_t y, uint8_t color,
                             int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) {
        Screen.drawPixel(x, y, color);
    }
}

static void drawCircleOutline(int16_t cx, int16_t cy, int16_t r, uint8_t color,
                              int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    int16_t x = r, y = 0, err = 1 - r;
    while (x >= y) {
        drawClippedPixel(cx + x, cy + y, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx + y, cy + x, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx - y, cy + x, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx - x, cy + y, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx - x, cy - y, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx - y, cy - x, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx + y, cy - x, color, cx0, cy0, cx1, cy1);
        drawClippedPixel(cx + x, cy - y, color, cx0, cy0, cx1, cy1);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x + 1); }
    }
}

static void fillCircleClipped(int16_t cx, int16_t cy, int16_t r, uint8_t color,
                              int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    for (int16_t dy = -r; dy <= r; dy++) {
        int16_t py = cy + dy;
        if (py < cy0 || py >= cy1) continue;
        int16_t dx = (int16_t)sqrtf((float)(r * r - dy * dy));
        int16_t x0 = cx - dx;
        int16_t x1 = cx + dx + 1;
        if (x0 < cx0) x0 = cx0;
        if (x1 > cx1) x1 = cx1;
        if (x1 > x0) Screen.fillRect(x0, py, x1 - x0, 1, color);
    }
}

static void fillTriangleClipped(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                                uint8_t color, int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    // Sort vertices by y ascending
    if (y0 > y1) { int16_t t; t=y0;y0=y1;y1=t; t=x0;x0=x1;x1=t; }
    if (y1 > y2) { int16_t t; t=y1;y1=y2;y2=t; t=x1;x1=x2;x2=t; }
    if (y0 > y1) { int16_t t; t=y0;y0=y1;y1=t; t=x0;x0=x1;x1=t; }
    if (y0 == y2) return;

    for (int16_t y = y0; y <= y2; y++) {
        if (y < cy0 || y >= cy1) continue;
        bool upper = (y < y1 || y1 == y0);
        int16_t xa = x0 + ((int32_t)(x2 - x0) * (y - y0)) / (y2 - y0);
        int16_t xb = upper
            ? ((y1 == y0) ? x1 : x0 + ((int32_t)(x1 - x0) * (y - y0)) / (y1 - y0))
            : ((y2 == y1) ? x2 : x1 + ((int32_t)(x2 - x1) * (y - y1)) / (y2 - y1));
        if (xa > xb) { int16_t t = xa; xa = xb; xb = t; }
        if (xa < cx0) xa = cx0;
        if (xb >= cx1) xb = cx1 - 1;
        if (xb >= xa) Screen.fillRect(xa, y, xb - xa + 1, 1, color);
    }
}

// ============================================================================
// SHARED PARTICLE POOLS (LOW RAM, REUSED ACROSS SCENES)
// ============================================================================

struct Particle {
    float x, y, vx, vy;
    float phase;
    uint8_t size;
    uint8_t life;
};

static const uint8_t MAX_P = 32;
static Particle g_p[MAX_P];
static float g_angle = 0.0f;
static float g_shootX = -50.0f, g_shootY = 0.0f;
static uint8_t g_shootTimer = 40;
static float g_windGust = 0.0f;
static float g_windTarget = 1.0f;
static float g_boatX[3] = { 60.0f, 190.0f, 310.0f };

const char* scenes1BitTitle(PixelSceneId scene) {
    switch (scene) {
        case SCENE_STARRY_NIGHT: return "STARRY NIGHT";
        case SCENE_MOON_CAMP:    return "MOONLIGHT FOREST CAMP";
        case SCENE_FIREPLACE:    return "COZY FIREPLACE";
        case SCENE_RAINY_CAT:    return "CAT AT RAINY WINDOW";
        case SCENE_RAINDROPS:    return "RAINDROPS ON GLASS";
        case SCENE_SAILBOATS:    return "MOUNTAIN SEA & SAILBOATS";
        case SCENE_WINDY_FOREST: return "WINDY FOREST & LEAVES";
        case SCENE_COFFEE:       return "STEAMING COFFEE CUP";
        case SCENE_CASSETTE:     return "CASSETTE TAPE DECK";
        case SCENE_VINYL:        return "VINYL TURNTABLE";
        default:                 return "PIXEL SCENE";
    }
}

void scenes1BitReset(PixelSceneId scene) {
    g_angle = 0.0f;
    g_shootX = -50.0f;
    g_shootTimer = 35;
    g_windGust = 0.4f;
    g_windTarget = 1.0f;
    g_boatX[0] = 55.0f;
    g_boatX[1] = 185.0f;
    g_boatX[2] = 305.0f;

    for (uint8_t i = 0; i < MAX_P; i++) {
        g_p[i].x = (float)(rand() % 380);
        g_p[i].y = (float)(rand() % 240);
        g_p[i].vx = 0.0f;
        g_p[i].vy = 0.0f;
        g_p[i].phase = (float)(rand() % 628) * 0.01f;
        g_p[i].size = 1 + (rand() % 3);
        g_p[i].life = 10 + (rand() % 60);
    }

    if (scene == SCENE_FIREPLACE || scene == SCENE_MOON_CAMP) {
        for (uint8_t i = 0; i < MAX_P; i++) {
            g_p[i].x = (float)((rand() % 60) - 30);
            g_p[i].y = (float)(rand() % 90);
            g_p[i].vy = 0.8f + (rand() % 18) * 0.1f;
            g_p[i].life = 15 + (rand() % 45);
        }
    } else if (scene == SCENE_RAINDROPS) {
        for (uint8_t i = 0; i < MAX_P; i++) {
            g_p[i].x = 12.0f + (float)(rand() % 368);
            g_p[i].y = (float)(rand() % 240);
            g_p[i].vy = 0.3f + (rand() % 12) * 0.15f;
            g_p[i].size = 2 + (rand() % 4);
            g_p[i].life = 20 + (rand() % 80);
        }
    } else if (scene == SCENE_WINDY_FOREST) {
        for (uint8_t i = 0; i < MAX_P; i++) {
            g_p[i].x = (float)(rand() % 380);
            g_p[i].y = (float)(rand() % 160);
            g_p[i].vx = 1.6f + (rand() % 15) * 0.15f;
            g_p[i].vy = 0.7f + (rand() % 10) * 0.12f;
        }
    }
}

void scenes1BitUpdate(PixelSceneId scene, bool isPlaying, uint32_t tick) {
    if (!isPlaying && (scene == SCENE_CASSETTE || scene == SCENE_VINYL)) {
        return; // Reels & vinyl pause when music pauses!
    }

    switch (scene) {
        case SCENE_STARRY_NIGHT:
            if (g_shootX > -40.0f) {
                g_shootX += 7.5f;
                g_shootY += 3.2f;
                if (g_shootX > 420.0f) {
                    g_shootX = -50.0f;
                    g_shootTimer = 45 + (rand() % 60);
                }
            } else if (g_shootTimer > 0) {
                g_shootTimer--;
                if (g_shootTimer == 0) {
                    g_shootX = 20.0f + (rand() % 140);
                    g_shootY = 10.0f + (rand() % 35);
                }
            }
            break;

        case SCENE_MOON_CAMP:
        case SCENE_FIREPLACE:
            for (uint8_t i = 0; i < 22; i++) {
                g_p[i].y += g_p[i].vy;
                g_p[i].x += sinf(tick * 0.14f + g_p[i].phase) * 0.7f;
                if (g_p[i].life > 0) g_p[i].life--;
                if (g_p[i].life == 0 || g_p[i].y > 125.0f) {
                    g_p[i].x = (float)((rand() % 56) - 28);
                    g_p[i].y = 0.0f;
                    g_p[i].vy = 1.0f + (rand() % 16) * 0.12f;
                    g_p[i].life = 22 + (rand() % 45);
                }
            }
            break;

        case SCENE_RAINY_CAT:
            for (uint8_t i = 0; i < 28; i++) {
                g_p[i].x -= 1.8f;
                g_p[i].y += 5.5f;
                if (g_p[i].y > 240.0f || g_p[i].x < 0.0f) {
                    g_p[i].x = (float)(rand() % 390);
                    g_p[i].y = (float)(-(rand() % 20));
                }
            }
            break;

        case SCENE_RAINDROPS:
            for (uint8_t i = 0; i < 24; i++) {
                if (g_p[i].life > 0) {
                    g_p[i].life--; // Clinging to glass before sliding
                } else {
                    g_p[i].vy += 0.12f;
                    if (g_p[i].vy > 4.5f) g_p[i].vy = 4.5f;
                    g_p[i].y += g_p[i].vy;
                    g_p[i].x += sinf(g_p[i].y * 0.08f + g_p[i].phase) * 0.45f;
                }
                if (g_p[i].y > 270.0f) {
                    g_p[i].x = 12.0f + (float)(rand() % 368);
                    g_p[i].y = 6.0f + (float)(rand() % 40);
                    g_p[i].vy = 0.2f;
                    g_p[i].size = 2 + (rand() % 4);
                    g_p[i].life = 15 + (rand() % 55);
                }
            }
            break;

        case SCENE_SAILBOATS:
            g_boatX[0] += 0.45f;
            g_boatX[1] += 0.85f;
            g_boatX[2] -= 0.60f;
            if (g_boatX[0] > 410.0f) g_boatX[0] = -30.0f;
            if (g_boatX[1] > 410.0f) g_boatX[1] = -36.0f;
            if (g_boatX[2] < -35.0f) g_boatX[2] = 405.0f;
            break;

        case SCENE_WINDY_FOREST:
            if (tick % 45 == 0) {
                g_windTarget = 0.4f + (rand() % 14) * 0.12f;
            }
            g_windGust += (g_windTarget - g_windGust) * 0.08f; // Smooth springy wind gusts
            for (uint8_t i = 0; i < 24; i++) {
                g_p[i].x += g_p[i].vx * (0.7f + g_windGust * 0.9f);
                g_p[i].y += g_p[i].vy + sinf(tick * 0.18f + g_p[i].phase) * 0.9f;
                if (g_p[i].x > 395.0f || g_p[i].y > 260.0f) {
                    g_p[i].x = (float)(rand() % 300) - 20.0f;
                    g_p[i].y = (float)(rand() % 65);
                }
            }
            break;

        case SCENE_COFFEE:
            g_angle += 0.14f;
            break;

        case SCENE_CASSETTE:
            g_angle += 0.18f;
            break;

        case SCENE_VINYL:
            g_angle += 0.12f;
            break;

        default:
            break;
    }
}

// ============================================================================
// 1. STARRY NIGHT (YILDIZLI GECE)
// ============================================================================
static void renderStarryNight(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;

    // Dark night sky background (inverted high-contrast 1-bit look!)
    Screen.fillRect(x0, y0, w, h, COLOR_FG);

    // Subtle Bayer dithered horizon glow near mountains
    for (int16_t band = 0; band < 3; band++) {
        int16_t by = y1 - 48 + band * 12;
        uint8_t whiteDensity = (band + 1) * 2;
        for (int16_t py = by; py < by + 12 && py < y1; py++) {
            const uint8_t* row = BAYER4[py & 3];
            for (int16_t px = x0; px < x1; px++) {
                if (row[px & 3] < whiteDensity) Screen.drawPixel(px, py, COLOR_BG);
            }
        }
    }

    // Crisp Crescent Moon (upper right)
    int16_t mx = x1 - 68;
    int16_t my = y0 + 36;
    fillCircleClipped(mx, my, 18, COLOR_BG, x0, y0, x1, y1);
    fillCircleClipped(mx + 8, my - 5, 16, COLOR_FG, x0, y0, x1, y1);

    // 26 Twinkling Pixel Stars (cross sparkle + dots)
    for (int i = 0; i < 26; i++) {
        int16_t sx = x0 + ((i * 53 + 17) % (w - 16)) + 8;
        int16_t sy = y0 + ((i * 37 + 11) % (h - 58)) + 6;
        if (abs(sx - mx) < 26 && abs(sy - my) < 26) continue;
        uint8_t phase = (tick / 4 + i * 3) % 12;
        if (phase < 2) {
            // 5px sparkle cross
            drawClippedPixel(sx, sy, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(sx - 1, sy, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(sx + 1, sy, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(sx, sy - 1, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(sx, sy + 1, COLOR_BG, x0, y0, x1, y1);
        } else if (phase < 9) {
            drawClippedPixel(sx, sy, COLOR_BG, x0, y0, x1, y1);
            if (i % 4 == 0) drawClippedPixel(sx + 1, sy, COLOR_BG, x0, y0, x1, y1);
        }
    }

    // Shooting Star with fading pixel trail
    if (g_shootX > -40.0f) {
        int16_t sx = x0 + (int16_t)g_shootX;
        int16_t sy = y0 + (int16_t)g_shootY;
        Screen.drawLine(sx, sy, sx - 22, sy - 9, COLOR_BG);
        drawClippedPixel(sx, sy + 1, COLOR_BG, x0, y0, x1, y1);
        drawClippedPixel(sx + 1, sy, COLOR_BG, x0, y0, x1, y1);
    }

    // Layered Mountain Silhouettes with crisp white rim highlight
    fillTriangleClipped(x0 - 10, y1, x0 + 75, y1 - 54, x0 + 165, y1, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 115, y1, x0 + 225, y1 - 66, x0 + 335, y1, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 260, y1, x0 + 345, y1 - 46, x1 + 20, y1, COLOR_FG, x0, y0, x1, y1);
    Screen.drawLine(x0, y1 - 1, x0 + 75, y1 - 54, COLOR_BG);
    Screen.drawLine(x0 + 115, y1 - 1, x0 + 225, y1 - 66, COLOR_BG);
    Screen.drawLine(x0 + 260, y1 - 1, x0 + 345, y1 - 46, COLOR_BG);
}

// ============================================================================
// 2. MOONLIGHT FOREST CAMP (AY ORMAN KAMPI)
// ============================================================================
static void drawPineTree(int16_t tx, int16_t baseY, int16_t scale,
                         int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    Screen.fillRect(tx - 2, baseY - 10, 4, 10, COLOR_FG);
    for (int tier = 0; tier < 3; tier++) {
        int16_t ty = baseY - 10 - tier * (scale * 7);
        int16_t tw = (scale * (14 - tier * 3));
        int16_t th = scale * 11;
        fillTriangleClipped(tx, ty - th, tx - tw, ty, tx + tw, ty, COLOR_FG, x0, y0, x1, y1);
    }
}

static void renderMoonCamp(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t groundY = y1 - 24;

    // Subtle Bayer night-sky tint at top
    fillDitherRect(x0, y0, x1 - x0, 28, 3, x0, y0, x1, y1);
    fillDitherRect(x0, y0 + 28, x1 - x0, 22, 1, x0, y0, x1, y1);

    // Full Pixel Moon with crater speckles
    int16_t mx = x0 + 58, my = y0 + 34;
    fillCircleClipped(mx, my, 17, COLOR_BG, x0, y0, x1, y1);
    drawCircleOutline(mx, my, 17, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(mx - 4, my - 3, 4, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(mx + 6, my + 5, 3, COLOR_FG, x0, y0, x1, y1);

    // Pine Forest Silhouettes
    drawPineTree(x0 + 26,  groundY, 2, x0, y0, x1, y1);
    drawPineTree(x0 + 74,  groundY, 1, x0, y0, x1, y1);
    drawPineTree(x1 - 32,  groundY, 2, x0, y0, x1, y1);
    drawPineTree(x1 - 76,  groundY, 2, x0, y0, x1, y1);
    drawPineTree(x1 - 112, groundY, 1, x0, y0, x1, y1);

    // Cozy A-Frame Tent (center-left)
    int16_t tentX = x0 + 135;
    fillTriangleClipped(tentX, groundY - 46, tentX - 42, groundY, tentX + 42, groundY, COLOR_FG, x0, y0, x1, y1);
    // Bright open tent doorway
    fillTriangleClipped(tentX, groundY - 30, tentX - 14, groundY, tentX + 14, groundY, COLOR_BG, x0, y0, x1, y1);
    Screen.drawLine(tentX, groundY - 46, tentX, groundY, COLOR_FG);

    // Crackling Campfire (center-right)
    int16_t fx = x0 + 236;
    Screen.fillRect(fx - 16, groundY - 5, 32, 5, COLOR_FG); // Logs
    Screen.drawLine(fx - 18, groundY - 2, fx + 18, groundY - 7, COLOR_FG);
    Screen.drawLine(fx - 18, groundY - 7, fx + 18, groundY - 2, COLOR_FG);

    int16_t flH = 22 + (int16_t)(sinf(tick * 0.55f) * 5.0f);
    int16_t flSway = (int16_t)(cosf(tick * 0.42f) * 3.0f);
    fillTriangleClipped(fx + flSway, groundY - 5 - flH, fx - 12, groundY - 5, fx + 12, groundY - 5, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(fx - flSway / 2, groundY - 5 - flH / 2, fx - 6, groundY - 5, fx + 6, groundY - 5, COLOR_BG, x0, y0, x1, y1);

    // Rising Embers & Sparks
    for (int i = 0; i < 16; i++) {
        int16_t ex = fx + (int16_t)(g_p[i].x * 0.5f);
        int16_t ey = groundY - 12 - (int16_t)g_p[i].y;
        if (ey > y0 + 4 && g_p[i].life > 5) {
            drawClippedPixel(ex, ey, COLOR_FG, x0, y0, x1, y1);
            if (g_p[i].life > 25) drawClippedPixel(ex + 1, ey, COLOR_FG, x0, y0, x1, y1);
        }
    }

    // Dithered Forest Ground
    Screen.drawLine(x0, groundY, x1, groundY, COLOR_FG);
    fillDitherRect(x0, groundY + 1, x1 - x0, y1 - groundY - 1, 6, x0, y0, x1, y1);
}

// ============================================================================
// 3. COZY FIREPLACE (ŞÖMİNE - YÜKSELEN VE KAYBOLAN PARILTILAR)
// ============================================================================
static void renderFireplace(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t cx = x0 + w / 2;

    // Brick surround walls (left & right pillars + top mantelpiece)
    const int16_t openingW = (w > 260) ? 210 : (w - 40);
    const int16_t openX0 = cx - openingW / 2;
    const int16_t openX1 = cx + openingW / 2;
    const int16_t mantelY = y0 + 20;
    const int16_t hearthY = y1 - 14;

    // Mantelpiece shelf
    Screen.fillRect(x0 + 8, y0 + 8, w - 16, 10, COLOR_FG);
    Screen.drawLine(x0 + 4, y0 + 18, x1 - 4, y0 + 18, COLOR_FG);

    // Brick pattern on left & right columns
    for (int16_t by = mantelY; by < hearthY; by += 12) {
        int16_t rowOff = (((by - mantelY) / 12) & 1) ? 10 : 0;
        Screen.drawLine(x0 + 10, by, openX0, by, COLOR_FG);
        Screen.drawLine(openX1, by, x1 - 10, by, COLOR_FG);
        for (int16_t bx = x0 + 10 + rowOff; bx < openX0; bx += 20) {
            Screen.drawLine(bx, by, bx, by + 12, COLOR_FG);
        }
        for (int16_t bx = openX1 + rowOff; bx < x1 - 10; bx += 20) {
            Screen.drawLine(bx, by, bx, by + 12, COLOR_FG);
        }
    }

    // Dark recessed firebox interior
    Screen.fillRect(openX0, mantelY, openingW, hearthY - mantelY, COLOR_FG);
    // Hearth base
    Screen.fillRect(x0 + 6, hearthY, w - 12, 8, COLOR_FG);
    fillDitherRect(x0 + 6, hearthY + 8, w - 12, y1 - hearthY - 8, 5, x0, y0, x1, y1);

    // Crossed wooden logs (white outline on black firebox)
    Screen.fillRect(cx - 46, hearthY - 12, 92, 9, COLOR_BG);
    Screen.fillRect(cx - 42, hearthY - 10, 84, 5, COLOR_FG);
    Screen.drawLine(cx - 38, hearthY - 14, cx + 38, hearthY - 4, COLOR_BG);
    Screen.drawLine(cx - 38, hearthY - 4,  cx + 38, hearthY - 14, COLOR_BG);

    // Multi-layered dancing white flames inside black firebox
    int16_t fireBase = hearthY - 12;
    int16_t maxFlH = (hearthY - mantelY) - 34;
    if (maxFlH < 36) maxFlH = 36;
    for (int f = -2; f <= 2; f++) {
        int16_t fx = cx + f * 22;
        float wave = sinf(tick * 0.48f + f * 1.3f);
        int16_t fh = (int16_t)(maxFlH * (0.62f - fabsf(f) * 0.12f) + wave * 11.0f);
        int16_t sway = (int16_t)(cosf(tick * 0.36f + f) * 6.0f);
        fillTriangleClipped(fx + sway, fireBase - fh, fx - 18, fireBase, fx + 18, fireBase,
                            COLOR_BG, openX0 + 2, mantelY + 2, openX1 - 2, hearthY);
        // Inner dark flicker core
        fillTriangleClipped(fx + sway / 2, fireBase - fh / 2, fx - 7, fireBase, fx + 7, fireBase,
                            COLOR_FG, openX0 + 2, mantelY + 2, openX1 - 2, hearthY);
    }

    // Rising & fading glowing embers/sparks!
    for (int i = 0; i < 22; i++) {
        int16_t ex = cx + (int16_t)(g_p[i].x * 1.4f);
        int16_t ey = fireBase - 10 - (int16_t)g_p[i].y;
        if (ey > mantelY + 4 && ey < fireBase && ex > openX0 + 4 && ex < openX1 - 4) {
            if (g_p[i].life > 28) {
                Screen.fillRect(ex, ey, 3, 3, COLOR_BG); // Bright glowing spark
            } else if (g_p[i].life > 12) {
                Screen.fillRect(ex, ey, 2, 2, COLOR_BG); // Medium ember
            } else if ((tick + i) % 2 == 0) {
                Screen.drawPixel(ex, ey, COLOR_BG);      // Fading twinkle
            }
        }
    }
}

// ============================================================================
// 4. CAT AT RAINY WINDOW (YAĞMURLU PENCERE & ŞEHİR IŞIKLARINI İZLEYEN KEDİ)
// ============================================================================
static void renderRainyCat(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t sillY = y1 - 22;

    // Night sky outside window (black)
    Screen.fillRect(x0 + 8, y0 + 6, w - 16, sillY - y0 - 6, COLOR_FG);

    // City Skyline Buildings with glowing lit windows
    static const uint8_t bldgW[9] = { 34, 42, 30, 48, 38, 44, 32, 46, 40 };
    static const uint8_t bldgH[9] = { 72, 95, 58, 108, 80, 92, 64, 102, 74 };
    int16_t bx = x0 + 12;
    for (int b = 0; b < 9 && bx < x1 - 14; b++) {
        int16_t bh = (bldgH[b] * (sillY - y0 - 14)) / 130;
        int16_t by = sillY - bh;
        // Thin white skyline outline
        Screen.drawRect(bx, by, bldgW[b] - 2, bh, COLOR_BG);
        // Glowing apartment windows (some twinkle gently)
        for (int16_t wy = by + 6; wy < sillY - 12; wy += 10) {
            for (int16_t wx = bx + 5; wx < bx + bldgW[b] - 9; wx += 8) {
                uint32_t hash = (b * 31 + wx * 7 + wy * 13);
                if ((hash % 5) != 0) {
                    if ((hash % 17) != 0 || ((tick / 18 + hash) % 3) != 0) {
                        Screen.fillRect(wx, wy, 4, 5, COLOR_BG);
                    }
                }
            }
        }
        bx += bldgW[b];
    }

    // Diagonal Falling Rain Streaks outside window
    for (int i = 0; i < 28; i++) {
        int16_t rx = x0 + 10 + ((int16_t)g_p[i].x % (w - 20));
        int16_t ry = y0 + 8 + ((int16_t)g_p[i].y % (sillY - y0 - 16));
        Screen.drawLine(rx, ry, rx - 3, ry + 9, COLOR_BG);
    }

    // Window Mullions (cross frame bars)
    int16_t midX = x0 + w / 2;
    int16_t midY = y0 + (sillY - y0) / 2;
    Screen.fillRect(midX - 3, y0 + 6, 6, sillY - y0 - 6, COLOR_BG);
    Screen.drawRect(midX - 3, y0 + 6, 6, sillY - y0 - 6, COLOR_FG);
    Screen.fillRect(x0 + 8, midY - 2, w - 16, 5, COLOR_BG);
    Screen.drawRect(x0 + 8, midY - 2, w - 16, 5, COLOR_FG);

    // Outer Window Frame & Sill
    Screen.drawRect(x0 + 8, y0 + 6, w - 16, sillY - y0 - 6, COLOR_FG);
    Screen.fillRect(x0 + 2, sillY, w - 4, 8, COLOR_FG);
    fillDitherRect(x0 + 2, sillY + 8, w - 4, y1 - sillY - 8, 5, x0, y0, x1, y1);

    // Crisp Silhouette Cat Sitting on Windowsill (watching the rain!)
    int16_t catX = x0 + (w / 3);
    int16_t catY = sillY;
    // White halo outline behind cat so silhouette pops against dark skyline
    fillCircleClipped(catX, catY - 22, 19, COLOR_BG, x0, y0, x1, y1);
    fillCircleClipped(catX + 6, catY - 46, 14, COLOR_BG, x0, y0, x1, y1);
    // Solid black body & head
    fillCircleClipped(catX, catY - 22, 17, COLOR_FG, x0, y0, x1, y1);
    Screen.fillRect(catX - 16, catY - 22, 32, 22, COLOR_FG);
    fillCircleClipped(catX + 6, catY - 46, 12, COLOR_FG, x0, y0, x1, y1);
    // Pointed Cat Ears
    fillTriangleClipped(catX - 4, catY - 54, catX - 2, catY - 66, catX + 5, catY - 55, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(catX + 8, catY - 55, catX + 15, catY - 66, catX + 17, catY - 54, COLOR_FG, x0, y0, x1, y1);
    // Gently Swaying Curled Tail
    float tailSway = sinf(tick * 0.12f) * 9.0f;
    for (int t = 0; t < 18; t++) {
        int16_t tx = catX - 16 - t;
        int16_t ty = catY - 4 - (int16_t)(sinf(t * 0.18f) * 10.0f + tailSway * (t / 18.0f));
        fillCircleClipped(tx, ty, 3, COLOR_FG, x0, y0, x1, y1);
    }
    // Occasional Blinking Eyes (profile glance)
    if ((tick % 55) > 3) {
        Screen.fillRect(catX + 10, catY - 48, 3, 2, COLOR_BG);
    }
}

// ============================================================================
// 5. RAINDROPS ON WINDOW GLASS (PENCEREYE VURAN YAĞMUR DAMLALARI)
// ============================================================================
static void renderRaindrops(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;

    // Soft dithered bokeh city lights behind wet glass
    fillDitherRect(x0, y0, w, h, 2, x0, y0, x1, y1);
    for (int b = 0; b < 7; b++) {
        int16_t bx = x0 + 36 + b * 54;
        int16_t by = y0 + 38 + ((b * 37) % (h - 70));
        int16_t br = 12 + (b % 3) * 5;
        drawCircleOutline(bx, by, br, COLOR_FG, x0, y0, x1, y1);
        drawCircleOutline(bx, by, br - 3, COLOR_FG, x0, y0, x1, y1);
    }

    // Tactile Water Droplets sliding down glass with highlights & trails
    for (int i = 0; i < 24; i++) {
        int16_t dx = x0 + ((int16_t)g_p[i].x % (w - 16)) + 8;
        int16_t dy = y0 + ((int16_t)g_p[i].y % (h - 12)) + 6;
        int16_t r = g_p[i].size + 2;

        // Wet streak trail behind moving drops
        if (g_p[i].life == 0) {
            int16_t trailLen = 10 + (int16_t)(g_p[i].vy * 6.0f);
            Screen.drawLine(dx, dy - r, dx, dy - r - trailLen, COLOR_FG);
        }

        // Crisp droplet body (teardrop silhouette + white specular glint!)
        fillCircleClipped(dx, dy, r, COLOR_FG, x0, y0, x1, y1);
        fillTriangleClipped(dx, dy - r - 3, dx - r + 1, dy - 1, dx + r - 1, dy - 1, COLOR_FG, x0, y0, x1, y1);
        // Inner refraction white crescent
        if (r >= 4) {
            fillCircleClipped(dx - 1, dy, r - 2, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(dx + 1, dy + 1, COLOR_FG, x0, y0, x1, y1);
        } else {
            drawClippedPixel(dx - 1, dy - 1, COLOR_BG, x0, y0, x1, y1);
        }
    }
    (void)tick;
}

// ============================================================================
// 6. MOUNTAIN SEA & SAILBOATS (DAĞDAN DENİZ & YELKENLİLER)
// ============================================================================
static void drawSailboat(int16_t bx, int16_t by, int16_t scale, float bob,
                         int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    int16_t y = by + (int16_t)bob;
    int16_t hullW = 14 * scale;
    int16_t hullH = 4 * scale;
    int16_t mastH = 15 * scale;

    // Hull
    Screen.fillRect(bx - hullW / 2, y - hullH, hullW, hullH, COLOR_FG);
    fillTriangleClipped(bx - hullW / 2, y - hullH, bx - hullW / 2 - 4 * scale, y - hullH,
                        bx - hullW / 2, y, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(bx + hullW / 2, y - hullH, bx + hullW / 2 + 4 * scale, y - hullH,
                        bx + hullW / 2, y, COLOR_FG, x0, y0, x1, y1);

    // Mast & Crisp Billowing Sails
    Screen.drawLine(bx, y - hullH, bx, y - hullH - mastH, COLOR_FG);
    // Main sail (white fill with crisp black outline)
    fillTriangleClipped(bx + 1, y - hullH - mastH + 2, bx + 1, y - hullH - 2,
                        bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_BG, x0, y0, x1, y1);
    Screen.drawLine(bx + 1, y - hullH - mastH + 2, bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_FG);
    Screen.drawLine(bx + 1, y - hullH - 2, bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_FG);
    // Jib sail (solid dark for crisp 1-bit contrast)
    fillTriangleClipped(bx - 1, y - hullH - mastH + 4, bx - 1, y - hullH - 2,
                        bx - hullW / 2 - scale, y - hullH - 2, COLOR_FG, x0, y0, x1, y1);
}

static void renderSailboats(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t horizonY = y0 + ((y1 - y0) * 46) / 100;

    // Sun & Gliding Seagulls
    int16_t sunX = x1 - 62, sunY = y0 + 26;
    drawCircleOutline(sunX, sunY, 13, COLOR_FG, x0, y0, x1, y1);
    fillDitherRect(sunX - 10, sunY - 10, 20, 20, 3, x0, y0, x1, y1);
    for (int g = 0; g < 3; g++) {
        int16_t gx = x0 + ((tick * 2 + g * 120) % (w + 40)) - 20;
        int16_t gy = y0 + 18 + g * 11 + (int16_t)(sinf(tick * 0.25f + g) * 3.0f);
        int16_t flap = ((tick / 4 + g) % 2 == 0) ? -3 : 2;
        Screen.drawLine(gx - 5, gy + flap, gx, gy, COLOR_FG);
        Screen.drawLine(gx, gy, gx + 5, gy + flap, COLOR_FG);
    }

    // Distant Layered Mountains with Snow Caps
    fillTriangleClipped(x0 - 15, horizonY, x0 + 75, horizonY - 52, x0 + 170, horizonY, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 57, horizonY - 38, x0 + 75, horizonY - 52, x0 + 93, horizonY - 38, COLOR_BG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 120, horizonY, x0 + 230, horizonY - 62, x0 + 340, horizonY, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 206, horizonY - 46, x0 + 230, horizonY - 62, x0 + 252, horizonY - 46, COLOR_BG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 270, horizonY, x0 + 355, horizonY - 40, x1 + 25, horizonY, COLOR_FG, x0, y0, x1, y1);

    // Horizon & Dithered Ocean Water with Animated Wave Crests
    Screen.drawLine(x0, horizonY, x1, horizonY, COLOR_FG);
    fillDitherRect(x0, horizonY + 1, w, y1 - horizonY - 1, 2, x0, y0, x1, y1);

    for (int row = 0; row < 5; row++) {
        int16_t wy = horizonY + 12 + row * ((y1 - horizonY - 18) / 5);
        int16_t shift = (tick * (row + 1)) % 48;
        for (int16_t wx = x0 - shift; wx < x1; wx += 48) {
            Screen.drawLine(wx, wy, wx + 18, wy, COLOR_FG);
            Screen.drawLine(wx + 4, wy - 1, wx + 12, wy - 1, COLOR_FG);
        }
    }

    // 3 Parallax Sailboats Bobbing Gently on the Waves
    drawSailboat(x0 + (int16_t)g_boatX[0], horizonY + 24, 1, sinf(tick * 0.16f) * 2.0f, x0, y0, x1, y1);
    drawSailboat(x0 + (int16_t)g_boatX[2], horizonY + 46, 2, sinf(tick * 0.14f + 2.0f) * 3.0f, x0, y0, x1, y1);
    drawSailboat(x0 + (int16_t)g_boatX[1], y1 - 14,       2, sinf(tick * 0.12f + 4.0f) * 3.5f, x0, y0, x1, y1);
}

// ============================================================================
// 7. WINDY FOREST & FALLING LEAVES (RÜZGARLI ORMAN & DÖKÜLEN YAPRAKLAR)
// ============================================================================
static void renderWindyForest(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t groundY = y1 - 18;

    // Ground with grass tufts
    Screen.drawLine(x0, groundY, x1, groundY, COLOR_FG);
    fillDitherRect(x0, groundY + 1, w, y1 - groundY - 1, 5, x0, y0, x1, y1);

    // 5 Swaying Stylized Trees bending with spring wind gusts
    const int16_t treeX[5] = { 48, 125, 210, 292, 355 };
    const int16_t treeH[5] = { 78, 96, 86, 102, 74 };

    for (int t = 0; t < 5; t++) {
        int16_t bx = x0 + treeX[t];
        int16_t th = (treeH[t] * (groundY - y0 - 16)) / 130;
        float sway = (sinf(tick * 0.15f + t * 0.9f) * 6.0f + g_windGust * 14.0f);
        int16_t topX = bx + (int16_t)sway;
        int16_t topY = groundY - th;

        // Curved trunk (thick 4px base tapering upward)
        for (int s = 0; s < 4; s++) {
            int16_t sx0 = bx + (int16_t)(sway * (s / 4.0f) * (s / 4.0f));
            int16_t sy0 = groundY - (th * s) / 4;
            int16_t sx1 = bx + (int16_t)(sway * ((s + 1) / 4.0f) * ((s + 1) / 4.0f));
            int16_t sy1 = groundY - (th * (s + 1)) / 4;
            Screen.drawLine(sx0, sy0, sx1, sy1, COLOR_FG);
            Screen.drawLine(sx0 + 1, sy0, sx1 + 1, sy1, COLOR_FG);
            if (s < 2) Screen.drawLine(sx0 - 1, sy0, sx1 - 1, sy1, COLOR_FG);
        }

        // Swaying leafy canopy clusters (crisp overlapping circles)
        int16_t r = 16 + (t % 2) * 5;
        fillCircleClipped(topX, topY, r, COLOR_FG, x0, y0, x1, y1);
        fillCircleClipped(topX - r + 4, topY + 8, r - 4, COLOR_FG, x0, y0, x1, y1);
        fillCircleClipped(topX + r - 3, topY + 7, r - 3, COLOR_FG, x0, y0, x1, y1);
        // Inner white highlight crescent on windward side
        drawCircleOutline(topX - 3, topY - 2, r - 4, COLOR_BG, x0, y0, x1, y1);
    }

    // Wind gust streak lines
    for (int g = 0; g < 4; g++) {
        int16_t wx = x0 + ((tick * 7 + g * 105) % (w + 60)) - 40;
        int16_t wy = y0 + 22 + g * 28;
        Screen.drawLine(wx, wy, wx + 28, wy, COLOR_FG);
        Screen.drawLine(wx + 28, wy, wx + 33, wy - 3, COLOR_FG);
    }

    // Tumbling Falling Leaves
    for (int i = 0; i < 22; i++) {
        int16_t lx = x0 + (int16_t)g_p[i].x;
        int16_t ly = y0 + (int16_t)g_p[i].y;
        if (ly >= groundY) continue;
        bool flip = ((tick / 3 + i) % 2) == 0;
        if (flip) {
            Screen.drawLine(lx - 2, ly - 1, lx + 2, ly + 1, COLOR_FG);
            Screen.drawLine(lx - 1, ly, lx + 1, ly + 2, COLOR_FG);
        } else {
            Screen.drawLine(lx - 2, ly + 1, lx + 2, ly - 1, COLOR_FG);
            Screen.drawLine(lx - 1, ly + 2, lx + 1, ly, COLOR_FG);
        }
    }
}

// ============================================================================
// 8. STEAMING COFFEE CUP (KAHVE BARDAĞI & SÜZÜLEN BUHARI)
// ============================================================================
static void renderCoffee(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t cx = x0 + w / 2;
    const int16_t tableY = y1 - 24;

    // Dithered wooden table surface
    Screen.drawLine(x0, tableY, x1, tableY, COLOR_FG);
    fillDitherRect(x0, tableY + 1, w, y1 - tableY - 1, 4, x0, y0, x1, y1);

    // Saucer plate
    Screen.fillRect(cx - 56, tableY - 6, 112, 6, COLOR_FG);
    Screen.fillRect(cx - 46, tableY - 2, 92, 4, COLOR_FG);
    Screen.drawLine(cx - 50, tableY - 5, cx + 50, tableY - 5, COLOR_BG);

    // Tactile Ceramic Coffee Mug
    const int16_t cupW = 76;
    const int16_t cupH = 60;
    const int16_t cupX = cx - cupW / 2;
    const int16_t cupY = tableY - 6 - cupH;

    // Mug body with crisp highlight & dithered right-side shading
    Screen.fillRect(cupX, cupY, cupW, cupH, COLOR_BG);
    Screen.drawRect(cupX, cupY, cupW, cupH, COLOR_FG);
    Screen.drawRect(cupX + 1, cupY + 1, cupW - 2, cupH - 2, COLOR_FG);
    // Dark coffee rim ellipse at top
    Screen.fillRect(cupX + 4, cupY + 3, cupW - 8, 6, COLOR_FG);
    // Tactile right-side Bayer shading + vertical glossy highlight on left
    fillDitherRect(cupX + cupW - 22, cupY + 11, 20, cupH - 14, 7, x0, y0, x1, y1);
    fillDitherRect(cupX + cupW - 10, cupY + 11, 8, cupH - 14, 12, x0, y0, x1, y1);
    Screen.fillRect(cupX + 8, cupY + 16, 4, cupH - 26, COLOR_FG);
    Screen.fillRect(cupX + 9, cupY + 18, 2, cupH - 30, COLOR_BG);

    // Curved Mug Handle (right side)
    drawCircleOutline(cupX + cupW + 2, cupY + 30, 17, COLOR_FG, cupX + cupW, y0, x1, y1);
    drawCircleOutline(cupX + cupW + 2, cupY + 30, 16, COLOR_FG, cupX + cupW, y0, x1, y1);
    drawCircleOutline(cupX + cupW + 2, cupY + 30, 11, COLOR_FG, cupX + cupW, y0, x1, y1);

    // 3 Graceful Curling Steam Ribbons rising & dissipating
    const int16_t steamH = (cupY - y0) - 10;
    for (int r = -1; r <= 1; r++) {
        int16_t baseX = cx + r * 18;
        for (int16_t dy = 4; dy < steamH; dy += 2) {
            float progress = (float)dy / (float)(steamH > 1 ? steamH : 1);
            // Dissolve near top
            if (progress > 0.72f && ((dy + tick + r) % 3 == 0)) continue;
            float wave = sinf(dy * 0.11f - g_angle + r * 1.9f) * (6.0f + progress * 8.0f);
            int16_t sx = baseX + (int16_t)wave;
            int16_t sy = cupY - dy;
            drawClippedPixel(sx, sy, COLOR_FG, x0, y0, x1, y1);
            if (progress < 0.65f) {
                drawClippedPixel(sx + 1, sy, COLOR_FG, x0, y0, x1, y1);
            }
        }
    }
}

// ============================================================================
// 9. CASSETTE TAPE DECK (KASET OYNATMA - ŞARKI BİLGİSİ ETİKETTE!)
// ============================================================================
static void drawTapeReel(int16_t cx, int16_t cy, int16_t tapeR, float angle,
                         int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    // Magnetic tape pack around hub
    fillCircleClipped(cx, cy, tapeR, COLOR_FG, x0, y0, x1, y1);
    // White hub
    fillCircleClipped(cx, cy, 13, COLOR_BG, x0, y0, x1, y1);
    drawCircleOutline(cx, cy, 13, COLOR_FG, x0, y0, x1, y1);
    // 3 Rotating Spoke Teeth
    for (int s = 0; s < 3; s++) {
        float a = angle + s * (2.0f * 3.14159265f / 3.0f);
        int16_t sx = cx + (int16_t)(cosf(a) * 11.0f);
        int16_t sy = cy + (int16_t)(sinf(a) * 11.0f);
        Screen.drawLine(cx, cy, sx, sy, COLOR_FG);
        Screen.drawLine(cx + 1, cy, sx + 1, sy, COLOR_FG);
    }
    fillCircleClipped(cx, cy, 4, COLOR_FG, x0, y0, x1, y1);
}

static void renderCassette(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t cw = (w > 280) ? 264 : (w - 16);
    const int16_t ch = (h > 170) ? 162 : (h - 10);
    const int16_t cx = x0 + (w - cw) / 2;
    const int16_t cy = y0 + (h - ch) / 2;

    // Outer Cassette Shell (crisp double-line bevel + 4 corner screws)
    Screen.drawRoundRect(cx, cy, cw, ch, 8, COLOR_FG);
    Screen.drawRoundRect(cx + 2, cy + 2, cw - 4, ch - 4, 7, COLOR_FG);
    drawCircleOutline(cx + 9, cy + 9, 3, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(cx + cw - 10, cy + 9, 3, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(cx + 9, cy + ch - 10, 3, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(cx + cw - 10, cy + ch - 10, 3, COLOR_FG, x0, y0, x1, y1);

    // Paper Label Sticker (top half of cassette)
    int16_t lblX = cx + 18, lblY = cy + 12, lblW = cw - 36, lblH = 44;
    Screen.drawRect(lblX, lblY, lblW, lblH, COLOR_FG);
    Screen.fillRect(lblX, lblY, lblW, 11, COLOR_FG);
    Screen.drawString(lblX + 5, lblY + 1, "SIDE A   C-90   HIGH BIAS", COLOR_BG, 1);

    // Live Track Name printed right on the cassette label (scrolled if long!)
    const char* name = Player.getCurrentTrackName();
    int16_t nameW = Screen.getStringWidth(name, 1);
    int16_t availW = lblW - 10;
    if (nameW > availW) {
        int16_t cycle = nameW + 30;
        int16_t shift = (int16_t)((tick * 2) % cycle);
        Screen.drawStringClipped(lblX + 5 - shift, lblY + 15, lblX + 4, lblX + lblW - 4, name, COLOR_FG, 1);
    } else {
        Screen.drawStringClipped(lblX + 5, lblY + 15, lblX + 4, lblX + lblW - 4, name, COLOR_FG, 1);
    }

    // Time & Source line on cassette label
    uint32_t pos = Player.getCurrentPositionSec();
    uint32_t dur = Player.getTrackDurationSec();
    char meta[40];
    snprintf(meta, sizeof(meta), "%02lu:%02lu / %02lu:%02lu  #%02d",
             (unsigned long)(pos / 60), (unsigned long)(pos % 60),
             (unsigned long)(dur / 60), (unsigned long)(dur % 60),
             Player.getCurrentTrackIndex() + 1);
    Screen.drawStringClipped(lblX + 5, lblY + 29, lblX + 4, lblX + lblW - 4, meta, COLOR_FG, 1);

    // Center Tape Window with Rotating Reels (Left unwinds, Right winds by progress!)
    int16_t winX = cx + 32, winY = cy + 62, winW = cw - 64, winH = 54;
    Screen.drawRect(winX, winY, winW, winH, COLOR_FG);
    fillDitherRect(winX + 2, winY + 2, winW - 4, winH - 4, 2, x0, y0, x1, y1);

    uint8_t pct = Player.getProgressPercent();
    int16_t leftR  = 24 - (pct * 8) / 100; // 24 -> 16
    int16_t rightR = 16 + (pct * 8) / 100; // 16 -> 24
    int16_t reelY  = winY + winH / 2;
    drawTapeReel(winX + 42,        reelY, leftR,  -g_angle, x0, y0, x1, y1);
    drawTapeReel(winX + winW - 42, reelY, rightR, -g_angle, x0, y0, x1, y1);

    // Bottom Trapezoid Capstan Bridge
    int16_t capY = cy + ch - 26;
    Screen.drawLine(cx + 46, cy + ch - 4, cx + 58, capY, COLOR_FG);
    Screen.drawLine(cx + cw - 46, cy + ch - 4, cx + cw - 58, capY, COLOR_FG);
    Screen.drawLine(cx + 58, capY, cx + cw - 58, capY, COLOR_FG);
    drawCircleOutline(cx + 80, capY + 12, 4, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(cx + cw - 80, capY + 12, 4, COLOR_FG, x0, y0, x1, y1);
}

// ============================================================================
// 10. VINYL RECORD TURNTABLE (PLAK OYNATMA ANİMASYONU)
// ============================================================================
static void renderVinyl(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t plW = (w > 290) ? 270 : (w - 14);
    const int16_t plH = h - 10;
    const int16_t px = x0 + (w - plW) / 2;
    const int16_t py = y0 + 5;

    // Turntable Plinth Housing
    Screen.drawRoundRect(px, py, plW, plH, 6, COLOR_FG);
    Screen.drawRoundRect(px + 2, py + 2, plW - 4, plH - 4, 5, COLOR_FG);

    // Spinning Vinyl Record (left-center of plinth)
    int16_t rMax = (plH / 2) - 8;
    if (rMax > 88) rMax = 88;
    if (rMax < 50) rMax = 50;
    int16_t vx = px + rMax + 18;
    int16_t vy = py + plH / 2;

    fillCircleClipped(vx, vy, rMax, COLOR_FG, x0, y0, x1, y1);

    // Concentric Vinyl Grooves (crisp white rings)
    for (int16_t gr = rMax - 6; gr > rMax / 3 + 4; gr -= 8) {
        drawCircleOutline(vx, vy, gr, COLOR_BG, x0, y0, x1, y1);
    }

    // Rotating Specular Glint Wedge (gives unmistakably smooth spinning feel!)
    for (int s = 0; s < 2; s++) {
        float a = g_angle + s * 3.14159265f;
        int16_t gx0 = vx + (int16_t)(cosf(a) * (rMax / 3 + 4));
        int16_t gy0 = vy + (int16_t)(sinf(a) * (rMax / 3 + 4));
        int16_t gx1 = vx + (int16_t)(cosf(a) * (rMax - 3));
        int16_t gy1 = vy + (int16_t)(sinf(a) * (rMax - 3));
        Screen.drawLine(gx0, gy0, gx1, gy1, COLOR_BG);
        Screen.drawLine(gx0 + 1, gy0, gx1 + 1, gy1, COLOR_BG);
    }

    // Center Paper Label + Spinning Index Mark + Spindle
    int16_t lblR = rMax / 3;
    fillCircleClipped(vx, vy, lblR, COLOR_BG, x0, y0, x1, y1);
    drawCircleOutline(vx, vy, lblR - 3, COLOR_FG, x0, y0, x1, y1);
    int16_t dotX = vx + (int16_t)(cosf(g_angle) * (lblR - 7));
    int16_t dotY = vy + (int16_t)(sinf(g_angle) * (lblR - 7));
    Screen.fillRect(dotX - 1, dotY - 1, 3, 3, COLOR_FG);
    fillCircleClipped(vx, vy, 3, COLOR_FG, x0, y0, x1, y1);

    // Articulated Tonearm (right side, tracks across vinyl by track progress!)
    int16_t pivX = px + plW - 26;
    int16_t pivY = py + 24;
    fillCircleClipped(pivX, pivY, 11, COLOR_FG, x0, y0, x1, y1);
    fillCircleClipped(pivX, pivY, 6, COLOR_BG, x0, y0, x1, y1);
    fillCircleClipped(pivX, pivY, 2, COLOR_FG, x0, y0, x1, y1);

    uint8_t pct = Player.getProgressPercent();
    // Arm angle sweeps smoothly from outer groove to inner groove
    float armAng = 2.08f + (pct / 100.0f) * 0.34f; // radians
    float armLen = (float)(rMax + 26);
    int16_t tipX = pivX + (int16_t)(cosf(armAng) * armLen);
    int16_t tipY = pivY + (int16_t)(sinf(armAng) * armLen);

    // Draw white halo + bold black tonearm so it stands out over dark vinyl
    Screen.drawLine(pivX - 1, pivY, tipX - 1, tipY, COLOR_BG);
    Screen.drawLine(pivX + 2, pivY, tipX + 2, tipY, COLOR_BG);
    Screen.drawLine(pivX, pivY, tipX, tipY, COLOR_FG);
    Screen.drawLine(pivX + 1, pivY, tipX + 1, tipY, COLOR_FG);

    // Cartridge Headshell at tip
    Screen.fillRect(tipX - 4, tipY - 3, 8, 7, COLOR_BG);
    Screen.drawRect(tipX - 4, tipY - 3, 8, 7, COLOR_FG);
    Screen.fillRect(tipX - 2, tipY - 1, 4, 3, COLOR_FG);

    // 33 RPM Strobe & Power Indicator (bottom-right of plinth)
    Screen.drawString(px + plW - 44, py + plH - 18, "33 RPM", COLOR_FG, 1);
    if ((tick / 8) % 2 == 0) {
        Screen.fillRect(px + plW - 14, py + plH - 28, 4, 4, COLOR_FG);
    } else {
        Screen.drawRect(px + plW - 14, py + plH - 28, 4, 4, COLOR_FG);
    }
}

// ============================================================================
// MAIN SCENE RENDER DISPATCHER
// ============================================================================
void scenes1BitRender(PixelSceneId scene, int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                      bool isPlaying, uint32_t tick) {
    const int16_t x0 = boxX + 2;
    const int16_t y0 = boxY + 17;
    const int16_t x1 = boxX + boxW - 2;
    const int16_t y1 = boxY + boxH - 2;

    switch (scene) {
        case SCENE_STARRY_NIGHT: renderStarryNight(x0, y0, x1, y1, tick); break;
        case SCENE_MOON_CAMP:    renderMoonCamp(x0, y0, x1, y1, tick); break;
        case SCENE_FIREPLACE:    renderFireplace(x0, y0, x1, y1, tick); break;
        case SCENE_RAINY_CAT:    renderRainyCat(x0, y0, x1, y1, tick); break;
        case SCENE_RAINDROPS:    renderRaindrops(x0, y0, x1, y1, tick); break;
        case SCENE_SAILBOATS:    renderSailboats(x0, y0, x1, y1, tick); break;
        case SCENE_WINDY_FOREST: renderWindyForest(x0, y0, x1, y1, tick); break;
        case SCENE_COFFEE:       renderCoffee(x0, y0, x1, y1, tick); break;
        case SCENE_CASSETTE:     renderCassette(x0, y0, x1, y1, tick); break;
        case SCENE_VINYL:        renderVinyl(x0, y0, x1, y1, tick); break;
        default: break;
    }
    (void)isPlaying;
}
