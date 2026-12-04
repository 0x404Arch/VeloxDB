file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(velox_tests ${TEST_SOURCES})

target_include_directories(velox_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(velox_tests PRIVATE velox_core)
target_compile_options(velox_tests PRIVATE -Wall -Wextra -O2)

add_test(NAME velox_tests COMMAND velox_tests)
set_tests_properties(velox_tests PROPERTIES TIMEOUT 120)
