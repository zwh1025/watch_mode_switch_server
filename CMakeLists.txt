cmake_minimum_required(VERSION 3.21)
project(stm32_health_watch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(WATCH_ENABLE_SANITIZERS "Enable AddressSanitizer and UBSan" OFF)
if(WATCH_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

enable_testing()

add_subdirectory(server)
add_subdirectory(tools/simulator)

install(TARGETS watch_server watch_sim RUNTIME DESTINATION bin)
install(FILES server/config/server.ini DESTINATION share/stm32-health-watch)
