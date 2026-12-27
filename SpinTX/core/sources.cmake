# Portable application sources, shared by every target build.
# Included from each target's CMake; defines:
#   CORE_PORTABLE_SRCS  files that use only hal/*.h + the C library (built by every target)
#   CORE_SRCS           all core files; adds the ones that need BLE, which is ESP-only until Phase 2
#   CORE_INCLUDE_DIRS   core + hal include dirs

set(CORE_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(HAL_DIR "${CORE_DIR}/../hal" ABSOLUTE)

set(CORE_PORTABLE_SRCS
    ${CORE_DIR}/hal_err.c
    ${CORE_DIR}/data.c
    ${CORE_DIR}/settings.c
    ${CORE_DIR}/sensors/hall.c
    ${CORE_DIR}/sensors/ld2410c.c
    ${CORE_DIR}/sensors/nmea.c
    ${CORE_DIR}/tasks/task_buttons.c
    ${CORE_DIR}/tasks/task_gps.c
    ${CORE_DIR}/tasks/task_rgb_led.c
    ${CORE_DIR}/tasks/task_speed_cadence.c
    ${CORE_DIR}/tasks/task_storage.c
    ${CORE_DIR}/tasks/task_weather.c
)

set(CORE_SRCS
    ${CORE_PORTABLE_SRCS}
    ${CORE_DIR}/app.c            # portable itself, but starts task_ble
    ${CORE_DIR}/tasks/task_ble.c # rc_ble (ESP-IDF), replaced in Phase 2
)

set(CORE_INCLUDE_DIRS
    ${CORE_DIR}
    ${CORE_DIR}/sensors
    ${CORE_DIR}/tasks
    ${HAL_DIR}
)
