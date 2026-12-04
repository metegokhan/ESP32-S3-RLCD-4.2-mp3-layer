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

static void fillDitherCircle(int16_t cx, int16_t cy, int16_t r, uint8_t density, uint8_t fgColor,
                             int16_t cx0, int16_t cy0, int16_t cx1, int16_t cy1) {
    if (r <= 0 || density == 0) return;
    if (density >= 16) {
        fillCircleClipped(cx, cy, r, fgColor, cx0, cy0, cx1, cy1);
        return;
    }
    for (int16_t dy = -r; dy <= r; dy++) {
        int16_t py = cy + dy;
        if (py < cy0 || py >= cy1) continue;
        int16_t dx = (int16_t)sqrtf((float)(r * r - dy * dy));
        int16_t x0 = cx - dx;
        int16_t x1 = cx + dx;
        if (x0 < cx0) x0 = cx0;
        if (x1 >= cx1) x1 = cx1 - 1;
        const uint8_t* row = BAYER4[py & 3];
        for (int16_t px = x0; px <= x1; px++) {
            if (row[px & 3] < density) {
                Screen.drawPixel(px, py, fgColor);
            }
        }
    }
}

struct Rivulet {
    int16_t pathX[32];
    int16_t pathY[32];
    uint8_t len;
    uint8_t pauseTimer;
    uint8_t size;
};
static const uint8_t NUM_RIVULETS = 5;
static Rivulet g_riv[NUM_RIVULETS];

