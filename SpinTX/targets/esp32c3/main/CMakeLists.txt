get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
include(${REPO_ROOT}/core/sources.cmake)
include(${REPO_ROOT}/platform/esp_idf/sources.cmake)

idf_component_register(
    SRCS
        "main.c"
        ${CORE_SRCS}
        ${PLATFORM_SRCS}
    INCLUDE_DIRS
        ${CORE_INCLUDE_DIRS}
        ${PLATFORM_INCLUDE_DIRS}
    PRIV_REQUIRES
        bt
        nvs_flash
        esp_driver_i2c
    REQUIRES
        esp_driver_gpio
        esp_driver_uart
        esp_driver_spi
        spi_flash
        esp_partition
        joltwallet__littlefs
        esp_adc
        aht
        dps310
        rc_ble
)