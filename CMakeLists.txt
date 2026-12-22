cmake_minimum_required(VERSION 3.20)

project(IEC104 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(iec104
    src/main.cpp
)

target_include_directories(iec104 PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

include(FetchContent)
FetchContent_Declare(ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI
  GIT_TAG v7.0.3
)
FetchContent_MakeAvailable(ftxui)
target_link_libraries(iec104 PRIVATE ftxui::ftxui)


target_compile_options(iec104 PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)