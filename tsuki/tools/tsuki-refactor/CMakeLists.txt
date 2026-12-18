set(LLVM_LINK_COMPONENTS
  Option
  Support
  )

add_tsuki_tool(tsuki-refactor
  TsukiRefactor.cpp
  TestSupport.cpp
  )

tsuki_target_link_libraries(tsuki-refactor
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  tsukiToolingRefactoring
  )
