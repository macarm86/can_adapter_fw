cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME can_adapter_fw)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Add libcanard and the DSDL code
include(cmake/dronecan.cmake)

# Git commit for GetNodeInfo; reconfigure when HEAD moves
set(FW_VCS_COMMIT 0)
if(EXISTS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
endif()
execute_process(
    COMMAND git rev-parse --short=8 HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE git_commit RESULT_VARIABLE git_result
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
)
if(git_result EQUAL 0 AND git_commit MATCHES "^[0-9a-f]+$")
    string(SUBSTRING ${git_commit} 0 8 git_commit)
    set(FW_VCS_COMMIT 0x${git_commit}U)
endif()

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Application sources, built with stricter warnings than the generated code
set(APP_SOURCES
    App/Src/app.c
    App/Src/battery.c
    App/Src/can.c
    App/Src/console.c
    App/Src/fault.c
    App/Src/led.c
    App/Src/node.c
    App/Src/uart.c
)

option(FW_CAN_SELFTEST "Run the CAN driver test at startup" OFF)
if(FW_CAN_SELFTEST)
    list(APPEND APP_SOURCES App/Src/can_selftest.c)
endif()

option(FW_WARNINGS_AS_ERRORS "Treat warnings in App/ as errors" OFF)
set(APP_WARNING_FLAGS -Wall -Wextra -Wshadow -Wdouble-promotion -Wformat=2 -Wundef)
if(FW_WARNINGS_AS_ERRORS)
    list(APPEND APP_WARNING_FLAGS -Werror)
endif()
set_source_files_properties(${APP_SOURCES} PROPERTIES COMPILE_OPTIONS "${APP_WARNING_FLAGS}")

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    ${APP_SOURCES}
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    App/Inc
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
    FW_VCS_COMMIT=${FW_VCS_COMMIT}
    $<$<BOOL:${FW_CAN_SELFTEST}>:FW_CAN_SELFTEST>
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
    dronecan
)

# Produce .hex and .bin next to the .elf
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${CMAKE_PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${CMAKE_PROJECT_NAME}.bin
    COMMENT "Creating ${CMAKE_PROJECT_NAME}.hex and ${CMAKE_PROJECT_NAME}.bin"
)
