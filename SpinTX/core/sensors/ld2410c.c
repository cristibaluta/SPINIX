#include "ld2410c.h"

#include "hal_gpio.h"

bool configure_presence_sensor(void) {
    return hal_gpio_input_init(HAL_PIN_PRESENCE) == HAL_OK;
}

int get_presence_level(void) {
    return hal_gpio_read(HAL_PIN_PRESENCE);
}
