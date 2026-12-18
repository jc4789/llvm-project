set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyGoogleModule STATIC
  AvoidNSObjectNewCheck.cpp
  AvoidThrowingObjCExceptionCheck.cpp
  AvoidUnderscoreInGoogletestNameCheck.cpp
  DefaultArgumentsCheck.cpp
  ExplicitMakePairCheck.cpp
  FloatTypesCheck.cpp
  FunctionNamingCheck.cpp
  GlobalNamesInHeadersCheck.cpp
  GlobalVariableDeclarationCheck.cpp
  GoogleTidyModule.cpp
  IntegerTypesCheck.cpp
  OverloadedUnaryAndCheck.cpp
  TodoCommentCheck.cpp
  UpgradeGoogletestCaseCheck.cpp
  UsingNamespaceDirectiveCheck.cpp

  LINK_LIBS
  tsukiTidy
  tsukiTidyMiscModule
  tsukiTidyModernizeModule
  tsukiTidyReadabilityModule
  tsukiTidyUtils

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyGoogleModule
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  )
