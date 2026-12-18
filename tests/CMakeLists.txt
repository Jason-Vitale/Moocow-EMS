include(FetchContent)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.18.0)
FetchContent_MakeAvailable(googletest)

target_compile_options(moocow_core PUBLIC
    -Wall -Wextra -Wpedantic
    $<$<CXX_COMPILER_ID:GNU>:-Wno-interference-size>
)

add_executable(core_tests
    core/spsc_queue_test.cpp
    core/shm_manager_test.cpp
)
target_link_libraries(core_tests PRIVATE moocow_core GTest::gtest_main)

add_executable(kalshi_tests
    kalshi/kalshi_codec_test.cpp
    kalshi/kalshi_signer_test.cpp
    kalshi/order_handler_test.cpp
)
target_link_libraries(kalshi_tests PRIVATE kalshi_gateway_lib GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(core_tests)
gtest_discover_tests(kalshi_tests)