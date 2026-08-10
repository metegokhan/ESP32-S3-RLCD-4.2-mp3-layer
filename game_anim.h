#ifndef GAME_ANIM_H
#define GAME_ANIM_H

#include "config.h"

class GameSimulation {
private:
    int16_t heroY;
    int16_t heroVelY;
    bool isJumping;
    
    int16_t obstacleX[3];
    int16_t obstacleWidth;
    int16_t obstacleHeight;

    int16_t groundOffset;
    uint32_t score;
    uint32_t highScore;
    uint8_t animFrame;

public:
    GameSimulation();
    void begin();
    
    // Update physics and obstacles (call periodically every 40-50ms)
    void update(bool isPlaying);

    // Render game animation inside top 50% box (Y: 72..148)
    void render(bool isPlaying);
};

extern GameSimulation GameAnim;

#endif // GAME_ANIM_H
