set(BOLT_PGO_CMAKE_CACHE "PGO" CACHE STRING "")
set(LLVM_ENABLE_PROJECTS "bolt;tsuki;lld" CACHE STRING "")

set(TSUKI_BOOTSTRAP_TARGETS
  stage2-tsuki-bolt
  stage2-distribution
  stage2-install-distribution
  CACHE STRING "")
set(BOOTSTRAP_TSUKI_BOOTSTRAP_TARGETS
  tsuki-bolt
  distribution
  install-distribution
  CACHE STRING "")

set(PGO_BUILD_CONFIGURATION
  ${CMAKE_CURRENT_LIST_DIR}/BOLT.cmake
  CACHE STRING "")
include(${CMAKE_CURRENT_LIST_DIR}/${BOLT_PGO_CMAKE_CACHE}.cmake)
