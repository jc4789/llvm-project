add_tsuki_library(tsukiAnalysisFlowSensitiveModels
  ChromiumCheckModel.cpp
  UncheckedOptionalAccessModel.cpp
  UncheckedStatusOrAccessModel.cpp

  LINK_LIBS
  tsukiAnalysis
  tsukiAnalysisFlowSensitive
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  )
