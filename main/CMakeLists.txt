idf_component_register(SRCS "baudpunk_main.c"
                    "tinyusb_cdc_echo.c"
                    "usb_descriptors.c"
                    INCLUDE_DIRS ""
                    REQUIRES tinyusb
                    PRIV_REQUIRES spi_flash)
