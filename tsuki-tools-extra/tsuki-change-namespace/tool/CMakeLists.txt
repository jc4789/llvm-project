include_directories(${CMAKE_CURRENT_SOURCE_DIR}/..)

set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_tool(tsuki-change-namespace
  TsukiChangeNamespace.cpp
  )
tsuki_target_link_libraries(tsuki-change-namespace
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
target_link_libraries(tsuki-change-namespace
  PRIVATE
  tsukiChangeNamespace
  )
