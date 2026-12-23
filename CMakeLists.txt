cmake_minimum_required(VERSION 3.20)
project(windows-automuter LANGUAGES CXX RC)

add_executable(automuter WIN32 src/main.cpp src/audio.cpp src/pseudo_smtc.cpp src/settings.cpp src/tray.cpp src/i18n.cpp resources/automuter.rc)
add_custom_target(automuter_version
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
        -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/automuter_version.h
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Version.cmake
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/automuter_version.h"
    VERBATIM)
add_dependencies(automuter automuter_version)
set_property(SOURCE resources/automuter.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/automuter.ico")
target_compile_features(automuter PRIVATE cxx_std_20)
target_compile_definitions(automuter PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_include_directories(automuter PRIVATE resources "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(automuter PRIVATE ole32 oleaut32 runtimeobject uuid wtsapi32 shell32 shcore)

get_filename_component(WINDOWS_SDK_ROOT "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
file(GLOB SDK_CPPWINRT_DIRS "${WINDOWS_SDK_ROOT}/Include/*/cppwinrt")
list(SORT SDK_CPPWINRT_DIRS COMPARE NATURAL ORDER DESCENDING)
find_path(CPPWINRT_INCLUDE_DIR winrt/Windows.Media.Control.h HINTS ${SDK_CPPWINRT_DIRS})
if(NOT CPPWINRT_INCLUDE_DIR)
    message(FATAL_ERROR "Windows SDK C++/WinRT headers not found. Install a recent Windows 10 or 11 SDK, or set CPPWINRT_INCLUDE_DIR.")
endif()
target_include_directories(automuter SYSTEM PRIVATE "${CPPWINRT_INCLUDE_DIR}")

if(MINGW)
    target_link_options(automuter PRIVATE -municode -static)
endif()

if(MSVC)
    target_compile_options(automuter PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()
