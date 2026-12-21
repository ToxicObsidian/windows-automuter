cmake_minimum_required(VERSION 3.20)
project(windows-automuter LANGUAGES CXX)

add_executable(windows-automuter WIN32 src/main.cpp)
target_compile_features(windows-automuter PRIVATE cxx_std_17)
target_compile_definitions(windows-automuter PRIVATE UNICODE _UNICODE)
target_link_libraries(windows-automuter PRIVATE ole32 uuid wtsapi32)

if(MINGW)
    target_link_options(windows-automuter PRIVATE -municode -static-libgcc -static-libstdc++)
endif()
