#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

SettingsManager Settings;

static const char* SETTINGS_FILE_PATH = "/sdcard/settings.cfg";
static const uint8_t VOL_STEPS[] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
static const uint8_t AUTOOFF_STEPS[] = {0, 15, 30, 45, 60, 90};
static const uint8_t TIMEOUT_STEPS[] = {1, 3, 5};
static const uint8_t FULLSCR_STEPS[] = {0, 10, 20, 30, 60};

SettingsManager::SettingsManager() {
    setDefaults();
}

void SettingsManager::setDefaults() {
    data.language = LANG_EN;        // Default: English
    data.repeatMode = 0;            // REPEAT_ALL
    data.gameMode = GAME_SET_AUTO;
    data.playlistView = PL_VIEW_TOP;
    data.defaultVolume = 60;
    data.autoOffMinutes = 30;
    data.autoFadeVolume = true;
    data.scanFolder = SCAN_ALL;
    data.startMenuTimeout = 5;
    data.autoResume = true;
    data.fullscreenSec = 30;
}

bool SettingsManager::load() {
    setDefaults();
    FILE* f = fopen(SETTINGS_FILE_PATH, "r");
    if (!f) {
        Serial.println("[SETTINGS] No settings.cfg found, using defaults (EN).");
        return false;
    }

    char line[64];
    while (fgets(line, sizeof(line), f)) {
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char* key = line;
        int val = atoi(eq + 1);

        if (strcmp(key, "lang") == 0 && (val == 0 || val == 1)) {
            data.language = (uint8_t)val;
        } else if (strcmp(key, "repeat") == 0 && val >= 0 && val <= 2) {
            data.repeatMode = (uint8_t)val;
        } else if (strcmp(key, "game") == 0 && val >= 0 && val < GAME_SET_COUNT) {
            data.gameMode = (uint8_t)val;
        } else if (strcmp(key, "playlist") == 0 && val >= 0 && val < PL_VIEW_COUNT) {
            data.playlistView = (uint8_t)val;
        } else if (strcmp(key, "volume") == 0 && val >= 10 && val <= 100) {
            data.defaultVolume = (uint8_t)val;
        } else if (strcmp(key, "autooff") == 0 && val >= 0 && val <= 90) {
            data.autoOffMinutes = (uint8_t)val;
        } else if (strcmp(key, "autofade") == 0) {
            data.autoFadeVolume = (val != 0);
        } else if (strcmp(key, "folder") == 0 && val >= 0 && val < SCAN_COUNT) {
            data.scanFolder = (uint8_t)val;
        } else if (strcmp(key, "timeout") == 0 && (val == 1 || val == 3 || val == 5)) {
            data.startMenuTimeout = (uint8_t)val;
        } else if (strcmp(key, "resume") == 0) {
            data.autoResume = (val != 0);
        } else if (strcmp(key, "fullscr") == 0 && (val == 0 || val == 10 || val == 20 || val == 30 || val == 60)) {
            data.fullscreenSec = (uint8_t)val;
        }
    }

    fclose(f);
    Serial.printf("[SETTINGS] Loaded settings.cfg (lang=%s)\n", data.language == LANG_TR ? "TR" : "EN");
    return true;
}

bool SettingsManager::save() {
    FILE* f = fopen(SETTINGS_FILE_PATH, "w");
    if (!f) {
        Serial.println("[SETTINGS] Failed to save settings.cfg!");
        return false;
    }

    fprintf(f, "lang=%u\n", data.language);
    fprintf(f, "repeat=%u\n", data.repeatMode);
    fprintf(f, "game=%u\n", data.gameMode);
    fprintf(f, "playlist=%u\n", data.playlistView);
    fprintf(f, "volume=%u\n", data.defaultVolume);
    fprintf(f, "autooff=%u\n", data.autoOffMinutes);
    fprintf(f, "autofade=%u\n", data.autoFadeVolume ? 1 : 0);
    fprintf(f, "folder=%u\n", data.scanFolder);
    fprintf(f, "timeout=%u\n", data.startMenuTimeout);
    fprintf(f, "resume=%u\n", data.autoResume ? 1 : 0);
    fprintf(f, "fullscr=%u\n", data.fullscreenSec);

    fclose(f);
    Serial.println("[SETTINGS] Saved settings to /sdcard/settings.cfg");
    return true;
}

