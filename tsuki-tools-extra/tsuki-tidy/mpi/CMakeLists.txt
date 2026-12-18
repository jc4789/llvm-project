set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyMPIModule STATIC
  BufferDerefCheck.cpp
  MPITidyModule.cpp
  TypeMismatchCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyMPIModule
  PRIVATE
  tsukiAnalysis
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiTooling
  tsukiStaticAnalyzerCheckers
  )
