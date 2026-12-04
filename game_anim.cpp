#include "game_anim.h"
#include "display_st7305.h"
#include "audio_player.h"
#include <math.h>
#include <stdlib.h>

GameSimulation GameAnim;

// ============================================================================
// FAST CLIPPED & SCALED PIXEL-ART SPRITE RENDERER
// Each row is a uint32_t bitmask where bit (w - 1 - x) is pixel x.
// Batches horizontal runs into fillRect calls for crisp, fast 25 FPS rendering.
// ============================================================================
static void drawSprite(int16_t x, int16_t y, const uint32_t* rows,
                       uint8_t w, uint8_t h, uint8_t scale, uint8_t color,
                       int16_t clipX0, int16_t clipY0, int16_t clipX1, int16_t clipY1) {
    for (uint8_t r = 0; r < h; r++) {
        uint32_t bits = rows[r];
        if (!bits) continue;
        int16_t py = y + r * scale;
        if (py + scale <= clipY0 || py >= clipY1) continue;

        int16_t py0 = (py < clipY0) ? clipY0 : py;
        int16_t py1 = (py + scale > clipY1) ? clipY1 : (py + scale);
        int16_t runStart = -1;

        for (uint8_t c = 0; c <= w; c++) {
            bool on = (c < w) && (((bits >> (w - 1 - c)) & 1U) != 0);
            if (on && runStart < 0) {
                runStart = c;
            } else if (!on && runStart >= 0) {
                int16_t px0 = x + runStart * scale;
                int16_t px1 = x + c * scale;
                if (px0 < clipX0) px0 = clipX0;
                if (px1 > clipX1) px1 = clipX1;
                if (px1 > px0 && py1 > py0) {
                    Screen.fillRect(px0, py0, px1 - px0, py1 - py0, color);
                }
                runStart = -1;
            }
        }
    }
}

// ============================================================================
// GAME 1: CHROME DINO RUN - HIGH-DETAIL PIXEL ART SPRITES
// ============================================================================

// Authentic Chrome T-Rex Standing / Jumping (20x22 -> 40x44 at 2x scale)
static const uint32_t SPR_DINO_IDLE[22] = {
    0b00000000001111111100,
    0b00000000011111111110,
    0b00000000011011111110, // Crisp white eye
    0b00000000011111111110,
    0b00000000011111111110,
    0b00000000011111000000, // Open mouth notch
    0b00000000011111111100, // Lower jaw
    0b00000000111111000000,
    0b10000001111111100000, // Tail tip + back
    0b10000011111111111000, // Tiny T-Rex arm
    0b11000111111110010000, // Tiny claw
    0b11101111111110000000,
    0b11111111111110000000,
    0b01111111111100000000,
    0b00111111111000000000,
    0b00011111110000000000,
    0b00001111100000000000,
    0b00001100110000000000,
    0b00001000010000000000,
    0b00001000010000000000,
    0b00001000010000000000,
    0b00001100011000000000
};

// Chrome T-Rex Run Frame 1 (left leg down, right leg raised)
static const uint32_t SPR_DINO_RUN1[22] = {
    0b00000000001111111100,
    0b00000000011111111110,
    0b00000000011011111110,
    0b00000000011111111110,
    0b00000000011111111110,
    0b00000000011111000000,
    0b00000000011111111100,
    0b00000000111111000000,
    0b10000001111111100000,
    0b10000011111111111000,
    0b11000111111110010000,
    0b11101111111110000000,
    0b11111111111110000000,
    0b01111111111100000000,
    0b00111111111000000000,
    0b00011111110000000000,
    0b00001111100000000000,
    0b00001100110000000000,
    0b00001000011000000000,
    0b00001000000000000000,
    0b00001000000000000000,
    0b00001100000000000000
};

// Chrome T-Rex Run Frame 2 (left leg raised, right leg down)
static const uint32_t SPR_DINO_RUN2[22] = {
    0b00000000001111111100,
    0b00000000011111111110,
    0b00000000011011111110,
    0b00000000011111111110,
    0b00000000011111111110,
    0b00000000011111000000,
    0b00000000011111111100,
    0b00000000111111000000,
    0b10000001111111100000,
    0b10000011111111111000,
    0b11000111111110010000,
    0b11101111111110000000,
    0b11111111111110000000,
    0b01111111111100000000,
    0b00111111111000000000,
    0b00011111110000000000,
    0b00001111100000000000,
    0b00001100110000000000,
    0b00001100010000000000,
    0b00000000010000000000,
    0b00000000010000000000,
    0b00000000011000000000
};

// Chrome T-Rex Ducking Frame 1 (26x14 -> 52x28 at 2x scale)
static const uint32_t SPR_DINO_DUCK1[14] = {
    0b00000000000000001111111100,
    0b00000000000000011111111110,
    0b10000000000000011011111110,
    0b11000000000000111111111110,
    0b11100111111111111111111110,
    0b11111111111111111111111110,
    0b01111111111111111110000000,
    0b00111111111111111100000000,
    0b00011111111111110000000000,
    0b00001111111111100000000000,
    0b00000111000111000000000000,
    0b00000100000011000000000000,
    0b00000100000000000000000000,
    0b00000110000000000000000000
};

// Chrome T-Rex Ducking Frame 2
static const uint32_t SPR_DINO_DUCK2[14] = {
    0b00000000000000001111111100,
    0b00000000000000011111111110,
    0b10000000000000011011111110,
    0b11000000000000111111111110,
    0b11100111111111111111111110,
    0b11111111111111111111111110,
    0b01111111111111111110000000,
    0b00111111111111111100000000,
    0b00011111111111110000000000,
    0b00001111111111100000000000,
    0b00000111000111000000000000,
    0b00000110000010000000000000,
    0b00000000000010000000000000,
    0b00000000000011000000000000
};

// Small Saguaro Cactus (10x18 -> 20x36 at 2x)
static const uint32_t SPR_CACTUS_SMALL[18] = {
    0b0000110000,
    0b0001111000,
    0b0001111000,
    0b0001111010,
    0b0101111011,
    0b1101111011,
    0b1101111011,
    0b1101111011,
    0b1101111111,
    0b1111111110,
    0b0111111000,
    0b0001111000,
    0b0001111000,
    0b0001111000,
    0b0001111000,
    0b0001111000,
    0b0001111000,
    0b0001111000
};

// Tall Saguaro Cactus (12x22 -> 24x44 at 2x)
static const uint32_t SPR_CACTUS_TALL[22] = {
    0b000001100000,
    0b000011110000,
    0b000011110000,
    0b000011110010,
    0b000011110111,
    0b010011110111,
    0b111011110111,
    0b111011110111,
    0b111011110111,
    0b111011111111,
    0b111011111110,
    0b111111110000,
    0b011111110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000,
    0b000011110000
};

// Pterodactyl Frame 1 - Wings Up (20x15 -> 40x30 at 2x)
static const uint32_t SPR_PTERO1[15] = {
    0b00000000110000000000,
    0b00000000111000000000,
    0b00000000111100000000,
    0b00000000111110000000,
    0b00001100111111000000,
    0b00111110111111000000,
    0b11111111111111100000,
    0b00001111111111111100,
    0b00000011111111111111,
    0b00000000111111111000,
    0b00000000001111100000,
    0b00000000000000000000,
    0b00000000000000000000,
    0b00000000000000000000,
    0b00000000000000000000
};

// Pterodactyl Frame 2 - Wings Down (20x15 -> 40x30 at 2x)
static const uint32_t SPR_PTERO2[15] = {
    0b00000000000000000000,
    0b00000000000000000000,
    0b00000000000000000000,
    0b00000000000000000000,
    0b00001100000000000000,
    0b00111110000000000000,
    0b11111111111110000000,
    0b00001111111111111100,
    0b00000011111111111111,
    0b00000000111111111000,
    0b00000000111110000000,
    0b00000000111100000000,
    0b00000000111000000000,
    0b00000000110000000000,
    0b00000000100000000000
};

// Chrome Outline Cloud (24x9 -> 48x18 at 2x)
static const uint32_t SPR_CLOUD[9] = {
    0b000000000111110000000000,
    0b000000001000001000000000,
    0b000001110000000110000000,
    0b000010000000000001110000,
    0b001100000000000000001000,
    0b010000000000000000000110,
    0b100000000000000000000001,
    0b011111111111111111111110,
    0b000000000000000000000000
};

// ============================================================================
// GAME 2: GALAGA - PIXEL ART SPRITES
// ============================================================================

// Galaga Player Fighter Ship (15x14 -> 30x28 at 2x)
static const uint32_t SPR_GALAGA_SHIP[14] = {
    0b000000010000000,
    0b000000111000000,
    0b000000111000000,
    0b000001101100000,
    0b000101111101000,
    0b000101101101000,
    0b000111111111000,
    0b100111111111001,
    0b101110111011101,
    0b111110111011111,
    0b111111111111111,
    0b111011111110111,
    0b100011010110001,
    0b000010010010000
};

// Boss Galaga Frame 1 (15x13 -> 30x26 at 2x)
static const uint32_t SPR_BOSS_1[13] = {
    0b000100000001000,
    0b000010111010000,
    0b000111111111000,
    0b001110111011100,
    0b011111111111110,
    0b111011111110111,
    0b111111010111111,
    0b110111111111011,
    0b100110111011001,
    0b000011000110000,
    0b000110000011000,
    0b001100000001100,
    0b000000000000000
};

