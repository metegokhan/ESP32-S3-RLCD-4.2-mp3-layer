#include "buttons.h"

ButtonManager Buttons;

#define LONG_PRESS_MS       450
#define MULTI_CLICK_WINDOW  320

ButtonManager::ButtonManager() {
    btnPrev  = {PIN_BTN_PREV,  HIGH, HIGH, 0, 0, 0};
    btnPause = {PIN_BTN_PAUSE, HIGH, HIGH, 0, 0, 0};
    btnNext  = {PIN_BTN_NEXT,  HIGH, HIGH, 0, 0, 0};
}

void ButtonManager::begin() {
    pinMode(PIN_BTN_PREV, INPUT_PULLUP);
    pinMode(PIN_BTN_NEXT, INPUT_PULLUP);
    pinMode(PIN_BTN_PAUSE, INPUT_PULLUP);
}

ButtonEvent ButtonManager::checkEvents() {
    unsigned long now = millis();

    // -------------------------------------------------------------------------
    // 1. BOOT BUTTON (GPIO 0): Single=Next/Prev, Double=Vol Up/Down, Long=Play/Pause
    // -------------------------------------------------------------------------
    static unsigned long prevPressStart = 0;
    static unsigned long lastPrevReleaseTime = 0;
    static uint8_t prevPressCount = 0;
    static bool prevLongHandled = false;

    bool prevReading = digitalRead(PIN_BTN_PREV);
    if (prevReading != btnPrev.lastState) {
        btnPrev.lastDebounceTime = now;
    }
    if ((now - btnPrev.lastDebounceTime) > BUTTON_DEBOUNCE_MS) {
        if (prevReading != btnPrev.debouncedState) {
            btnPrev.debouncedState = prevReading;
            if (btnPrev.debouncedState == LOW) { // Pressed down
                prevPressStart = now;
                prevLongHandled = false;
                prevPressCount++;
                lastPrevReleaseTime = now;
            } else { // Released (HIGH)
                if (prevLongHandled) {
                    prevPressCount = 0;
                }
            }
        }
    }
    btnPrev.lastState = prevReading;

    if (btnPrev.debouncedState == HIGH) {
        prevLongHandled = false;
    }

    if (btnPrev.debouncedState == LOW && !prevLongHandled && (now - prevPressStart >= LONG_PRESS_MS)) {
        prevLongHandled = true;
        prevPressCount = 0;
        return BTN_PAUSE_CLICK;
    }

    if (prevPressCount > 0 && !prevLongHandled && btnPrev.debouncedState == HIGH && (now - lastPrevReleaseTime > MULTI_CLICK_WINDOW)) {
        uint8_t count = prevPressCount;
        prevPressCount = 0;
        if (count >= 3) return BTN_PREV_TRIPLE_CLICK;
        if (count == 2) return BTN_PREV_DOUBLE_CLICK;
        return BTN_PREV_CLICK;
    }

    // -------------------------------------------------------------------------
    // 2. KEY BUTTON (GPIO 18): 1x=Click, 2x=Vol, 3x=Repeat Mode, Long=Play/Pause
    // -------------------------------------------------------------------------
    static unsigned long nextPressStart = 0;
    static unsigned long lastNextReleaseTime = 0;
    static uint8_t nextPressCount = 0;
    static bool nextLongHandled = false;

    bool nextReading = digitalRead(PIN_BTN_NEXT);
    if (nextReading != btnNext.lastState) {
        btnNext.lastDebounceTime = now;
    }
    if ((now - btnNext.lastDebounceTime) > BUTTON_DEBOUNCE_MS) {
        if (nextReading != btnNext.debouncedState) {
            btnNext.debouncedState = nextReading;
            if (nextReading == LOW) { // Pressed down
                nextPressStart = now;
                nextLongHandled = false;
                nextPressCount++;
                lastNextReleaseTime = now;
            } else { // Released (HIGH)
                if (nextLongHandled) {
                    nextPressCount = 0;
                }
            }
        }
    }
    btnNext.lastState = nextReading;

    if (btnNext.debouncedState == HIGH) {
        nextLongHandled = false;
    }

    if (btnNext.debouncedState == LOW && !nextLongHandled && (now - nextPressStart >= LONG_PRESS_MS)) {
        nextLongHandled = true;
        nextPressCount = 0;
        return BTN_PAUSE_CLICK;
    }

    if (nextPressCount > 0 && !nextLongHandled && btnNext.debouncedState == HIGH && (now - lastNextReleaseTime > MULTI_CLICK_WINDOW)) {
        uint8_t count = nextPressCount;
        nextPressCount = 0;
        if (count >= 3) return BTN_NEXT_TRIPLE_CLICK;
        if (count == 2) return BTN_NEXT_DOUBLE_CLICK;
        return BTN_NEXT_CLICK;
    }

    return BTN_NONE;
}
