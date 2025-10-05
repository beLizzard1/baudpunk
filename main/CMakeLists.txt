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
    target_link_libraries(${COMPONENT_LIB} PRIVATE "-Wl,--start-group" tinyusb "-Wl,--end-group")
endif()
