#include "buttons.h"

ButtonManager Buttons;

#define LONG_PRESS_MS       400
#define MULTI_CLICK_WINDOW  240
#define MENU_DEBOUNCE_MS    15

static unsigned long prevPressStart = 0;
static unsigned long lastPrevReleaseTime = 0;
static uint8_t prevPressCount = 0;
static bool prevLongHandled = false;

static unsigned long nextPressStart = 0;
static unsigned long lastNextReleaseTime = 0;
static uint8_t nextPressCount = 0;
static bool nextLongHandled = false;

ButtonManager::ButtonManager() {
    btnPrev  = {PIN_BTN_PREV,  HIGH, HIGH, 0, 0, 0};
    btnPause = {PIN_BTN_PAUSE, HIGH, HIGH, 0, 0, 0};
    btnNext  = {PIN_BTN_NEXT,  HIGH, HIGH, 0, 0, 0};
}

void ButtonManager::begin() {
    pinMode(PIN_BTN_PREV, INPUT_PULLUP);
    pinMode(PIN_BTN_NEXT, INPUT_PULLUP);
    pinMode(PIN_BTN_PAUSE, INPUT_PULLUP);
    delay(5);
    resetState();
}

void ButtonManager::resetState() {
    unsigned long now = millis();
    bool p = digitalRead(PIN_BTN_PREV);
    bool n = digitalRead(PIN_BTN_NEXT);
    btnPrev.lastState = p;
    btnPrev.debouncedState = p;
    btnPrev.lastDebounceTime = now;
    btnNext.lastState = n;
    btnNext.debouncedState = n;
    btnNext.lastDebounceTime = now;

    prevPressCount = 0;
    prevLongHandled = (p == LOW);
    nextPressCount = 0;
    nextLongHandled = (n == LOW);
}

ButtonEvent ButtonManager::checkEvents(bool menuMode) {
    unsigned long now = millis();
    unsigned long debounceMs = menuMode ? MENU_DEBOUNCE_MS : BUTTON_DEBOUNCE_MS;

    // -------------------------------------------------------------------------
    // 1. RIGHT PHYSICAL BUTTON (BOOT / GPIO 0)
    // -------------------------------------------------------------------------
    bool prevReading = digitalRead(PIN_BTN_PREV);
    if (prevReading != btnPrev.lastState) {
        btnPrev.lastDebounceTime = now;
    }
    if ((now - btnPrev.lastDebounceTime) >= debounceMs) {
        if (prevReading != btnPrev.debouncedState) {
            btnPrev.debouncedState = prevReading;
            if (btnPrev.debouncedState == LOW) { // Pressed down
                prevPressStart = now;
                prevLongHandled = false;
                if (!menuMode) {
                    prevPressCount++;
                    lastPrevReleaseTime = now;
                }
            } else { // Released (HIGH)
                if (menuMode) {
                    if (!prevLongHandled) {
                        btnPrev.lastState = prevReading;
                        return BTN_PREV_CLICK; // Instant 0ms menu navigation!
                    }
                    prevLongHandled = false;
                } else {
                    if (prevLongHandled) {
                        prevPressCount = 0;
                    }
                }
            }
        }
    }
    btnPrev.lastState = prevReading;

    if (!menuMode && btnPrev.debouncedState == HIGH) {
        prevLongHandled = false;
    }

    if (btnPrev.debouncedState == LOW && !prevLongHandled && (now - prevPressStart >= LONG_PRESS_MS)) {
        prevLongHandled = true;
        prevPressCount = 0;
        return BTN_PAUSE_CLICK;
    }

    if (!menuMode && prevPressCount > 0 && !prevLongHandled && btnPrev.debouncedState == HIGH && (now - lastPrevReleaseTime > MULTI_CLICK_WINDOW)) {
        uint8_t count = prevPressCount;
        prevPressCount = 0;
        if (count >= 3) return BTN_PREV_TRIPLE_CLICK;
        if (count == 2) return BTN_PREV_DOUBLE_CLICK;
        return BTN_PREV_CLICK;
    }

    // -------------------------------------------------------------------------
    // 2. LEFT PHYSICAL BUTTON (KEY / GPIO 18)
    // -------------------------------------------------------------------------
    bool nextReading = digitalRead(PIN_BTN_NEXT);
    if (nextReading != btnNext.lastState) {
        btnNext.lastDebounceTime = now;
    }
    if ((now - btnNext.lastDebounceTime) >= debounceMs) {
        if (nextReading != btnNext.debouncedState) {
            btnNext.debouncedState = nextReading;
            if (nextReading == LOW) { // Pressed down
                nextPressStart = now;
                nextLongHandled = false;
                if (!menuMode) {
                    nextPressCount++;
                    lastNextReleaseTime = now;
                }
            } else { // Released (HIGH)
                if (menuMode) {
                    if (!nextLongHandled) {
                        btnNext.lastState = nextReading;
                        return BTN_NEXT_CLICK; // Instant 0ms menu navigation!
                    }
                    nextLongHandled = false;
                } else {
                    if (nextLongHandled) {
                        nextPressCount = 0;
                    }
                }
            }
        }
    }
    btnNext.lastState = nextReading;

    if (!menuMode && btnNext.debouncedState == HIGH) {
        nextLongHandled = false;
    }

    if (btnNext.debouncedState == LOW && !nextLongHandled && (now - nextPressStart >= LONG_PRESS_MS)) {
        nextLongHandled = true;
        nextPressCount = 0;
        return BTN_PAUSE_CLICK;
    }

    if (!menuMode && nextPressCount > 0 && !nextLongHandled && btnNext.debouncedState == HIGH && (now - lastNextReleaseTime > MULTI_CLICK_WINDOW)) {
        uint8_t count = nextPressCount;
        nextPressCount = 0;
        if (count >= 3) return BTN_NEXT_TRIPLE_CLICK;
        if (count == 2) return BTN_NEXT_DOUBLE_CLICK;
        return BTN_NEXT_CLICK;
    }

    return BTN_NONE;
}
