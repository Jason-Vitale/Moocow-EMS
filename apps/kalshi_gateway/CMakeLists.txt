find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)

# Everything but main, so the tests can link it
add_library(kalshi_gateway_lib STATIC kalshi_signer.cpp kalshi_rest.cpp)
target_include_directories(kalshi_gateway_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kalshi_gateway_lib PUBLIC moocow_core CURL::libcurl OpenSSL::Crypto)

add_executable(kalshi_gateway main.cpp)
target_link_libraries(kalshi_gateway PRIVATE kalshi_gateway_lib)
