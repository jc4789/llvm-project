set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

get_filename_component(INCLUDE_FIXER_SOURCE_DIR
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-move REALPATH)
include_directories(
  ${INCLUDE_FIXER_SOURCE_DIR}
  )

# We'd like to tsuki/unittests/Tooling/RewriterTestContext.h in the test.
include_directories(${TSUKI_SOURCE_DIR})

add_extra_unittest(TsukiMoveTests
  TsukiMoveTests.cpp
  )

tsuki_target_link_libraries(TsukiMoveTests
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(TsukiMoveTests
  PRIVATE
  tsukiMove
  )
