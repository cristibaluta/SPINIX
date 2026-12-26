#pragma once

// I2C
#define PIN_I2C_SDA     5
#define PIN_I2C_SCL     6

// SPI (e-ink display)
#define PIN_SPI_CLK     4
#define PIN_SPI_MOSI    7
#define PIN_SPI_CS      10
#define PIN_SPI_DC      3
#define PIN_SPI_RST     1
#define PIN_SPI_BUSY    0

// Buttons
#define PIN_BUTTON      9

// LED
// PIN_LED and PIN_LED_RGB are the same pin: the on-board WS2812 is driven by
// task_rgb_led through RMT, so nothing else may drive GPIO 8 as a plain output.
#define PIN_LED         8
#define PIN_LED_RGB     8

// UART (GPS)
#define PIN_GPS_TX      21
#define PIN_GPS_RX      20

// Hall sensors
// -1 = not connected. GPIO 0 is already PIN_SPI_BUSY; pick free pins when wiring.
#define PIN_HALL_WHEEL  -1
#define PIN_HALL_CRANK  -1

// Flash
#define PIN_FLASH_CS    2