set(LLVM_LINK_COMPONENTS
  Support
  TargetParser
  )

add_tsuki_library(tsukiScalableStaticAnalysisTool
  Utils.cpp

  LINK_LIBS
  tsukiBasic
  tsukiScalableStaticAnalysisCore
  )
