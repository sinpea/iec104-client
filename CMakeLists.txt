cmake_minimum_required(VERSION 3.20)

project(IEC104 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Boost REQUIRED CONFIG)
find_package(Threads REQUIRED)
find_package(Crow REQUIRED)



add_executable(iec104
    src/main.cpp
    src/message_structs.cpp
    src/manage-configuration.cpp
)

add_executable(server
    src/server.cpp
    src/message_structs.cpp
    src/manage-configuration.cpp
    src/asdu.cpp
)

target_include_directories(iec104 PRIVATE
    ${PROJECT_SOURCE_DIR}/include/shared/
    ${PROJECT_SOURCE_DIR}/include/iec104_engine/
)

target_include_directories(server PRIVATE
    ${PROJECT_SOURCE_DIR}/include/shared
    ${PROJECT_SOURCE_DIR}/include/server
)

include(FetchContent)
FetchContent_Declare(
    tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG v3.5.2
)

FetchContent_MakeAvailable(tomlplusplus)


target_link_libraries(iec104 PRIVATE
    tomlplusplus::tomlplusplus
    Boost::headers
    Threads::Threads
)

target_link_libraries(server PRIVATE
    tomlplusplus::tomlplusplus
    Boost::headers
    Threads::Threads
    Crow::Crow
)

if(UNIX AND NOT APPLE)
    target_link_libraries(iec104 PRIVATE rt)
    target_link_libraries(server PRIVATE rt)
endif()

target_compile_options(iec104 PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_compile_options(server PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)
