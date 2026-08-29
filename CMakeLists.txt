cmake_minimum_required(VERSION 3.15)
project(miniadc CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    add_definitions(-D_WIN32_WINNT=0x0601)
endif()

include_directories(${CMAKE_SOURCE_DIR}/third_party/asio/include)
include_directories(${CMAKE_SOURCE_DIR}/include)

add_executable(miniadc
    src/main.cpp
    src/backend.cpp
    src/load_balancer.cpp
    src/health_checker.cpp
    src/waf.cpp
    src/config.cpp
    src/metrics.cpp
    src/proxy_session.cpp
    src/server.cpp
)

target_compile_definitions(miniadc PRIVATE ASIO_STANDALONE ASIO_NO_DEPRECATED)

if(WIN32)
    target_link_libraries(miniadc ws2_32 mswsock)
    if(MINGW)
        # Statically link the MinGW runtime so miniadc.exe doesn't depend on
        # libstdc++-6.dll / libgcc_s_seh-1.dll / libwinpthread-1.dll being
        # present (or version-matched) on the machine it runs on.
        target_link_options(miniadc PRIVATE -static-libgcc -static-libstdc++ -static)
    endif()
endif()

find_package(Threads REQUIRED)
target_link_libraries(miniadc Threads::Threads)

enable_testing()
add_executable(miniadc_tests
    tests/main.cpp
    tests/test_load_balancer.cpp
    tests/test_waf.cpp
    tests/test_config.cpp
    src/backend.cpp
    src/load_balancer.cpp
    src/waf.cpp
    src/config.cpp
)
target_include_directories(miniadc_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/doctest
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(miniadc_tests Threads::Threads)
if(WIN32 AND MINGW)
    target_link_options(miniadc_tests PRIVATE -static-libgcc -static-libstdc++ -static)
endif()
add_test(NAME miniadc_tests COMMAND miniadc_tests)
