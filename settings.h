#ifndef SETTINGS_H
#define SETTINGS_H

#include "config.h"

enum UiLanguage : uint8_t {
    LANG_EN = 0,
    LANG_TR = 1
};

enum GameSettingMode : uint8_t {
    GAME_SET_OFF = 0,
    GAME_SET_AUTO = 1,
    GAME_SET_DINO = 2,
    GAME_SET_GALAGA = 3,
    GAME_SET_PACMAN = 4,
    GAME_SET_COUNT = 5
};

enum PlaylistViewMode : uint8_t {
    PL_VIEW_OFF = 0,
    PL_VIEW_TOP = 1,          // Song info on left, playlist on right of top panel
    PL_VIEW_REPLACE_GAME = 2, // Full playlist in place of game simulation
    PL_VIEW_COUNT = 3
};

enum ScanFolderMode : uint8_t {
    SCAN_MP3 = 0,
    SCAN_AUDIO = 1,
    SCAN_MUSIC = 2,
    SCAN_ROOT = 3,
    SCAN_ALL = 4,
    SCAN_COUNT = 5
};

struct PlayerSettings {
    uint8_t language;         // LANG_EN (default) or LANG_TR
    uint8_t repeatMode;       // 0: ALL, 1: ONE, 2: OFF
    uint8_t gameMode;         // GameSettingMode
    uint8_t playlistView;     // PlaylistViewMode
    uint8_t defaultVolume;    // 10,20,30,40,50,60,70,80,90,100
    uint8_t autoOffMinutes;   // 0(Off), 15, 30, 45, 60, 90
    bool    autoFadeVolume;   // true: -3%/min in last 30 min
    uint8_t scanFolder;       // ScanFolderMode
    uint8_t startMenuTimeout; // 1, 3, 5 seconds
};

class SettingsManager {
public:
    PlayerSettings data;

    SettingsManager();
    void setDefaults();
    bool load();
    bool save();

    bool isTurkish() const { return data.language == LANG_TR; }

    // Cycle individual setting values for UI
    void cycleLanguage();
    void cycleRepeat();
    void cycleGameMode();
    void cyclePlaylistView();
    void cycleDefaultVolume();
    void cycleAutoOff();
    void cycleAutoFade();
    void cycleScanFolder();
    void cycleMenuTimeout();

    // Localized human-readable labels (EN / TR)
    const char* getLanguageLabel() const;
    const char* getRepeatLabel() const;
    const char* getGameModeLabel() const;
    const char* getPlaylistViewLabel() const;
    const char* getScanFolderLabel() const;
};

extern SettingsManager Settings;

#endif // SETTINGS_H
