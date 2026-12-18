set(TSUKID_TEST_DEPS
  tsukid
  TsukidTests
  tsukid-indexer
  tsukid-remap
  split-file
  )

if (LLVM_INCLUDE_BENCHMARKS)
  list(APPEND TSUKID_TEST_DEPS IndexBenchmark)
endif()

if(TSUKID_BUILD_XPC)
  list(APPEND TSUKID_TEST_DEPS tsukid-xpc-test-client)
  list(APPEND TSUKID_TEST_DEPS TsukidXpcUnitTests)
endif()

if(TSUKID_BUILD_DEXP)
  # No tests for it, but we should still make sure they build.
  list(APPEND TSUKID_TEST_DEPS dexp)
endif()

if(TSUKID_ENABLE_REMOTE)
  list(APPEND TSUKID_TEST_DEPS tsukid-index-server tsukid-index-server-monitor)
endif()

foreach(dep FileCheck count not llvm-config)
  if(TARGET ${dep})
    list(APPEND TSUKID_TEST_DEPS ${dep})
  endif()
endforeach()

configure_lit_site_cfg(
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in
  ${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py
  MAIN_CONFIG
  ${CMAKE_CURRENT_SOURCE_DIR}/lit.cfg.py
  )

# Copy an empty compile_flags.txt to make sure tests don't pick up arbitrary
# commands from parents.
file(
  TOUCH
  ${CMAKE_CURRENT_BINARY_DIR}/compile_flags.txt
)

add_lit_testsuite(check-tsukid "Running the Tsukid regression tests"
  # tsukid doesn't put unittest configs in test/unit like every other project.
  # Because of that, this needs to pass two folders here, while every other
  # project only needs to pass CMAKE_CURRENT_BINARY_DIR.
  ${CMAKE_CURRENT_BINARY_DIR}/../unittests;${CMAKE_CURRENT_BINARY_DIR}
  DEPENDS ${TSUKID_TEST_DEPS})
