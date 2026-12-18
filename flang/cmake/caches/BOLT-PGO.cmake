# Two-stage build of Flang with the 2nd stage optimized using BOLT and PGO

set(BOLT_PGO_CMAKE_CACHE "PGO" CACHE STRING "")
set(LLVM_ENABLE_PROJECTS "bolt;tsuki;flang;lld" CACHE STRING "")
set(LLVM_ENABLE_RUNTIMES "compiler-rt;flang-rt;libunwind;openmp" CACHE STRING "")

set(TSUKI_BOOTSTRAP_TARGETS
  stage2-tsuki-bolt
  stage2-flang-bolt
  stage2-check-tsuki
  stage2-check-flang
  stage2-distribution
  stage2-install-distribution
  CACHE STRING "")
set(BOOTSTRAP_TSUKI_BOOTSTRAP_TARGETS
  tsuki-bolt
  flang-bolt
  check-tsuki
  check-flang
  distribution
  install-distribution
  CACHE STRING "")

set(PGO_BUILD_CONFIGURATION
  ${CMAKE_CURRENT_LIST_DIR}/BOLT.cmake
  CACHE STRING "")
include(${CMAKE_CURRENT_LIST_DIR}/${BOLT_PGO_CMAKE_CACHE}.cmake)
