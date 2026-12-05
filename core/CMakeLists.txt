add_library(moocow_core INTERFACE)
target_include_directories(moocow_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(moocow_core INTERFACE -Wall -Wextra -Wpedantic)