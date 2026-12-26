# Zephyr / nRF Connect SDK platform sources. Defines PLATFORM_SRCS and PLATFORM_INCLUDE_DIRS.

set(PLATFORM_DIR ${CMAKE_CURRENT_LIST_DIR})

set(PLATFORM_SRCS
    ${PLATFORM_DIR}/platform.c
    ${PLATFORM_DIR}/hal_os.c
    ${PLATFORM_DIR}/hal_led.c
    ${PLATFORM_DIR}/sensors.c
)

set(PLATFORM_INCLUDE_DIRS
    ${PLATFORM_DIR}
)
