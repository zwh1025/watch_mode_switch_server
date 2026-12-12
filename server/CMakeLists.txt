find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(Python3 COMPONENTS Interpreter QUIET)

add_library(watch_core STATIC
    src/protocol/crc16.cpp
    src/protocol/protocol.cpp
    src/app/policy.cpp
    src/cli.cpp
    src/infra/config.cpp
    src/infra/logger.cpp
    src/storage/sqlite_storage.cpp
)
target_include_directories(watch_core PUBLIC include)
target_link_libraries(watch_core PUBLIC Threads::Threads SQLite::SQLite3)
target_compile_options(watch_core PRIVATE -Wall -Wextra -Wpedantic -Werror)

# GCC 9 still ships std::filesystem in the separate stdc++fs library.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 10.0)
    target_link_libraries(watch_core PUBLIC stdc++fs)
endif()

add_executable(watch_server
    src/main.cpp
    src/net/session.cpp
    src/net/epoll_server.cpp
)
target_link_libraries(watch_server PRIVATE watch_core)
target_compile_options(watch_server PRIVATE -Wall -Wextra -Wpedantic -Werror)

enable_testing()

add_executable(watch_tests
    tests/test_main.cpp
)
target_link_libraries(watch_tests PRIVATE watch_core)
target_compile_options(watch_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_test(NAME watch_tests COMMAND watch_tests)

if(Python3_Interpreter_FOUND)
    add_test(
        NAME integration_cli
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/test_cli.py
                --server $<TARGET_FILE:watch_server>
                --sim $<TARGET_FILE:watch_sim>
                --workdir ${CMAKE_CURRENT_BINARY_DIR}/integration
    )
    set_tests_properties(integration_cli PROPERTIES TIMEOUT 40)
endif()
