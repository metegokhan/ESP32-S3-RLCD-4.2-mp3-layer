#ifndef GAME_ANIM_H
#define GAME_ANIM_H

#include "config.h"
#include "scenes_1bit.h"

enum GameMode : uint8_t {
    GAME_DINO = 0,
    GAME_GALAGA = 1,
    GAME_PACMAN = 2,
    GAME_VU_METER = 3,
    GAME_SPECTRUM = 4,
    GAME_OSCILLOSCOPE = 5,
    GAME_SCENE_FIRST = 6, // 6..15 -> SCENE_STARRY_NIGHT .. SCENE_VINYL
    GAME_MODE_COUNT = 6 + SCENE_COUNT
};

class GameSimulation {
private:
    GameMode currentGame;
    int16_t lastTrackIdx;
    uint8_t lastGameSetting;
    uint16_t cycleCursor;
    uint32_t tickCount;
    uint32_t score;
    uint32_t highScore[3];

    // ---- DINO RUN STATE ----
    struct DinoObstacle {
        int16_t x;
        uint8_t type; // 0: small cactus, 1: tall cactus, 2: double cactus, 3: low ptero, 4: mid ptero
        bool active;
    };
    struct Cloud {
        int16_t x;
        int16_t y;
    };
    float dinoY;
    float dinoVelY;
    bool dinoJumping;
    bool dinoDucking;
    uint8_t dinoDuckTimer;
    int16_t groundOffset;
    DinoObstacle obstacles[3];
    Cloud clouds[3];

    // ---- GALAGA STATE ----
    static const uint8_t GALAGA_ROWS = 3;
    static const uint8_t GALAGA_COLS = 6;
    static const uint8_t GALAGA_MAX_ALIENS = GALAGA_ROWS * GALAGA_COLS;
    static const uint8_t GALAGA_MAX_BULLETS = 4;
    static const uint8_t GALAGA_MAX_EBULLETS = 3;
    static const uint8_t GALAGA_MAX_EXPLOSIONS = 4;
    static const uint8_t GALAGA_NUM_STARS = 18;

    struct GalagaAlien {
        bool alive;
        bool diving;
        uint8_t type; // 0: boss, 1: butterfly, 2: bee
        uint8_t row;
        uint8_t col;
        float x;
        float y;
        float divePhase;
        float diveStartX;
    };
    struct Bullet {
        bool active;
        int16_t x;
        int16_t y;
    };
    struct Explosion {
        bool active;
        int16_t x;
        int16_t y;
        uint8_t frame;
    };
    struct Star {
        int16_t x;
        int16_t y;
        uint8_t speed;
    };

    float shipX;
    float shipTargetX;
    uint8_t fireCooldown;
    uint8_t galagaStage;
    int16_t formOffsetX;
    int8_t formDir;
    uint8_t diveCooldown;
    GalagaAlien aliens[GALAGA_MAX_ALIENS];
    Bullet playerBullets[GALAGA_MAX_BULLETS];
    Bullet enemyBullets[GALAGA_MAX_EBULLETS];
    Explosion explosions[GALAGA_MAX_EXPLOSIONS];
    Star stars[GALAGA_NUM_STARS];

    // ---- PAC-MAN STATE ----
    static const uint8_t PAC_COLS = 24;
    static const uint8_t PAC_ROWS = 10;
    static const uint8_t PAC_GHOSTS = 3;

    struct PacGhost {
        int16_t x;      // pixel coordinates relative to maze origin
        int16_t y;
        int8_t dir;     // 0:R, 1:L, 2:U, 3:D
        bool frightened;
        bool eaten;
        uint8_t respawnTimer;
    };

    uint8_t pacMaze[PAC_ROWS][PAC_COLS]; // 0: empty, 1: wall, 2: dot, 3: power pellet
    int16_t pacX;
    int16_t pacY;
    int8_t pacDir;      // 0:R, 1:L, 2:U, 3:D
    uint8_t pacPowerTimer;
    uint8_t pacLevel;
    uint16_t pacDotsLeft;
    PacGhost ghosts[PAC_GHOSTS];

    // ---- AUDIO VISUALIZER STATE (VU, SPECTRUM, SCOPE) ----
    float vuNeedleL, vuVelL, vuPeakL;
    float vuNeedleR, vuVelR, vuPeakR;
    float specVal[16];
    float specPeak[16];
    float specPeakVel[16];
    int8_t scopeLast[128];

    // Helper methods
    int16_t customBoxY;
    int16_t customBoxH;
    void getGameBox(int16_t &boxX, int16_t &boxY, int16_t &boxW, int16_t &boxH) const;
    void resetDino();
    void resetGalaga(bool nextStage = false);
    void resetPacman(bool nextLevel = false);
    void resetAudioVisuals();
    void resetCurrentGame();

    void updateDino();
    void updateGalaga();
    void updatePacman();
    void updateAudioVisuals(bool isPlaying);

    void renderDino(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);
    void renderGalaga(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);
    void renderPacman(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);
    void renderVuMeter(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);
    void renderSpectrum(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);
    void renderOscilloscope(int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH);

public:
    GameSimulation();
    void begin();

    // Set game viewport Y and Height dynamically (for Top Playlist vs Full Game layout)
    void setViewport(int16_t y, int16_t h);

    // Sync active game with track index and user's GameSettingMode
    void syncTrack(int16_t trackIndex, uint8_t gameSetting = 1);

    // Update physics and game logic (call periodically every 40ms)
    void update(bool isPlaying);

    // Render active game animation inside game box
    void render(bool isPlaying);
};

extern GameSimulation GameAnim;

#endif // GAME_ANIM_H
