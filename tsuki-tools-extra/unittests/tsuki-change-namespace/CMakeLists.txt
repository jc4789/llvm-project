set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

get_filename_component(CHANGE_NAMESPACE_SOURCE_DIR
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-change-namespace REALPATH)
include_directories(
  ${CHANGE_NAMESPACE_SOURCE_DIR}
  )

# We'd like tsuki/unittests/Tooling/RewriterTestContext.h in the test.
include_directories(${TSUKI_SOURCE_DIR})

add_extra_unittest(TsukiChangeNamespaceTests
  ChangeNamespaceTests.cpp
  )

tsuki_target_link_libraries(TsukiChangeNamespaceTests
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
target_link_libraries(TsukiChangeNamespaceTests
  PRIVATE
  tsukiChangeNamespace
  )
