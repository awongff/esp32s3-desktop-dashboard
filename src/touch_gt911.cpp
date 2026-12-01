#include "touch_gt911.h"
#include "pins.h"
#include <Wire.h>

bool TouchGT911::begin(int sda, int scl, int rst, int irq, uint8_t addr) {
    _addr = addr;

    // GT911 address selection reset sequence (0x5D when INT is LOW during RST rising edge)
    pinMode(irq, OUTPUT);
    pinMode(rst, OUTPUT);
    digitalWrite(irq, LOW);
    digitalWrite(rst, LOW);
    delay(15);
    digitalWrite(rst, HIGH);
    delay(10);
    pinMode(irq, INPUT);
    delay(50);

    Wire.begin(sda, scl, 400000);

    uint8_t id[4] = {0};
    if (!readRegs(0x8140, id, 4)) {
        return false;
    }
    return true;
}

void TouchGT911::writeReg(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(val);
    Wire.endTransmission();
}

bool TouchGT911::readRegs(uint16_t reg, uint8_t* buf, size_t len) {
    Wire.beginTransmission(_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;

    size_t got = Wire.requestFrom(_addr, (uint8_t)len);
    if (got != len) return false;
    for (size_t i = 0; i < len; i++) {
        buf[i] = Wire.read();
    }
    return true;
}

bool TouchGT911::read(uint16_t& x, uint16_t& y) {
    uint8_t status = 0;
    if (!readRegs(0x814E, &status, 1)) return false;

    bool ready = (status & 0x80) != 0;
    uint8_t points = status & 0x0F;

    if (!ready) return false;

    if (points == 0) {
        writeReg(0x814E, 0);
        return false;
    }

    uint8_t data[4] = {0};
    bool ok = readRegs(0x8150, data, 4);
    writeReg(0x814E, 0);

    if (!ok) return false;

    x = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
    y = (uint16_t)data[2] | ((uint16_t)data[3] << 8);

    if (x >= LCD_WIDTH)  x = LCD_WIDTH - 1;
    if (y >= LCD_HEIGHT) y = LCD_HEIGHT - 1;
    return true;
}