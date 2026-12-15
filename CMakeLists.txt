cmake_minimum_required(VERSION 3.16)

# Fetch the same ESP-IDF + Arduino + Bluepad32 template used by the CYD
# firmware project. Recursive checkout is needed for its Arduino component.
find_package(Git REQUIRED)
set(THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/third_party")

function(clone_dependency name url)
    set(dest "${THIRD_PARTY_DIR}/${name}")
    if(NOT IS_DIRECTORY "${dest}/.git")
        file(MAKE_DIRECTORY "${THIRD_PARTY_DIR}")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" clone --depth 1 --recursive "${url}" "${dest}"
            RESULT_VARIABLE clone_result
            COMMAND_ERROR_IS_FATAL ANY
        )
    endif()
endfunction()

clone_dependency("bluepad32-template" "https://github.com/ricardoquesada/esp-idf-arduino-bluepad32-template.git")
clone_dependency("TFT_eSPI" "https://github.com/Bodmer/TFT_eSPI.git")
clone_dependency("XPT2046_Touchscreen" "https://github.com/PaulStoffregen/XPT2046_Touchscreen.git")

set(BLUEPAD32_TEMPLATE "${THIRD_PARTY_DIR}/bluepad32-template")
list(APPEND EXTRA_COMPONENT_DIRS "${BLUEPAD32_TEMPLATE}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cyd_mode7_racer VERSION 1.0.0)
