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
endif()

find_package(Threads REQUIRED)
target_link_libraries(miniadc Threads::Threads)