// Boss Galaga Frame 2
static const uint32_t SPR_BOSS_2[13] = {
    0b001000000000100,
    0b000100111001000,
    0b000111111111000,
    0b001110111011100,
    0b011111111111110,
    0b111011111110111,
    0b111111010111111,
    0b010111111111010,
    0b001110111011100,
    0b001011000110100,
    0b010001000100010,
    0b000000000000000,
    0b000000000000000
};

// Butterfly Alien Frame 1 (13x10 -> 26x20 at 2x)
static const uint32_t SPR_BUTTERFLY_1[10] = {
    0b0010000000100,
    0b0001011101000,
    0b1101111111011,
    0b1111011101111,
    0b1111111111111,
    0b0111111111110,
    0b0011101011100,
    0b0110001000110,
    0b1100000000011,
    0b0000000000000
};

// Butterfly Alien Frame 2
static const uint32_t SPR_BUTTERFLY_2[10] = {
    0b0001000001000,
    0b0001011101000,
    0b0111111111110,
    0b1111011101111,
    0b1111111111111,
    0b0011111111100,
    0b0001101011000,
    0b0011001001100,
    0b0010000000100,
    0b0000000000000
};

// Bee Alien Frame 1 (13x10 -> 26x20 at 2x)
static const uint32_t SPR_BEE_1[10] = {
    0b0000100010000,
    0b0000011100000,
    0b0011111111100,
    0b0111011101110,
    0b1111111111111,
    0b1101111111011,
    0b1000111110001,
    0b0001100011000,
    0b0010000000100,
    0b0000000000000
};

// Bee Alien Frame 2
static const uint32_t SPR_BEE_2[10] = {
    0b0001000001000,
    0b0000111110000,
    0b0011111111100,
    0b0111011101110,
    0b1111111111111,
    0b0101111111010,
    0b0010111110100,
    0b0001000001000,
    0b0000100010000,
    0b0000000000000
};

// Pixel Starburst Explosion (13x13 -> 26x26 at 2x)
static const uint32_t SPR_EXPLODE_1[13] = {
    0b0000000000000,
    0b0000000000000,
    0b0000001000000,
    0b0001001001000,
    0b0000111110000,
    0b0000110110000,
    0b0011100011100,
    0b0000110110000,
    0b0000111110000,
    0b0001001001000,
    0b0000001000000,
    0b0000000000000,
    0b0000000000000
};

static const uint32_t SPR_EXPLODE_2[13] = {
    0b0000001000000,
    0b0100001000010,
    0b0010000000100,
    0b0001010101000,
    0b0000000000000,
    0b0001000001000,
    0b1100000000011,
    0b0001000001000,
    0b0000000000000,
    0b0001010101000,
    0b0010000000100,
    0b0100001000010,
    0b0000001000000
};

// ============================================================================
// GAME 3: PAC-MAN - PIXEL ART SPRITES (14x14 native crisp 1:1)
// ============================================================================

// Pac-Man Closed Circle (14x14)
static const uint32_t SPR_PAC_CLOSED[14] = {
    0b00001111110000,
    0b00111111111100,
    0b01111111111110,
    0b01111111111110,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b01111111111110,
    0b01111111111110,
    0b00111111111100,
    0b00001111110000
};

// Pac-Man Right Open (14x14)
static const uint32_t SPR_PAC_RIGHT[14] = {
    0b00001111110000,
    0b00111111111100,
    0b01111111111100,
    0b01111111110000,
    0b11111111000000,
    0b11111100000000,
    0b11111000000000,
    0b11111000000000,
    0b11111100000000,
    0b11111111000000,
    0b01111111110000,
    0b01111111111100,
    0b00111111111100,
    0b00001111110000
};

// Pac-Man Left Open (14x14)
static const uint32_t SPR_PAC_LEFT[14] = {
    0b00001111110000,
    0b00111111111100,
    0b00111111111110,
    0b00001111111110,
    0b00000011111111,
    0b00000000111111,
    0b00000000011111,
    0b00000000011111,
    0b00000000111111,
    0b00000011111111,
    0b00001111111110,
    0b00111111111110,
    0b00111111111100,
    0b00001111110000
};

// Pac-Man Up Open (14x14)
static const uint32_t SPR_PAC_UP[14] = {
    0b00001000010000,
    0b00111000011100,
    0b01111100111110,
    0b01111100111110,
    0b11111100111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b01111111111110,
    0b01111111111110,
    0b00111111111100,
    0b00001111110000
};

// Pac-Man Down Open (14x14)
static const uint32_t SPR_PAC_DOWN[14] = {
    0b00001111110000,
    0b00111111111100,
    0b01111111111110,
    0b01111111111110,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111100111111,
    0b01111100111110,
    0b01111100111110,
    0b00111000011100,
    0b00001000010000
};

// Classic Ghost Frame 1 (14x14) - white eyes with black pupils
static const uint32_t SPR_GHOST_1[14] = {
    0b00001111110000,
    0b00111111111100,
    0b01111111111110,
    0b01100111100110,
    0b11000011000011,
    0b11011011011011,
    0b11011011011011,
    0b11100111100111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11011100111011,
    0b10001100110001
};

// Classic Ghost Frame 2 (wavy skirt alternate)
static const uint32_t SPR_GHOST_2[14] = {
    0b00001111110000,
    0b00111111111100,
    0b01111111111110,
    0b01100111100110,
    0b11000011000011,
    0b11011011011011,
    0b11011011011011,
    0b11100111100111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b11111111111111,
    0b01110111101110,
    0b00110011001100
};

// Frightened Ghost (hollow outline + scared eyes + wiggly mouth)
static const uint32_t SPR_GHOST_SCARED[14] = {
    0b00001111110000,
    0b00110000001100,
    0b01000000000010,
    0b01000000000010,
    0b10001100110001,
    0b10001100110001,
    0b10000000000001,
    0b10000000000001,
    0b10010100101001,
    0b10101011010101,
    0b10000000000001,
    0b10000000000001,
    0b10110011001101,
    0b01001100110010
};

// Symmetric, Zero-Dead-End 24x10 Classic Pac-Man Maze Template
static const char* const PAC_MAZE_TEMPLATE[10] = {
    "########################",
    "#O.....#........#.....O#",
    "#.####.#.######.#.####.#",
    "#......................#",
    "####.#.####  ####.#.####",
    ".....#.#        #.#.....",
    "####.#.##########.#.####",
    "#......................#",
    "#O.....##.####.##.....O#",
    "########################"
};

// Direction deltas: 0:Right, 1:Left, 2:Up, 3:Down
static const int8_t DIR_DX[4] = { 1, -1, 0, 0 };
static const int8_t DIR_DY[4] = { 0, 0, -1, 1 };
static const int8_t DIR_OPP[4] = { 1, 0, 3, 2 };

// ============================================================================
// CONSTRUCTOR & LIFECYCLE
// ============================================================================

GameSimulation::GameSimulation() {
    currentGame = GAME_DINO;
    lastTrackIdx = -1;
    tickCount = 0;
    score = 0;
    highScore[GAME_DINO]   = 2450;
    highScore[GAME_GALAGA] = 4800;
    highScore[GAME_PACMAN] = 3200;

    dinoY = 0;
    dinoVelY = 0;
    dinoJumping = false;
    dinoDucking = false;
    dinoDuckTimer = 0;
    groundOffset = 0;

    shipX = 180;
    shipTargetX = 180;
    fireCooldown = 0;
    galagaStage = 1;
    formOffsetX = 0;
    formDir = 1;
    diveCooldown = 30;

    pacX = 0;
    pacY = 0;
    pacDir = 0;
    pacPowerTimer = 0;
    pacLevel = 1;
    pacDotsLeft = 0;
    customBoxY = 102;
    customBoxH = 192;

    vuNeedleL = vuVelL = vuPeakL = 0.0f;
    vuNeedleR = vuVelR = vuPeakR = 0.0f;
    for (int i = 0; i < 16; i++) {
        specVal[i] = 0.0f;
        specPeak[i] = 0.0f;
        specPeakVel[i] = 0.0f;
    }
    memset(scopeLast, 0, sizeof(scopeLast));
}

void GameSimulation::setViewport(int16_t y, int16_t h) {
    customBoxY = y;
    customBoxH = h;
}

void GameSimulation::getGameBox(int16_t &boxX, int16_t &boxY, int16_t &boxW, int16_t &boxH) const {
#if BROKEN_SCREEN_MODE == 1
    boxX = 152;
    boxW = 144;
    boxY = 140;
    boxH = 240;
#else
    boxX = 4;
    boxW = 392;
    boxY = customBoxY;
    boxH = customBoxH;
#endif
}

void GameSimulation::begin() {
    tickCount = 0;
    lastTrackIdx = -1;
    lastGameSetting = 255;
    cycleCursor = 0;
    currentGame = GAME_DINO;
    resetCurrentGame();
}

