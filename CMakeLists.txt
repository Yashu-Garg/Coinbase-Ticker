cmake_minimum_required(VERSION 3.16)
project(ticker CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(POLICY CMP0167)
  cmake_policy(SET CMP0167 NEW)
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

find_package(Boost REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SIMDJSON REQUIRED IMPORTED_TARGET GLOBAL simdjson)

add_library(ticker_core INTERFACE)
target_include_directories(ticker_core INTERFACE ${CMAKE_SOURCE_DIR}/include)

add_executable(ticker
  src/main.cpp
  src/config/settings.cpp
  src/service.cpp
  src/feed/feed_source.cpp
  src/feed/websocket_client.cpp
  src/pipeline/processor.cpp
  src/logging/csv_writer.cpp
)
target_include_directories(ticker PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(ticker PRIVATE
  ticker_core
  Boost::headers
  OpenSSL::SSL
  OpenSSL::Crypto
  Threads::Threads
  PkgConfig::SIMDJSON
)

enable_testing()
add_subdirectory(tests)
