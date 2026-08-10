#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include "config.h"
#include <FS.h>
#include <SD_MMC.h>
#include <SPI.h>

#define MAX_TRACKS 100
#define MAX_FILENAME_LEN 128

enum PlaybackState {
    STATE_STOPPED,
    STATE_PLAYING,
    STATE_PAUSED
};

enum RepeatMode {
    REPEAT_ALL = 0, // Bütün şarkılar tekrar (1..N -> 1)
    REPEAT_ONE,     // Tek şarkı tekrar
    REPEAT_OFF      // Tekrar kapalı
};

class AudioPlayer {
private:
    char trackList[MAX_TRACKS][MAX_FILENAME_LEN];
    uint16_t totalTracks;
    int16_t currentTrackIdx;
    volatile PlaybackState state;
    RepeatMode repeatMode;

    volatile uint32_t trackDurationSec;
    volatile uint32_t currentPositionSec;
    unsigned long lastProgressUpdate;

    uint8_t volumePercent; // 0 to 100

    File currentMp3File;
    bool isSdAvailable;

    void initES8311Codec();
    void scanSDCard();

public:
    AudioPlayer();
    void begin();
    
    // Playback Controls
    void playTrack(int16_t index);
    void nextTrack();
    void prevTrack();
    void togglePlayPause();

    // Repeat Mode Controls
    void toggleRepeatMode();
    RepeatMode getRepeatMode() const { return repeatMode; }
    const char* getRepeatModeStr() const;

    // Volume Controls
    void setVolume(uint8_t vol);
    void volumeUp();
    void volumeDown();
    uint8_t getVolume() const { return volumePercent; }

    // Background Core 1 Task Processing
    void processAudioTask();

    // Status Queries
    PlaybackState getState() const { return state; }
    bool isPlaying() const { return state == STATE_PLAYING; }
    uint16_t getTotalTracks() const { return totalTracks; }
    int16_t getCurrentTrackIndex() const { return currentTrackIdx; }
    const char* getCurrentTrackName() const;
    
    uint32_t getCurrentPositionSec() const;
    uint32_t getTrackDurationSec() const;
    uint8_t getProgressPercent() const;
};

extern AudioPlayer Player;

#endif // AUDIO_PLAYER_H
