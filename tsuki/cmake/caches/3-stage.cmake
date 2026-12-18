set(TSUKI_BOOTSTRAP_TARGETS
  tsuki
  check-all
  check-llvm
  check-tsuki
  test-suite
  stage3
  stage3-tsuki
  stage3-check-all
  stage3-check-llvm
  stage3-check-tsuki
  stage3-test-suite CACHE STRING "")

set(LLVM_TARGETS_TO_BUILD Native CACHE STRING "")

include(${CMAKE_CURRENT_LIST_DIR}/3-stage-base.cmake)
