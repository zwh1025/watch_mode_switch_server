find_package(Threads REQUIRED)

add_library(watch_core STATIC
    src/protocol/crc16.cpp
    src/protocol/protocol.cpp
    src/app/policy.cpp
    src/infra/config.cpp
    src/infra/logger.cpp
)
target_include_directories(watch_core PUBLIC include)
target_link_libraries(watch_core PUBLIC Threads::Threads)
target_compile_options(watch_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(watch_server
    src/main.cpp
    src/net/session.cpp
    src/net/epoll_server.cpp
)
target_link_libraries(watch_server PRIVATE watch_core)
target_compile_options(watch_server PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()

add_executable(watch_tests
    tests/test_main.cpp
)
target_link_libraries(watch_tests PRIVATE watch_core)
target_compile_options(watch_tests PRIVATE -Wall -Wextra -Wpedantic)

add_test(NAME watch_tests COMMAND watch_tests)
