set(LLVM_LINK_COMPONENTS
  support
  FrontendOpenMP
  )

add_tsuki_library(tsukiMove STATIC
  Move.cpp
  HelperDeclRefGraph.cpp

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiMove
  PRIVATE
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )

add_subdirectory(tool)
