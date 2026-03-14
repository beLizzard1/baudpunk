idf_component_register(SRCS "baudpunk_main.c"
                    "modem_dsp.c"
                    "usb_http_api.c"
                    "usb_lwip_netif.c"
                    "tinyusb_cdc_echo.c"
                    "usb_descriptors.c"
                    "${CMAKE_SOURCE_DIR}/third_party/tinyusb_overrides/lib/networking/dhserver.c"
                    INCLUDE_DIRS ""
                    PRIV_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/third_party/tinyusb_overrides/lib/networking"
                    REQUIRES tinyusb usb lwip espressif__esp-dsp
                    PRIV_REQUIRES spi_flash)

# Ensure the tinyusb static library and main's objects are both searched to
# resolve mutual references (tinyusb expects application-provided
# tud_descriptor_* callbacks). Wrapping in --start-group/--end-group forces
# the linker to repeatedly search libraries to resolve those cross-archive
# symbols without putting application code into the vendored tinyusb tree.
if (TARGET ${COMPONENT_LIB})
    # Create a small static target for the usb descriptor object so we can
    # explicitly include it in the same linker group as the tinyusb archive.
    # This forces the linker to search both archives repeatedly and resolve
    # cross-archive references (tinyusb's usbd.c expects the application
    # tud_descriptor_* callbacks which are defined here).
    add_library(usb_descriptors STATIC "${CMAKE_CURRENT_SOURCE_DIR}/usb_descriptors.c")
    # Ensure the descriptor object can find TinyUSB headers (tusb.h).
    # Prefer upstream/vendor include locations inside components/tinyusb.
    target_include_directories(usb_descriptors PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/components/tinyusb/include
        ${CMAKE_SOURCE_DIR}/components/tinyusb/src/src
    )

    # Link the tinyusb and usb_descriptors libraries by file path inside a
    # linker group so the linker sees the actual archive paths and will
    # repeatedly search them to resolve symbols declared across archives.
    # Only reference $<TARGET_FILE:tinyusb> when the tinyusb CMake target
    # actually exists; some vendored/register configurations provide the
    # TinyUSB sources as an IDF component without creating a `tinyusb`
    # target, in which case the generator-expression would fail during
    # configure. When the target isn't present fall back to linking the
    # descriptor object into the component and rely on the component
    # dependency to provide TinyUSB objects at final link time.
    if (TARGET tinyusb)
        target_link_libraries(${COMPONENT_LIB} PRIVATE "-Wl,--start-group" $<TARGET_FILE:tinyusb> $<TARGET_FILE:usb_descriptors> "-Wl,--end-group")
    else()
        # Fallback: just ensure the descriptor object is linked into the
        # component library. The IDF build system will handle ordering so
        # TinyUSB objects from the `tinyusb` component (if present) are
        # available at final link time.
        target_link_libraries(${COMPONENT_LIB} PRIVATE $<TARGET_FILE:usb_descriptors>)
    endif()
endif()
