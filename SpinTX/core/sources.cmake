# Portable application sources, shared by every target build.
# Included from each target's CMake; defines CORE_SRCS and CORE_INCLUDE_DIRS.

set(CORE_DIR ${CMAKE_CURRENT_LIST_DIR})

set(CORE_SRCS
    ${CORE_DIR}/data.c
    ${CORE_DIR}/settings.c
    ${CORE_DIR}/sensors/hall.c
    ${CORE_DIR}/sensors/ld2410c.c
    ${CORE_DIR}/sensors/nmea_parser.c
    ${CORE_DIR}/tasks/task_ble.c
    ${CORE_DIR}/tasks/task_buttons.c
    ${CORE_DIR}/tasks/task_gps.c
    ${CORE_DIR}/tasks/task_rgb_led.c
    ${CORE_DIR}/tasks/task_speed_cadence.c
    ${CORE_DIR}/tasks/task_storage.c
    ${CORE_DIR}/tasks/task_weather.c
)

set(CORE_INCLUDE_DIRS
    ${CORE_DIR}
    ${CORE_DIR}/sensors
    ${CORE_DIR}/tasks
)
