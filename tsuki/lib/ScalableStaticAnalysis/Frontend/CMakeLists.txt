set(LLVM_LINK_COMPONENTS
  Support
  TargetParser
  )

add_tsuki_library(tsukiScalableStaticAnalysisFrontend
  TUSummaryExtractorFrontendAction.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiScalableStaticAnalysisAnalyses
  tsukiScalableStaticAnalysisCore
  tsukiSema
  )
