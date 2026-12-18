# Specialize the tsuki-doc target to avoid building other projects
add_lit_testsuite(check-tsuki-extra-tsuki-doc "Running tsuki-doc tests"
  ${CMAKE_CURRENT_BINARY_DIR}
  EXCLUDE_FROM_CHECK_ALL
  DEPENDS tsuki-doc
  DEPENDS ${LLVM_UTILS_DEPS}
)

if (LLVM_INCLUDE_BENCHMARKS)
   add_dependencies(check-tsuki-extra-tsuki-doc TsukiDocBenchmark)
endif()
