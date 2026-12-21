cmake_minimum_required(VERSION 3.20)
project(windows-automuter LANGUAGES CXX RC)

add_executable(automuter WIN32 src/main.cpp src/settings.cpp src/tray.cpp src/i18n.cpp resources/automuter.rc)
set_property(SOURCE resources/automuter.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/automuter.ico")
target_compile_features(automuter PRIVATE cxx_std_17)
target_compile_definitions(automuter PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_include_directories(automuter PRIVATE resources)
target_link_libraries(automuter PRIVATE ole32 uuid wtsapi32 shell32)

if(MINGW)
    target_link_options(automuter PRIVATE -municode -static-libgcc -static-libstdc++)
endif()

if(MSVC)
    target_compile_options(automuter PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()
