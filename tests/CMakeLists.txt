find_package(Catch2 3 REQUIRED)

add_executable(ticker_tests
  types_test.cpp
  window_test.cpp
  window_reference_test.cpp
  message_parser_test.cpp
  settings_test.cpp
  ../src/config/settings.cpp
)
target_link_libraries(ticker_tests PRIVATE
  ticker_core
  Catch2::Catch2WithMain
  Threads::Threads
  PkgConfig::SIMDJSON
)

include(CTest)
include(Catch)
catch_discover_tests(ticker_tests)
