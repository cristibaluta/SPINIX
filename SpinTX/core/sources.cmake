# Portable application sources, shared by every target build.
# Included from each target's CMake; defines:
#   CORE_SRCS           files that use only hal/*.h + the C library
#   CORE_INCLUDE_DIRS   core + hal include dirs

set(CORE_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(HAL_DIR "${CORE_DIR}/../hal" ABSOLUTE)
# Code shared with SpinRX (SPINIX/shared)
get_filename_component(SHARED_DIR "${CORE_DIR}/../../shared" ABSOLUTE)

set(CORE_SRCS
    ${SHARED_DIR}/spinix_broadcast.c
    ${CORE_DIR}/app.c
    ${CORE_DIR}/app_settings.c
    ${CORE_DIR}/battery.c
    ${CORE_DIR}/ble_protocol.c
    ${CORE_DIR}/climb.c
    ${CORE_DIR}/hal_err.c
    ${CORE_DIR}/data.c
    ${CORE_DIR}/sensor_status.c
    ${CORE_DIR}/sensors/hall.c
    ${CORE_DIR}/sensors/ld2410c.c
    ${CORE_DIR}/sensors/nmea.c
    ${CORE_DIR}/sensors/qmc5883l.c
    ${CORE_DIR}/sensors/vl6180x.c
    ${CORE_DIR}/tasks/task_battery.c
    ${CORE_DIR}/tasks/task_ble.c
    ${CORE_DIR}/tasks/task_buttons.c
    ${CORE_DIR}/tasks/task_compass.c
    ${CORE_DIR}/tasks/task_gps.c
    ${CORE_DIR}/tasks/task_power.c
    ${CORE_DIR}/tasks/task_rgb_led.c
    ${CORE_DIR}/tasks/task_speed_cadence.c
    ${CORE_DIR}/tasks/task_storage.c
    ${CORE_DIR}/tasks/task_weather.c
    ${CORE_DIR}/track_line.c
)

set(CORE_INCLUDE_DIRS
    ${CORE_DIR}
    ${CORE_DIR}/sensors
    ${CORE_DIR}/tasks
    ${HAL_DIR}
    ${SHARED_DIR}
)
