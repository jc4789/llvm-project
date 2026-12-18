set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyPerformanceModule STATIC
  AvoidEndlCheck.cpp
  EnumSizeCheck.cpp
  ForRangeCopyCheck.cpp
  ImplicitConversionInLoopCheck.cpp
  InefficientAlgorithmCheck.cpp
  InefficientStringConcatenationCheck.cpp
  InefficientVectorOperationCheck.cpp
  MoveConstArgCheck.cpp
  MoveConstructorInitCheck.cpp
  NoAutomaticMoveCheck.cpp
  NoIntToPtrCheck.cpp
  NoexceptDestructorCheck.cpp
  NoexceptFunctionBaseCheck.cpp
  NoexceptMoveConstructorCheck.cpp
  NoexceptSwapCheck.cpp
  PerformanceTidyModule.cpp
  PreferSingleCharOverloadsCheck.cpp
  StringViewConversionsCheck.cpp
  TriviallyDestructibleCheck.cpp
  TypePromotionInMathFnCheck.cpp
  UnnecessaryCopyInitializationCheck.cpp
  UnnecessaryValueParamCheck.cpp
  UseStdMoveCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyPerformanceModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiAnalysis
  tsukiBasic
  tsukiLex
  )
