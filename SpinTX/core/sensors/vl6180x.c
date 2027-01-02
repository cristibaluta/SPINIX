#include "vl6180x.h"

#include "hal_i2c.h"

#define ADDR 0x29

// 16-bit register addresses
#define REG_MODEL_ID                  0x000
#define REG_SYSTEM_INTERRUPT_CLEAR    0x015
#define REG_SYSTEM_FRESH_OUT_OF_RESET 0x016
#define REG_SYSRANGE_START            0x018
#define REG_SYSRANGE_INTERMEASUREMENT 0x01B
#define REG_SYSRANGE_MAX_CONVERGENCE  0x01C
#define REG_RESULT_RANGE_STATUS       0x04D
#define REG_RESULT_INTERRUPT_STATUS   0x04F
#define REG_RESULT_RANGE_VAL          0x062

#define MODEL_ID              0xB4
#define RANGE_DEVICE_READY    0x01
#define RANGE_START_CONTINUOUS 0x03
#define INTERRUPT_NEW_SAMPLE  0x04
#define CLEAR_ALL_INTERRUPTS  0x07
// One measurement every (n + 1) * 10 ms. A measurement takes about 3.2 ms + up to the
// max convergence time + the averaging time (set below): it must fit in the period.
#define INTERMEASUREMENT_10MS 0x00
#define MAX_CONVERGENCE_MS    4

// ST application note AN4545, "mandatory" private settings, then the recommended
// public ones (averaging shortened to 8 samples, ~1.8 ms, for a 10 ms period;
// interrupt status on new range sample).
static const struct {
    uint16_t reg;
    uint8_t value;
} s_settings[] = {
    {0x0207, 0x01}, {0x0208, 0x01}, {0x0096, 0x00}, {0x0097, 0xfd}, {0x00e3, 0x00},
    {0x00e4, 0x04}, {0x00e5, 0x02}, {0x00e6, 0x01}, {0x00e7, 0x03}, {0x00f5, 0x02},
    {0x00d9, 0x05}, {0x00db, 0xce}, {0x00dc, 0x03}, {0x00dd, 0xf8}, {0x009f, 0x00},
    {0x00a3, 0x3c}, {0x00b7, 0x00}, {0x00bb, 0x3c}, {0x00b2, 0x09}, {0x00ca, 0x09},
    {0x0198, 0x01}, {0x01b0, 0x17}, {0x01ad, 0x00}, {0x00ff, 0x05}, {0x0100, 0x05},
    {0x0199, 0x05}, {0x01a6, 0x1b}, {0x01ac, 0x3e}, {0x01a7, 0x1f}, {0x0030, 0x00},

    {0x0011, 0x10},  // GPIO1: interrupt output, active low (not wired)
    {0x010a, 0x08},  // readout averaging period
    {0x003f, 0x46},  // ALS analogue gain
    {0x0031, 0xff},  // recalibrate temperature every 255 measurements
    {0x0040, 0x63},  // ALS integration time 100 ms
    {0x002e, 0x01},  // calibrate temperature now
    {0x0014, INTERRUPT_NEW_SAMPLE},
};

static int write_reg(uint16_t reg, uint8_t value) {
    const uint8_t buf[3] = {(uint8_t)(reg >> 8), (uint8_t)reg, value};
    return hal_i2c_write(ADDR, buf, sizeof(buf));
}

static int read_reg(uint16_t reg, uint8_t *value) {
    const uint8_t addr[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return hal_i2c_write_read(ADDR, addr, sizeof(addr), value, 1);
}

bool vl6180x_init(void) {
    uint8_t value = 0;
    if (read_reg(REG_MODEL_ID, &value) != HAL_OK || value != MODEL_ID) return false;

    if (read_reg(REG_SYSTEM_FRESH_OUT_OF_RESET, &value) != HAL_OK) return false;
    if (value == 1) {
        for (size_t i = 0; i < sizeof(s_settings) / sizeof(s_settings[0]); i++) {
            if (write_reg(s_settings[i].reg, s_settings[i].value) != HAL_OK) return false;
        }
        if (write_reg(REG_SYSTEM_FRESH_OUT_OF_RESET, 0) != HAL_OK) return false;
    }

    // Not ready: still measuring, set up before a reset that kept the sensor powered
    if (read_reg(REG_RESULT_RANGE_STATUS, &value) != HAL_OK) return false;
    if (!(value & RANGE_DEVICE_READY)) return true;

    return write_reg(REG_SYSRANGE_INTERMEASUREMENT, INTERMEASUREMENT_10MS) == HAL_OK &&
           write_reg(REG_SYSRANGE_MAX_CONVERGENCE, MAX_CONVERGENCE_MS) == HAL_OK &&
           write_reg(REG_SYSRANGE_START, RANGE_START_CONTINUOUS) == HAL_OK;
}

int vl6180x_read(uint8_t *mm) {
    uint8_t irq = 0;
    int err = read_reg(REG_RESULT_INTERRUPT_STATUS, &irq);
    if (err != HAL_OK) return err;
    if ((irq & 0x07) != INTERRUPT_NEW_SAMPLE) return HAL_ERR_TIMEOUT;

    uint8_t status = 0, range = 0;
    err = read_reg(REG_RESULT_RANGE_STATUS, &status);
    if (err == HAL_OK) err = read_reg(REG_RESULT_RANGE_VAL, &range);
    if (err == HAL_OK) err = write_reg(REG_SYSTEM_INTERRUPT_CLEAR, CLEAR_ALL_INTERRUPTS);
    if (err != HAL_OK) return err;

    // Error code in bits 7:4; 0 is a good measurement
    *mm = (status >> 4) == 0 ? range : VL6180X_NO_TARGET;
    return HAL_OK;
}
