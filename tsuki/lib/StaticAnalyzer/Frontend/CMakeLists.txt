include_directories( ${CMAKE_CURRENT_BINARY_DIR}/../Checkers )

set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiStaticAnalyzerFrontend
  AnalysisConsumer.cpp
  AnalyzerHelpFlags.cpp
  CheckerRegistry.cpp
  CreateCheckerManager.cpp
  FrontendActions.cpp
  ModelConsumer.cpp
  ModelInjector.cpp

  LINK_LIBS
  tsukiAST
  tsukiASTMatchers
  tsukiAnalysis
  tsukiBasic
  tsukiCrossTU
  tsukiFrontend
  tsukiLex
  tsukiStaticAnalyzerCheckers
  tsukiStaticAnalyzerCore

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
