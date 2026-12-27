get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
include(${REPO_ROOT}/core/sources.cmake)
include(${REPO_ROOT}/platform/esp_idf/sources.cmake)

# lvgl comes from idf_component.yml (dependencies there are added automatically)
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
        esp_lcd
        esp_driver_spi
        esp_driver_gpio
        esp_timer
        spi_flash
)
