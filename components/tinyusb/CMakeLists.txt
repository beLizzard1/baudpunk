cmake_minimum_required(VERSION 3.16)

idf_component_register(
    INCLUDE_DIRS "include"
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src")
    message(STATUS "TinyUSB sources detected in components/tinyusb/src; adding to component library")
    file(GLOB_RECURSE TINYUSB_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
    if(TINYUSB_SRCS)
        target_sources(${COMPONENT_LIB} PRIVATE ${TINYUSB_SRCS})
    endif()
else()
    message(STATUS "No TinyUSB source tree found in components/tinyusb/src. See components/tinyusb/README.md to vendor upstream TinyUSB.")
endif()
