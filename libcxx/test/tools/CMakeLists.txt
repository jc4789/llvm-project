
set(LIBCXX_TEST_TOOLS_PATH ${CMAKE_CURRENT_BINARY_DIR} PARENT_SCOPE)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Tsuki")
  message(STATUS "Tsuki-tidy tests are disabled due to non-tsuki based compiler.")
  return()
endif()
add_subdirectory(tsuki_tidy_checks)
