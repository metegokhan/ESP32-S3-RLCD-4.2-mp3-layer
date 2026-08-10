#include "game_anim.h"
#include "display_st7305.h"

GameSimulation GameAnim;

// 12x12 Pixel Dino / Pixel Hero Bitmaps
static const uint8_t dinoRun1[] PROGMEM = {
    0x07, 0xE0, //    ######
    0x04, 0x20, //    #    #
    0x07, 0xE0, //    ######
    0x03, 0xC0, //     ####
    0x0F, 0xF0, //   ########
    0x1F, 0xF8, //  ##########
    0x1F, 0xF8, //  ##########
    0x0E, 0x70, //   ###  ###
    0x0A, 0x50, //   # #  # #
    0x0A, 0x50, //   # #  # #
    0x08, 0x10, //   #      #
    0x0C, 0x00  //   ##
};

static const uint8_t dinoRun2[] PROGMEM = {
    0x07, 0xE0, //    ######
    0x04, 0x20, //    #    #
    0x07, 0xE0, //    ######
    0x03, 0xC0, //     ####
    0x0F, 0xF0, //   ########
    0x1F, 0xF8, //  ##########
    0x1F, 0xF8, //  ##########
    0x0E, 0x70, //   ###  ###
    0x0A, 0x50, //   # #  # #
    0x0A, 0x50, //   # #  # #
    0x02, 0x40, //     #  #
    0x00, 0x60  //        ##
};

GameSimulation::GameSimulation() {
#if BROKEN_SCREEN_MODE == 1
    heroY = 320;
#else
    heroY = 260; // Landscape ground Y
#endif
    heroVelY = 0;
    isJumping = false;
    groundOffset = 0;
    score = 0;
    highScore = 2450;
    animFrame = 0;

    obstacleWidth = 8;
    obstacleHeight = 14;

    obstacleX[0] = ACTIVE_X_OFFSET + 120;
    obstacleX[1] = ACTIVE_X_OFFSET + 240;
    obstacleX[2] = ACTIVE_X_OFFSET + 360;
}

void GameSimulation::begin() {
    score = 0;
#if BROKEN_SCREEN_MODE == 1
    heroY = 320;
#else
    heroY = 260;
#endif
    isJumping = false;
}

void GameSimulation::update(bool isPlaying) {
    if (!isPlaying) return;

    // Scroll ground and obstacles
    groundOffset = (groundOffset + 3) % ACTIVE_X_WIDTH;
    score += 1;
    if (score > highScore) highScore = score;

    animFrame = (animFrame + 1) % 10;

    // Move obstacles right to left
    for (int i = 0; i < 3; i++) {
        obstacleX[i] -= 4;
        if (obstacleX[i] < (ACTIVE_X_OFFSET - 15)) {
            obstacleX[i] = ACTIVE_X_OFFSET + ACTIVE_X_WIDTH + (rand() % 60);
        }

        // Auto Jump Trigger when obstacle gets close to Hero
        int16_t heroX = ACTIVE_X_OFFSET + 30;
        if (obstacleX[i] > heroX - 10 && obstacleX[i] < heroX + 25 && !isJumping) {
            isJumping = true;
            heroVelY = -8; // Jump velocity
        }
    }

    // Hero Jump Physics
    int16_t targetGroundY = (BROKEN_SCREEN_MODE == 1) ? 320 : 260;
    if (isJumping) {
        heroY += heroVelY;
        heroVelY += 1; // Gravity

        if (heroY >= targetGroundY) {
            heroY = targetGroundY;
            isJumping = false;
            heroVelY = 0;
        }
    }
}

void GameSimulation::render(bool isPlaying) {
#if BROKEN_SCREEN_MODE == 1
    const int16_t boxX = 152;
    const int16_t boxW = 144;
    const int16_t boxY = 140;
    const int16_t boxH = 240;
    const int16_t groundY = 320;
    const int16_t heroX = 175;
#else
    // Full Screen 400x300 Landscape Box
    const int16_t boxX = 4;
    const int16_t boxW = 392;
    const int16_t boxY = 120;
    const int16_t boxH = 172;
    const int16_t groundY = 260;
    const int16_t heroX = 40;
#endif

    // Draw Game Box Border (Positive Theme: Black lines on White BG)
    Screen.drawRect(boxX, boxY, boxW, boxH, COLOR_FG);
    
    // Header Info inside game box
    Screen.drawString(boxX + 4, boxY + 4, "RETRO GAME SIMULATION", COLOR_FG, 1);
    
    char scoreStr[32];
    snprintf(scoreStr, sizeof(scoreStr), "SCORE:%05lu  HI:%05lu", (unsigned long)score, (unsigned long)highScore);
    Screen.drawString(boxX + boxW - 145, boxY + 4, scoreStr, COLOR_FG, 1);

    // Draw Scrolling Ground Line
    Screen.drawLine(boxX + 2, groundY, boxX + boxW - 2, groundY, COLOR_FG);

    // Draw Ground Texture
    for (int16_t x = boxX + 2; x < boxX + boxW - 2; x += 16) {
        int16_t dotX = (x - groundOffset + ACTIVE_X_WIDTH) % (boxW - 4) + boxX + 2;
        if (dotX >= boxX + 2 && dotX <= boxX + boxW - 2) {
            Screen.drawPixel(dotX, groundY + 3, COLOR_FG);
        }
    }

    // Draw Hero Character
    int16_t drawHeroY = heroY - 12;
    if (drawHeroY < boxY + 16) drawHeroY = boxY + 16;

    const uint8_t* currentDino = (animFrame < 5 || isJumping) ? dinoRun1 : dinoRun2;
    Screen.drawBitmap(heroX, drawHeroY, currentDino, 12, 12, COLOR_FG);

    // Draw Obstacles (Cacti / Hurdles)
    for (int i = 0; i < 3; i++) {
        int16_t ox = obstacleX[i];
        if (ox >= boxX + 2 && ox <= boxX + boxW - 8) {
            int16_t oy = groundY - obstacleHeight;
            Screen.fillRect(ox + 3, oy, 3, obstacleHeight, COLOR_FG);
            Screen.fillRect(ox, oy + 4, 3, 5, COLOR_FG);
            Screen.fillRect(ox + 5, oy + 2, 3, 6, COLOR_FG);
        }
    }

    // If Paused, Overlay "PAUSED" banner
    if (!isPlaying) {
        Screen.fillRect(boxX + (boxW - 160)/2, boxY + (boxH - 26)/2, 160, 26, COLOR_BG);
        Screen.drawRect(boxX + (boxW - 160)/2, boxY + (boxH - 26)/2, 160, 26, COLOR_FG);
        Screen.drawString(boxX + (boxW - 120)/2, boxY + (boxH - 26)/2 + 7, "[GAME PAUSED]", COLOR_FG, 1);
    }
}