void SettingsManager::cycleLanguage() {
    data.language = (data.language == LANG_EN) ? LANG_TR : LANG_EN;
}

void SettingsManager::cycleRepeat() {
    data.repeatMode = (data.repeatMode + 1) % 3;
}

void SettingsManager::cycleGameMode() {
    data.gameMode = (data.gameMode + 1) % GAME_SET_COUNT;
}

void SettingsManager::cyclePlaylistView() {
    data.playlistView = (data.playlistView + 1) % PL_VIEW_COUNT;
}

void SettingsManager::cycleDefaultVolume() {
    const size_t n = sizeof(VOL_STEPS) / sizeof(VOL_STEPS[0]);
    for (size_t i = 0; i < n; i++) {
        if (VOL_STEPS[i] == data.defaultVolume) {
            data.defaultVolume = VOL_STEPS[(i + 1) % n];
            return;
        }
    }
    data.defaultVolume = 60;
}

void SettingsManager::cycleAutoOff() {
    const size_t n = sizeof(AUTOOFF_STEPS) / sizeof(AUTOOFF_STEPS[0]);
    for (size_t i = 0; i < n; i++) {
        if (AUTOOFF_STEPS[i] == data.autoOffMinutes) {
            data.autoOffMinutes = AUTOOFF_STEPS[(i + 1) % n];
            return;
        }
    }
    data.autoOffMinutes = 30;
}

void SettingsManager::cycleAutoFade() {
    data.autoFadeVolume = !data.autoFadeVolume;
}

void SettingsManager::cycleScanFolder() {
    data.scanFolder = (data.scanFolder + 1) % SCAN_COUNT;
}

void SettingsManager::cycleMenuTimeout() {
    const size_t n = sizeof(TIMEOUT_STEPS) / sizeof(TIMEOUT_STEPS[0]);
    for (size_t i = 0; i < n; i++) {
        if (TIMEOUT_STEPS[i] == data.startMenuTimeout) {
            data.startMenuTimeout = TIMEOUT_STEPS[(i + 1) % n];
            return;
        }
    }
    data.startMenuTimeout = 5;
}

void SettingsManager::cycleAutoResume() {
    data.autoResume = !data.autoResume;
}

void SettingsManager::cycleFullscreenSec() {
    const size_t n = sizeof(FULLSCR_STEPS) / sizeof(FULLSCR_STEPS[0]);
    for (size_t i = 0; i < n; i++) {
        if (FULLSCR_STEPS[i] == data.fullscreenSec) {
            data.fullscreenSec = FULLSCR_STEPS[(i + 1) % n];
            return;
        }
    }
    data.fullscreenSec = 30;
}

const char* SettingsManager::getLanguageLabel() const {
    return isTurkish() ? "Türkçe" : "English";
}

const char* SettingsManager::getRepeatLabel() const {
    if (isTurkish()) {
        switch (data.repeatMode) {
            case 0: return "Tümü (ALL)";
            case 1: return "Şarkı (ONE)";
            default: return "Yok (OFF)";
        }
    } else {
        switch (data.repeatMode) {
            case 0: return "All (ALL)";
            case 1: return "Track (ONE)";
            default: return "None (OFF)";
        }
    }
}

