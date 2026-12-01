#pragma once
#include <Arduino.h>

class TouchGT911 {
public:
    bool begin(int sda, int scl, int rst, int irq, uint8_t addr = 0x5D);
    bool read(uint16_t& x, uint16_t& y);

private:
    uint8_t _addr = 0x5D;
    void writeReg(uint16_t reg, uint8_t val);
    bool readRegs(uint16_t reg, uint8_t* buf, size_t len);
};