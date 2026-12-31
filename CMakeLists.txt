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
find_package(ZUI CONFIG REQUIRED COMPONENTS SuiteTheme Dropdown Forms)
add_executable(zsfe src/main.c src/video.c src/window.c src/effect.c src/files.c)
target_compile_options(zsfe PRIVATE --opt-code-size)
target_link_libraries(zsfe PRIVATE ZUI::Core ZUI::SuiteTheme zgdk zvb_sound zvb_gfx)
zos_add_outputs(zsfe)

add_custom_target(zsfe_assets
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/jump.zsf"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/fire.zsf"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/engine.zsf"
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    VERBATIM)
add_dependencies(zsfe zsfe_assets)
