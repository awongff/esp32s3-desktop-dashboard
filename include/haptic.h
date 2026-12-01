#pragma once
#include <Arduino.h>

enum class HapticPattern : uint8_t { CLICK, TOGGLE, SOFT, ERROR, PULSE };

class HapticEngine {
public:
    void begin(uint8_t pin);
    void trigger(HapticPattern p);  // safe to call from anywhere

private:
    static void task(void* arg);
    uint8_t _pin = 0;
    QueueHandle_t _queue = nullptr;
};