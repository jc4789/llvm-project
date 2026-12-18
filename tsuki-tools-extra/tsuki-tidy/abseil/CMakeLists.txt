set(LLVM_LINK_COMPONENTS
  support
  FrontendOpenMP
  )

add_tsuki_library(tsukiTidyAbseilModule STATIC
  AbseilTidyModule.cpp
  CleanupCtadCheck.cpp
  DurationAdditionCheck.cpp
  DurationComparisonCheck.cpp
  DurationConversionCastCheck.cpp
  DurationDivisionCheck.cpp
  DurationFactoryFloatCheck.cpp
  DurationFactoryScaleCheck.cpp
  DurationRewriter.cpp
  DurationSubtractionCheck.cpp
  DurationUnnecessaryConversionCheck.cpp
  FasterStrsplitDelimiterCheck.cpp
  NoInternalDependenciesCheck.cpp
  NoNamespaceCheck.cpp
  RedundantStrcatCallsCheck.cpp
  StrCatAppendCheck.cpp
  StringFindStartswithCheck.cpp
  StringFindStrContainsCheck.cpp
  TimeComparisonCheck.cpp
  TimeSubtractionCheck.cpp
  UpgradeDurationConversionsCheck.cpp
  UncheckedStatusOrAccessCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyAbseilModule
  PRIVATE
  tsukiAnalysisFlowSensitive
  tsukiAnalysisFlowSensitiveModels
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiTooling
  tsukiTransformer
  )
