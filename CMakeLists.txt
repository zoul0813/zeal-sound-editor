cmake_minimum_required(VERSION 3.19)
set(ZOS_TOOLCHAIN sdcc)
include($ENV{ZOS_PATH}/cmake/zos_init.cmake)
project(zeal-sound-editor C)
find_program(CMAKE_OBJCOPY NAMES objcopy REQUIRED)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
zos_use(zvb)
zos_use(zgdk)
zos_use(zui)
find_package(ZVB_SDK CONFIG REQUIRED)
find_package(ZGDK CONFIG REQUIRED)
find_package(ZUI CONFIG REQUIRED COMPONENTS SuiteTheme OPTIONAL_COMPONENTS Dropdown Forms)
add_executable(zsefx src/main.c src/video.c src/window.c src/effect.c src/files.c)
target_compile_options(zsefx PRIVATE --opt-code-size)
if(ZUI_Dropdown_FOUND)
    target_compile_definitions(zsefx PRIVATE ZSEFX_ZUI_DROPDOWN)
endif()
if(ZUI_Forms_FOUND)
    target_compile_definitions(zsefx PRIVATE ZSEFX_ZUI_FORMS)
endif()
target_link_libraries(zsefx PRIVATE ZUI::Core ZUI::SuiteTheme zgdk zvb_sound zvb_gfx)
zos_add_outputs(zsefx)

add_custom_target(zsefx_examples
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/jump.zsf"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/fire.zsf"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/engine.zsf"
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    VERBATIM)
add_dependencies(zsefx zsefx_examples)
