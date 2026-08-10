#ifndef BUTTONS_H
#define BUTTONS_H

#include "config.h"

enum ButtonEvent {
    BTN_NONE = 0,
    BTN_PREV_CLICK,
    BTN_PREV_DOUBLE_CLICK,
    BTN_PREV_TRIPLE_CLICK,
    BTN_PREV_LONG_PRESS,
    BTN_PAUSE_CLICK,
    BTN_NEXT_CLICK,
    BTN_NEXT_DOUBLE_CLICK,
    BTN_NEXT_TRIPLE_CLICK,
    BTN_NEXT_LONG_PRESS
};

class ButtonManager {
private:
    struct ButtonState {
        uint8_t pin;
        bool lastState;
        bool debouncedState;
        unsigned long lastDebounceTime;
        unsigned long lastPressTime;
        uint8_t clickCount;
    };

    ButtonState btnPrev;
    ButtonState btnPause;
    ButtonState btnNext;

public:
    ButtonManager();
    void begin();
    
    // Non-blocking update method returns single, double, triple or long press events
    ButtonEvent checkEvents();
};

extern ButtonManager Buttons;

#endif // BUTTONS_H
