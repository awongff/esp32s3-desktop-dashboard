#pragma once

// Display: NV3041A QSPI (480x272)
#define LCD_WIDTH   480
#define LCD_HEIGHT  272
#define LCD_CS      45
#define LCD_SCK     47
#define LCD_D0      21
#define LCD_D1      48
#define LCD_D2      40
#define LCD_D3      39
#define LCD_BL      1

// Touch: GT911 Capacitive (I2C)
#define TOUCH_SDA   8
#define TOUCH_SCL   4
#define TOUCH_INT   3
#define TOUCH_RST   38
#define TOUCH_ADDR  0x5D

// External PWM Haptic Vibration Motor Module
#define HAPTIC_PIN  17