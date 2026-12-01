#include "haptic.h"

struct Step { bool on; uint16_t ms; };
struct Pattern { const Step* steps; uint8_t count; };

// erms need ~100ms+ to spin up, ~80ms+ gaps so pulses feel separate
// maxed-ish for an erm, any longer just turns into a lazy buzz
static const Step CLICK_S[]  = {{1, 220}};
static const Step TOGGLE_S[] = {{1, 200}, {0, 100}, {1, 230}};
static const Step SOFT_S[]   = {{1, 170}};
static const Step ERROR_S[]  = {{1, 240}, {0, 120}, {1, 240}, {0, 120}, {1, 240}};
static const Step PULSE_S[]  = {{1, 120}, {0, 70}, {1, 200}};

#define PAT(a) {a, sizeof(a) / sizeof(a[0])}
static const Pattern PATTERNS[] = {PAT(CLICK_S), PAT(TOGGLE_S), PAT(SOFT_S), PAT(ERROR_S), PAT(PULSE_S)};

void HapticEngine::begin(uint8_t pin) {
    _pin = pin;
    pinMode(_pin, OUTPUT);
    digitalWrite(_pin, LOW);

    // queue of 1 + overwrite = latest tap wins, no pile-ups when spam tapping
    _queue = xQueueCreate(1, sizeof(HapticPattern));
    xTaskCreatePinnedToCore(task, "haptic", 2048, this, 2, nullptr, 0);
}

void HapticEngine::trigger(HapticPattern p) {
    if (_queue) xQueueOverwrite(_queue, &p);
}

void HapticEngine::task(void* arg) {
    auto* self = static_cast<HapticEngine*>(arg);
    HapticPattern p;
    for (;;) {
        // sleeps until a pattern arrives, zero cpu when idle
        if (xQueueReceive(self->_queue, &p, portMAX_DELAY) != pdTRUE) continue;

        const Pattern& pat = PATTERNS[static_cast<uint8_t>(p)];
        for (uint8_t i = 0; i < pat.count; i++) {
            digitalWrite(self->_pin, pat.steps[i].on);
            vTaskDelay(pdMS_TO_TICKS(pat.steps[i].ms));
        }
        digitalWrite(self->_pin, LOW);  // always end off, no stuck motor
    }
}