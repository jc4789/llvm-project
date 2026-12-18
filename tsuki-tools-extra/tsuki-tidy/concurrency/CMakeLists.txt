set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyConcurrencyModule STATIC
  ConcurrencyTidyModule.cpp
  MtUnsafeCheck.cpp
  ThreadCanceltypeAsynchronousCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyConcurrencyModule
  PRIVATE
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )
