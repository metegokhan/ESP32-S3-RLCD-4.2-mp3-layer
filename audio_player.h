#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include "config.h"
#include "settings.h"
#include <FS.h>
#include <SD_MMC.h>
#include <SPI.h>

#define MAX_TRACKS       120
#define MAX_PATH_LEN     160
#define MAX_NAME_LEN     96
#define MAX_PLAYLISTS    20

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
    char trackPath[MAX_TRACKS][MAX_PATH_LEN];   // Path relative to SD root, e.g. "/mp3/song.mp3"
    char trackName[MAX_TRACKS][MAX_NAME_LEN];   // Clean display name (no path, no .mp3)
    uint16_t trackDuration[MAX_TRACKS];         // Duration in seconds (0 = not yet estimated)
    uint16_t totalTracks;
    int16_t currentTrackIdx;

    char playlistPath[MAX_PLAYLISTS][MAX_PATH_LEN];
    char playlistName[MAX_PLAYLISTS][MAX_NAME_LEN];
    uint16_t totalPlaylists;
    char activeSourceName[MAX_NAME_LEN];
    char activeSourcePath[MAX_PATH_LEN];
    bool activeSourceIsM3U;
    uint8_t activeFolderMode;

    volatile PlaybackState state;
    RepeatMode repeatMode;

    volatile uint32_t trackDurationSec;
    volatile uint32_t currentPositionSec;
    volatile uint32_t currentFilePos;
    volatile uint32_t currentFileSize;
    unsigned long lastProgressUpdate;

    uint8_t volumePercent; // 0 to 100

    File currentMp3File;
    bool isSdAvailable;
    bool audioTaskStarted;

    void initES8311Codec();
    void scanFolderDir(const char* relDir);
    void scanM3UInDir(const char* relDir);
    void addTrack(const char* relPath, const char* displayTitle, uint16_t durSec);
    void startAudioTaskIfNeeded();
    bool loadM3UFilePath(const char* relM3uPath, const char* displayName);

public:
    AudioPlayer();
    bool mountSD();
    void beginHardware();
    void scanM3UPlaylists();

    // Track Source Loaders
    bool loadFolderTracks(uint8_t scanFolderMode);
    bool loadM3UPlaylist(int16_t playlistIdx);

    // Resume Persistence (/sdcard/resume.cfg)
    bool saveResumeState();
    bool resumeLastSession(uint8_t fallbackFolderMode);

    // Playback Controls
    void playTrack(int16_t index, uint32_t resumeBytePos = 0);
    void nextTrack();
    void prevTrack();
    void togglePlayPause();
    void stopPlayback();
    void stopAndSleep();

    // Repeat Mode Controls
    void setRepeatMode(RepeatMode mode);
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
    bool isSDReady() const { return isSdAvailable; }
    PlaybackState getState() const { return state; }
    bool isPlaying() const { return state == STATE_PLAYING; }
    uint16_t getTotalTracks() const { return totalTracks; }
    int16_t getCurrentTrackIndex() const { return currentTrackIdx; }
    const char* getCurrentTrackName() const;
    const char* getTrackNameAt(int16_t idx) const;
    uint16_t getTrackDurationAt(int16_t idx);
    const char* getActiveSourceName() const { return activeSourceName; }

    // M3U Playlist Queries
    uint16_t getTotalPlaylists() const { return totalPlaylists; }
    const char* getPlaylistNameAt(int16_t idx) const;

    uint32_t getCurrentPositionSec() const;
    uint32_t getTrackDurationSec() const;
    uint8_t getProgressPercent() const;

    // Real-time PCM audio telemetry for VU meter, Spectrum, Oscilloscope
    struct AudioTelemetry {
        uint8_t vuLeft;        // 0..100
        uint8_t vuRight;       // 0..100
        uint8_t spectrum[16];  // 16 frequency bands, 0..100
        int8_t  scope[128];    // 128 waveform samples, -64..+63
    };
    void getTelemetry(AudioTelemetry &out) const;
};

extern AudioPlayer Player;

#endif // AUDIO_PLAYER_H
