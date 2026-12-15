cmake_minimum_required(VERSION 3.16)

# Fetch ESP-IDF + Arduino + Bluepad32. The Arduino component is a Git
# submodule, so both fresh clones and interrupted/partial clones are handled.
find_package(Git REQUIRED)
set(THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/third_party")

function(clone_dependency name url)
    set(dest "${THIRD_PARTY_DIR}/${name}")
    if(EXISTS "${dest}" AND NOT IS_DIRECTORY "${dest}/.git")
        # A previous interrupted clone or ZIP extraction left an unusable
        # directory. Remove it before cloning; Git cannot clone into it.
        file(REMOVE_RECURSE "${dest}")
    endif()

    file(MAKE_DIRECTORY "${THIRD_PARTY_DIR}")
    if(NOT IS_DIRECTORY "${dest}/.git")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" clone --depth 1 --recursive "${url}" "${dest}"
            RESULT_VARIABLE clone_result
        )
        if(NOT clone_result EQUAL 0)
            message(FATAL_ERROR "Could not clone ${name} from ${url} (exit ${clone_result})")
        endif()
    else()
        # A previous clone may exist but have missing submodules.
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${dest}" submodule update --init --recursive
            RESULT_VARIABLE submodule_result
        )
        if(NOT submodule_result EQUAL 0)
            message(FATAL_ERROR "Could not initialize submodules for ${name} (exit ${submodule_result})")
        endif()
    endif()
endfunction()

clone_dependency("bluepad32-template" "https://github.com/ricardoquesada/esp-idf-arduino-bluepad32-template.git")
clone_dependency("TFT_eSPI" "https://github.com/Bodmer/TFT_eSPI.git")
clone_dependency("XPT2046_Touchscreen" "https://github.com/PaulStoffregen/XPT2046_Touchscreen.git")

set(BLUEPAD32_TEMPLATE "${THIRD_PARTY_DIR}/bluepad32-template")
if(NOT EXISTS "${BLUEPAD32_TEMPLATE}/components/arduino/CMakeLists.txt")
    message(FATAL_ERROR "Arduino ESP-IDF component is missing. Delete third_party/bluepad32-template and rebuild so its submodule can be cloned.")
endif()

list(APPEND EXTRA_COMPONENT_DIRS "${BLUEPAD32_TEMPLATE}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cyd_mode7_racer VERSION 1.0.0)
