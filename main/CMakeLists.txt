idf_component_register(SRCS "baudpunk_main.c"
                    "tinyusb_cdc_echo.c"
                    "usb_descriptors.c"
                    INCLUDE_DIRS ""
                    REQUIRES tinyusb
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
    target_link_libraries(${COMPONENT_LIB} PRIVATE "-Wl,--start-group" $<TARGET_FILE:tinyusb> $<TARGET_FILE:usb_descriptors> "-Wl,--end-group")
endif()
