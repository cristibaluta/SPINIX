# Portable application sources, shared by every target build.
# Included from each target's CMake; defines:
#   CORE_SRCS           files that use only hal/*.h, LVGL + the C library
#   CORE_INCLUDE_DIRS   core + hal include dirs

set(CORE_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(HAL_DIR "${CORE_DIR}/../hal" ABSOLUTE)
# Code shared with SpinTX (SPINIX/shared)
get_filename_component(SHARED_DIR "${CORE_DIR}/../../shared" ABSOLUTE)

set(CORE_SRCS
    ${SHARED_DIR}/spinix_broadcast.c
    ${CORE_DIR}/ancs.c
    ${CORE_DIR}/app.c
    ${CORE_DIR}/hal_err.c
    ${CORE_DIR}/text.c
    ${CORE_DIR}/tasks/task_buttons.c
    ${CORE_DIR}/tasks/task_display.c
    ${CORE_DIR}/tasks/task_phone.c
    ${CORE_DIR}/tasks/task_receiver.c
)

set(CORE_INCLUDE_DIRS
    ${CORE_DIR}
    ${CORE_DIR}/tasks
    ${HAL_DIR}
    ${SHARED_DIR}
)
