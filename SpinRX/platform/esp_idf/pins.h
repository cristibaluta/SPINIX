#pragma once

// SpinRX board (ESP32-C3) wiring.

// e-paper (SSD1681, 200x200), SPI2
#define PIN_EPD_CLK   2
#define PIN_EPD_MOSI  4
#define PIN_EPD_CS    10
#define PIN_EPD_DC    3
#define PIN_EPD_RST   1
#define PIN_EPD_BUSY  0

#define PIN_BUTTON    9  // to GND when pressed; also the BOOT strap pin

// Wired but not used yet
#define PIN_I2C_SDA   5
#define PIN_I2C_SCL   6
#define PIN_LED       8
