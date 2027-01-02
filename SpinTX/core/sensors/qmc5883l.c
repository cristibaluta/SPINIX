#include "qmc5883l.h"

#include "hal_i2c.h"
#include "hal_os.h"

#define ADDR 0x0D

#define REG_DATA    0x00  // X, Y, Z, little endian, then the status register
#define REG_CTRL1   0x09
#define REG_CTRL2   0x0A
#define REG_PERIOD  0x0B
#define REG_CHIP_ID 0x0D

#define CHIP_ID          0xFF
#define STATUS_OVL       0x02
#define CTRL2_SOFT_RST   0x80
#define PERIOD_RECOMMEND 0x01
// Oversampling 512, +-8 G, 10 Hz, continuous
#define CTRL1_CONTINUOUS 0x11

static int write_reg(uint8_t reg, uint8_t value) {
    const uint8_t buf[2] = {reg, value};
    return hal_i2c_write(ADDR, buf, sizeof(buf));
}

static int read_regs(uint8_t reg, uint8_t *buf, size_t len) {
    return hal_i2c_write_read(ADDR, &reg, 1, buf, len);
}

bool qmc5883l_init(void) {
    uint8_t id = 0;
    if (read_regs(REG_CHIP_ID, &id, 1) != HAL_OK || id != CHIP_ID) return false;
    if (write_reg(REG_CTRL2, CTRL2_SOFT_RST) != HAL_OK) return false;
    hal_sleep_ms(10);
    return write_reg(REG_PERIOD, PERIOD_RECOMMEND) == HAL_OK &&
           write_reg(REG_CTRL1, CTRL1_CONTINUOUS) == HAL_OK;
}

int qmc5883l_read(int16_t xyz[3]) {
    uint8_t buf[7];
    int err = read_regs(REG_DATA, buf, sizeof(buf));
    if (err != HAL_OK) return err;
    if (buf[6] & STATUS_OVL) return HAL_ERR_IO;
    for (int i = 0; i < 3; i++) {
        xyz[i] = (int16_t)(buf[2 * i] | (buf[2 * i + 1] << 8));
    }
    return HAL_OK;
}
