set( LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Option
  Support
  )

add_tsuki_tool(tsuki-check
  TsukiCheck.cpp
  )

tsuki_target_link_libraries(tsuki-check
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiDriver
  tsukiFrontend
  tsukiOptions
  tsukiRewriteFrontend
  tsukiSerialization
  tsukiStaticAnalyzerFrontend
  tsukiTooling
  tsukiToolingSyntax
  )
