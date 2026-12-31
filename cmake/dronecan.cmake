# DroneCAN: libcanard and C code generated from DSDL at build time.
# Provides the "dronecan" library.

set(EXTERNAL_DIR ${CMAKE_SOURCE_DIR}/External)
set(DSDL_OUT_DIR ${CMAKE_BINARY_DIR}/dsdl)

# Types to generate. List nested types too: they produce source files as well.
set(DSDL_MESSAGES
    ardupilot.equipment.power.BatteryCells
    ardupilot.equipment.power.BatteryContinuous
    ardupilot.equipment.power.BatteryPeriodic
    uavcan.equipment.power.BatteryInfo
    uavcan.protocol.HardwareVersion
    uavcan.protocol.NodeStatus
    uavcan.protocol.SoftwareVersion
)
set(DSDL_SERVICES
    uavcan.protocol.GetNodeInfo
)

foreach(file libcanard/canard.c DSDL/uavcan dronecan_dsdlc/dronecan_dsdlc.py)
    if(NOT EXISTS ${EXTERNAL_DIR}/${file})
        message(FATAL_ERROR "External/${file} is missing. Run: git submodule update --init")
    endif()
endforeach()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND ${Python3_EXECUTABLE} -c "import dronecan, em, pexpect; em.expand"
    RESULT_VARIABLE python_result OUTPUT_QUIET ERROR_QUIET
)
if(NOT python_result EQUAL 0)
    message(FATAL_ERROR "Python packages for DSDL are missing. "
        "Run: \"${Python3_EXECUTABLE}\" -m pip install -r requirements.txt")
endif()

set(DSDL_SOURCES)
set(DSDL_BUILD_ARGS)
foreach(type ${DSDL_MESSAGES})
    list(APPEND DSDL_SOURCES ${DSDL_OUT_DIR}/src/${type}.c)
    list(APPEND DSDL_BUILD_ARGS --build ${type})
endforeach()
foreach(type ${DSDL_SERVICES})
    list(APPEND DSDL_SOURCES ${DSDL_OUT_DIR}/src/${type}_req.c ${DSDL_OUT_DIR}/src/${type}_res.c)
    list(APPEND DSDL_BUILD_ARGS --build ${type})
endforeach()

file(GLOB_RECURSE DSDL_INPUTS CONFIGURE_DEPENDS
    ${EXTERNAL_DIR}/DSDL/uavcan/*.uavcan
    ${EXTERNAL_DIR}/DSDL/ardupilot/*.uavcan
    ${EXTERNAL_DIR}/dronecan_dsdlc/*.py
    ${EXTERNAL_DIR}/dronecan_dsdlc/templates/*.em
)

add_custom_command(
    OUTPUT ${DSDL_SOURCES}
    COMMAND ${Python3_EXECUTABLE} ${EXTERNAL_DIR}/dronecan_dsdlc/dronecan_dsdlc.py
        -O ${DSDL_OUT_DIR} ${DSDL_BUILD_ARGS}
        ${EXTERNAL_DIR}/DSDL/uavcan ${EXTERNAL_DIR}/DSDL/ardupilot
    DEPENDS ${DSDL_INPUTS} ${CMAKE_CURRENT_LIST_FILE}
    COMMENT "Generating C code from DSDL"
    VERBATIM
)

add_library(dronecan STATIC ${EXTERNAL_DIR}/libcanard/canard.c ${DSDL_SOURCES})
# SYSTEM: warnings in these headers are not ours to fix
target_include_directories(dronecan SYSTEM PUBLIC
    ${EXTERNAL_DIR}/libcanard
    ${DSDL_OUT_DIR}/include
)
