set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_tool(pp-trace
  PPTrace.cpp
  PPCallbacksTracker.cpp

  DEPENDS
  TsukiDriverOptions
  )

tsuki_target_link_libraries(pp-trace
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiOptions
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )
