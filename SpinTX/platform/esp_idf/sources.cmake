# ESP-IDF platform sources. Defines PLATFORM_SRCS and PLATFORM_INCLUDE_DIRS.

set(PLATFORM_DIR ${CMAKE_CURRENT_LIST_DIR})

set(PLATFORM_SRCS
    ${PLATFORM_DIR}/platform.c
    ${PLATFORM_DIR}/board_pins.c
    ${PLATFORM_DIR}/hal_battery.c
    ${PLATFORM_DIR}/hal_ble.c
    ${PLATFORM_DIR}/hal_os.c
    ${PLATFORM_DIR}/hal_gpio.c
    ${PLATFORM_DIR}/hal_i2c.c
    ${PLATFORM_DIR}/hal_power.c
    ${PLATFORM_DIR}/hal_uart.c
    ${PLATFORM_DIR}/hal_kv.c
    ${PLATFORM_DIR}/hal_fs.c
    ${PLATFORM_DIR}/hal_led.c
    ${PLATFORM_DIR}/sensors.c
)

set(PLATFORM_INCLUDE_DIRS
    ${PLATFORM_DIR}
)
