set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-query
  )

add_extra_unittest(TsukiQueryTests
  QueryEngineTest.cpp
  QueryParserTest.cpp
  )

tsuki_target_link_libraries(TsukiQueryTests
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiDynamicASTMatchers
  tsukiFrontend
  tsukiSerialization
  tsukiTooling
  )
target_link_libraries(TsukiQueryTests
  PRIVATE
  tsukiQuery
  )
