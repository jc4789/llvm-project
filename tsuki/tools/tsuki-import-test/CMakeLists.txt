set(LLVM_LINK_COMPONENTS
  Core
  Support
  TargetParser
  )

add_tsuki_executable(tsuki-import-test
  tsuki-import-test.cpp
  DEPENDS
  intrinsics_gen
  )

set(TSUKI_IMPORT_TEST_LIB_DEPS
  tsukiAST
  tsukiBasic
  tsukiCodeGen
  tsukiDriver
  tsukiFrontend
  tsukiLex
  tsukiParse
  tsukiSerialization
  )

tsuki_target_link_libraries(tsuki-import-test
  PRIVATE
  ${TSUKI_IMPORT_TEST_LIB_DEPS}
  )
