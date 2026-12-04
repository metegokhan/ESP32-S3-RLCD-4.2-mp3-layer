#ifndef SCENES_1BIT_H
#define SCENES_1BIT_H

#include "config.h"

enum PixelSceneId : uint8_t {
    SCENE_STARRY_NIGHT = 0,
    SCENE_MOON_CAMP = 1,
    SCENE_FIREPLACE = 2,
    SCENE_RAINY_CAT = 3,
    SCENE_RAINDROPS = 4,
    SCENE_SAILBOATS = 5,
    SCENE_WINDY_FOREST = 6,
    SCENE_COFFEE = 7,
    SCENE_CASSETTE = 8,
    SCENE_VINYL = 9,
    SCENE_COUNT = 10
};

// Initialize/reset internal particle state for a scene
void scenes1BitReset(PixelSceneId scene);

// Advance physics/particles (call at 25 FPS)
void scenes1BitUpdate(PixelSceneId scene, bool isPlaying, uint32_t tick);

// Render crisp 1-bit pixel-art scene inside (boxX, boxY, boxW, boxH)
void scenes1BitRender(PixelSceneId scene, int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                      bool isPlaying, uint32_t tick);

// Header title for each scene
const char* scenes1BitTitle(PixelSceneId scene);

#endif // SCENES_1BIT_H