const char* SettingsManager::getGameModeLabel() const {
    if (isTurkish()) {
        switch (data.gameMode) {
            case GAME_SET_OFF:          return "Kapalı";
            case GAME_SET_AUTO:         return "Tümü (Sıra ile)";
            case GAME_SET_GAMES_CYCLE:  return "Oyunlar (Sıra ile)";
            case GAME_SET_AUDIO_CYCLE:  return "Ses Görs. (Sıra ile)";
            case GAME_SET_SCENES_CYCLE: return "Animasyon (Sıra ile)";
            case GAME_SET_DINO:         return "Dino Run";
            case GAME_SET_GALAGA:       return "Galaga";
            case GAME_SET_PACMAN:       return "Pac-Man";
            case GAME_SET_VU:           return "Stereo VU Metre";
            case GAME_SET_SPECTRUM:     return "Spektrum Analizi";
            case GAME_SET_SCOPE:        return "Osiloskop";
            case GAME_SET_STARRY:       return "Yıldızlı Gece";
            case GAME_SET_CAMP:         return "Ay Orman Kampı";
            case GAME_SET_FIREPLACE:    return "Şömine";
            case GAME_SET_RAINY_CAT:    return "Pencere & Kedi";
            case GAME_SET_RAINDROPS:    return "Yağmur Damlaları";
            case GAME_SET_SAILBOATS:    return "Dağ & Yelkenliler";
            case GAME_SET_WINDY:        return "Rüzgarlı Orman";
            case GAME_SET_COFFEE:       return "Kahve & Buhar";
            case GAME_SET_CASSETTE:     return "Kaset Çalar";
            case GAME_SET_VINYL:        return "Plak (Pikap)";
            default:                    return "Tümü (Sıra ile)";
        }
    } else {
        switch (data.gameMode) {
            case GAME_SET_OFF:          return "Off";
            case GAME_SET_AUTO:         return "All (Cycle)";
            case GAME_SET_GAMES_CYCLE:  return "Games (Cycle)";
            case GAME_SET_AUDIO_CYCLE:  return "Audio (Cycle)";
            case GAME_SET_SCENES_CYCLE: return "Scenes (Cycle)";
            case GAME_SET_DINO:         return "Dino Run";
            case GAME_SET_GALAGA:       return "Galaga";
            case GAME_SET_PACMAN:       return "Pac-Man";
            case GAME_SET_VU:           return "Stereo VU Meter";
            case GAME_SET_SPECTRUM:     return "Spectrum Analyzer";
            case GAME_SET_SCOPE:        return "Oscilloscope";
            case GAME_SET_STARRY:       return "Starry Night";
            case GAME_SET_CAMP:         return "Moonlight Camp";
            case GAME_SET_FIREPLACE:    return "Fireplace";
            case GAME_SET_RAINY_CAT:    return "Rainy Window Cat";
            case GAME_SET_RAINDROPS:    return "Raindrops";
            case GAME_SET_SAILBOATS:    return "Sea & Sailboats";
            case GAME_SET_WINDY:        return "Windy Forest";
            case GAME_SET_COFFEE:       return "Steaming Coffee";
            case GAME_SET_CASSETTE:     return "Cassette Deck";
            case GAME_SET_VINYL:        return "Vinyl Record";
            default:                    return "All (Cycle)";
        }
    }
}

const char* SettingsManager::getPlaylistViewLabel() const {
    if (isTurkish()) {
        switch (data.playlistView) {
            case PL_VIEW_OFF:          return "Kapalı";
            case PL_VIEW_TOP:          return "Üstte (Sağda)";
            case PL_VIEW_REPLACE_GAME: return "Oyun Yerine";
            default:                   return "Üstte";
        }
    } else {
        switch (data.playlistView) {
            case PL_VIEW_OFF:          return "Off";
            case PL_VIEW_TOP:          return "Top (Right)";
            case PL_VIEW_REPLACE_GAME: return "Replace Game";
            default:                   return "Top (Right)";
        }
    }
}

const char* SettingsManager::getScanFolderLabel() const {
    switch (data.scanFolder) {
        case SCAN_MP3:   return "/mp3";
        case SCAN_AUDIO: return "/audio";
        case SCAN_MUSIC: return "/music";
        case SCAN_ROOT:  return "SD Root";
        case SCAN_ALL:   return isTurkish() ? "Tümü" : "All";
        default:         return isTurkish() ? "Tümü" : "All";
    }
}
