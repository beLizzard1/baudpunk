# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(baudpunk)

# Force-include a small header that maps ESP_EARLY_LOGI to ESP_LOGI so we do
# not have to edit vendored tinyusb sources. Use target_compile_options via
# a global property so this affects all targets.
# Force-include header that maps ESP_EARLY_LOGI to ESP_LOGI for all translations.
# add_compile_options is global and will apply during target generation.
add_compile_options(-include ${CMAKE_SOURCE_DIR}/main/include/tusb_early_log.h)