void GameSimulation::syncTrack(int16_t trackIndex, uint8_t gameSetting) {
    if (trackIndex < 0) trackIndex = 0;

    bool trackChanged = (trackIndex != lastTrackIdx);
    bool settingChanged = (gameSetting != lastGameSetting);
    if (!trackChanged && !settingChanged) return;

    if (settingChanged) {
        cycleCursor = 0;
    } else if (trackChanged && lastTrackIdx >= 0) {
        // Always step cleanly by +1 on every track change (never repeats!)
        cycleCursor++;
    }

    lastTrackIdx = trackIndex;
    lastGameSetting = gameSetting;

    GameMode targetMode = currentGame;
    if (gameSetting == GAME_SET_AUTO) {
        targetMode = static_cast<GameMode>(cycleCursor % GAME_MODE_COUNT);
    } else if (gameSetting == GAME_SET_GAMES_CYCLE) {
        targetMode = static_cast<GameMode>(cycleCursor % 3);
    } else if (gameSetting == GAME_SET_AUDIO_CYCLE) {
        targetMode = static_cast<GameMode>(GAME_VU_METER + (cycleCursor % 3));
    } else if (gameSetting == GAME_SET_SCENES_CYCLE) {
        targetMode = static_cast<GameMode>(GAME_SCENE_FIRST + (cycleCursor % SCENE_COUNT));
    } else if (gameSetting >= GAME_SET_DINO && gameSetting < GAME_SET_COUNT) {
        targetMode = static_cast<GameMode>(gameSetting - GAME_SET_DINO);
    } else {
        targetMode = static_cast<GameMode>(cycleCursor % GAME_MODE_COUNT);
    }

    bool modeChanged = (targetMode != currentGame);
    currentGame = targetMode;
    if (modeChanged || settingChanged) {
        resetCurrentGame();
    }
}

void GameSimulation::resetAudioVisuals() {
    vuNeedleL = vuVelL = vuPeakL = 0.0f;
    vuNeedleR = vuVelR = vuPeakR = 0.0f;
    for (int i = 0; i < 16; i++) {
        specVal[i] = 0.0f;
        specPeak[i] = 0.0f;
        specPeakVel[i] = 0.0f;
    }
    memset(scopeLast, 0, sizeof(scopeLast));
}

void GameSimulation::resetCurrentGame() {
    score = 0;
    if (currentGame >= GAME_SCENE_FIRST) {
        scenes1BitReset(static_cast<PixelSceneId>(currentGame - GAME_SCENE_FIRST));
        return;
    }
    switch (currentGame) {
        case GAME_DINO:
            resetDino();
            break;
        case GAME_GALAGA:
            resetGalaga(false);
            break;
        case GAME_PACMAN:
            resetPacman(false);
            break;
        case GAME_VU_METER:
        case GAME_SPECTRUM:
        case GAME_OSCILLOSCOPE:
            resetAudioVisuals();
            break;
        default:
            resetDino();
            break;
    }
}

// ============================================================================
// GAME 1: CHROME DINO RUN - LOGIC & RENDER
// ============================================================================

void GameSimulation::resetDino() {
    int16_t boxX, boxY, boxW, boxH;
    getGameBox(boxX, boxY, boxW, boxH);

    dinoY = 0.0f; // Height above ground (0 = on ground, >0 = in air)
    dinoVelY = 0.0f;
    dinoJumping = false;
    dinoDucking = false;
    dinoDuckTimer = 0;
    groundOffset = 0;

    for (int i = 0; i < 3; i++) {
        obstacles[i].x = boxX + boxW + i * 165 + (rand() % 45);
        obstacles[i].type = i % 3;
        obstacles[i].active = true;
    }

    clouds[0].x = boxX + 70;  clouds[0].y = boxY + 28;
    clouds[1].x = boxX + 200; clouds[1].y = boxY + 46;
    clouds[2].x = boxX + 320; clouds[2].y = boxY + 24;
}

void GameSimulation::updateDino() {
    int16_t boxX, boxY, boxW, boxH;
    getGameBox(boxX, boxY, boxW, boxH);

    const int16_t heroX = boxX + 32;
    const int16_t scrollSpeed = 6;

    groundOffset = (groundOffset + scrollSpeed) % 400;
    if (tickCount % 2 == 0) {
        score += 1;
        if (score > highScore[GAME_DINO]) highScore[GAME_DINO] = score;
    }

    // Parallax clouds (slow drift)
    if (tickCount % 2 == 0) {
        for (int i = 0; i < 3; i++) {
            clouds[i].x -= 1;
            if (clouds[i].x < boxX - 52) {
                clouds[i].x = boxX + boxW + 10 + (rand() % 40);
                clouds[i].y = boxY + 22 + (rand() % 34);
            }
        }
    }

    // Move obstacles & find rightmost obstacle for fair spacing
    int16_t maxRightX = boxX + boxW;
    for (int i = 0; i < 3; i++) {
        if (obstacles[i].x > maxRightX) maxRightX = obstacles[i].x;
    }

    bool needDuck = false;
    bool needJump = false;

    for (int i = 0; i < 3; i++) {
        int16_t spd = (obstacles[i].type >= 3) ? (scrollSpeed + 1) : scrollSpeed;
        obstacles[i].x -= spd;

        if (obstacles[i].x < boxX - 60) {
            obstacles[i].x = maxRightX + 145 + (rand() % 95);
            maxRightX = obstacles[i].x;
            // Introduce pterodactyls after a short warm-up
            if (score > 40 && (rand() % 100) < 35) {
                obstacles[i].type = (rand() % 2 == 0) ? 3 : 4; // 3: low ptero, 4: mid ptero
            } else {
                obstacles[i].type = rand() % 3; // 0: small, 1: tall, 2: double cactus
            }
        }

        // Smart Auto-Pilot AI
        int16_t dist = obstacles[i].x - heroX;
        if (obstacles[i].type == 4) {
            // Mid-altitude pterodactyl -> DUCK cleanly under it!
            if (dist > -36 && dist < 82) {
                needDuck = true;
            }
        } else {
            // Ground cactus or low pterodactyl -> JUMP cleanly over it!
            if (dist > 14 && dist < 68) {
                needJump = true;
            }
        }
    }

    if (needDuck && !dinoJumping) {
        dinoDucking = true;
        dinoDuckTimer = 4;
    } else if (dinoDuckTimer > 0) {
        dinoDuckTimer--;
        if (dinoDuckTimer == 0) dinoDucking = false;
    } else {
        dinoDucking = false;
    }

    if (needJump && !dinoJumping && !dinoDucking) {
        dinoJumping = true;
        dinoVelY = 12.6f; // Crisp upward impulse
    }

    if (dinoJumping) {
        dinoY += dinoVelY;
        dinoVelY -= 1.25f; // Gravity
        if (dinoY <= 0.0f) {
            dinoY = 0.0f;
            dinoVelY = 0.0f;
            dinoJumping = false;
        }
    }
}

