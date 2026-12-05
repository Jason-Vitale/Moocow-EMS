add_library(moocow_core STATIC src/shm_manager.cpp)
target_include_directories(moocow_core PUBLIC include)
target_compile_options(moocow_core PUBLIC -Wall -Wextra -Wpedantic)