cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(spintx)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
include(${REPO_ROOT}/core/sources.cmake)
include(${REPO_ROOT}/platform/zephyr/sources.cmake)

# Only the core files already ported to hal/*.h are built here (CORE_PORTABLE_SRCS).
target_sources(app PRIVATE
    src/main.c
    ${CORE_PORTABLE_SRCS}
    ${PLATFORM_SRCS}
)
target_include_directories(app PRIVATE
    ${CORE_INCLUDE_DIRS}
    ${PLATFORM_INCLUDE_DIRS}
)
