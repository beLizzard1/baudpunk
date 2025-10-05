cmake_minimum_required(VERSION 3.16)

set(_TINYUSB_INCLUDES "include")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/src")
        list(APPEND _TINYUSB_INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/src/src")
endif()

# Instead of compiling the entire vendored tree (including examples and BSP
# files which expect board-specific headers), only register the core
# TinyUSB source files required for a device CDC build on Espressif (esp32sx
# port). This avoids pulling in example code that refers to missing
# bsp/board_api.h headers.
set(TINYUSB_SRCS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/tusb.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/common/tusb_fifo.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/device/usbd.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/device/usbd_control.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/class/cdc/cdc_device.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/src/portable/espressif/esp32sx/dcd_esp32sx.c"
)

# Only keep files that actually exist in the vendored tree and warn otherwise.
set(_existing_srces "")
foreach(_f ${TINYUSB_SRCS})
    if(EXISTS "${_f}")
        list(APPEND _existing_srces "${_f}")
    else()
        message(WARNING "TinyUSB expected source not found: ${_f}")
    endif()
endforeach()

if(_existing_srces)
    message(STATUS "TinyUSB core sources present in vendored tree: ${_existing_srces}")
    # If the vendored upstream TinyUSB CMake is present, prefer using it and
    # link the produced tinyusb target into this IDF component. In that case
    # avoid compiling the core sources again into the IDF component (which
    # would create duplicate objects and link-time mismatches). Instead
    # register an include-only component and link the upstream `tinyusb`
    # target. The application-provided descriptor callbacks are added into
    # the component library so the callbacks are available at link time.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/CMakeLists.txt")
        message(STATUS "Found upstream TinyUSB CMake; adding as subdirectory and linking tinyusb target")
        add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR}/tinyusb EXCLUDE_FROM_ALL)
        if(TARGET tinyusb)
            # Register include dirs only for the IDF component; the core
            # compilation is handled by the upstream tinyusb target.
            idf_component_register(INCLUDE_DIRS ${_TINYUSB_INCLUDES})

            # If we provide a local usb_descriptors.c, try to add it directly
            # into the upstream tinyusb target so the callbacks become part of
            # libtinyusb.a and are available to the core at link time.
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c")
                target_sources(tinyusb PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c)
            endif()

            # Link the upstream tinyusb target into the component library so
            # its objects are available at final link time. This ensures the
            # tinyusb objects and application objects (from COMPONENT_LIB)
            # participate in the final link.
            target_link_libraries(${COMPONENT_LIB} PRIVATE tinyusb)
        else()
            message(WARNING "Upstream TinyUSB added, but CMake target 'tinyusb' not found. Falling back to component sources.")
            # Ensure any local usb_descriptors.c is compiled into the component
            # fallback so the descriptor callbacks are always available at
            # link time (this avoids requiring the upstream CMake to expose a
            # modifiable 'tinyusb' target). We append the descriptor file to
            # the list of existing core sources when present.
            set(_fallback_srces ${_existing_srces})
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c")
                list(APPEND _fallback_srces "${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c")
            endif()
            idf_component_register(SRCS ${_fallback_srces} INCLUDE_DIRS ${_TINYUSB_INCLUDES})
        endif()
    else()
        # When the upstream CMake isn't detected, register the curated list
        # of core sources. Also include a local usb_descriptors.c (if
        # present) so the application-provided tud_descriptor_* callbacks
        # are compiled into the tinyusb component and available at link
        # time to resolve references from the core device code.
        set(_reg_srces ${_existing_srces})
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c")
            list(APPEND _reg_srces "${CMAKE_CURRENT_SOURCE_DIR}/src/usb_descriptors.c")
        endif()
        message(STATUS "Registering TinyUSB core sources: ${_reg_srces}")
        idf_component_register(SRCS ${_reg_srces}
                                                 INCLUDE_DIRS ${_TINYUSB_INCLUDES})
    endif()
else()
    message(WARNING "No TinyUSB core sources found; falling back to include-only component registration.")
    idf_component_register(INCLUDE_DIRS ${_TINYUSB_INCLUDES})
endif()
