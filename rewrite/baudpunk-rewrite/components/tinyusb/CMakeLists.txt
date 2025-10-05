idf_component_register(SRCS ""
                       INCLUDE_DIRS "include"
                       REQUIRES)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src")
    message(STATUS "TinyUSB source found in components/tinyusb/src; adding sources")
    file(GLOB_RECURSE TINYUSB_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
    target_sources(${COMPONENT_LIB} PRIVATE ${TINYUSB_SRCS})
endif()