static void resetRivulet(uint8_t idx) {
    int16_t sx = 18 + (rand() % 356);
    int16_t sy = 6 + (rand() % 45);
    g_riv[idx].pathX[0] = sx;
    g_riv[idx].pathY[0] = sy;
    g_riv[idx].len = 1;
    g_riv[idx].pauseTimer = 8 + (rand() % 28);
    g_riv[idx].size = 2 + (rand() % 2);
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
            g_p[i].x = (float)((rand() % 72) - 36);
            g_p[i].y = (float)(rand() % 180);
            g_p[i].vy = 0.9f + (rand() % 18) * 0.11f;
            g_p[i].size = 2 + (rand() % 3);
            g_p[i].life = 15 + (rand() % 75);
        }
    } else if (scene == SCENE_RAINDROPS) {
        // g_p[0..17]: clinging glass beads; g_p[18..31]: fast outside rain streaks
        for (uint8_t i = 0; i < 18; i++) {
            g_p[i].x = 14.0f + (float)(rand() % 364);
            g_p[i].y = 10.0f + (float)(rand() % 210);
            g_p[i].size = 1 + (rand() % 3);
            g_p[i].life = 25 + (rand() % 90);
        }
        for (uint8_t i = 18; i < MAX_P; i++) {
            g_p[i].x = 10.0f + (float)(rand() % 372);
            g_p[i].y = (float)(rand() % 240);
            g_p[i].vy = 7.0f + (rand() % 5);
        }
        for (uint8_t r = 0; r < NUM_RIVULETS; r++) {
            resetRivulet(r);
            // Pre-seed a few steps so rivulets are visible right away
            uint8_t seedSteps = 3 + (rand() % 12);
            for (uint8_t s = 0; s < seedSteps && g_riv[r].len < 31; s++) {
                uint8_t n = g_riv[r].len;
                g_riv[r].pathX[n] = g_riv[r].pathX[n - 1] + ((rand() % 3) - 1) * 2;
                g_riv[r].pathY[n] = g_riv[r].pathY[n - 1] + 5 + (rand() % 4);
                g_riv[r].len++;
            }
        }
    } else if (scene == SCENE_WINDY_FOREST) {
        for (uint8_t i = 0; i < MAX_P; i++) {
            g_p[i].x = 90.0f + (float)(rand() % 290);
            g_p[i].y = 18.0f + (float)(rand() % 130);
            g_p[i].vx = 1.8f + (rand() % 16) * 0.14f;
            g_p[i].vy = 0.5f + (rand() % 10) * 0.10f;
            g_p[i].size = 1 + (rand() % 2);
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
            for (uint8_t i = 0; i < 26; i++) {
                g_p[i].y += g_p[i].vy;
                if (g_p[i].life > 0) g_p[i].life--;
                if (g_p[i].life == 0 || g_p[i].y > 220.0f) {
                    g_p[i].x = (float)((rand() % 54) - 27);
                    g_p[i].y = (float)(rand() % 10);
                    g_p[i].vy = 1.1f + (rand() % 15) * 0.12f;
                    g_p[i].size = 2 + (rand() % 3);
                    g_p[i].life = 45 + (rand() % 70);
                }
            }
            break;

        case SCENE_RAINY_CAT:
            for (uint8_t i = 0; i < 30; i++) {
                g_p[i].y += 6.5f + (i % 3);
                if (g_p[i].y > 260.0f) {
                    g_p[i].x = (float)(rand() % 380);
                    g_p[i].y = (float)(-(rand() % 24));
                }
            }
            break;

        case SCENE_RAINDROPS:
            // 1. Update clinging glass beads (occasionally splatter fresh drops)
            for (uint8_t i = 0; i < 18; i++) {
                if (g_p[i].life > 0) {
                    g_p[i].life--;
                } else {
                    // Fresh raindrop splatters onto a new spot on the glass
                    g_p[i].x = 14.0f + (float)(rand() % 364);
                    g_p[i].y = 10.0f + (float)(rand() % 210);
                    g_p[i].size = 1 + (rand() % 3);
                    g_p[i].life = 35 + (rand() % 95);
                }
            }
            // 2. Fast outside rain streaks
            for (uint8_t i = 18; i < MAX_P; i++) {
                g_p[i].y += g_p[i].vy;
                if (g_p[i].y > 250.0f) {
                    g_p[i].x = 10.0f + (float)(rand() % 372);
                    g_p[i].y = (float)(-(rand() % 18));
                }
            }
            // 3. Realistic stop-and-go meandering water rivulets on glass!
            for (uint8_t r = 0; r < NUM_RIVULETS; r++) {
                if (g_riv[r].pauseTimer > 0) {
                    g_riv[r].pauseTimer--; // Surface tension pause
                } else {
                    uint8_t n = g_riv[r].len;
                    int16_t headX = g_riv[r].pathX[n - 1];
                    int16_t headY = g_riv[r].pathY[n - 1];
                    if (n < 31 && headY < 245) {
                        int16_t stepX = ((rand() % 3) - 1) * (1 + (rand() % 2));
                        int16_t stepY = 5 + (rand() % 6);
                        g_riv[r].pathX[n] = headX + stepX;
                        g_riv[r].pathY[n] = headY + stepY;
                        g_riv[r].len++;
                        // Random pause due to glass surface tension
                        g_riv[r].pauseTimer = (rand() % 3 == 0) ? (6 + (rand() % 18)) : (1 + (rand() % 3));
                    } else {
                        resetRivulet(r);
                    }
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
            if (tick % 40 == 0) {
                g_windTarget = 0.5f + (rand() % 14) * 0.11f;
            }
            g_windGust += (g_windTarget - g_windGust) * 0.08f;
            for (uint8_t i = 0; i < 24; i++) {
                g_p[i].x += g_p[i].vx * (0.75f + g_windGust * 0.85f);
                g_p[i].y += g_p[i].vy + sinf(tick * 0.20f + g_p[i].phase) * 1.1f;
                if (g_p[i].x > 392.0f || g_p[i].y > 255.0f) {
                    // Detach fresh leaf from the right/leeward canopy of the heroic tree!
                    g_p[i].x = 120.0f + (float)(rand() % 85);
                    g_p[i].y = 22.0f + (float)(rand() % 75);
                    g_p[i].vx = 1.8f + (rand() % 14) * 0.14f;
                    g_p[i].vy = 0.45f + (rand() % 9) * 0.10f;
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
// 3. COZY FIREPLACE (8-BIT PIXEL ART: CHARRED LOGS, GLOWING COALS, S-CURVE EMBERS)
// ============================================================================
static void renderFireplace(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t cx = x0 + w / 2;
    const int16_t baseY = y1 - 8;

    // 1. Deep night-black background with retro horizontal scanline + Bayer glow bands
    Screen.fillRect(x0, y0, w, h, COLOR_FG);

    int16_t glowTop = baseY - (h * 55) / 100;
    for (int16_t py = glowTop; py < y1; py++) {
        // Horizontal scanline banding (every 3rd row lit subtly) + Bayer fade at top
        if (py < glowTop + 16) {
            uint8_t d = (uint8_t)(((py - glowTop) * 4) / 16);
            const uint8_t* row = BAYER4[py & 3];
            for (int16_t px = x0; px < x1; px++) {
                if (row[px & 3] < d) Screen.drawPixel(px, py, COLOR_BG);
            }
        } else if (((py - glowTop) % 3) == 0) {
            for (int16_t px = x0; px < x1; px += 2) {
                Screen.drawPixel(px, py, COLOR_BG);
            }
        }
    }

    // 2. Multi-tone Bayer-Dithered Organic Flame Halo (NO crude triangles!)
    const int16_t fireW = 130;
    const int16_t maxFlH = (h > 200) ? 74 : 56;
    for (int16_t dx = -fireW / 2; dx <= fireW / 2; dx += 2) {
        float normX = (float)dx / (float)(fireW / 2); // -1..+1
        float envelope = 1.0f - normX * normX;
        if (envelope <= 0.0f) continue;

        float tongue = sinf(dx * 0.11f + tick * 0.38f) * 0.30f
                     + cosf(dx * 0.21f - tick * 0.52f) * 0.22f
                     + sinf(dx * 0.06f - tick * 0.24f) * 0.18f;
        int16_t colH = (int16_t)(maxFlH * envelope * (0.68f + tongue));
        if (colH < 6) continue;

        int16_t px = cx + dx;
        for (int16_t dy = 0; dy < colH; dy += 2) {
            int16_t py = baseY - 14 - dy;
            if (py < y0 + 4) break;
            float t = (float)dy / (float)colH; // 0=hot base, 1=tip
            // Convert heat to Bayer density (16=solid white core -> 2=sparse outer sparks)
            uint8_t heat = (t < 0.32f) ? 16 : (t < 0.58f ? 11 : (t < 0.80f ? 6 : 3));
            const uint8_t* row = BAYER4[(py >> 1) & 3];
            if (row[(px >> 1) & 3] < heat) {
                Screen.fillRect(px, py, 2, 2, COLOR_BG);
            }
        }
    }

    // 3. Glowing Coal Bed nestled between logs (pulsing hot coals!)
    for (int c = -5; c <= 5; c++) {
        int16_t coalX = cx + c * 9 + ((c * 7) % 5);
        int16_t coalY = baseY - 16 - abs(c % 3) * 4;
        int16_t cr = 5 + ((c + 5) % 3);
        fillCircleClipped(coalX, coalY, cr, COLOR_BG, x0, y0, x1, y1);
        // Dark charred crust on top of each coal
        fillDitherCircle(coalX, coalY - 2, cr - 1, 10, COLOR_FG, x0, y0, x1, y1);
    }

    // 4. Crossed Charred Pixel-Art Logs (foreground silhouettes with glowing white rim edges!)
    // Left angled log
    for (int i = -6; i <= 6; i++) {
        Screen.drawLine(cx - 72, baseY + i - 2, cx - 22, baseY - 26 + i, COLOR_FG);
    }
    Screen.drawLine(cx - 68, baseY - 8, cx - 22, baseY - 32, COLOR_BG); // Hot upper rim
    // Right angled log
    for (int i = -6; i <= 6; i++) {
        Screen.drawLine(cx + 22, baseY - 24 + i, cx + 72, baseY + i - 1, COLOR_FG);
    }
    Screen.drawLine(cx + 22, baseY - 30, cx + 68, baseY - 7, COLOR_BG); // Hot upper rim
    // Front main horizontal-tilted log with bark texture
    for (int i = -7; i <= 7; i++) {
        Screen.drawLine(cx - 46, baseY + 2 + i, cx + 44, baseY - 16 + i, COLOR_FG);
    }
    Screen.drawLine(cx - 44, baseY - 6, cx + 42, baseY - 24, COLOR_BG); // Glowing top edge
    // Bark grain highlights
    for (int b = -30; b <= 26; b += 14) {
        Screen.drawLine(cx + b, baseY - 5 - (b / 5), cx + b + 7, baseY - 6 - (b / 5), COLOR_BG);
    }

    // 5. Graceful S-Curve Rising Ember Plume + Fine Pixel Spark Trails!
    for (int i = 0; i < 26; i++) {
        float rise = g_p[i].y;
        float progress = rise / (float)(h > 40 ? (h - 24) : 120);
        if (progress > 1.0f) continue;

        // Graceful S-spiral convection path
        float sCurve = sinf(rise * 0.045f - tick * 0.08f) * (24.0f + progress * 16.0f);
        int16_t ex = cx + (int16_t)(sCurve + g_p[i].x * (0.45f + progress * 0.35f));
        int16_t ey = baseY - 22 - (int16_t)rise;
        if (ey <= y0 + 3 || ey >= baseY - 10) continue;

        // Tiny spark dust trail below ember
        drawClippedPixel(ex - 1, ey + 5, COLOR_BG, x0, y0, x1, y1);
        if (i % 2 == 0) drawClippedPixel(ex + 2, ey + 9, COLOR_BG, x0, y0, x1, y1);

        // Glowing rounded pixel ember shrinking as it ascends
        if (progress < 0.35f && g_p[i].size >= 3) {
            fillCircleClipped(ex, ey, 3, COLOR_BG, x0, y0, x1, y1);
            drawClippedPixel(ex - 1, ey - 1, COLOR_FG, x0, y0, x1, y1);
        } else if (progress < 0.72f) {
            Screen.fillRect(ex - 1, ey - 1, 3, 3, COLOR_BG);
        } else if ((tick + i) % 2 == 0) {
            Screen.fillRect(ex, ey, 2, 2, COLOR_BG);
        }
    }
}

// ============================================================================
// 4. CAT AT RAINY WINDOW (LO-FI 8-BIT CITY SKYLINE, CRANE, RIM-LIT CAT)
// ============================================================================
static void renderRainyCat(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t sillY = y1 - 12;
    const int16_t transomY = y0 + (h * 22) / 100;
    const int16_t mullionX = x0 + (w * 42) / 100;

    // Deep night sky
    Screen.fillRect(x0 + 6, y0 + 4, w - 12, sillY - y0 - 4, COLOR_FG);

    // Subtle Bayer skyline glow near horizon
    for (int16_t py = sillY - 32; py < sillY; py++) {
        uint8_t d = (uint8_t)(((py - (sillY - 32)) * 5) / 32);
        const uint8_t* row = BAYER4[py & 3];
        for (int16_t px = x0 + 6; px < x1 - 6; px++) {
            if (row[px & 3] < d) Screen.drawPixel(px, py, COLOR_BG);
        }
    }

    // Rooftop Construction Crane in mid-right background (just like Image 4!)
    int16_t craneX = x0 + (w * 56) / 100;
    int16_t craneTopY = transomY + 14;
    Screen.drawLine(craneX, sillY - 20, craneX, craneTopY, COLOR_BG);
    Screen.drawLine(craneX + 3, sillY - 20, craneX + 3, craneTopY, COLOR_BG);
    Screen.drawLine(craneX - 18, craneTopY + 4, craneX + 54, craneTopY + 4, COLOR_BG);
    Screen.drawLine(craneX, craneTopY - 6, craneX + 46, craneTopY + 4, COLOR_BG);
    if ((tick / 10) % 2 == 0) {
        Screen.fillRect(craneX, craneTopY - 8, 2, 2, COLOR_BG); // Blinking aviation beacon
    }

    // Layered City Apartment Buildings with varied lit window grids & glowing signs
    static const uint8_t bldgW[9] = { 38, 46, 36, 52, 42, 48, 38, 44, 42 };
    static const uint8_t bldgH[9] = { 66, 86, 54, 96, 74, 88, 62, 92, 70 };
    int16_t bx = x0 + 8;
    for (int b = 0; b < 9 && bx < x1 - 10; b++) {
        int16_t bh = (bldgH[b] * (sillY - transomY - 8)) / 105;
        int16_t by = sillY - bh;
        Screen.fillRect(bx, by, bldgW[b] - 2, bh, COLOR_FG);
        Screen.drawLine(bx, by, bx + bldgW[b] - 3, by, COLOR_BG);
        Screen.drawLine(bx, by, bx, sillY - 1, COLOR_BG);

        // Glowing neon-style billboard on building 0 & 4
        if (b == 0 || b == 4) {
            Screen.fillRect(bx + 4, by + 6, bldgW[b] - 12, 9, COLOR_BG);
            for (int eq = 0; eq < 5; eq++) {
                int16_t eh = 2 + ((tick / 4 + eq * 3 + b) % 5);
                Screen.fillRect(bx + 6 + eq * 4, by + 14 - eh, 2, eh, COLOR_FG);
            }
        }

        // Lit apartment windows
        for (int16_t wy = by + 18; wy < sillY - 8; wy += 8) {
            for (int16_t wx = bx + 4; wx < bx + bldgW[b] - 8; wx += 7) {
                uint32_t hash = (b * 29 + wx * 7 + wy * 13);
                if ((hash % 4) == 0) {
                    if ((hash % 19) != 0 || ((tick / 20 + hash) % 3) != 0) {
                        Screen.fillRect(wx, wy, 3, 4, COLOR_BG);
                    }
                }
            }
        }
        bx += bldgW[b];
    }

    // Crisp Vertical Falling Rain Streaks outside glass
    for (int i = 0; i < 30; i++) {
        int16_t rx = x0 + 8 + ((int16_t)g_p[i].x % (w - 16));
        int16_t ry = y0 + 6 + ((int16_t)g_p[i].y % (sillY - y0 - 12));
        int16_t rlen = 6 + (i % 7);
        Screen.drawLine(rx, ry, rx, ry + rlen, COLOR_BG);
    }

    // Heavy Dark Window Frame & Mullions (4-pane classic frame)
    Screen.fillRect(mullionX - 4, y0 + 4, 8, sillY - y0 - 4, COLOR_FG);
    Screen.drawLine(mullionX - 4, y0 + 4, mullionX - 4, sillY, COLOR_BG);
    Screen.fillRect(x0 + 6, transomY - 3, w - 12, 6, COLOR_FG);
    Screen.drawLine(x0 + 6, transomY + 3, x1 - 6, transomY + 3, COLOR_BG);
    Screen.drawRect(x0 + 6, y0 + 4, w - 12, sillY - y0 - 4, COLOR_FG);
    Screen.fillRect(x0 + 2, sillY, w - 4, y1 - sillY, COLOR_FG);

    // Iconic Silhouette Cat in Bottom-Left Pane with Crisp White Rim-Light Edge!
    int16_t catX = x0 + (w * 21) / 100;
    int16_t catY = sillY;
    int16_t earTwitch = ((tick % 70) < 4) ? 2 : 0;

    // White rim-light along right edge (city glow reflection, just like Image 4!)
    fillCircleClipped(catX + 2, catY - 18, 17, COLOR_BG, x0 + 7, y0, mullionX - 5, sillY);
    fillCircleClipped(catX + 4, catY - 40, 12, COLOR_BG, x0 + 7, y0, mullionX - 5, sillY);
    fillTriangleClipped(catX + 6, catY - 48, catX + 13 + earTwitch, catY - 59, catX + 15, catY - 45,
                        COLOR_BG, x0 + 7, y0, mullionX - 5, sillY);

    // Solid black cat body, head & pointed ears
    fillCircleClipped(catX, catY - 18, 17, COLOR_FG, x0 + 7, y0, mullionX - 5, sillY);
    Screen.fillRect(catX - 18, catY - 16, 36, 16, COLOR_FG);
    fillCircleClipped(catX + 2, catY - 40, 12, COLOR_FG, x0 + 7, y0, mullionX - 5, sillY);
    fillTriangleClipped(catX - 8, catY - 46, catX - 6, catY - 59, catX + 1, catY - 48,
                        COLOR_FG, x0 + 7, y0, mullionX - 5, sillY);
    fillTriangleClipped(catX + 4, catY - 48, catX + 11 + earTwitch, catY - 59, catX + 13, catY - 46,
                        COLOR_FG, x0 + 7, y0, mullionX - 5, sillY);
    // Curled tail resting on sill
    float tailBob = sinf(tick * 0.10f) * 3.0f;
    for (int t = 0; t < 16; t++) {
        int16_t tx = catX - 18 - t;
        int16_t ty = catY - 3 - (int16_t)(sinf(t * 0.22f) * 4.0f + tailBob * (t / 16.0f));
        fillCircleClipped(tx, ty, 3, COLOR_FG, x0 + 7, y0, mullionX - 5, sillY);
    }
}

// ============================================================================
// 5. RAINDROPS ON WINDOW GLASS (STORMY CLOUDS, ROOFTOPS, MEANDERING RIVULETS!)
// ============================================================================
static void renderRaindrops(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t winX0 = x0 + 6, winY0 = y0 + 3, winX1 = x1 - 6, winY1 = y1 - 10;
    const int16_t winW = winX1 - winX0;
    const int16_t winH = winY1 - winY0;

    // 1. Stormy Bayer-Dithered Overcast Sky & Billowing Storm Clouds (slow drift)
    fillDitherRect(winX0, winY0, winW, winH, 10, winX0, winY0, winX1, winY1);

    int16_t cloudShift = (int16_t)((tick / 4) % 90);
    // Brighter cloud gaps (mid-light dither)
    for (int c = 0; c < 6; c++) {
        int16_t cx = winX0 + ((c * 78 + cloudShift) % (winW + 80)) - 40;
        int16_t cy = winY0 + 28 + (c % 3) * 26;
        fillDitherCircle(cx, cy, 34, 10, COLOR_BG, winX0, winY0, winX1, winY1);
        fillDitherCircle(cx + 22, cy + 6, 26, 8, COLOR_BG, winX0, winY0, winX1, winY1);
    }
    // Dark storm cloud bellies layered on top
    for (int c = 0; c < 5; c++) {
        int16_t cx = winX0 + ((c * 92 + cloudShift * 2) % (winW + 90)) - 45;
        int16_t cy = winY0 + 18 + (c % 2) * 34;
        fillDitherCircle(cx, cy, 30, 14, COLOR_FG, winX0, winY0, winX1, winY1);
        fillDitherCircle(cx - 18, cy + 8, 22, 13, COLOR_FG, winX0, winY0, winX1, winY1);
    }

    // 2. Distant Rooftops, Slanted Roof, Antennas & Tree Silhouettes at bottom
    int16_t roofBase = winY1;
    // Left pitched roof with rain-sheen lines
    fillTriangleClipped(winX0, roofBase, winX0, roofBase - 36, winX0 + 82, roofBase,
                        COLOR_FG, winX0, winY0, winX1, winY1);
    Screen.drawLine(winX0, roofBase - 36, winX0 + 82, roofBase, COLOR_BG);
    Screen.drawLine(winX0 + 12, roofBase - 26, winX0 + 48, roofBase - 2, COLOR_BG);
    // Distant neighborhood skyline & trees
    for (int b = 0; b < 11; b++) {
        int16_t bx = winX0 + 74 + b * 28;
        int16_t bh = 14 + ((b * 19 + 7) % 20);
        Screen.fillRect(bx, roofBase - bh, 24, bh, COLOR_FG);
        if (b % 3 == 0) {
            // TV Antenna
            Screen.drawLine(bx + 10, roofBase - bh, bx + 10, roofBase - bh - 12, COLOR_FG);
            Screen.drawLine(bx + 6, roofBase - bh - 9, bx + 14, roofBase - bh - 9, COLOR_FG);
        }
    }

    // 3. Layer A: Fast Outside Rain Streaks falling behind the glass
    for (int i = 18; i < MAX_P; i++) {
        int16_t rx = winX0 + ((int16_t)g_p[i].x % (winW - 8)) + 4;
        int16_t ry = winY0 + ((int16_t)g_p[i].y % (winH - 12)) + 2;
        Screen.drawLine(rx, ry, rx, ry + 8, COLOR_BG);
    }

    // 4. Layer B: Clinging Stationary Glass Droplets (splattering randomly on glass)
    for (int i = 0; i < 18; i++) {
        int16_t dx = winX0 + ((int16_t)g_p[i].x % (winW - 14)) + 7;
        int16_t dy = winY0 + ((int16_t)g_p[i].y % (winH - 18)) + 6;
        int16_t r = g_p[i].size;
        if (r <= 1) {
            drawClippedPixel(dx, dy, COLOR_BG, winX0, winY0, winX1, winY1);
            drawClippedPixel(dx + 1, dy + 1, COLOR_FG, winX0, winY0, winX1, winY1);
        } else {
            fillCircleClipped(dx, dy, r, COLOR_FG, winX0, winY0, winX1, winY1);
            // Bright refraction crescent on top-left of bead
            drawClippedPixel(dx - 1, dy - 1, COLOR_BG, winX0, winY0, winX1, winY1);
            drawClippedPixel(dx, dy - 1, COLOR_BG, winX0, winY0, winX1, winY1);
            if (r >= 3) drawClippedPixel(dx - 1, dy, COLOR_BG, winX0, winY0, winX1, winY1);
        }
    }

    // 5. Layer C: Meandering Stop-and-Go Water Rivulets snaking down the glass!
    for (uint8_t r = 0; r < NUM_RIVULETS; r++) {
        uint8_t n = g_riv[r].len;
        if (n < 2) continue;
        // Shimmering jagged wet trail (1px dark + 1px bright specular refraction side-by-side)
        for (uint8_t k = 1; k < n; k++) {
            int16_t ax = winX0 + (g_riv[r].pathX[k - 1] % (winW - 16)) + 8;
            int16_t ay = winY0 + g_riv[r].pathY[k - 1];
            int16_t bx = winX0 + (g_riv[r].pathX[k] % (winW - 16)) + 8;
            int16_t by = winY0 + g_riv[r].pathY[k];
            if (ay >= winY1 || by >= winY1) break;
            Screen.drawLine(ax, ay, bx, by, COLOR_FG);
            Screen.drawLine(ax + 1, ay, bx + 1, by, COLOR_BG);
        }
        // Heavy leading droplet head at bottom of rivulet
        int16_t hx = winX0 + (g_riv[r].pathX[n - 1] % (winW - 16)) + 8;
        int16_t hy = winY0 + g_riv[r].pathY[n - 1];
        if (hy < winY1 - 2) {
            int16_t hr = g_riv[r].size + 1;
            fillCircleClipped(hx, hy, hr, COLOR_FG, winX0, winY0, winX1, winY1);
            drawClippedPixel(hx - 1, hy - 1, COLOR_BG, winX0, winY0, winX1, winY1);
            drawClippedPixel(hx, hy, COLOR_BG, winX0, winY0, winX1, winY1);
        }
    }

    // 6. Dark Window Frame & Wet Sill with Shimmering Puddle Glints
    Screen.fillRect(x0, y0, 6, h, COLOR_FG);
    Screen.fillRect(x1 - 6, y0, 6, h, COLOR_FG);
    Screen.fillRect(x0, winY1, w, y1 - winY1, COLOR_FG);
    for (int s = 0; s < 8; s++) {
        int16_t sx = winX0 + 18 + s * 44 + ((tick / 6 + s * 7) % 10);
        Screen.drawLine(sx, winY1 + 2, sx + 8, winY1 + 2, COLOR_BG);
    }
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

    Screen.fillRect(bx - hullW / 2, y - hullH, hullW, hullH, COLOR_FG);
    fillTriangleClipped(bx - hullW / 2, y - hullH, bx - hullW / 2 - 4 * scale, y - hullH,
                        bx - hullW / 2, y, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(bx + hullW / 2, y - hullH, bx + hullW / 2 + 4 * scale, y - hullH,
                        bx + hullW / 2, y, COLOR_FG, x0, y0, x1, y1);

    Screen.drawLine(bx, y - hullH, bx, y - hullH - mastH, COLOR_FG);
    fillTriangleClipped(bx + 1, y - hullH - mastH + 2, bx + 1, y - hullH - 2,
                        bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_BG, x0, y0, x1, y1);
    Screen.drawLine(bx + 1, y - hullH - mastH + 2, bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_FG);
    Screen.drawLine(bx + 1, y - hullH - 2, bx + hullW / 2 + 3 * scale, y - hullH - 2, COLOR_FG);
    fillTriangleClipped(bx - 1, y - hullH - mastH + 4, bx - 1, y - hullH - 2,
                        bx - hullW / 2 - scale, y - hullH - 2, COLOR_FG, x0, y0, x1, y1);
}

static void renderSailboats(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t horizonY = y0 + ((y1 - y0) * 46) / 100;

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

    fillTriangleClipped(x0 - 15, horizonY, x0 + 75, horizonY - 52, x0 + 170, horizonY, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 57, horizonY - 38, x0 + 75, horizonY - 52, x0 + 93, horizonY - 38, COLOR_BG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 120, horizonY, x0 + 230, horizonY - 62, x0 + 340, horizonY, COLOR_FG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 206, horizonY - 46, x0 + 230, horizonY - 62, x0 + 252, horizonY - 46, COLOR_BG, x0, y0, x1, y1);
    fillTriangleClipped(x0 + 270, horizonY, x0 + 355, horizonY - 40, x1 + 25, horizonY, COLOR_FG, x0, y0, x1, y1);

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

    drawSailboat(x0 + (int16_t)g_boatX[0], horizonY + 24, 1, sinf(tick * 0.16f) * 2.0f, x0, y0, x1, y1);
    drawSailboat(x0 + (int16_t)g_boatX[2], horizonY + 46, 2, sinf(tick * 0.14f + 2.0f) * 3.0f, x0, y0, x1, y1);
    drawSailboat(x0 + (int16_t)g_boatX[1], y1 - 14,       2, sinf(tick * 0.12f + 4.0f) * 3.5f, x0, y0, x1, y1);
}

// ============================================================================
// 7. WINDY AUTUMN TREE & FALLING LEAVES (8-BIT DETAILED TREE, BRANCHES & MEADOW)
// ============================================================================
static void renderWindyForest(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t tick) {
    const int16_t w = x1 - x0;
    const int16_t h = y1 - y0;
    const int16_t groundY = y1 - ((h > 200) ? 46 : 30);

    // 1. Soft Bayer Sky + Drifting Puffy Cumulus Clouds (upper right & left)
    fillDitherRect(x0, y0, w, groundY - y0, 1, x0, y0, x1, y1);
    int16_t cShift = (int16_t)((tick / 5) % (w + 120));
    int16_t clX1 = x0 + ((260 + cShift) % (w + 80)) - 40;
    fillCircleClipped(clX1,      y0 + 30, 22, COLOR_BG, x0, y0, x1, y1);
    fillCircleClipped(clX1 + 20, y0 + 24, 26, COLOR_BG, x0, y0, x1, y1);
    fillCircleClipped(clX1 + 42, y0 + 32, 18, COLOR_BG, x0, y0, x1, y1);
    drawCircleOutline(clX1,      y0 + 30, 22, COLOR_FG, x0, y0, x1, y1);
    drawCircleOutline(clX1 + 20, y0 + 24, 26, COLOR_FG, x0, y0, x1, y1);

    // 2. Rolling Wind-Swept Grassy Meadow with Animated Swaying Grass Blades!
    Screen.drawLine(x0, groundY, x1, groundY, COLOR_FG);
    fillDitherRect(x0, groundY + 1, w, 12, 3, x0, y0, x1, y1);
    fillDitherRect(x0, groundY + 13, w, y1 - groundY - 13, 8, x0, y0, x1, y1);
    for (int16_t gx = x0 + 4; gx < x1 - 4; gx += 7) {
        float grassBend = 3.0f + g_windGust * 5.0f + sinf(tick * 0.22f - gx * 0.05f) * 3.0f;
        int16_t gy = groundY + ((gx * 13) % 10);
        int16_t gh = 7 + (gx % 5);
        Screen.drawLine(gx, gy, gx + (int16_t)grassBend, gy - gh, COLOR_FG);
    }

    // 3. Heroic Detailed 8-Bit Pixel-Art Tree (left-of-center, rich organic silhouette!)
    const int16_t tx = x0 + (w * 34) / 100; // Tree trunk base X
    const int16_t trunkH = (h > 200) ? 88 : 54;
    const int16_t crownY = groundY - trunkH;

    // Root flare & gnarled textured bark trunk
    for (int16_t dy = 0; dy <= trunkH; dy++) {
        float t = (float)dy / (float)trunkH; // 0=base, 1=crown fork
        int16_t halfW = (int16_t)(13.0f - t * 6.0f + ((dy < 10) ? (10 - dy) * 0.7f : 0.0f));
        int16_t curveX = tx + (int16_t)(sinf(t * 2.4f) * 5.0f + g_windGust * t * 3.0f);
        int16_t py = groundY - dy;
        Screen.fillRect(curveX - halfW, py, halfW * 2, 1, COLOR_FG);
        // Sunlit vertical bark highlight grooves on right side of trunk
        if (halfW > 4 && ((dy + (dy / 7)) % 3 != 0)) {
            drawClippedPixel(curveX + halfW - 3, py, COLOR_BG, x0, y0, x1, y1);
            if (dy % 5 < 3) drawClippedPixel(curveX + 1, py, COLOR_BG, x0, y0, x1, y1);
        }
    }

    // Organic Branching Boughs extending into canopy
    int16_t forkX = tx + 4;
    for (int thick = -2; thick <= 2; thick++) {
        Screen.drawLine(forkX + thick, crownY + 8, forkX - 42, crownY - 14 + thick, COLOR_FG);
        Screen.drawLine(forkX + thick, crownY + 6, forkX + 52, crownY - 12 + thick, COLOR_FG);
        Screen.drawLine(forkX + thick, crownY + 4, forkX - 10, crownY - 38 + thick, COLOR_FG);
        Screen.drawLine(forkX + thick, crownY + 4, forkX + 22, crownY - 34 + thick, COLOR_FG);
    }

    // 4. Layered 8-Bit Organic Leaf Clusters (3-tone Bayer shaded: shadow -> mid -> sunlit edge!)
    struct FoliageClump { int8_t ox, oy; uint8_t r; uint8_t shade; };
    static const FoliageClump clumps[] = {
        // Deep shadow underside clusters (solid dark)
        { -46, -12, 18, 16 }, { -22, -8,  20, 16 }, {  10, -6,  20, 16 }, {  42, -10, 18, 16 },
        { -54, -26, 17, 15 }, { -30, -24, 22, 15 }, {   0, -22, 24, 14 }, {  34, -22, 22, 14 },
        {  58, -18, 16, 14 },
        // Mid-tone textured Bayer-dithered foliage body
        { -44, -40, 19, 11 }, { -18, -42, 23, 10 }, {  14, -40, 23, 10 }, {  44, -36, 19, 10 },
        { -28, -56, 19,  9 }, {   4, -58, 22,  9 }, {  32, -52, 18,  8 },
        { -10, -70, 17,  8 }, {  16, -66, 16,  7 },
        // Sunlit outer-right & top bright leaf highlights!
        {  48, -28, 14,  5 }, {  34, -48, 14,  5 }, {  18, -62, 13,  4 }, {  56, -16, 12,  5 },
        {  -6, -68, 12,  5 }, {  28, -32, 15,  6 }
    };

    const float scaleY = (h > 200) ? 1.25f : 0.88f;
    const float scaleX = (h > 200) ? 1.15f : 1.00f;

    for (size_t i = 0; i < sizeof(clumps) / sizeof(clumps[0]); i++) {
        // Organic rustling: each clump sways slightly out-of-phase in the wind!
        float rustleX = sinf(tick * 0.16f + i * 0.7f) * (2.5f + g_windGust * 3.5f);
        float rustleY = cosf(tick * 0.13f + i * 0.9f) * 1.4f;
        int16_t cx = forkX + (int16_t)(clumps[i].ox * scaleX + rustleX);
        int16_t cy = crownY + (int16_t)(clumps[i].oy * scaleY + rustleY);
        int16_t cr = (int16_t)(clumps[i].r * scaleY);

        // Clear bright underlay for sunlit clumps so dither pops cleanly
        if (clumps[i].shade <= 6) {
            fillCircleClipped(cx, cy, cr, COLOR_BG, x0, y0, x1, y1);
            fillDitherCircle(cx, cy, cr, clumps[i].shade, COLOR_FG, x0, y0, x1, y1);
            // Crisp stippled leaf edge dots
            for (int a = 0; a < 8; a++) {
                float ang = a * 0.785f + (i * 0.3f);
                drawClippedPixel(cx + (int16_t)(cosf(ang) * cr), cy + (int16_t)(sinf(ang) * cr),
                                 COLOR_FG, x0, y0, x1, y1);
            }
        } else {
            fillDitherCircle(cx, cy, cr, clumps[i].shade, COLOR_FG, x0, y0, x1, y1);
        }
    }

    // 5. Tumbling 8-Bit Fluttering Leaves sailing across the open sky to the right!
    for (int i = 0; i < 24; i++) {
        int16_t lx = x0 + (int16_t)g_p[i].x;
        int16_t ly = y0 + (int16_t)g_p[i].y;
        if (ly >= groundY + 6) continue;
        uint8_t rot = (tick / 3 + i) % 4;
        if (rot == 0) {
            Screen.fillRect(lx - 2, ly - 1, 4, 2, COLOR_FG);
            drawClippedPixel(lx + 2, ly - 1, COLOR_FG, x0, y0, x1, y1);
        } else if (rot == 1) {
            Screen.drawLine(lx - 2, ly - 2, lx + 2, ly + 2, COLOR_FG);
            Screen.drawLine(lx - 1, ly - 2, lx + 2, ly + 1, COLOR_FG);
        } else if (rot == 2) {
            Screen.fillRect(lx - 1, ly - 2, 2, 4, COLOR_FG);
        } else {
            Screen.drawLine(lx - 2, ly + 2, lx + 2, ly - 2, COLOR_FG);
            Screen.drawLine(lx - 1, ly + 2, lx + 2, ly - 1, COLOR_FG);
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
