#include "buttons.h"

ButtonManager Buttons;

#define LONG_PRESS_MS  450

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
    // 1. BOOT BUTTON (GPIO 0): Single=Prev, Double=Vol Down, Long Press=Play/Pause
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
                    prevPressCount = 0; // Reset after long press release
                }
            }
        }
    }
    btnPrev.lastState = prevReading;

    // Reset long-handled flag once button is fully released
    if (btnPrev.debouncedState == HIGH) {
        prevLongHandled = false;
    }

    // Trigger Long Press ONCE while held down, then lock out until button release!
    if (btnPrev.debouncedState == LOW && !prevLongHandled && (now - prevPressStart >= LONG_PRESS_MS)) {
        prevLongHandled = true;
        prevPressCount = 0;
        return BTN_PAUSE_CLICK; // Trigger Play/Pause ONCE
    }

    // Process Single & Double Clicks only if long press was NOT triggered
    if (prevPressCount > 0 && !prevLongHandled && btnPrev.debouncedState == HIGH && (now - lastPrevReleaseTime > DOUBLE_CLICK_MS)) {
        if (prevPressCount >= 2) {
            prevPressCount = 0;
            return BTN_PREV_DOUBLE_CLICK;
        } else {
            prevPressCount = 0;
            return BTN_PREV_CLICK;
        }
    }

    // -------------------------------------------------------------------------
    // 2. KEY BUTTON (GPIO 18): Single=Next, Double=Vol Up, Long Press=Play/Pause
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
                    nextPressCount = 0; // Reset after long press release
                }
            }
        }
    }
    btnNext.lastState = nextReading;

    // Reset long-handled flag once button is fully released
    if (btnNext.debouncedState == HIGH) {
        nextLongHandled = false;
    }

    // Trigger Long Press ONCE while held down, then lock out until button release!
    if (btnNext.debouncedState == LOW && !nextLongHandled && (now - nextPressStart >= LONG_PRESS_MS)) {
        nextLongHandled = true;
        nextPressCount = 0;
        return BTN_PAUSE_CLICK; // Trigger Play/Pause ONCE
    }

    // Process Single & Double Clicks only if long press was NOT triggered
    if (nextPressCount > 0 && !nextLongHandled && btnNext.debouncedState == HIGH && (now - lastNextReleaseTime > DOUBLE_CLICK_MS)) {
        if (nextPressCount >= 2) {
            nextPressCount = 0;
            return BTN_NEXT_DOUBLE_CLICK;
        } else {
            nextPressCount = 0;
            return BTN_NEXT_CLICK;
        }
    }

    return BTN_NONE;
}