void GameSimulation::renderDino(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t clipX0 = boxX + 2;
    const int16_t clipY0 = boxY + 17;
    const int16_t clipX1 = boxX + boxW - 2;
    const int16_t clipY1 = boxY + boxH - 2;

    const int16_t groundY = clipY1 - 22;
    const int16_t heroX = clipX0 + 28;

    // 1. Parallax Clouds
    for (int i = 0; i < 3; i++) {
        drawSprite(clouds[i].x, clouds[i].y, SPR_CLOUD, 24, 9, 2, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
    }

    // 2. Chrome-Style Desert Horizon Line with Bumps & Pebbles
    Screen.drawLine(clipX0, groundY, clipX1, groundY, COLOR_FG);
    for (int16_t gx = -groundOffset; gx < boxW + 400; gx += 48) {
        int16_t x = clipX0 + gx;
        // Small horizon bump
        if (x >= clipX0 + 4 && x <= clipX1 - 12) {
            Screen.drawLine(x, groundY, x + 8, groundY, COLOR_BG);
            Screen.drawLine(x + 1, groundY - 2, x + 6, groundY - 2, COLOR_FG);
            Screen.drawPixel(x, groundY - 1, COLOR_FG);
            Screen.drawPixel(x + 7, groundY - 1, COLOR_FG);
        }
        // Ground dashes & pebbles below horizon
        int16_t px1 = x + 16;
        if (px1 >= clipX0 && px1 + 5 <= clipX1) {
            Screen.drawLine(px1, groundY + 4, px1 + 5, groundY + 4, COLOR_FG);
        }
        int16_t px2 = x + 32;
        if (px2 >= clipX0 && px2 + 2 <= clipX1) {
            Screen.drawLine(px2, groundY + 8, px2 + 2, groundY + 8, COLOR_FG);
        }
        int16_t px3 = x + 6;
        if (px3 >= clipX0 && px3 <= clipX1) {
            Screen.drawPixel(px3, groundY + 11, COLOR_FG);
            Screen.drawPixel(px3 + 1, groundY + 11, COLOR_FG);
        }
    }

    // 3. Obstacles (Cacti & Pterodactyls)
    bool wingUp = ((tickCount / 4) % 2) == 0;
    for (int i = 0; i < 3; i++) {
        int16_t ox = obstacles[i].x;
        switch (obstacles[i].type) {
            case 0: // Small cactus (20x36)
                drawSprite(ox, groundY - 35, SPR_CACTUS_SMALL, 10, 18, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                break;
            case 1: // Tall cactus (24x44)
                drawSprite(ox, groundY - 43, SPR_CACTUS_TALL, 12, 22, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                break;
            case 2: // Double cactus cluster
                drawSprite(ox, groundY - 35, SPR_CACTUS_SMALL, 10, 18, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                drawSprite(ox + 18, groundY - 43, SPR_CACTUS_TALL, 12, 22, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                break;
            case 3: // Low-flying Pterodactyl
                drawSprite(ox, groundY - 36, wingUp ? SPR_PTERO1 : SPR_PTERO2, 20, 15, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                break;
            case 4: // Mid-altitude Pterodactyl (Dino ducks under!)
                drawSprite(ox, groundY - 62, wingUp ? SPR_PTERO1 : SPR_PTERO2, 20, 15, 2, COLOR_FG,
                           clipX0, clipY0, clipX1, clipY1);
                break;
        }
    }

    // 4. Chrome T-Rex Hero
    bool runLeg1 = ((tickCount / 3) % 2) == 0;
    if (dinoDucking && !dinoJumping) {
        drawSprite(heroX, groundY - 27, runLeg1 ? SPR_DINO_DUCK1 : SPR_DINO_DUCK2, 26, 14, 2, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
    } else {
        const uint32_t* spr = dinoJumping ? SPR_DINO_IDLE : (runLeg1 ? SPR_DINO_RUN1 : SPR_DINO_RUN2);
        int16_t drawY = groundY - 43 - (int16_t)dinoY;
        drawSprite(heroX, drawY, spr, 20, 22, 2, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
    }
}

// ============================================================================
// GAME 2: GALAGA - LOGIC & RENDER
// ============================================================================

void GameSimulation::resetGalaga(bool nextStage) {
    int16_t boxX, boxY, boxW, boxH;
    getGameBox(boxX, boxY, boxW, boxH);

    if (!nextStage) {
        galagaStage = 1;
        shipX = boxX + boxW / 2.0f;
        shipTargetX = shipX;
    } else {
        galagaStage++;
    }

    fireCooldown = 0;
    formOffsetX = 0;
    formDir = 1;
    diveCooldown = 25;

    for (uint8_t r = 0; r < GALAGA_ROWS; r++) {
        for (uint8_t c = 0; c < GALAGA_COLS; c++) {
            uint8_t idx = r * GALAGA_COLS + c;
            aliens[idx].alive = true;
            aliens[idx].diving = false;
            aliens[idx].type = r; // 0: Boss, 1: Butterfly, 2: Bee
            aliens[idx].row = r;
            aliens[idx].col = c;
            aliens[idx].divePhase = 0.0f;
            aliens[idx].diveStartX = 0.0f;
            aliens[idx].x = 0;
            aliens[idx].y = 0;
        }
    }

    for (uint8_t i = 0; i < GALAGA_MAX_BULLETS; i++) playerBullets[i].active = false;
    for (uint8_t i = 0; i < GALAGA_MAX_EBULLETS; i++) enemyBullets[i].active = false;
    for (uint8_t i = 0; i < GALAGA_MAX_EXPLOSIONS; i++) explosions[i].active = false;

    for (uint8_t i = 0; i < GALAGA_NUM_STARS; i++) {
        stars[i].x = boxX + 6 + (rand() % (boxW - 12));
        stars[i].y = boxY + 20 + (rand() % (boxH - 26));
        stars[i].speed = (i % 3 == 0) ? 2 : 1;
    }
}

void GameSimulation::updateGalaga() {
    int16_t boxX, boxY, boxW, boxH;
    getGameBox(boxX, boxY, boxW, boxH);

    const int16_t clipX0 = boxX + 2;
    const int16_t clipY0 = boxY + 17;
    const int16_t clipX1 = boxX + boxW - 2;
    const int16_t clipY1 = boxY + boxH - 2;
    const int16_t shipY = clipY1 - 30;

    // 1. Scroll Starfield
    for (uint8_t i = 0; i < GALAGA_NUM_STARS; i++) {
        stars[i].y += stars[i].speed;
        if (stars[i].y >= clipY1) {
            stars[i].y = clipY0 + 1;
            stars[i].x = clipX0 + 4 + (rand() % (boxW - 12));
        }
    }

    // 2. Sway Formation Left-Right
    int16_t maxSway = (boxW > 200) ? 44 : 12;
    if (tickCount % 2 == 0) {
        formOffsetX += formDir * 2;
        if (formOffsetX > maxSway) { formOffsetX = maxSway; formDir = -1; }
        if (formOffsetX < -maxSway) { formOffsetX = -maxSway; formDir = 1; }
    }

    int16_t colSpacing = (boxW > 200) ? 44 : 20;
    int16_t formLeft = clipX0 + (boxW - 4 - (GALAGA_COLS - 1) * colSpacing) / 2 + formOffsetX;

    // 3. Update Aliens & Trigger Dives
    uint8_t aliveCount = 0;
    uint8_t divingCount = 0;
    for (uint8_t i = 0; i < GALAGA_MAX_ALIENS; i++) {
        if (!aliens[i].alive) continue;
        aliveCount++;
        if (aliens[i].diving) {
            divingCount++;
            aliens[i].divePhase += 0.14f;
            aliens[i].y += 3.6f;
            aliens[i].x = aliens[i].diveStartX + sinf(aliens[i].divePhase) * 46.0f;

            // Fire enemy plasma bolt mid-dive
            if (aliens[i].y > clipY0 + 60 && aliens[i].y < clipY0 + 95 && (rand() % 18 == 0)) {
                for (uint8_t b = 0; b < GALAGA_MAX_EBULLETS; b++) {
                    if (!enemyBullets[b].active) {
                        enemyBullets[b].active = true;
                        enemyBullets[b].x = (int16_t)aliens[i].x;
                        enemyBullets[b].y = (int16_t)aliens[i].y + 10;
                        break;
                    }
                }
            }

            // Loop back to formation if passed bottom
            if (aliens[i].y > clipY1 + 12) {
                aliens[i].diving = false;
            }
        } else {
            aliens[i].x = formLeft + aliens[i].col * colSpacing;
            aliens[i].y = clipY0 + 16 + aliens[i].row * 26;
        }
    }

    if (aliveCount == 0) {
        resetGalaga(true);
        return;
    }

    // Launch a new diver periodically
    if (diveCooldown > 0) {
        diveCooldown--;
    } else if (divingCount < 2) {
        uint8_t startIdx = rand() % GALAGA_MAX_ALIENS;
        for (uint8_t k = 0; k < GALAGA_MAX_ALIENS; k++) {
            uint8_t idx = (startIdx + k) % GALAGA_MAX_ALIENS;
            if (aliens[idx].alive && !aliens[idx].diving) {
                aliens[idx].diving = true;
                aliens[idx].divePhase = 0.0f;
                aliens[idx].diveStartX = aliens[idx].x;
                diveCooldown = 28 + (rand() % 20);
                break;
            }
        }
    }

    // 4. Smart Fighter AI: dodge enemy bullets, else track lowest/diving alien
    bool dodging = false;
    for (uint8_t b = 0; b < GALAGA_MAX_EBULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        if (enemyBullets[b].y > shipY - 55 && enemyBullets[b].y < shipY + 12) {
            if (abs(enemyBullets[b].x - (int16_t)shipX) < 22) {
                shipTargetX = (enemyBullets[b].x > shipX) ? (shipX - 38) : (shipX + 38);
                dodging = true;
                break;
            }
        }
    }

    if (!dodging) {
        int8_t bestIdx = -1;
        float bestScore = -10000.0f;
        for (uint8_t i = 0; i < GALAGA_MAX_ALIENS; i++) {
            if (!aliens[i].alive) continue;
            float s = aliens[i].y * 2.0f + (aliens[i].diving ? 140.0f : 0.0f) - fabsf(aliens[i].x - shipX) * 0.4f;
            if (s > bestScore) {
                bestScore = s;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0) {
            shipTargetX = aliens[bestIdx].x;
        }
    }

    // Clamp ship target inside bounds
    if (shipTargetX < clipX0 + 20) shipTargetX = clipX0 + 20;
    if (shipTargetX > clipX1 - 20) shipTargetX = clipX1 - 20;

    // Smooth fighter movement
    float dx = shipTargetX - shipX;
    if (dx > 5.0f) shipX += 5.0f;
    else if (dx < -5.0f) shipX -= 5.0f;
    else shipX = shipTargetX;

    // Auto-fire laser when aligned with an alien
    if (fireCooldown > 0) fireCooldown--;
    if (fireCooldown == 0 && fabsf(shipTargetX - shipX) < 16.0f && !dodging) {
        for (uint8_t b = 0; b < GALAGA_MAX_BULLETS; b++) {
            if (!playerBullets[b].active) {
                playerBullets[b].active = true;
                playerBullets[b].x = (int16_t)shipX;
                playerBullets[b].y = shipY - 2;
                fireCooldown = 7;
                break;
            }
        }
    }

    // 5. Move Player Bullets & Check Collisions
    for (uint8_t b = 0; b < GALAGA_MAX_BULLETS; b++) {
        if (!playerBullets[b].active) continue;
        playerBullets[b].y -= 9;
        if (playerBullets[b].y < clipY0) {
            playerBullets[b].active = false;
            continue;
        }

        for (uint8_t i = 0; i < GALAGA_MAX_ALIENS; i++) {
            if (!aliens[i].alive) continue;
            if (abs(playerBullets[b].x - (int16_t)aliens[i].x) < 15 &&
                abs(playerBullets[b].y - (int16_t)aliens[i].y) < 13) {
                aliens[i].alive = false;
                playerBullets[b].active = false;

                uint32_t pts = (aliens[i].type == 0) ? 200 : (aliens[i].type == 1 ? 150 : 100);
                if (aliens[i].diving) pts *= 2;
                score += pts;
                if (score > highScore[GAME_GALAGA]) highScore[GAME_GALAGA] = score;

                for (uint8_t e = 0; e < GALAGA_MAX_EXPLOSIONS; e++) {
                    if (!explosions[e].active) {
                        explosions[e].active = true;
                        explosions[e].x = (int16_t)aliens[i].x;
                        explosions[e].y = (int16_t)aliens[i].y;
                        explosions[e].frame = 0;
                        break;
                    }
                }
                break;
            }
        }
    }

    // 6. Move Enemy Bullets
    for (uint8_t b = 0; b < GALAGA_MAX_EBULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        enemyBullets[b].y += 5;
        if (enemyBullets[b].y > clipY1) {
            enemyBullets[b].active = false;
        }
    }

    // 7. Advance Explosions
    for (uint8_t e = 0; e < GALAGA_MAX_EXPLOSIONS; e++) {
        if (!explosions[e].active) continue;
        explosions[e].frame++;
        if (explosions[e].frame >= 6) {
            explosions[e].active = false;
        }
    }
}

void GameSimulation::renderGalaga(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t clipX0 = boxX + 2;
    const int16_t clipY0 = boxY + 17;
    const int16_t clipX1 = boxX + boxW - 2;
    const int16_t clipY1 = boxY + boxH - 2;
    const int16_t shipY = clipY1 - 30;

    // 1. Twinkling Starfield
    for (uint8_t i = 0; i < GALAGA_NUM_STARS; i++) {
        if (((tickCount + i * 3) % 10) != 0) {
            Screen.drawPixel(stars[i].x, stars[i].y, COLOR_FG);
            if (stars[i].speed == 2) {
                Screen.drawPixel(stars[i].x, stars[i].y + 1, COLOR_FG);
            }
        }
    }

    // 2. Aliens
    bool flap = ((tickCount / 6) % 2) == 0;
    uint8_t scale = (boxW > 200) ? 2 : 1;
    for (uint8_t i = 0; i < GALAGA_MAX_ALIENS; i++) {
        if (!aliens[i].alive) continue;
        int16_t ax = (int16_t)aliens[i].x;
        int16_t ay = (int16_t)aliens[i].y;
        if (aliens[i].type == 0) {
            drawSprite(ax - (15 * scale) / 2, ay - (13 * scale) / 2,
                       flap ? SPR_BOSS_1 : SPR_BOSS_2, 15, 13, scale, COLOR_FG,
                       clipX0, clipY0, clipX1, clipY1);
        } else if (aliens[i].type == 1) {
            drawSprite(ax - (13 * scale) / 2, ay - (10 * scale) / 2,
                       flap ? SPR_BUTTERFLY_1 : SPR_BUTTERFLY_2, 13, 10, scale, COLOR_FG,
                       clipX0, clipY0, clipX1, clipY1);
        } else {
            drawSprite(ax - (13 * scale) / 2, ay - (10 * scale) / 2,
                       flap ? SPR_BEE_1 : SPR_BEE_2, 13, 10, scale, COLOR_FG,
                       clipX0, clipY0, clipX1, clipY1);
        }
    }

    // 3. Player Laser Bolts
    for (uint8_t b = 0; b < GALAGA_MAX_BULLETS; b++) {
        if (!playerBullets[b].active) continue;
        Screen.fillRect(playerBullets[b].x - 1, playerBullets[b].y, 2, 8, COLOR_FG);
    }

    // 4. Enemy Plasma Bolts
    for (uint8_t b = 0; b < GALAGA_MAX_EBULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        int16_t bx = enemyBullets[b].x;
        int16_t by = enemyBullets[b].y;
        Screen.drawRect(bx - 2, by - 2, 4, 5, COLOR_FG);
        Screen.drawPixel(bx, by, COLOR_FG);
    }

    // 5. Pixel Starburst Explosions
    for (uint8_t e = 0; e < GALAGA_MAX_EXPLOSIONS; e++) {
        if (!explosions[e].active) continue;
        const uint32_t* espr = (explosions[e].frame < 3) ? SPR_EXPLODE_1 : SPR_EXPLODE_2;
        drawSprite(explosions[e].x - (13 * scale) / 2, explosions[e].y - (13 * scale) / 2,
                   espr, 13, 13, scale, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
    }

    // 6. Player Galaga Fighter Ship
    drawSprite((int16_t)shipX - (15 * scale) / 2, shipY, SPR_GALAGA_SHIP, 15, 14, scale, COLOR_FG,
               clipX0, clipY0, clipX1, clipY1);

    // 7. Stage & Mini Lives Icons in Bottom-Left
    if (boxW > 200) {
        drawSprite(clipX0 + 4, clipY1 - 15, SPR_GALAGA_SHIP, 15, 14, 1, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
        drawSprite(clipX0 + 21, clipY1 - 15, SPR_GALAGA_SHIP, 15, 14, 1, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
        char stg[12];
        snprintf(stg, sizeof(stg), "STG %02u", galagaStage);
        Screen.drawString(clipX1 - 42, clipY1 - 12, stg, COLOR_FG, 1);
    }
}

// ============================================================================
// GAME 3: PAC-MAN - LOGIC & RENDER
// ============================================================================

void GameSimulation::resetPacman(bool nextLevel) {
    if (!nextLevel) {
        pacLevel = 1;
    } else {
        pacLevel++;
    }

    pacDotsLeft = 0;
    for (uint8_t r = 0; r < PAC_ROWS; r++) {
        for (uint8_t c = 0; c < PAC_COLS; c++) {
            char ch = PAC_MAZE_TEMPLATE[r][c];
            if (ch == '#') {
                pacMaze[r][c] = 1;
            } else if (ch == '.') {
                pacMaze[r][c] = 2;
                pacDotsLeft++;
            } else if (ch == 'O') {
                pacMaze[r][c] = 3;
                pacDotsLeft++;
            } else {
                pacMaze[r][c] = 0;
            }
        }
    }

    const int16_t cell = 16;
    // Start Pac-Man at bottom-center corridor (row 7, col 12)
    pacX = 12 * cell;
    pacY = 7 * cell;
    pacDir = 0;
    pacPowerTimer = 0;

    // Start 3 ghosts in/above the ghost house
    const uint8_t ghostStartCol[PAC_GHOSTS] = { 11, 12, 9 };
    const uint8_t ghostStartRow[PAC_GHOSTS] = { 3, 5, 5 };
    const int8_t  ghostStartDir[PAC_GHOSTS] = { 1, 2, 0 };
    for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
        ghosts[g].x = ghostStartCol[g] * cell;
        ghosts[g].y = ghostStartRow[g] * cell;
        ghosts[g].dir = ghostStartDir[g];
        ghosts[g].frightened = false;
        ghosts[g].eaten = false;
        ghosts[g].respawnTimer = 0;
    }
}

void GameSimulation::updatePacman() {
    const int16_t cell = 16;
    const int16_t pacSpeed = 2;
    const int16_t ghostSpeed = 2;

    if (pacPowerTimer > 0) {
        pacPowerTimer--;
        if (pacPowerTimer == 0) {
            for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
                ghosts[g].frightened = false;
            }
        }
    }

    // Helper lambda to check if a grid cell is walkable
    auto isWalkable = [&](int16_t c, int16_t r) -> bool {
        if (r < 0 || r >= PAC_ROWS) return false;
        if (c < 0 || c >= PAC_COLS) return (r == 5); // Wrap-around tunnel on row 5
        return pacMaze[r][c] != 1;
    };

    // 1. Pac-Man AI at tile centers
    if ((pacX % cell == 0) && (pacY % cell == 0)) {
        int16_t pc = pacX / cell;
        int16_t pr = pacY / cell;

        // Eat dot / power pellet
        if (pc >= 0 && pc < PAC_COLS && pr >= 0 && pr < PAC_ROWS) {
            if (pacMaze[pr][pc] == 2) {
                pacMaze[pr][pc] = 0;
                if (pacDotsLeft > 0) pacDotsLeft--;
                score += 10;
            } else if (pacMaze[pr][pc] == 3) {
                pacMaze[pr][pc] = 0;
                if (pacDotsLeft > 0) pacDotsLeft--;
                score += 50;
                pacPowerTimer = 110; // ~4.4 seconds powered up!
                for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
                    if (!ghosts[g].eaten) ghosts[g].frightened = true;
                }
            }
            if (score > highScore[GAME_PACMAN]) highScore[GAME_PACMAN] = score;
        }

        if (pacDotsLeft == 0) {
            resetPacman(true);
            return;
        }

        // Choose best direction at intersection
        int8_t bestDir = pacDir;
        int32_t bestScore = -100000;

        for (int8_t d = 0; d < 4; d++) {
            int16_t nc = pc + DIR_DX[d];
            int16_t nr = pr + DIR_DY[d];
            if (!isWalkable(nc, nr)) continue;

            // Avoid entering the ghost house interior (row 5, cols 8..15)
            if (nr == 5 && nc >= 8 && nc <= 15) continue;

            int32_t s = 0;
            // Slight preference to keep moving forward (avoid jittering back & forth)
            if (d == DIR_OPP[pacDir]) s -= 35;

            int16_t wc = (nc + PAC_COLS) % PAC_COLS;
            if (pacMaze[nr][wc] == 2) s += 40;
            if (pacMaze[nr][wc] == 3) s += 75;

            // Check distance to nearest dot in this direction (2-step lookahead)
            int16_t nc2 = (wc + DIR_DX[d] + PAC_COLS) % PAC_COLS;
            int16_t nr2 = nr + DIR_DY[d];
            if (nr2 >= 0 && nr2 < PAC_ROWS && (pacMaze[nr2][nc2] == 2 || pacMaze[nr2][nc2] == 3)) {
                s += 18;
            }

            // Evaluate ghost proximity
            int16_t nextPx = nc * cell;
            int16_t nextPy = nr * cell;
            for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
                if (ghosts[g].eaten) continue;
                int32_t dist = abs(nextPx - ghosts[g].x) + abs(nextPy - ghosts[g].y);
                if (ghosts[g].frightened) {
                    // Chase frightened ghosts!
                    s += (260 - dist) / 2;
                } else {
                    // Evade dangerous ghosts!
                    if (dist < 48) s -= (180 - dist * 2);
                    else if (dist < 80) s -= 25;
                }
            }

            s += (rand() % 9); // Tie-breaker
            if (s > bestScore) {
                bestScore = s;
                bestDir = d;
            }
        }
        pacDir = bestDir;
    }

    // Move Pac-Man
    pacX += DIR_DX[pacDir] * pacSpeed;
    pacY += DIR_DY[pacDir] * pacSpeed;

    // Tunnel wrap-around
    if (pacX < 0) pacX = (PAC_COLS - 1) * cell;
    if (pacX > (PAC_COLS - 1) * cell) pacX = 0;

    // 2. Ghosts AI & Movement
    for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
        if (ghosts[g].eaten) {
            if (ghosts[g].respawnTimer > 0) {
                ghosts[g].respawnTimer--;
            } else {
                ghosts[g].eaten = false;
                ghosts[g].frightened = false;
                ghosts[g].x = 11 * cell;
                ghosts[g].y = 5 * cell;
                ghosts[g].dir = 2; // Exit ghost house upward
            }
            continue;
        }

        // Frightened ghosts move slightly slower (skip every 3rd tick)
        if (ghosts[g].frightened && (tickCount % 3 == 0)) continue;

        if ((ghosts[g].x % cell == 0) && (ghosts[g].y % cell == 0)) {
            int16_t gc = ghosts[g].x / cell;
            int16_t gr = ghosts[g].y / cell;

            int8_t bestDir = ghosts[g].dir;
            int32_t bestScore = -100000;

            for (int8_t d = 0; d < 4; d++) {
                int16_t nc = gc + DIR_DX[d];
                int16_t nr = gr + DIR_DY[d];
                if (!isWalkable(nc, nr)) continue;

                int32_t s = 0;
                if (d == DIR_OPP[ghosts[g].dir]) s -= 60;

                // Encourage ghosts inside house to exit upward through gate
                if (gr == 5 && gc >= 8 && gc <= 15) {
                    if (nr < gr) s += 80;
                    if (abs(nc - 11) < abs(gc - 11)) s += 40;
                }

                int32_t dist = abs(nc * cell - pacX) + abs(nr * cell - pacY);
                if (ghosts[g].frightened) {
                    s += dist; // Flee from Pac-Man
                } else {
                    // Ghost 0 chases directly, others mix patrol & chase
                    if (g == 0) s -= dist;
                    else s -= dist / 2;
                }

                s += (rand() % 35);
                if (s > bestScore) {
                    bestScore = s;
                    bestDir = d;
                }
            }
            ghosts[g].dir = bestDir;
        }

        ghosts[g].x += DIR_DX[ghosts[g].dir] * ghostSpeed;
        ghosts[g].y += DIR_DY[ghosts[g].dir] * ghostSpeed;

        if (ghosts[g].x < 0) ghosts[g].x = (PAC_COLS - 1) * cell;
        if (ghosts[g].x > (PAC_COLS - 1) * cell) ghosts[g].x = 0;

        // 3. Pac-Man <-> Ghost Collision
        if (abs(ghosts[g].x - pacX) < 10 && abs(ghosts[g].y - pacY) < 10) {
            if (ghosts[g].frightened) {
                ghosts[g].eaten = true;
                ghosts[g].frightened = false;
                ghosts[g].respawnTimer = 45;
                score += 200;
                if (score > highScore[GAME_PACMAN]) highScore[GAME_PACMAN] = score;
            } else {
                // Smoothly respawn Pac-Man at start corridor without halting the music visualizer
                pacX = 12 * cell;
                pacY = 7 * cell;
                pacDir = 0;
            }
        }
    }
}

void GameSimulation::renderPacman(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t clipX0 = boxX + 2;
    const int16_t clipY0 = boxY + 17;
    const int16_t clipX1 = boxX + boxW - 2;
    const int16_t clipY1 = boxY + boxH - 2;

    const int16_t cell = 16;
    const int16_t mazeW = PAC_COLS * cell; // 384
    const int16_t mazeH = PAC_ROWS * cell; // 160
    const int16_t ox = clipX0 + (clipX1 - clipX0 - mazeW) / 2;
    const int16_t oy = clipY0 + (clipY1 - clipY0 - mazeH) / 2;

    // 1. Render Retro Hollow Arcade Maze Walls + Pellets
    bool powerBlink = ((tickCount / 4) % 2) == 0;
    for (uint8_t r = 0; r < PAC_ROWS; r++) {
        for (uint8_t c = 0; c < PAC_COLS; c++) {
            int16_t x = ox + c * cell;
            int16_t y = oy + r * cell;
            uint8_t tile = pacMaze[r][c];

            if (tile == 1) {
                // Draw clean arcade wall outlines only on edges adjacent to open corridors!
                bool topOpen    = (r > 0 && pacMaze[r - 1][c] != 1);
                bool bottomOpen = (r < PAC_ROWS - 1 && pacMaze[r + 1][c] != 1);
                bool leftOpen   = (c > 0 && pacMaze[r][c - 1] != 1);
                bool rightOpen  = (c < PAC_COLS - 1 && pacMaze[r][c + 1] != 1);

                // Outer frame edges on border tiles
                if (r == 0) Screen.drawLine(x, y + 1, x + cell - 1, y + 1, COLOR_FG);
                if (r == PAC_ROWS - 1) Screen.drawLine(x, y + cell - 2, x + cell - 1, y + cell - 2, COLOR_FG);
                if (c == 0) Screen.drawLine(x + 1, y, x + 1, y + cell - 1, COLOR_FG);
                if (c == PAC_COLS - 1) Screen.drawLine(x + cell - 2, y, x + cell - 2, y + cell - 1, COLOR_FG);

                if (topOpen)    Screen.fillRect(x, y, cell, 2, COLOR_FG);
                if (bottomOpen) Screen.fillRect(x, y + cell - 2, cell, 2, COLOR_FG);
                if (leftOpen)   Screen.fillRect(x, y, 2, cell, COLOR_FG);
                if (rightOpen)  Screen.fillRect(x + cell - 2, y, 2, cell, COLOR_FG);

                // Subtle diagonal hatching inside inner wall blocks for crisp monochrome contrast
                if (!topOpen && !bottomOpen && !leftOpen && !rightOpen) {
                    Screen.drawPixel(x + 4, y + 4, COLOR_FG);
                    Screen.drawPixel(x + 12, y + 12, COLOR_FG);
                }
            } else if (tile == 2) {
                // Classic 2x2 pellet dot
                Screen.fillRect(x + 7, y + 7, 2, 2, COLOR_FG);
            } else if (tile == 3 && powerBlink) {
                // Blinking 6x6 Power Pellet
                Screen.fillRect(x + 5, y + 6, 6, 4, COLOR_FG);
                Screen.fillRect(x + 6, y + 5, 4, 6, COLOR_FG);
            }
        }
    }

    // Ghost House Door Bar (row 4, cols 11..12)
    Screen.drawLine(ox + 11 * cell, oy + 4 * cell + 8, ox + 13 * cell - 1, oy + 4 * cell + 8, COLOR_FG);

    // 2. Render Ghosts
    bool skirtAlt = ((tickCount / 4) % 2) == 0;
    for (uint8_t g = 0; g < PAC_GHOSTS; g++) {
        if (ghosts[g].eaten) continue;
        const uint32_t* gspr;
        if (ghosts[g].frightened) {
            // Flash between scared and normal when power-up is almost over
            if (pacPowerTimer < 25 && ((tickCount / 3) % 2 == 0)) {
                gspr = skirtAlt ? SPR_GHOST_1 : SPR_GHOST_2;
            } else {
                gspr = SPR_GHOST_SCARED;
            }
        } else {
            gspr = skirtAlt ? SPR_GHOST_1 : SPR_GHOST_2;
        }
        drawSprite(ox + ghosts[g].x + 1, oy + ghosts[g].y + 1, gspr, 14, 14, 1, COLOR_FG,
                   clipX0, clipY0, clipX1, clipY1);
    }

    // 3. Render Pac-Man (directional chomping animation)
    bool mouthOpen = ((tickCount / 3) % 2) == 0;
    const uint32_t* pspr = SPR_PAC_CLOSED;
    if (mouthOpen) {
        switch (pacDir) {
            case 0: pspr = SPR_PAC_RIGHT; break;
            case 1: pspr = SPR_PAC_LEFT;  break;
            case 2: pspr = SPR_PAC_UP;    break;
            case 3: pspr = SPR_PAC_DOWN;  break;
        }
    }
    drawSprite(ox + pacX + 1, oy + pacY + 1, pspr, 14, 14, 1, COLOR_FG,
               clipX0, clipY0, clipX1, clipY1);
}

// ============================================================================
// AUDIO VISUALIZERS: VINTAGE STEREO VU METER, 16-BAND SPECTRUM, OSCILLOSCOPE
// ============================================================================

void GameSimulation::updateAudioVisuals(bool isPlaying) {
    AudioPlayer::AudioTelemetry tel;
    if (isPlaying) {
        Player.getTelemetry(tel);
    } else {
        memset(&tel, 0, sizeof(tel));
    }

    // 1. Ballistic spring-damped VU needles (fast attack, authentic analog decay)
    auto stepNeedle = [](float target, float &pos, float &vel, float &peak) {
        float stiffness = (target > pos) ? 0.34f : 0.14f;
        float damping   = 0.62f;
        vel = (vel + (target - pos) * stiffness) * damping;
        pos += vel;
        if (pos < 0.0f) { pos = 0.0f; vel = 0.0f; }
        if (pos > 100.0f) { pos = 100.0f; vel *= -0.25f; }
        if (pos > peak) peak = pos;
        else {
            peak -= 0.75f;
            if (peak < pos) peak = pos;
        }
    };

    stepNeedle((float)tel.vuLeft,  vuNeedleL, vuVelL, vuPeakL);
    stepNeedle((float)tel.vuRight, vuNeedleR, vuVelR, vuPeakR);

    // 2. 16-band spectrum smoothing + gravity-falling peak caps
    for (int i = 0; i < 16; i++) {
        float target = (float)tel.spectrum[i];
        if (target > specVal[i]) {
            specVal[i] = specVal[i] * 0.35f + target * 0.65f;
        } else {
            specVal[i] = specVal[i] * 0.72f + target * 0.28f;
        }
        if (specVal[i] > specPeak[i]) {
            specPeak[i] = specVal[i];
            specPeakVel[i] = 0.0f;
        } else {
            specPeakVel[i] += 0.35f;
            specPeak[i] -= specPeakVel[i];
            if (specPeak[i] < specVal[i]) {
                specPeak[i] = specVal[i];
                specPeakVel[i] = 0.0f;
            }
        }
    }

    // 3. Oscilloscope waveform copy
    memcpy(scopeLast, tel.scope, sizeof(scopeLast));
}

// Helper: Draw one vintage analog VU meter inside (mx, my, mw, mh)
static void drawSingleAnalogVU(int16_t mx, int16_t my, int16_t mw, int16_t mh,
                               const char* chLabel, float level, float peak) {
    // Recessed double-bezel vintage housing
    Screen.drawRect(mx, my, mw, mh, COLOR_FG);
    Screen.drawRect(mx + 2, my + 2, mw - 4, mh - 4, COLOR_FG);

    // Subtle corner screws (tactile instrument look)
    Screen.fillRect(mx + 5, my + 5, 2, 2, COLOR_FG);
    Screen.fillRect(mx + mw - 7, my + 5, 2, 2, COLOR_FG);
    Screen.fillRect(mx + 5, my + mh - 7, 2, 2, COLOR_FG);
    Screen.fillRect(mx + mw - 7, my + mh - 7, 2, 2, COLOR_FG);

    // Channel badge in top-left corner
    Screen.fillRect(mx + 10, my + 6, 13, 12, COLOR_FG);
    Screen.drawString(mx + 14, my + 7, chLabel, COLOR_BG, 1);

    // Pivot center near bottom-center of meter
    const int16_t cx = mx + mw / 2;
    const int16_t cy = my + mh - 10;
    int16_t rOuter = (mh - 36);
    int16_t maxRByW = (int16_t)((mw * 0.56f));
    if (rOuter > maxRByW) rOuter = maxRByW;
    if (rOuter < 48) rOuter = 48;

    const float deg2rad = 3.14159265f / 180.0f;
    // Scale sweeps from -48 deg (-20 dB) to +48 deg (+3 dB); 0 dB is at +18 deg (~70%)
    const float minAng = -48.0f;
    const float maxAng =  48.0f;
    const float zeroAng = 18.0f;

    // 1. Draw main curved scale arc (-48..+18 deg: crisp 2px; +18..+48 deg: thick hatched overload zone!)
    int16_t prevX = 0, prevY = 0;
    for (int step = 0; step <= 48; step++) {
        float aDeg = minAng + (maxAng - minAng) * (step / 48.0f);
        float aRad = aDeg * deg2rad;
        int16_t ax = cx + (int16_t)(sinf(aRad) * rOuter);
        int16_t ay = cy - (int16_t)(cosf(aRad) * rOuter);
        if (step > 0) {
            Screen.drawLine(prevX, prevY, ax, ay, COLOR_FG);
            Screen.drawLine(prevX, prevY + 1, ax, ay + 1, COLOR_FG);
            // Thickened "red zone" (+0 to +3 dB) with bold double band
            if (aDeg >= zeroAng) {
                int16_t ax2 = cx + (int16_t)(sinf(aRad) * (rOuter - 4));
                int16_t ay2 = cy - (int16_t)(cosf(aRad) * (rOuter - 4));
                Screen.drawLine(ax, ay, ax2, ay2, COLOR_FG);
            }
        }
        prevX = ax;
        prevY = ay;
    }

    // 2. Scale graduation ticks & dB markings (-20, 10, 5, 3, 0, +3)
    struct VuMark { float frac; const char* txt; bool major; };
    static const VuMark marks[] = {
        {0.00f, "-20", true},
        {0.16f, "10",  true},
        {0.30f, "7",   false},
        {0.42f, "5",   true},
        {0.55f, "3",   true},
        {0.64f, "1",   false},
        {0.71f, "0",   true},
        {0.84f, "+1",  false},
        {1.00f, "+3",  true}
    };

    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++) {
        float aDeg = minAng + (maxAng - minAng) * marks[i].frac;
        float aRad = aDeg * deg2rad;
        int16_t tickLen = marks[i].major ? 8 : 5;
        int16_t x0 = cx + (int16_t)(sinf(aRad) * rOuter);
        int16_t y0 = cy - (int16_t)(cosf(aRad) * rOuter);
        int16_t x1 = cx + (int16_t)(sinf(aRad) * (rOuter + tickLen));
        int16_t y1 = cy - (int16_t)(cosf(aRad) * (rOuter + tickLen));
        Screen.drawLine(x0, y0, x1, y1, COLOR_FG);

        if (marks[i].major) {
            int16_t tx = cx + (int16_t)(sinf(aRad) * (rOuter + 16)) - (int16_t)(strlen(marks[i].txt) * 3);
            int16_t ty = cy - (int16_t)(cosf(aRad) * (rOuter + 16)) - 5;
            if (tx > mx + 3 && tx < mx + mw - 18 && ty > my + 4) {
                Screen.drawString(tx, ty, marks[i].txt, COLOR_FG, 1);
            }
        }
    }

    // Lower % scale dots (20%, 40%, 60%, 80%, 100%)
    for (int p = 1; p <= 5; p++) {
        float frac = (p / 5.0f) * 0.71f;
        float aRad = (minAng + (maxAng - minAng) * frac) * deg2rad;
        int16_t dx = cx + (int16_t)(sinf(aRad) * (rOuter - 8));
        int16_t dy = cy - (int16_t)(cosf(aRad) * (rOuter - 8));
        Screen.fillRect(dx - 1, dy - 1, 2, 2, COLOR_FG);
    }

    // Bold classic "VU" label centered above pivot
    Screen.drawString(cx - 8, cy - (rOuter / 2) + 2, "VU", COLOR_FG, 2);

    // 3. Peak-hold indicator dot along outer arc
    if (peak > 4.0f) {
        float pRad = (minAng + (maxAng - minAng) * (peak / 100.0f)) * deg2rad;
        int16_t px = cx + (int16_t)(sinf(pRad) * (rOuter - 3));
        int16_t py = cy - (int16_t)(cosf(pRad) * (rOuter - 3));
        Screen.fillRect(px - 1, py - 1, 3, 3, COLOR_FG);
    }

    // 4. Crisp 2px Ballistic Needle Pointer
    float nRad = (minAng + (maxAng - minAng) * (level / 100.0f)) * deg2rad;
    int16_t nx = cx + (int16_t)(sinf(nRad) * (rOuter + 3));
    int16_t ny = cy - (int16_t)(cosf(nRad) * (rOuter + 3));
    int16_t sx = cx + (int16_t)(sinf(nRad) * 8);
    int16_t sy = cy - (int16_t)(cosf(nRad) * 8);
    Screen.drawLine(sx, sy, nx, ny, COLOR_FG);
    Screen.drawLine(sx + 1, sy, nx + 1, ny, COLOR_FG);

    // 5. Pivot dome housing at bottom center
    Screen.fillRect(cx - 10, cy - 6, 20, 7, COLOR_FG);
    Screen.fillRect(cx - 7,  cy - 8, 14, 2, COLOR_FG);
    Screen.fillRect(cx - 2,  cy - 4, 4,  3, COLOR_BG);
}

void GameSimulation::renderVuMeter(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t pad = 4;
    const int16_t topY = boxY + 20;
    const int16_t meterH = boxH - 24;
    const int16_t meterW = (boxW - pad * 3) / 2;

    drawSingleAnalogVU(boxX + pad, topY, meterW, meterH, "L", vuNeedleL, vuPeakL);
    drawSingleAnalogVU(boxX + pad * 2 + meterW, topY, meterW, meterH, "R", vuNeedleR, vuPeakR);
}

void GameSimulation::renderSpectrum(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t clipX0 = boxX + 6;
    const int16_t clipY0 = boxY + 22;
    const int16_t clipX1 = boxX + boxW - 6;
    const int16_t baseY  = boxY + boxH - 16;
    const int16_t maxH   = baseY - clipY0;
    if (maxH < 20) return;

    // Subtle dotted dB reference gridlines
    for (int g = 1; g <= 3; g++) {
        int16_t gy = baseY - (maxH * g) / 4;
        for (int16_t gx = clipX0; gx < clipX1; gx += 6) {
            Screen.drawPixel(gx, gy, COLOR_FG);
        }
    }

    // Baseline
    Screen.drawLine(clipX0, baseY + 1, clipX1, baseY + 1, COLOR_FG);

    // 16 Segmented Retro LED Bars + Gravity Peak-Hold Caps
    const int16_t availW = clipX1 - clipX0;
    const int16_t slotW = availW / 16;
    const int16_t barW = (slotW > 5) ? (slotW - 4) : (slotW - 1);
    const int16_t startX = clipX0 + (availW - slotW * 16) / 2 + 2;

    for (int i = 0; i < 16; i++) {
        int16_t bx = startX + i * slotW;
        int16_t h = (int16_t)((specVal[i] * maxH) / 100.0f);
        if (h > maxH) h = maxH;

        // Draw crisp 4px segmented blocks (3px solid + 1px white gap)
        for (int16_t seg = 0; seg < h; seg += 4) {
            int16_t sh = (h - seg >= 3) ? 3 : (h - seg);
            int16_t sy = baseY - seg - sh;
            Screen.fillRect(bx, sy, barW, sh, COLOR_FG);
        }

        // Floating Peak-Hold Cap (2px solid)
        int16_t ph = (int16_t)((specPeak[i] * maxH) / 100.0f);
        if (ph > maxH) ph = maxH;
        if (ph > 2) {
            int16_t py = baseY - ph - 2;
            if (py < clipY0) py = clipY0;
            Screen.fillRect(bx, py, barW, 2, COLOR_FG);
        }
    }

    // Frequency scale labels
    static const char* const freqLbl[5] = { "63Hz", "250", "1kHz", "4kHz", "14k" };
    static const uint8_t freqIdx[5] = { 0, 3, 6, 10, 15 };
    for (int k = 0; k < 5; k++) {
        int16_t lx = startX + freqIdx[k] * slotW - 2;
        if (lx + 24 > clipX1) lx = clipX1 - 24;
        Screen.drawString(lx, baseY + 3, freqLbl[k], COLOR_FG, 1);
    }
}

void GameSimulation::renderOscilloscope(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH) {
    const int16_t x0 = boxX + 6;
    const int16_t y0 = boxY + 20;
    const int16_t x1 = boxX + boxW - 6;
    const int16_t y1 = boxY + boxH - 6;
    const int16_t w  = x1 - x0;
    const int16_t h  = y1 - y0;
    const int16_t midY = y0 + h / 2;
    const int16_t midX = x0 + w / 2;

    // Outer scope graticule frame
    Screen.drawRect(x0, y0, w, h, COLOR_FG);

    // Dotted grid divisions (8 vertical x 4 horizontal)
    for (int c = 1; c < 8; c++) {
        int16_t gx = x0 + (w * c) / 8;
        for (int16_t gy = y0 + 2; gy < y1 - 2; gy += 6) {
            Screen.drawPixel(gx, gy, COLOR_FG);
        }
    }
    for (int r = 1; r < 4; r++) {
        int16_t gy = y0 + (h * r) / 4;
        for (int16_t gx = x0 + 2; gx < x1 - 2; gx += 6) {
            Screen.drawPixel(gx, gy, COLOR_FG);
        }
    }

    // Center crosshair graduation ticks
    for (int16_t gx = x0 + 8; gx < x1 - 4; gx += 12) {
        Screen.drawLine(gx, midY - 2, gx, midY + 2, COLOR_FG);
    }
    for (int16_t gy = y0 + 8; gy < y1 - 4; gy += 12) {
        Screen.drawLine(midX - 2, gy, midX + 2, gy, COLOR_FG);
    }

    // Connected 2px-thick waveform trace
    const float ampScale = (h * 0.44f) / 64.0f;
    int16_t prevX = x0 + 2;
    int16_t prevY = midY - (int16_t)(scopeLast[0] * ampScale);
    if (prevY < y0 + 2) prevY = y0 + 2;
    if (prevY > y1 - 3) prevY = y1 - 3;

    for (int i = 1; i < 128; i++) {
        int16_t px = x0 + 2 + ((w - 4) * i) / 127;
        int16_t py = midY - (int16_t)(scopeLast[i] * ampScale);
        if (py < y0 + 2) py = y0 + 2;
        if (py > y1 - 3) py = y1 - 3;

        Screen.drawLine(prevX, prevY, px, py, COLOR_FG);
        Screen.drawLine(prevX, prevY + 1, px, py + 1, COLOR_FG);
        prevX = px;
        prevY = py;
    }

    // Instrument corner labels
    Screen.drawString(x0 + 5, y0 + 3, "CH:L+R", COLOR_FG, 1);
    Screen.drawString(x1 - 62, y0 + 3, "TRIG:AUTO", COLOR_FG, 1);
}

// ============================================================================
// PUBLIC UPDATE & RENDER DISPATCHERS
// ============================================================================

void GameSimulation::update(bool isPlaying) {
    tickCount++;

    // Audio visualizers decay smoothly to 0 even when paused
    if (currentGame == GAME_VU_METER || currentGame == GAME_SPECTRUM || currentGame == GAME_OSCILLOSCOPE) {
        updateAudioVisuals(isPlaying);
        return;
    }

    // 1-bit pixel art scenes animate smoothly
    if (currentGame >= GAME_SCENE_FIRST) {
        scenes1BitUpdate(static_cast<PixelSceneId>(currentGame - GAME_SCENE_FIRST), isPlaying, tickCount);
        return;
    }

    if (!isPlaying) return;

    switch (currentGame) {
        case GAME_DINO:
            updateDino();
            break;
        case GAME_GALAGA:
            updateGalaga();
            break;
        case GAME_PACMAN:
            updatePacman();
            break;
        default:
            break;
    }
}

void GameSimulation::render(bool isPlaying) {
    int16_t boxX, boxY, boxW, boxH;
    getGameBox(boxX, boxY, boxW, boxH);

    // Outer Frame
    Screen.drawRect(boxX, boxY, boxW, boxH, COLOR_FG);
    Screen.drawLine(boxX, boxY + 16, boxX + boxW - 1, boxY + 16, COLOR_FG);

    // Title & Right-Side Telemetry / Score Header
    const char* title = "CHROME DINO RUN";
    if (currentGame >= GAME_SCENE_FIRST) {
        title = scenes1BitTitle(static_cast<PixelSceneId>(currentGame - GAME_SCENE_FIRST));
    } else if (currentGame == GAME_GALAGA) title = "GALAGA ARCADE";
    else if (currentGame == GAME_PACMAN) title = "PAC-MAN MAZE";
    else if (currentGame == GAME_VU_METER) title = "ANALOG STEREO VU METER";
    else if (currentGame == GAME_SPECTRUM) title = "16-BAND SPECTRUM ANALYZER";
    else if (currentGame == GAME_OSCILLOSCOPE) title = "LIVE OSCILLOSCOPE";

    Screen.drawString(boxX + 6, boxY + 3, title, COLOR_FG, 1);

    char rightStr[36];
    if (currentGame >= GAME_SCENE_FIRST) {
        snprintf(rightStr, sizeof(rightStr), "%02u/%02u",
                 (unsigned)(currentGame - GAME_SCENE_FIRST + 1), (unsigned)SCENE_COUNT);
        Screen.drawString(boxX + boxW - 36, boxY + 3, rightStr, COLOR_FG, 1);
    } else if (currentGame == GAME_VU_METER) {
        snprintf(rightStr, sizeof(rightStr), "L:%02d%%  R:%02d%%", (int)vuNeedleL, (int)vuNeedleR);
        Screen.drawString(boxX + boxW - 90, boxY + 3, rightStr, COLOR_FG, 1);
    } else if (currentGame == GAME_SPECTRUM || currentGame == GAME_OSCILLOSCOPE) {
        snprintf(rightStr, sizeof(rightStr), "PCM LIVE");
        Screen.drawString(boxX + boxW - 56, boxY + 3, rightStr, COLOR_FG, 1);
    } else if (currentGame == GAME_PACMAN) {
        snprintf(rightStr, sizeof(rightStr), "LVL:%02u  SCORE:%05lu",
                 pacLevel, (unsigned long)score);
        Screen.drawString(boxX + boxW - 142, boxY + 3, rightStr, COLOR_FG, 1);
    } else {
        snprintf(rightStr, sizeof(rightStr), "HI:%05lu  SCORE:%05lu",
                 (unsigned long)highScore[currentGame], (unsigned long)score);
        Screen.drawString(boxX + boxW - 142, boxY + 3, rightStr, COLOR_FG, 1);
    }

    // Render Active Mode
    if (currentGame >= GAME_SCENE_FIRST) {
        scenes1BitRender(static_cast<PixelSceneId>(currentGame - GAME_SCENE_FIRST),
                         boxX, boxY, boxW, boxH, isPlaying, tickCount);
    } else {
        switch (currentGame) {
            case GAME_DINO:
                renderDino(boxX, boxY, boxW, boxH);
                break;
            case GAME_GALAGA:
                renderGalaga(boxX, boxY, boxW, boxH);
                break;
            case GAME_PACMAN:
                renderPacman(boxX, boxY, boxW, boxH);
                break;
            case GAME_VU_METER:
                renderVuMeter(boxX, boxY, boxW, boxH);
                break;
            case GAME_SPECTRUM:
                renderSpectrum(boxX, boxY, boxW, boxH);
                break;
            case GAME_OSCILLOSCOPE:
                renderOscilloscope(boxX, boxY, boxW, boxH);
                break;
            default:
                break;
        }
    }

    // If Paused, Overlay "[PAUSED]" Banner on games
    if (!isPlaying && currentGame < GAME_VU_METER) {
        int16_t pw = 140;
        int16_t ph = 26;
        int16_t px = boxX + (boxW - pw) / 2;
        int16_t py = boxY + (boxH - ph) / 2;
        Screen.fillRect(px, py, pw, ph, COLOR_BG);
        Screen.drawRect(px, py, pw, ph, COLOR_FG);
        Screen.drawRect(px + 2, py + 2, pw - 4, ph - 4, COLOR_FG);
        Screen.drawString(px + 28, py + 7, "[GAME PAUSED]", COLOR_FG, 1);
    }
}
