add_executable(watch_sim sim_main.cpp)
target_link_libraries(watch_sim PRIVATE watch_core)
target_compile_options(watch_sim PRIVATE -Wall -Wextra -Wpedantic)
